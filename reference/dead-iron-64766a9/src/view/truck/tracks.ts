import * as THREE from 'three';
import type { VehicleSpec } from '../../sim/specs';
import { part } from '../geometry';
import { len2 } from '../../core/math';

/**
 * A TRACKED VEHICLE'S RUNNING GEAR AS DRAWN (run 4; the model is sim/vehicle.ts, CONFIG.truck.track).
 *
 * Two draw calls for all of it, however many wheels she has:
 *  - her ROAD WHEELS, every one the same shape, as instances (each where the model's spring
 *    has it, turning with its track);
 *  - her TRACKS' PLATES, as instances: each side's plates are laid at even spaces round that
 *    side's run (round the idler at the bow, under each road wheel wherever its spring has it,
 *    round the sprocket at the tail and back along the top), and moved along it by as far as
 *    the track has turned, so the track is seen to go round and to follow the ground.
 */
/** How a side's track is to be drawn: on and tight, slack, thrown off its sprocket, or parted and lying on the ground. */
export type TrackLook = 'on' | 'slack' | 'thrown' | 'broken';
const NO_LOOK: readonly TrackLook[] = ['on', 'on'];

export interface TrackRun {
  idler: { z: number; y: number; r: number };
  sprocket: { z: number; y: number; r: number };
  /** The height of the top run's middle line. */
  top: number;
  plate: { long: number; thick: number; bar: number };
  /** About how far apart the plates are (m): the number to a side is the run's length over this. */
  pitch: number;
}

const m4 = new THREE.Matrix4();
const q = new THREE.Quaternion();
const p = new THREE.Vector3();
const ONE = new THREE.Vector3(1, 1, 1);
const X = new THREE.Vector3(1, 0, 0);
const HALF_TURN = new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 1, 0), Math.PI);

export class TrackGear {
  readonly root = new THREE.Group();
  private readonly wheels: THREE.InstancedMesh;
  private readonly plates: THREE.InstancedMesh;
  /** The plates to a side, and how far each track has gone round (m). */
  private readonly count: number;
  private readonly travel = [0, 0];
  /** A side's run as points (z, y), and the length along it to each. */
  private readonly run: number[] = [];
  private readonly along: number[] = [];
  private readonly plateColour: THREE.Color;
  private readonly mud = new THREE.Color(0x4b3f2e);

  constructor(
    private readonly spec: VehicleSpec,
    private readonly R: TrackRun,
    wheel: THREE.BufferGeometry,
    wheelMaterial: THREE.Material,
  ) {
    const TR = spec.track!;
    const n = TR.stations.length * 2;
    this.wheels = new THREE.InstancedMesh(wheel, wheelMaterial, n);
    this.wheels.name = 'roadWheels';
    // A plate: flat steel the track's width across, with a bar across its outer face (its outer face is its -y).
    const L = R.plate;
    const plate = new THREE.BoxGeometry(TR.width, L.thick, L.long).translate(0, 0, 0);
    const bar = new THREE.BoxGeometry(TR.width, L.bar, L.long * 0.28).translate(0, -(L.thick + L.bar) / 2, 0);
    const horn = new THREE.BoxGeometry(0.05, 0.08, L.long * 0.5).translate(0, L.thick / 2 + 0.04, 0);
    const geo = mergePlain([plate, bar, horn]);
    const mat = new THREE.MeshLambertMaterial({ color: 0x3b3c3a, flatShading: true });
    this.plateColour = mat.color.clone();
    // (The run's length standing, for how many plates go round it.)
    this.lay(TR.stations.map(() => spec.wheel.radius));
    this.count = Math.max(8, Math.round(this.along[this.along.length - 1] / R.pitch));
    this.plates = new THREE.InstancedMesh(geo, mat, this.count * 2);
    this.plates.name = 'trackPlates';
    // (They move every frame and reach well beyond their first place: never culled by it.)
    this.wheels.frustumCulled = this.plates.frustumCulled = false;
    this.root.add(this.wheels, this.plates);
  }

  /** One side's run as it is now, from the heights of that side's road wheels' middles (front first): fills `run` and `along`. */
  private lay(wheelY: number[], look: TrackLook = 'on'): void {
    const { idler: I, sprocket: S, top, plate } = this.R;
    const TR = this.spec.track!;
    const r = this.run;
    r.length = 0;
    const add = (z: number, y: number): void => void r.push(z, y);
    if (look === 'broken') {
      // PARTED: it has run off her and lies flat on the ground, out from under her bow and back past her tail (there and back, as a flat loop).
      const len = (S.z - I.z) * 2 + 2;
      add(I.z - 0.6, plate.thick / 2 + 0.002);
      add(I.z - 0.6 + len / 2, plate.thick / 2 + 0.002);
      add(I.z - 0.6 + len, plate.thick / 2 + 0.002);
      add(I.z - 0.6 + len, plate.thick / 2);
      add(I.z - 0.6, plate.thick / 2);
      this.measure();
      return;
    }
    // (Slack, or off its sprocket, the top run hangs down onto the wheels.)
    const sag = look === 'on' ? 0 : look === 'slack' ? 0.1 : 0.22;
    // Round the idler: from its top, forward and down to where the track leaves for the first road wheel.
    for (let k = 0; k <= 6; k++) {
      const a = Math.PI / 2 + (k / 6) * Math.PI * 0.9;
      add(I.z + I.r * Math.cos(a), I.y + I.r * Math.sin(a));
    }
    // Under each road wheel (the plate's middle line is half a plate above the wheel's foot).
    const foot = this.spec.wheel.radius - plate.thick / 2;
    TR.stations.forEach((z, i) => add(z, wheelY[i] - foot));
    // Round the sprocket: up its back to its top.
    for (let k = 0; k <= 6; k++) {
      const a = -Math.PI * 0.4 + (k / 6) * Math.PI * 0.9;
      add(S.z + S.r * Math.cos(a), S.y + S.r * Math.sin(a));
    }
    // Back along the top, sagging a little between the rollers, to the idler's top.
    add((S.z + I.z) / 2 + 1.2, top - sag);
    add((S.z + I.z) / 2 - 1.2, top - sag);
    this.measure();
  }

