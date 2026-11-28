import { keyName } from '../core/keybindings';
import * as THREE from 'three';
import { sight } from './sight';
import { heldPose } from './heldPose';
import { CONFIG } from '../config';
import type { Intent } from '../core/intents';
import type { Handedness } from '../player/xrInput';
import { boltsOut, canTakeOff, liveOffset, fitsOn, inTheWay, mountsMissing, isGone, kitOnIt, stowedIn, looseLabel, looseMass, massAt, placeOf, placesOf, toolFor } from '../sim/parts';
import type { LoosePart, TruckState, WorldState } from '../sim/world';
import { lieOf, partShape, type PartsView, type RackSlot } from '../view/partsView';
import { SPECS, specOf } from '../sim/specs';
import { standOf, standRefusal, stands } from '../sim/stands';
import { standQuat } from '../view/standsView';
import { roomFor } from '../sim/cargo';
import { wayWords } from './bolting';
import type { ToolHand } from './toolkit';
import { len2 } from '../core/math';

/**
 * PARTS OFF THE TRUCKS, in your hands (renovation step R2; sim/parts.ts has the rules,
 * view/partsView.ts the shapes). What comes off by hand: a part held on by nothing but its
 * weight and a pin (the hoops, the load), or a bolted or screwed one once its bolts are out
 * (the spanner and the screwdriver: app/bolting.ts, step R3).
 *
 * VR
 *   - A grip on such a part on a truck takes it off, into that hand; a grip on one lying on
 *     the ground picks it up. It stays in the hand while the grip is held.
 *   - A heavy part (over `CONFIG.parts.oneHand` kg) in one hand only drags along the ground;
 *     the other hand's grip on it too and it is lifted between them, turned with your hands.
 *   - Brought to its place on a truck of the same make (a pale part shows it there), let go
 *     and it goes on. Anywhere else, let go and it lies on the ground.
 * Desktop
 *   - Look at the part and click: it comes off, or up off the ground. Carried before you.
 *   - Look at its place on a truck (the pale part shows) and click: it goes on. Click on the
 *     ground or Q: it is put down there.
 *
 * Nothing names a fault: the prompts say what a click does to which part.
 */
const C = CONFIG.parts;
const HANDS: Handedness[] = ['left', 'right'];

export interface PartFrame {
  state: WorldState;
  playerId: string;
  inXR: boolean;
  camera: THREE.Camera;
  hands: Record<Handedness, ToolHand>;
  /** VR: this hand is busy with something else (a tool, the hook, the kit, a control). */
  taken: Record<Handedness, boolean>;
  /** Desktop: the left button went down this frame (and nothing else took it); Q; nothing else carried. */
  click: boolean;
  /**
   * Desktop and a controller on foot (owner, 21 Nov 2026: "hold down the mouse to grab things
   * and let go to drop"): `click` is the left button (a controller's RT) pressed, which grabs;
   * `drop` that button let go, which puts down what is carried, as the old second click did.
   */
  drop?: boolean;
  putDown: boolean;
  free: boolean;
  /** Desktop: the key that turns the part you carry was pressed this frame (R: a quarter turn; with Shift, tipped over). */
  turn?: boolean;
  tip?: boolean;
  /** A truck's design frame as drawn (null: she is not drawn), and the ground's surface as it is now. */
  designOf: (id: string) => THREE.Object3D | null;
  surface: (x: number, z: number) => number;
}

/** A part you could take: off a truck (`truck`, `place`) or off the ground (`part`). */
interface Pick {
  truck?: TruckState;
  place?: string;
  part?: LoosePart;
  /** A new one off the parts yard's stock. */
  rack?: RackSlot;
  /** In plain words, for the prompt. */
  label: string;
}

const v = new THREE.Vector3();
const local = new THREE.Vector3();
const yawQuat = (yaw: number): THREE.Quaternion => new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 1, 0), yaw);

export class PartHands {
  /** What a click would do now (desktop), for the prompt line. */
  hint: string | null = null;
  /** The hot bar key a tool is on (desktop; '' for none): set by the app from the inventory. */
  keyOf: (tool: string) => string = () => '';
  /** Desktop, empty-handed: what holds the part you look at on (nothing to click: said only when the prompt has nothing else to say). */
  note: string | null = null;
  private readonly claimed: Record<Handedness, boolean> = { left: false, right: false };
  /** Where the parts in my own hands are this frame (world: the grip's place and the part's turn). */
  private readonly mine = new Map<string, { pos: THREE.Vector3; quat: THREE.Quaternion }>();
  /** VR: how the part in each hand is turned in that hand (set as it is taken, upright; then it turns with your wrist). */
  private readonly inHand = new Map<string, THREE.Quaternion>();
  /** Desktop: how the part you carry has been turned (R: about the upright; Shift+R: tipped over). */
  private readonly spun = new THREE.Quaternion();
  private spunFor: string | null = null;
  /** VR: the hand that has come to help lift a heavy part (it holds nothing of its own). */
  private helper: Handedness | null = null;

