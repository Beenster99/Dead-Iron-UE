import * as THREE from 'three';
import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import type { Vec3 } from '../core/math';
import { poseFromCode } from '../player/handGesture';
import type { PlayerPose, PlayerState, WorldState } from '../sim/world';
import { armGeometry, decodeLook, handGeometries, headGeometry, lookFromId, torsoGeometry, legGeometry } from './avatarOutfits';
import { flatMaterial } from './geometry';
import { worksOf } from './truck/works';
import { designToWorld } from '../sim/vehicle';

const COLORS = [0xd8582a, 0x2a8ad8, 0x3aa84a, 0xc8a020, 0x9a4ad0, 0x20a8a0];

/** A player's colour (name tag, hat accent): from the number in their id, the same for everyone. */
export function playerColor(id: EntityId): number {
  const n = Number(/(\d+)$/.exec(id)?.[1] ?? 1);
  return COLORS[(n - 1 + COLORS.length) % COLORS.length];
}

interface Avatar {
  root: THREE.Group;
  /** Head position and orientation (eased toward the pose); `face` hangs in it. */
  head: THREE.Group;
  face: THREE.Mesh;
  /** Hangs from the neck, turned to `bodyYaw` and leaning toward the waist. */
  torso: THREE.Mesh;
  /** Arms: upper arm from the shoulder to the elbow, forearm from the elbow to the hand. */
  upper: [THREE.Mesh, THREE.Mesh];
  fore: [THREE.Mesh, THREE.Mesh];
  left: THREE.Mesh;
  right: THREE.Mesh;
  /** Legs (desktop players; hidden otherwise): hip to knee, knee to the boot's sole. Where the feet last were, and how far through a stride. */
  thigh: [THREE.Mesh, THREE.Mesh];
  shin: [THREE.Mesh, THREE.Mesh];
  lastFeet: THREE.Vector3;
  stride: number;
  /** The torso's heading (rad): follows the head's, lagging. */
  bodyYaw: number;
  look: number;
  tag: THREE.Sprite;
  tagName: string;
  fresh: boolean;
}

/** One vertex-coloured material for every figure (their colours are in the geometry), and your own hands. */
let figureMat: THREE.Material | null = null;
export const figureMaterial = (): THREE.Material => (figureMat ??= flatMaterial());
const DOWN = new THREE.Vector3(0, -1, 0);
const FWD = new THREE.Vector3(0, 0, -1);
/** How high the figure lies above the ground on its back (m): its body's thickness over the floor. */
const LIE_Y = 0.09;
const Y = new THREE.Vector3(0, 1, 0);

/**
 * Players' figures (Workboat World's avatar system: looks in avatarOutfits.ts, sizes in
 * CONFIG.avatar), an upper-body figure each:
 *   - the head where their head is, turned as it is;
 *   - the torso hanging from the neck right under the head (so the head can't come off it),
 *     turned toward where they look but lagging, leaning when the head is off the feet;
 *   - two-part arms: the elbow is worked out from the shoulder and the hand (two bones of
 *     fixed length: the law of cosines gives how far along and how far out the elbow sits,
 *     bent down, out and back like a real one). A hand beyond reach stretches the forearm;
 *   - their hands: VR hands where their controllers are, in their gesture (relaxed, a fist,
 *     pointing, the finger); a desktop player's on the steering wheel's rim while they
 *     drive, otherwise hanging relaxed at their sides;
 *   - their name over the head, on a tag edged in their colour.
 * Positions ease toward each new pose. Your own figure isn't drawn (you see your own hands,
 * player/ownHands.ts); the slice is one player, so for now a figure is only seen as the
 * "twin" (App: ?twin=1), which stands in front of you and copies you, for checking it.
 */
export class AvatarsView {
  readonly group = new THREE.Group();
  private readonly avatars = new Map<EntityId, Avatar>();
  private readonly tmpV = new THREE.Vector3();
  private readonly tmpQ = new THREE.Quaternion();
  private readonly yawQ = new THREE.Quaternion();
  private readonly bodyQ = new THREE.Quaternion();
  private readonly neck = new THREE.Vector3();
  private readonly waist = new THREE.Vector3();
  private readonly shoulder = new THREE.Vector3();
  private readonly hand = new THREE.Vector3();
  private readonly elbow = new THREE.Vector3();
  private readonly dir = new THREE.Vector3();
  private readonly bend = new THREE.Vector3();
  private readonly hip = new THREE.Vector3();
  private readonly foot = new THREE.Vector3();
  private readonly legFwd = new THREE.Vector3();
  private readonly legRight = new THREE.Vector3();
  private readonly legMove = new THREE.Vector3();