  /** The lengths along the run to each of its points. */
  private measure(): void {
    const r = this.run;
    const a = this.along;
    a.length = 0;
    let s = 0;
    const n = r.length / 2;
    for (let i = 0; i <= n; i++) {
      a.push(s);
      const j = (i + 1) % n;
      const k = i % n;
      s += len2(r[j * 2] - r[k * 2], r[j * 2 + 1] - r[k * 2 + 1]);
    }
    a.length = n + 1;
  }

  /**
   * Draws the running gear: `wheelAt` each road wheel's middle (design frame: left, right, from
   * the front back), `spin` how far each has turned (rad), `omega` each track's speed (rad/s at
   * the road wheels: left, right), `dirt` how muddy they are (0..1).
   */
  update(wheelAt: readonly THREE.Vector3[], spin: readonly number[], omega: readonly [number, number], dt: number, dirt: number, how: readonly TrackLook[] = NO_LOOK): void {
    const TR = this.spec.track!;
    for (let i = 0; i < wheelAt.length; i++) {
      // (A wheel's outer face is its +x: the left-hand ones are turned round. Rolling forward, a wheel's
      // top goes forward (-z): a NEGATIVE turn about x on the right, positive on a turned-round left one,
      // as a truck's wheels are drawn. Change set 221: they had the signs the other way and rolled backwards.)
      q.setFromAxisAngle(X, i % 2 === 0 ? spin[i] : -spin[i]);
      if (i % 2 === 0) q.premultiply(HALF_TURN);
      m4.compose(wheelAt[i], q, ONE);
      this.wheels.setMatrixAt(i, m4);
    }
    this.wheels.instanceMatrix.needsUpdate = true;
    const ys: number[] = [];
    for (let side = 0; side < 2; side++) {
      ys.length = 0;
      for (let i = side; i < wheelAt.length; i += 2) ys.push(wheelAt[i].y);
      const look = how[side] ?? 'on';
      this.lay(ys, look);
      const total = this.along[this.along.length - 1];
      const gap = total / this.count;
      // (Going forward, the plates on the ground go back under her: the way the run is laid.)
      this.travel[side] = (((this.travel[side] + omega[side] * this.spec.wheel.radius * dt) % gap) + gap) % gap;
      // (Off its sprocket, it has ridden outward a hand's breadth.)
      const x = (side === 0 ? -1 : 1) * (TR.halfTrack + (look === 'thrown' ? 0.16 : look === 'broken' ? 0.1 : 0));
      const n = this.run.length / 2;
      let seg = 0;
      for (let k = 0; k < this.count; k++) {
        const s = k * gap + this.travel[side];
        while (seg < n - 1 && this.along[seg + 1] < s) seg++;
        const a = seg;
        const b = (seg + 1) % n;
        const len = this.along[seg + 1] - this.along[seg] || 1;
        const f = (s - this.along[seg]) / len;
        const z0 = this.run[a * 2], y0 = this.run[a * 2 + 1];
        const tz = (this.run[b * 2] - z0) / len, ty = (this.run[b * 2 + 1] - y0) / len;
        p.set(x, y0 + ty * len * f, z0 + tz * len * f);
        // (A plate's length lies along the run; its outer face looks away from the wheels.)
        q.setFromAxisAngle(X, Math.atan2(-ty, tz));
        m4.compose(p, q, ONE);
        this.plates.setMatrixAt(side * this.count + k, m4);
      }
    }
    this.plates.instanceMatrix.needsUpdate = true;
    (this.plates.material as THREE.MeshLambertMaterial).color.copy(this.plateColour).lerp(this.mud, Math.min(1, dirt));
  }

  /** The running gear as plain painted shapes where it stands now, for her far shape (view/truckView.ts `setFar`). */
  bake(): THREE.BufferGeometry[] {
    const out: THREE.BufferGeometry[] = [];
    for (let i = 0; i < this.plates.count; i++) {
      this.plates.getMatrixAt(i, m4);
      const TR = this.spec.track!;
      out.push(part(new THREE.BoxGeometry(TR.width, this.R.plate.thick, this.R.plate.long).applyMatrix4(m4), 0x3b3c3a, 'chassis'));
    }
    return out;
  }
}

/** Plain shapes merged into one (positions and normals only). */
function mergePlain(parts: THREE.BufferGeometry[]): THREE.BufferGeometry {
  const pos: number[] = [];
  const nor: number[] = [];
  for (const g0 of parts) {
    const g = g0.toNonIndexed();
    pos.push(...(g.getAttribute('position').array as Float32Array));
    nor.push(...(g.getAttribute('normal').array as Float32Array));
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
  g.setAttribute('normal', new THREE.Float32BufferAttribute(nor, 3));
  return g;
}