  constructor(
    private readonly view: PartsView,
    private readonly send: (control: string, value: number, extra?: Partial<Intent>) => void,
    private readonly pulse: (hand: Handedness, intensity: number, ms: number) => void,
  ) {}

  private held(f: { state: WorldState; playerId: string }, hand?: number): LoosePart | null {
    for (const o of Object.values(f.state.parts ?? {})) if (o.where === 'held' && o.holder === f.playerId && (hand === undefined || o.hand === hand)) return o;
    return null;
  }

  /**
   * Desktop, empty-handed: the eye's line meets a part you could take (off a truck, the ground, a
   * bed or the yard). The kit is picked by looking roughly toward a piece; a part only when
   * looked straight at, so then the part is meant, and the kit leaves the click to it.
   */
  aimed(f: PartFrameLite & { camera: THREE.Camera }): boolean {
    if (this.held(f)) return false;
    return !!this.looked(f, f.camera.getWorldPosition(new THREE.Vector3()), f.camera.getWorldDirection(new THREE.Vector3()));
  }

  /** You are carrying a part (desktop: nothing else is worked meanwhile). */
  holding(f: { state: WorldState; playerId: string }): boolean {
    return !!this.held(f);
  }

  /** Desktop: where the thing carried is (world), for the elastic hand to hold it (App); null if nothing. */
  handPoint(f: { state: WorldState; playerId: string }, out: THREE.Vector3): THREE.Vector3 | null {
    const k = this.held(f);
    const at = k ? this.mine.get(k.id) : null;
    return at ? out.copy(at.pos) : null;
  }

  /** A VR hand holds a part, helps lift one, or its grip was the parts' this press. */
  busy(f: { state: WorldState; playerId: string }, h: Handedness): boolean {
    return this.claimed[h] || this.helper === h || !!this.held(f, h === 'left' ? 0 : 1);
  }

  /** Whether a grip pressed with the hand here would be the parts' (so it must not pull you along). */
  wants(f: PartFrameLite, h: Handedness, pos: THREE.Vector3): boolean {
    if (this.busy(f, h)) return true;
    const other = this.held(f, h === 'left' ? 1 : 0);
    if (other && this.heavy(other) && this.nearPart(f, other, pos) < C.reach * 2) return true;
    return !!this.nearest(f, pos);
  }

  /** Some truck to address an intent to (an intent needs one; a part off the yard has none of its own). */
  private anyTruck(f: { state: WorldState }): string {
    return Object.keys(f.state.trucks)[0] ?? '';
  }

  /** VR: a hand on a part on a work stand, turning it (the hand's turn and place when it took hold). */
  private readonly turning: Record<Handedness, { id: string; from: THREE.Quaternion; at: THREE.Vector3; yaw: number; roll: number } | null> = { left: null, right: null };

  /** The work stand (its number) whose clamp is within reach of a hand letting a part go, if it would take it. */
  private standNear(f: PartFrameLite, o: LoosePart, p: THREE.Vector3): number | null {
    let best: number | null = null;
    let bestD: number = CONFIG.restore.stand.grab;
    stands().forEach((st, k) => {
      const d = p.distanceTo(new THREE.Vector3(st.x, st.y, st.z));
      if (d < bestD && !standRefusal(f.state, o, st.id)) [best, bestD] = [k, d];
    });
    return best;
  }

  /** Desktop: the work stand (its number) the eye's line points at, within reach. */
  private standLooked(f: PartFrameLite, o: LoosePart, from: THREE.Vector3, dir: THREE.Vector3): number | null {
    let best: number | null = null;
    let bestD: number = CONFIG.restore.stand.reach;
    stands().forEach((st, k) => {
      const c = new THREE.Vector3(st.x, st.y, st.z);
      const d = c.distanceTo(from);
      // (Within about the width of a part of the clamp, along the line.)
      const off = new THREE.Vector3().subVectors(c, from).cross(dir).length();
      if (d < bestD && off < 0.45 && c.clone().sub(from).dot(dir) > 0) [best, bestD] = [k, d];
    });
    void f;
    void o;
    return best;
  }

  /** Desktop: the part on a work stand the eye's line meets (to turn it), whatever is in your hands. */
  standPartAimed(f: PartFrameLite & { camera: THREE.Camera }): LoosePart | null {
    const pick = this.looked(f, f.camera.getWorldPosition(new THREE.Vector3()), f.camera.getWorldDirection(new THREE.Vector3()));
    return pick?.part?.where === 'stand' ? pick.part : null;
  }

  /** A make's name for the prompt (the yard's board says it too). */
  private makeOf(kind: string): string {
    return SPECS[kind]?.name ?? kind;
  }

  private heavy(o: LoosePart): boolean {
    return looseMass(o) > C.oneHand;
  }