  /**
   * Legs (Workboat World's), on desktop players: from the hips at the waist down to the feet,
   * each a thigh and a shin, the knee placed as the elbows are (two bones of fixed length),
   * bending forward. The feet are on the floor under the hips, striding as the figure moves;
   * sitting in the cab the floor is nearer the hips, so the knees come up and forward.
   */
  private placeLegs(a: Avatar, on: boolean, dt: number, seated = false, lying = false): void {
    const c = CONFIG.avatar;
    for (const m of [...a.thigh, ...a.shin]) m.visible = on;
    if (!on) return;
    const yaw = a.bodyYaw;
    const fwd = this.legFwd.set(-Math.sin(yaw), 0, -Math.cos(yaw));
    const right = this.legRight.set(Math.cos(yaw), 0, -Math.sin(yaw));
    const moved = this.tmpV.subVectors(a.root.position, a.lastFeet).setY(0);
    a.lastFeet.copy(a.root.position);
    // (In a seat the figure goes with the truck: the feet stay on the pedals, not walking.)
    const speed = dt > 0 && !seated ? Math.min(3, moved.length() / dt) : 0;
    const st = c.stride;
    a.stride += speed * dt * st.perM * Math.PI;
    const swing = Math.min(1, speed / 1.2) * st.length * 0.5;
    if (speed > 0.05) this.legMove.copy(moved).normalize();
    else this.legMove.copy(fwd);
    // (Sitting in a seat, the hips are low over the floor: the feet go out in front, as on the pedals.
    // Only in a seat: a crouch has the hips as low, and looked like sitting. Change set 240.)
    const sat = seated ? Math.min(1, Math.max(0, 1 - (this.waist.y - 0.45) / 0.35)) : 0;
    for (const i of [0, 1] as const) {
      const s = i ? 1 : -1;
      const hip = this.hip.copy(right).multiplyScalar(s * c.hipHalf).add(this.waist);
      const ph = a.stride + (i ? Math.PI : 0);
      const foot = this.foot.copy(hip).setY(0).addScaledVector(fwd, 0.03 + 0.45 * sat).addScaledVector(this.legMove, Math.sin(ph) * swing);
      foot.y += Math.max(0, Math.cos(ph)) * st.lift * Math.min(1, speed / 0.6);
      // On your back: the legs straight out along the ground behind the head, a little apart.
      if (lying) foot.copy(hip).addScaledVector(fwd, -(c.thigh + c.shin) * 0.97).addScaledVector(right, s * 0.05).setY(LIE_Y);
      const L1 = c.thigh;
      const L2 = c.shin;
      this.dir.subVectors(foot, hip);
      const dist = this.dir.length();
      this.dir.divideScalar(dist || 1);
      const reach = Math.min(Math.max(dist, Math.abs(L1 - L2) + 0.01), (L1 + L2) * 0.999);
      const along = (L1 * L1 - L2 * L2 + reach * reach) / (2 * reach);
      const out = Math.sqrt(Math.max(0, L1 * L1 - along * along));
      this.bend.copy(fwd).addScaledVector(right, s * 0.15);
      this.bend.addScaledVector(this.dir, -this.bend.dot(this.dir));
      if (this.bend.lengthSq() < 1e-6) this.bend.copy(fwd);
      this.bend.normalize();
      const knee = this.elbow.copy(hip).addScaledVector(this.dir, along).addScaledVector(this.bend, out);
      this.yawQ.setFromAxisAngle(Y, yaw);
      a.thigh[i].position.copy(hip);
      a.thigh[i].quaternion.setFromUnitVectors(DOWN, this.tmpV.subVectors(knee, hip).normalize()).multiply(this.yawQ);
      // The shin to the foot (stretching a little if the foot is out of reach), the boot's toe forward.
      this.tmpV.subVectors(foot, knee);
      const sl = this.tmpV.length();
      a.shin[i].position.copy(knee);
      a.shin[i].quaternion.setFromUnitVectors(DOWN, this.tmpV.divideScalar(sl || 1)).multiply(this.yawQ);
      a.shin[i].scale.set(1, Math.min(1.25, Math.max(0.3, sl / L2)), 1);
    }
  }