  // ---- where things are ----

  /** A part's place on a truck (world): where its grip goes and her turn. Null if she is not drawn. */
  private placeAt(f: PartFrameLite, t: TruckState, place: string): { pos: THREE.Vector3; quat: THREE.Quaternion } | null {
    const design = f.designOf(t.id);
    const p = placeOf(t.spec, place);
    if (!design || !p) return null;
    return { pos: design.localToWorld(new THREE.Vector3(p.grip[0], p.grip[1] + liveOffset(t, p), p.grip[2])), quat: design.getWorldQuaternion(new THREE.Quaternion()) };
  }

  /** A loose part's pose (world), as it is drawn: in a hand, or lying. */
  private poseOf(f: PartFrameLite, o: LoosePart): { pos: THREE.Vector3; quat: THREE.Quaternion } | null {
    const g = partShape(o.kind, o.place);
    if (!g) return null;
    // On a work stand (sim/stands.ts): its middle at the clamp, as it sits on a truck, turned round its upright and tipped about the spindle.
    if (o.where === 'stand') {
      const st = standOf(o.on);
      if (!st) return null;
      const quat = standQuat(st.yaw, o.yaw, o.roll ?? 0);
      const mid = g.boundingBox!.getCenter(new THREE.Vector3()).applyQuaternion(quat);
      return { pos: new THREE.Vector3(st.x, st.y, st.z).sub(mid), quat };
    }
    // A part with a lifting eye (run 2, P7: an engine) stands upright on its foot, or hangs on a crane's hook by its eye.
    const P = placeOf(o.kind, o.place);
    if (P?.eye) {
      const up = P.grip[1] - (P.foot ?? P.grip[1]);
      if (o.where === 'lying') return { pos: new THREE.Vector3(o.at[0], f.surface(o.at[0], o.at[1]) + up, o.at[1]), quat: yawQuat(o.yaw) };
      if (o.where === 'hook') {
        const L = o.on ? f.state.trucks[o.on]?.winch.load : null;
        if (!L) return null;
        const quat = yawQuat(o.yaw);
        const off = new THREE.Vector3(P.eye[0] - P.grip[0], P.eye[1] - P.grip[1], P.eye[2] - P.grip[2]).applyQuaternion(quat);
        return { pos: new THREE.Vector3(...L.pos).sub(off), quat };
      }
      if (o.where === 'carried') {
        const t = o.on ? f.state.trucks[o.on] : null;
        const design = t ? f.designOf(t.id) : null;
        const F = t ? specOf(t).loadFloor : null;
        if (!design || !F) return null;
        return { pos: design.localToWorld(new THREE.Vector3(o.at[0], F.y + (o.lift ?? 0) + up, o.at[1])), quat: design.getWorldQuaternion(new THREE.Quaternion()).multiply(yawQuat(o.yaw)) };
      }
    }
    if (o.where === 'lying') {
      const l = lieOf(g);
      return { pos: new THREE.Vector3(o.at[0], f.surface(o.at[0], o.at[1]) + l.lift, o.at[1]), quat: yawQuat(o.yaw).multiply(l.quat) };
    }
    if (o.where === 'carried') {
      // On a truck's load floor: in her design frame, riding with her.
      const t = o.on ? f.state.trucks[o.on] : null;
      const design = t ? f.designOf(t.id) : null;
      const F = t ? specOf(t).loadFloor : null;
      if (!design || !F) return null;
      const l = lieOf(g);
      return { pos: design.localToWorld(new THREE.Vector3(o.at[0], F.y + (o.lift ?? 0) + l.lift, o.at[1])), quat: design.getWorldQuaternion(new THREE.Quaternion()).multiply(yawQuat(o.yaw)).multiply(l.quat) };
    }
    const own = o.holder === f.playerId ? this.mine.get(o.id) : null;
    if (own) return own;
    // Someone else has it: at their hand, as their pose says.
    // (A desktop player's out in front of them, not inside their body: app/heldPose.ts.)
    const pose = f.state.players[o.holder ?? '']?.pose;
    const held = { pos: new THREE.Vector3(), quat: new THREE.Quaternion() };
    if (!pose || !heldPose(pose, o.hand, held, 0.7)) return null;
    return { pos: held.pos, quat: yawQuat(Math.atan2(2 * (pose.head[6] * pose.head[4] + pose.head[3] * pose.head[5]), 1 - 2 * (pose.head[4] ** 2 + pose.head[5] ** 2))) };
  }

  /** A loose part's pose (world) as drawn, by its id: for the machine's own controls on it (view/generatorView.ts, app/generatorHands.ts). */
  poseOfPart(f: PartFrameLite, id: string): { pos: THREE.Vector3; quat: THREE.Quaternion } | null {
    const o = f.state.parts[id];
    return o ? this.poseOf(f, o) : null;
  }

  /** How far `p` is from a part as it stands (from its shape's box, in the part's own frame). */
  private distanceTo(g: THREE.BufferGeometry, pose: { pos: THREE.Vector3; quat: THREE.Quaternion }, p: THREE.Vector3): number {
    local.copy(p).sub(pose.pos).applyQuaternion(pose.quat.clone().invert());
    return g.boundingBox!.distanceToPoint(local);
  }

  private nearPart(f: PartFrameLite, o: LoosePart, p: THREE.Vector3): number {
    const g = partShape(o.kind, o.place);
    const pose = this.poseOf(f, o);
    return g && pose ? this.distanceTo(g, pose, p) : Infinity;
  }

  /** Everything that could be taken now: the hand parts still on trucks near you, and the parts lying about. */
  private *candidates(f: PartFrameLite, near: THREE.Vector3): Generator<Pick & { g: THREE.BufferGeometry; pose: { pos: THREE.Vector3; quat: THREE.Quaternion } }> {
    for (const t of Object.values(f.state.trucks)) {
      if (len2(t.pos[0] - near.x, t.pos[2] - near.z) > 12) continue;
      for (const p of placesOf(t.spec)) {
        // (Not one too heavy for hands: an engine goes on a crane's hook.)
        if (!canTakeOff(t, p.id, f.state) || massAt(t, p.id) > CONFIG.parts.handMost) continue;
        const g = partShape(t.spec, p.id);
        const pose = this.placeAt(f, t, p.id);
        if (g && pose) yield { truck: t, place: p.id, label: p.label, g, pose };
      }
    }
    for (const o of Object.values(f.state.parts ?? {})) {
      if (o.where === 'held' || o.where === 'hook' || looseMass(o) > CONFIG.parts.handMost) continue;
      const g = partShape(o.kind, o.place);
      const pose = this.poseOf(f, o);
      if (g && pose && pose.pos.distanceTo(near) < 12) yield { part: o, label: looseLabel(o), g, pose };
    }
    // The parts yard's stock.
    for (const s of this.view.slots) {
      if (s.pos.distanceTo(near) > 12) continue;
      const g = partShape(s.kind, s.place);
      if (g) yield { rack: s, label: s.label, g, pose: { pos: s.pos, quat: s.quat } };
    }
  }

  /** The truck whose load floor `p` (world) is over (a hand just above it), with where on it (her design frame), or null. */
  private floorAt(f: PartFrameLite, p: THREE.Vector3, above = 0.9): { truck: TruckState; x: number; z: number } | null {
    for (const t of Object.values(f.state.trucks)) {
      const F = specOf(t).loadFloor;
      const design = F ? f.designOf(t.id) : null;
      if (!F || !design || len2(t.pos[0] - p.x, t.pos[2] - p.z) > 10) continue;
      const l = design.worldToLocal(p.clone());
      if (Math.abs(l.x) < F.x + 0.25 && l.z > F.z[0] - 0.25 && l.z < F.z[1] + 0.25 && l.y > F.y - 0.15 && l.y < F.y + above) return { truck: t, x: l.x, z: l.z };
    }
    return null;
  }

  /** Desktop: the load floor the eye's line comes down on (within `CONFIG.parts.look`), or null. */
  private floorLooked(f: PartFrameLite, from: THREE.Vector3, dir: THREE.Vector3): { truck: TruckState; x: number; z: number } | null {
    for (let d = 0.5; d <= C.look + 1; d += 0.05) {
      const at = this.floorAt(f, from.clone().addScaledVector(dir, d), 0.05);
      if (at) return at;
    }
    return null;
  }

  /** A part's turn (rad about the upright) as one in her design frame. */
  private yawOn(f: PartFrameLite, t: TruckState, quat: THREE.Quaternion): number {
    const design = f.designOf(t.id);
    const q = design ? design.getWorldQuaternion(new THREE.Quaternion()).invert().multiply(quat) : quat;
    const ahead = new THREE.Vector3(0, 0, -1).applyQuaternion(q);
    return Math.atan2(-ahead.x, -ahead.z);
  }

  /** The part nearest a VR hand, within reach. */
  private nearest(f: PartFrameLite, p: THREE.Vector3): Pick | null {
    let best: Pick | null = null;
    const bestD: number = C.reach;
    let bestScore = Infinity;
    for (const c of this.candidates(f, p)) {
      const d = this.distanceTo(c.g, c.pose, p);
      // (A hand inside two parts at once, the hoops round the load, takes the one whose grip is nearer.)
      const score = d + 0.1 * c.pose.pos.distanceTo(p);
      if (d < bestD && score < bestScore) [best, bestScore] = [c, score];
    }
    return best;
  }