  sync(state: WorldState, ownId: EntityId | null, dt: number, seatFrame?: (truck: string) => THREE.Object3D | null): void {
    const c = CONFIG.avatar;
    const seen = new Set<EntityId>();
    for (const p of Object.values(state.players)) {
      if (p.id === ownId || !p.pose) continue;
      seen.add(p.id);
      // In a seat: the pose on the truck as she is drawn here, not where she was when it was sent.
      const frame = p.pose.seat && seatFrame ? seatFrame(p.pose.seat.truck) : null;
      const pose = frame ? onTruck(p.pose, frame) : p.pose;
      const look = p.look ?? lookFromId(p.id);
      let a = this.avatars.get(p.id);
      if (a && a.look !== look) {
        this.remove(p.id, a);
        a = undefined;
      }
      a ??= this.create(p.id, look);
      // (Eased toward a pose sent over the network, to hide its steps; not in a seat, where it is fixed to her and would trail behind her.)
      const k = a.fresh || frame ? 1 : Math.min(1, dt * 15);
      a.root.position.lerp(this.tmpV.fromArray(pose.position), k);
      const h = pose.head;
      a.head.position.lerp(this.tmpV.set(h[0] - a.root.position.x, h[1] - a.root.position.y, h[2] - a.root.position.z), k);
      a.head.quaternion.slerp(this.tmpQ.set(h[3], h[4], h[5], h[6]), k);
      if (a.tagName !== p.name) drawTag(a, p.name);
      a.tag.position.set(a.head.position.x, a.head.position.y + 0.38, a.head.position.z);

      // The torso's heading: toward the head's, lagging, never twisted more than maxTwistDeg.
      const f = this.dir.copy(FWD).applyQuaternion(a.head.quaternion);
      const headYaw = Math.atan2(-f.x, -f.z);
      if (a.fresh) a.bodyYaw = headYaw;
      let d = wrap(headYaw - a.bodyYaw);
      a.bodyYaw += d * Math.min(1, dt * c.bodyTurnRate);
      d = wrap(headYaw - a.bodyYaw);
      const max = (c.maxTwistDeg * Math.PI) / 180;
      if (Math.abs(d) > max) a.bodyYaw = headYaw - Math.sign(d) * max;
      // Hung from the neck, right under the head; the waist part way back over the feet.
      this.neck.copy(a.head.position);
      this.neck.y -= c.neckDrop;
      // ON YOUR BACK (eyes within `lieEye` of the feet, and not in a seat): the body lies along the
      // ground behind the head, as the head faces, not hanging down through the floor. Change set 240.)
      const eye = h[1] - pose.position[1];
      const seatedNow = Object.values(state.trucks).some((t) => t.driver === p.id || t.passenger === p.id);
      const lying = !seatedNow && !pose.left && !pose.right && eye < c.lieEye;
      if (lying) {
        this.neck.y = Math.max(this.neck.y, LIE_Y + 0.08);
        this.waist.set(this.neck.x - Math.sin(a.bodyYaw) * c.torsoLength * -1, LIE_Y + 0.08, this.neck.z - Math.cos(a.bodyYaw) * c.torsoLength * -1);
      } else this.waist.set(this.neck.x * (1 - c.lean), this.neck.y - c.torsoLength, this.neck.z * (1 - c.lean));
      this.dir.subVectors(this.waist, this.neck).normalize();
      // (Lying: turned half way round about its own length, so it lies on its back, not on its face.)
      this.yawQ.setFromAxisAngle(Y, a.bodyYaw + (lying ? Math.PI : 0));
      this.bodyQ.setFromUnitVectors(DOWN, this.dir).multiply(this.yawQ);
      a.torso.position.copy(this.neck);
      a.torso.quaternion.copy(this.bodyQ);

      // (A desktop player has no tracked hands: that is who gets legs.)
      const seated = Object.values(state.trucks).some((t) => t.driver === p.id || t.passenger === p.id);
      this.placeLegs(a, !pose.left && !pose.right, dt, seated, lying);

      const held = heldHands(p, state);
      const L1 = c.upperArm;
      const L2 = c.forearm;
      for (const [i, mesh, s] of [
        [0, a.left, -1],
        [1, a.right, 1],
      ] as const) {
        const tracked = i === 0 ? pose.left : pose.right;
        const hq = i === 0 ? pose.leftQ : pose.rightQ;
        const at = tracked ?? held?.[i] ?? null;
        this.shoulder.set(s * c.shoulderHalf, -c.shoulderDrop, 0).applyQuaternion(this.bodyQ).add(this.neck);
        if (at) {
          // Hands snap fast toward a new grip, then follow it.
          mesh.position.lerp(this.tmpV.set(at[0] - a.root.position.x, at[1] - a.root.position.y, at[2] - a.root.position.z), a.fresh ? 1 : Math.min(1, dt * 20));
        } else {
          // Nothing to hold: hanging relaxed at the side, a little forward.
          mesh.position.copy(this.tmpV.set(s * 0.03, -(L1 + L2) * 0.97, -0.06).applyQuaternion(this.bodyQ).add(this.shoulder));
        }
        this.hand.copy(mesh.position);
        // The elbow (two-bone reach): along the shoulder-hand line by `along`, out from it by `out`.
        this.dir.subVectors(this.hand, this.shoulder);
        const dist = this.dir.length();
        this.dir.divideScalar(dist || 1);
        const reach = Math.min(Math.max(dist, Math.abs(L1 - L2) + 0.01), (L1 + L2) * 0.999);
        const along = (L1 * L1 - L2 * L2 + reach * reach) / (2 * reach);
        const out = Math.sqrt(Math.max(0, L1 * L1 - along * along));
        // Elbows bend down, out to the side and back, in the body's axes.
        this.bend.set(s * 0.5, -1, 0.4).applyQuaternion(this.bodyQ);
        this.bend.addScaledVector(this.dir, -this.bend.dot(this.dir));
        if (this.bend.lengthSq() < 1e-6) this.bend.set(s, 0, 0).applyQuaternion(this.bodyQ);
        this.bend.normalize();
        this.elbow.copy(this.shoulder).addScaledVector(this.dir, along).addScaledVector(this.bend, out);
        const up = a.upper[i];
        up.position.copy(this.shoulder);
        up.quaternion.setFromUnitVectors(DOWN, this.tmpV.subVectors(this.elbow, this.shoulder).normalize());
        // The forearm runs to the hand itself; beyond reach it stretches.
        const fore = a.fore[i];
        this.tmpV.subVectors(this.hand, this.elbow);
        const fl = this.tmpV.length();
        fore.position.copy(this.elbow);
        fore.quaternion.setFromUnitVectors(DOWN, this.tmpV.divideScalar(fl || 1));
        fore.scale.set(1, Math.max(0.2, fl / L2), 1);
        // Turned as their real hand is (VR); otherwise along the forearm.
        if (hq && tracked) mesh.quaternion.slerp(this.tmpQ.set(hq[0], hq[1], hq[2], hq[3]), a.fresh ? 1 : Math.min(1, dt * 20));
        else mesh.quaternion.setFromUnitVectors(FWD, this.tmpV);
        // The hand's gesture (VR); a desktop player's hands grip what they hold.
        const poseName = tracked ? poseFromCode(pose.poses?.[i]) : held ? 'fist' : 'rest';
        mesh.geometry = handGeometries(a.look, s)[poseName];
      }
      a.fresh = false;
    }
    for (const [id, a] of this.avatars) if (!seen.has(id)) this.remove(id, a);
  }