  /** The part the eye's line meets first (desktop), within `CONFIG.parts.look`. */
  private looked(f: PartFrameLite, from: THREE.Vector3, dir: THREE.Vector3): Pick | null {
    let best: Pick | null = null;
    let bestD: number = C.look;
    const ray = new THREE.Ray();
    for (const c of this.candidates(f, from)) {
      // (In the part's own frame, against its box.)
      const inv = c.pose.quat.clone().invert();
      ray.origin.copy(from).sub(c.pose.pos).applyQuaternion(inv);
      ray.direction.copy(dir).applyQuaternion(inv);
      const hit = ray.intersectBox(c.g.boundingBox!.clone().expandByScalar(0.03), v);
      const d = hit ? hit.distanceTo(ray.origin) : Infinity;
      // (Not one behind what your look meets: app/sight.ts.)
      if (d < bestD && sight.seenAt(d)) [best, bestD] = [c, d];
    }
    return best;
  }

  /**
   * Desktop, empty-handed: the part on a truck the eye's line meets that will not lift off yet, and
   * what holds it (so the player knows which tool to take, or what to take off first).
   */
  private heldOnBy(f: PartFrameLite, from: THREE.Vector3, dir: THREE.Vector3): string | null {
    let best: string | null = null;
    let bestD: number = C.look;
    const ray = new THREE.Ray();
    for (const t of Object.values(f.state.trucks)) {
      if (t.parts.tarp || len2(t.pos[0] - from.x, t.pos[2] - from.z) > 8) continue;
      for (const p of placesOf(t.spec)) {
        if (isGone(t, p.id) || canTakeOff(t, p.id, f.state)) continue;
        const g = partShape(t.spec, p.id);
        const pose = this.placeAt(f, t, p.id);
        if (!g || !pose) continue;
        const inv = pose.quat.clone().invert();
        ray.origin.copy(from).sub(pose.pos).applyQuaternion(inv);
        ray.direction.copy(dir).applyQuaternion(inv);
        const hit = ray.intersectBox(g.boundingBox!, v);
        const d = hit ? hit.distanceTo(ray.origin) : Infinity;
        if (d >= bestD || !sight.seenAt(d)) continue;
        bestD = d;
        const name = p.label.toLowerCase();
        const way = inTheWay(t, p);
        const tool = toolFor(p);
        const n = p.bolts.length - [...Array(p.bolts.length).keys()].filter((i) => boltsOut(t, p.id) & (1 << i)).length;
        best = way.parts.length
          ? `The ${name}: take off the ${wayWords(way.parts, null, this.keyOf)} first`
          : way.shut
            ? `The ${name}: ${specOf(t).cabTilt ? 'tip her cab forward' : 'open her bonnet'} to get at it`
            : p.cab && t.bonnet[0] && t.bonnet[1]
              ? `The ${name}: lower her cab to get at it`
            : kitOnIt(f.state, t, p.id)
              ? `The ${name}: take her kit off it first`
              : stowedIn(f.state, t, p.id)
                ? `The ${name}: take her things out of its lockers first`
              : tool
                ? `The ${name}: ${n} ${tool === 'spanner' ? 'bolt' : 'screw'}${n === 1 ? '' : 's'}. The ${tool}${this.keyOf(tool) ? ` (${this.keyOf(tool)})` : ''} undoes ${n === 1 ? 'it' : 'them'}`
                : null;
      }
    }
    return best;
  }

  /** The truck a held part could go on, with its place (world), if one is within `reach` of `p` (or, desktop, looked at). */
  private fitNear(
    f: PartFrameLite,
    o: LoosePart,
    p: THREE.Vector3,
    look?: { from: THREE.Vector3; dir: THREE.Vector3 },
    goes: (o: LoosePart, t: TruckState) => boolean = fitsOn,
  ): { truck: TruckState; pos: THREE.Vector3; quat: THREE.Quaternion } | null {
    let best: { truck: TruckState; pos: THREE.Vector3; quat: THREE.Quaternion } | null = null;
    let bestD = Infinity;
    for (const t of Object.values(f.state.trucks)) {
      if (!goes(o, t)) continue;
      const at = this.placeAt(f, t, o.place);
      if (!at) continue;
      let d: number;
      if (look) {
        // Looked at squarely enough, and near enough.
        const to = v.subVectors(at.pos, look.from);
        const angle = look.dir.angleTo(to);
        d = to.length() < C.look + 0.5 && angle < 0.3 && sight.seen(at.pos) ? angle : Infinity;
      } else d = at.pos.distanceTo(p) < C.fitReach ? at.pos.distanceTo(p) : Infinity;
      if (d < bestD) [best, bestD] = [{ truck: t, ...at }, d];
    }
    return best;
  }

  // ---- each frame on foot ----