  private remove(id: EntityId, a: Avatar): void {
    this.group.remove(a.root);
    (a.tag.material.map as THREE.Texture).dispose();
    a.tag.material.dispose();
    // (The hands' geometries are shared, per look and pose.)
    for (const m of [a.face, a.torso, ...a.upper, ...a.fore, ...a.thigh, ...a.shin]) m.geometry.dispose();
    this.avatars.delete(id);
  }

  private create(id: EntityId, look: number): Avatar {
    const color = playerColor(id);
    const l = decodeLook(look);
    const mat = figureMaterial();
    const root = new THREE.Group();
    root.name = `avatar:${id}`;
    const head = new THREE.Group();
    const face = new THREE.Mesh(headGeometry(l, color), mat);
    head.add(face);
    const torso = new THREE.Mesh(torsoGeometry(l, color), mat);
    const c = CONFIG.avatar;
    const upper: [THREE.Mesh, THREE.Mesh] = [new THREE.Mesh(armGeometry(l, c.upperArm, false), mat), new THREE.Mesh(armGeometry(l, c.upperArm, false), mat)];
    const fore: [THREE.Mesh, THREE.Mesh] = [new THREE.Mesh(armGeometry(l, c.forearm, true), mat), new THREE.Mesh(armGeometry(l, c.forearm, true), mat)];
    const thigh: [THREE.Mesh, THREE.Mesh] = [new THREE.Mesh(legGeometry(l, c.thigh, false), mat), new THREE.Mesh(legGeometry(l, c.thigh, false), mat)];
    const shin: [THREE.Mesh, THREE.Mesh] = [new THREE.Mesh(legGeometry(l, c.shin, true), mat), new THREE.Mesh(legGeometry(l, c.shin, true), mat)];
    for (const m of [...thigh, ...shin]) m.visible = false;
    const left = new THREE.Mesh(handGeometries(look, -1).rest, mat);
    const right = new THREE.Mesh(handGeometries(look, 1).rest, mat);
    const canvas = document.createElement('canvas');
    canvas.width = 256;
    canvas.height = 64;
    const tex = new THREE.CanvasTexture(canvas);
    tex.colorSpace = THREE.SRGBColorSpace;
    const tag = new THREE.Sprite(new THREE.SpriteMaterial({ map: tex, transparent: true, depthWrite: false, fog: false, toneMapped: false }));
    tag.scale.set(0.6, 0.15, 1);
    tag.userData.color = color;
    root.add(head, torso, ...upper, ...fore, ...thigh, ...shin, left, right, tag);
    this.group.add(root);
    const a: Avatar = { root, head, face, torso, upper, fore, left, right, thigh, shin, lastFeet: new THREE.Vector3(), stride: 0, bodyYaw: 0, look, tag, tagName: '', fresh: true };
    this.avatars.set(id, a);
    return a;
  }
}