  /** Works the parts from your hands. Returns whether the desktop's click was used. */
  update(f: PartFrame): boolean {
    this.hint = null;
    this.note = null;
    this.mine.clear();
    let ghost: { kind: string; place: string; pos: THREE.Vector3; quat: THREE.Quaternion } | null = null;
    let used = false;
    if (!f.state.parts) f.state.parts = {};
    const camPos = f.camera.getWorldPosition(new THREE.Vector3());
    const look = f.camera.getWorldDirection(new THREE.Vector3());
    const viewYaw = Math.atan2(-look.x, -look.z);

    if (f.inXR) {
      if (this.helper && !f.hands[this.helper].gripDown) this.helper = null;
      for (const h of HANDS) {
        const hand = f.hands[h];
        const idx = h === 'left' ? 0 : 1;
        if (!hand.gripDown) this.claimed[h] = false;
        if (!hand.tracked) continue;
        const o = this.held(f, idx);
        // Turning a part on a work stand (sim/stands.ts): the part follows the hand's turn, round its
        // upright and about the stand's spindle; pulled away from it, it comes off into the hand.
        const turn = this.turning[h];
        if (turn) {
          const on = f.state.parts[turn.id];
          const st = on?.where === 'stand' ? standOf(on.on) : undefined;
          if (!hand.gripDown || !on || !st) {
            this.turning[h] = null;
            continue;
          }
          if (hand.pos.distanceTo(turn.at) > CONFIG.restore.stand.grab) {
            this.send('partTake', idx, { targetId: this.anyTruck(f), ref: on.id });
            this.turning[h] = null;
            this.pulse(h, 0.6, 50);
            continue;
          }
          // (The hand's turn since it took hold, measured about the upright and about the spindle.)
          const d = hand.quat.clone().multiply(turn.from.clone().invert());
          const fwd = new THREE.Vector3(0, 0, -1).applyQuaternion(d);
          const dYaw = Math.atan2(-fwd.x, -fwd.z);
          const spindle = new THREE.Vector3(-Math.sin(st.yaw), 0, -Math.cos(st.yaw));
          const up = new THREE.Vector3(0, 1, 0).applyQuaternion(d);
          const dRoll = Math.atan2(up.clone().cross(new THREE.Vector3(0, 1, 0)).dot(spindle), up.y);
          const yaw = turn.yaw + dYaw;
          const roll = turn.roll - dRoll;
          if (Math.abs(yaw - on.yaw) + Math.abs(roll - (on.roll ?? 0)) > 0.02) this.send('standTurn', 1, { targetId: this.anyTruck(f), ref: on.id, args: [yaw, roll] });
          continue;
        }
        if (!o) {
          if (hand.gripPressed && !f.taken[h] && this.helper !== h) {
            // The other hand's heavy part: this one comes to help lift it.
            const other = this.held(f, 1 - idx);
            if (other && this.heavy(other) && this.nearPart(f, other, hand.pos) < C.reach * 2) {
              this.helper = h;
              this.pulse(h, 0.4, 30);
              continue;
            }
            const pick = this.nearest(f, hand.pos);
            // (A part on a work stand: the grip takes hold of it to turn it; pulled away, it comes off into the hand. Below.)
            if (pick?.part?.where === 'stand') {
              this.turning[h] = { id: pick.part.id, from: hand.quat.clone(), at: hand.pos.clone(), yaw: pick.part.yaw, roll: pick.part.roll ?? 0 };
              this.claimed[h] = true;
              this.pulse(h, 0.4, 30);
              continue;
            }
            if (pick?.truck && pick.place) this.send('partOff', idx, { targetId: pick.truck.id, ref: pick.place });
            else if (pick?.part) this.send('partTake', idx, { targetId: this.anyTruck(f), ref: pick.part.id });
            else if (pick?.rack) this.send('partNew', idx, { targetId: this.anyTruck(f), ref: `${pick.rack.kind}|${pick.rack.place}` });
            if (pick) {
              this.claimed[h] = true;
              this.pulse(h, 0.6, 50);
            }
          }
          continue;
        }
        // In the hand. Heavy and in one hand: it drags on the ground under the hand. With the
        // other hand helping: lifted between them, turned with the line between your hands.
        const helping = this.helper === (h === 'left' ? 'right' : 'left') && f.hands[this.helper].tracked;
        const g = partShape(o.kind, o.place);
        let pos = hand.pos.clone();
        // (As it is taken: upright, turned the way the hand points. After that it turns with your wrist, any way up.)
        let grip = this.inHand.get(o.id);
        if (!grip) {
          const fwd = v.set(0, 0, -1).applyQuaternion(hand.quat);
          grip = hand.quat.clone().invert().multiply(yawQuat(len2(fwd.x, fwd.z) > 0.2 ? Math.atan2(-fwd.x, -fwd.z) : viewYaw));
          this.inHand.set(o.id, grip);
        }
        // (A heavy part dragged in one hand stays upright: only its heading follows the hand.)
        let quat = hand.quat.clone().multiply(grip);
        if (this.heavy(o) && !helping) {
          const ahead = v.set(0, 0, -1).applyQuaternion(quat);
          quat = yawQuat(len2(ahead.x, ahead.z) > 0.2 ? Math.atan2(-ahead.x, -ahead.z) : viewYaw);
        }
        if (helping) {
          const b = f.hands[this.helper!].pos;
          pos = hand.pos.clone().add(b).multiplyScalar(0.5);
          const along = v.subVectors(b, hand.pos);
          quat = yawQuat(Math.atan2(-along.z, along.x));
        } else if (this.heavy(o) && g) {
          // (Its lowest corner on the ground, under the hand.)
          const ground = f.surface(pos.x, pos.z);
          const low = g.boundingBox!.clone().applyMatrix4(new THREE.Matrix4().makeRotationFromQuaternion(quat)).min.y;
          pos.y = Math.min(pos.y, ground - low + 0.01);
        }
        this.mine.set(o.id, { pos, quat });
        const fit = this.fitNear(f, o, pos);
        if (fit) ghost = { kind: o.kind, place: o.place, pos: fit.pos, quat: fit.quat };
        // (Over a truck's bed: it goes in it.)
        // (Let go at a work stand's clamp: it is clamped on it. sim/stands.ts.)
        const stand = fit ? null : this.standNear(f, o, hand.pos);
        // (Only if there is room for it there: sim/cargo.ts. Else it goes down where you are.)
        const over = fit || stand ? null : this.floorAt(f, hand.pos);
        const floor = over && roomFor(f.state, o, over.truck.id, over.x, over.z, this.yawOn(f, over.truck, quat)) ? over : null;
        if (!hand.gripDown) {
          if (fit) this.send('partFit', 1, { targetId: fit.truck.id, ref: o.id });
          else if (stand !== null) this.send('partStand', stand, { targetId: this.anyTruck(f), ref: o.id });
          else if (floor) this.send('partStow', 1, { targetId: floor.truck.id, ref: o.id, args: [floor.x, floor.z, this.yawOn(f, floor.truck, quat)] });
          else if (o.from === 'rack' && this.view.inYard(pos)) this.send('partReturn', 1, { targetId: this.anyTruck(f), ref: o.id });
          else {
            const ahead = v.set(0, 0, -1).applyQuaternion(quat);
            const yaw = Math.atan2(-ahead.x, -ahead.z);
            this.send('partLay', 1, { targetId: this.anyTruck(f), ref: o.id, args: [pos.x, pos.z, yaw] });
          }
          if (this.helper && this.helper !== h) this.helper = null;
          this.pulse(h, fit ? 0.9 : 0.4, fit ? 70 : 40);
        }
      }
    } else {
      const o = this.held(f);
      if (o) {
        // Carried before you, low in your view, turned the way you look; R turns it a quarter turn, Shift+R tips it over.
        if (this.spunFor !== o.id) {
          this.spunFor = o.id;
          this.spun.identity();
        }
        if (f.turn) this.spun.premultiply(new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 1, 0), Math.PI / 2));
        if (f.tip) this.spun.premultiply(new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(1, 0, 0), Math.PI / 2));
        const quat = yawQuat(viewYaw).multiply(this.spun);
        const pos = camPos.clone().add(new THREE.Vector3(0.12, -0.38, -0.95).applyQuaternion(f.camera.getWorldQuaternion(new THREE.Quaternion())));
        this.mine.set(o.id, { pos, quat });
        const fit = this.fitNear(f, o, pos, { from: camPos, dir: look });
        const label = looseLabel(o).toLowerCase();
        if (fit) {
          ghost = { kind: o.kind, place: o.place, pos: fit.pos, quat: fit.quat };
          this.hint = `Left click: put the ${label} on here`;
          if (f.drop) {
            this.send('partFit', 1, { targetId: fit.truck.id, ref: o.id });
            used = true;
          }
        } else {
          // Where you look on the ground (within a few metres), else a step ahead of your feet.
          let aim: THREE.Vector3 | null = null;
          for (let d = 0.4; d <= 4 && !aim; d += 0.08) {
            const p = camPos.clone().addScaledVector(look, d);
            if (p.y <= f.surface(p.x, p.z)) aim = p;
          }
          const at = aim ?? camPos.clone().addScaledVector(v.set(look.x, 0, look.z).normalize(), 1.4);
          // Looking into a truck's bed: in it. At the parts yard with a new one: back on the stock.
          // A work stand looked at (sim/stands.ts): the part clamped on it.
          const stand = this.standLooked(f, o, camPos, look);
          const standNo = stand !== null ? standRefusal(f.state, o, `stand-${stand}`) : null;
          const into = stand !== null ? null : this.floorLooked(f, camPos, look);
          // (Only if it fits there, among what she carries already: sim/cargo.ts.)
          const floor = into && roomFor(f.state, o, into.truck.id, into.x, into.z, this.yawOn(f, into.truck, quat)) ? into : null;
          const back = stand === null && !floor && o.from === 'rack' && !!aim && this.view.inYard(aim);
          // (Its place looked at, but what it hangs on is off her: say what goes back first. Change set 300.)
          const blocked = stand === null && !floor ? this.fitNear(f, o, pos, { from: camPos, dir: look }, (q, t) => !!mountsMissing(q, t)?.length) : null;
          const mounts = blocked ? mountsMissing(o, blocked.truck)! : [];
          this.hint =
            blocked
              ? `The ${label} hangs on her ${mounts.map((m) => m.label.toLowerCase()).join(' and ')}: put ${mounts.length > 1 ? 'those' : 'that'} back on first`
              : stand !== null
              ? standNo === 'heavy'
                ? `The ${label} is too heavy for the work stand`
                : standNo === 'taken'
                  ? 'There is a part on that stand already'
                  : `Left click: clamp the ${label} on the work stand`
              : floor
                ? `Left click: put the ${label} in the back of the truck`
                : into
                  ? `No room for the ${label} in the back of this truck`
                  : back
                    ? `Left click: put the ${label} back on the yard's stock`
                    : aim
                      ? `Left click: put the ${label} down here`
                      : '';
          if (f.drop && stand !== null) {
            if (!standNo) this.send('partStand', stand, { targetId: this.anyTruck(f), ref: o.id });
            used = true;
          } else if (f.drop && floor) {
            this.send('partStow', 1, { targetId: floor.truck.id, ref: o.id, args: [floor.x, floor.z, this.yawOn(f, floor.truck, quat)] });
            used = true;
          } else if (f.drop && back) {
            this.send('partReturn', 1, { targetId: this.anyTruck(f), ref: o.id });
            used = true;
          } else if ((f.drop && aim && !into) || f.putDown) {
            // (WHERE YOU LOOK DECIDES, docs/RESCUE_KIT_EASE_PLAN.md 6.4: a click at the ground puts it down there; Q, in front of you.)
            this.send('partLay', 1, { targetId: this.anyTruck(f), ref: o.id, args: [at.x, at.z, viewYaw] });
            used = true;
          }
        }
        // (Q, a controller's B: put it down in front of you. The right button only looks round.)
        this.hint = `${this.hint ? `${this.hint}     ` : ''}${keyName('putDown')}: put it down     R: turn it${o.note ? `     Mr. Hughes's note, "${o.note}"` : ''}`;
      } else if (f.free) {
        const pick = this.looked(f, camPos, look);
        if (pick) {
          const name = pick.label.toLowerCase();
          this.hint = pick.rack ? `Left click: take a new ${name} (${this.makeOf(pick.rack.kind)})` : pick.part ? `Left click: pick up the ${name}${pick.part.note ? `     Mr. Hughes's note, "${pick.part.note}"` : ''}` : `Left click: take off the ${name}`;
          if (f.click) {
            if (pick.truck && pick.place) this.send('partOff', 1, { targetId: pick.truck.id, ref: pick.place });
            else if (pick.part) this.send('partTake', 1, { targetId: this.anyTruck(f), ref: pick.part.id });
            else if (pick.rack) this.send('partNew', 1, { targetId: this.anyTruck(f), ref: `${pick.rack.kind}|${pick.rack.place}` });
            used = true;
          }
        } else this.note = this.heldOnBy(f, camPos, look);
      }
    }
    // (A part let go is taken afresh next time: upright again.)
    for (const id of this.inHand.keys()) if (!this.mine.has(id)) this.inHand.delete(id);
    this.view.showGhost(ghost?.kind ?? null, ghost?.place ?? null, ghost?.pos, ghost?.quat);
    return used;
  }

  /** In the seat: nothing is worked; a part you were carrying is put down where you got in. */
  idle(f: { state: WorldState; playerId: string; camera: THREE.Camera }): void {
    this.hint = null;
    this.note = null;
    this.mine.clear();
    this.helper = null;
    this.view.showGhost(null, null);
    const o = this.held(f);
    if (!o) return;
    const p = f.camera.getWorldPosition(new THREE.Vector3());
    this.send('partLay', 1, { targetId: this.anyTruck(f), ref: o.id, args: [p.x - 1.8, p.z, 0] });
  }

  /** Every frame, after `update` or `idle`: each loose part's mesh put where it is. */
  draw(f: PartFrameLite): void {
    const parts = f.state.parts ?? {};
    this.view.prune(parts);
    for (const o of Object.values(parts)) {
      const m = this.view.mesh(o);
      if (!m) continue;
      const pose = this.poseOf(f, o);
      m.visible = !!pose;
      if (!pose) continue;
      m.position.copy(pose.pos);
      m.quaternion.copy(pose.quat);
    }
  }
}

/** What finding and drawing the parts needs of the world. */
export interface PartFrameLite {
  state: WorldState;
  playerId: string;
  designOf: (id: string) => THREE.Object3D | null;
  surface: (x: number, z: number) => number;
}