/**
 * Where an untracked (desktop) player's hands are: on the steering wheel's rim while they
 * drive. [left, right] in the world, or null.
 */
function heldHands(p: PlayerState, state: WorldState): [Vec3, Vec3] | null {
  const t = Object.values(state.trucks).find((tr) => tr.driver === p.id);
  if (!t || p.pose?.offset) return null;
  // Her own wheel (each kind's cab has its wheel in its own place: view/truck/works.ts), given in
  // her design frame: designToWorld takes it from there to the world, as she lies.
  const S = worksOf(t.spec).cab.steering;
  const tilt = new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(1, 0, 0), S.tilt);
  const rim = (x: number): Vec3 => {
    const v = new THREE.Vector3(x * S.radius * 0.94, S.radius * 0.35, 0).applyQuaternion(tilt).add(new THREE.Vector3(...S.centre));
    return designToWorld(t, [v.x, v.y, v.z]);
  };
  return [rim(-1), rim(1)];
}

/** An angle wrapped to -pi..pi. */
function wrap(a: number): number {
  return Math.atan2(Math.sin(a), Math.cos(a));
}

/** Draw a name on the avatar's tag: white text on a dark pill edged in the avatar colour. */
function drawTag(a: Avatar, name: string): void {
  a.tagName = name;
  const map = a.tag.material.map as THREE.CanvasTexture;
  const canvas = map.image as HTMLCanvasElement;
  const g = canvas.getContext('2d');
  if (!g) return;
  const w = canvas.width;
  const h = canvas.height;
  g.clearRect(0, 0, w, h);
  g.font = 'bold 34px system-ui, sans-serif';
  const tw = Math.min(w - 12, g.measureText(name).width + 36);
  const x = (w - tw) / 2;
  g.fillStyle = 'rgba(14, 22, 26, 0.75)';
  g.beginPath();
  g.roundRect(x, 6, tw, h - 12, (h - 12) / 2);
  g.fill();
  g.lineWidth = 4;
  g.strokeStyle = `#${(a.tag.userData.color as number).toString(16).padStart(6, '0')}`;
  g.stroke();
  g.fillStyle = '#f2f5f5';
  g.textAlign = 'center';
  g.textBaseline = 'middle';
  g.fillText(name, w / 2, h / 2 + 1, tw - 20);
  map.needsUpdate = true;
}

/** A seated player's pose (its `seat`, in her design frame), in the world as `frame` (her design frame as drawn) stands now. */
function onTruck(pose: PlayerPose, frame: THREE.Object3D): PlayerPose {
  const S = pose.seat!;
  frame.updateWorldMatrix(true, false);
  const q = frame.getWorldQuaternion(new THREE.Quaternion());
  const at = (p: readonly number[] | null): [number, number, number] | null => (p ? (frame.localToWorld(new THREE.Vector3(p[0], p[1], p[2])).toArray() as [number, number, number]) : null);
  const turn = (r: readonly number[] | null): [number, number, number, number] | null => (r ? (q.clone().multiply(new THREE.Quaternion(r[0], r[1], r[2], r[3])).toArray() as [number, number, number, number]) : null);
  const head = at(S.head)!;
  const hq = turn(S.head.slice(3))!;
  return { ...pose, position: [head[0], head[1] - 1.2, head[2]], head: [...head, ...hq] as PlayerPose['head'], left: at(S.left), right: at(S.right), leftQ: turn(S.leftQ), rightQ: turn(S.rightQ) };
}
