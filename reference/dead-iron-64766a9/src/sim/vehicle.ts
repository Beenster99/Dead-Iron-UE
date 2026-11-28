import { softActive, stationAt, stepSoft } from './softBody';
import { faultsAtStart } from './faults';
import { faultIn, setFault } from './catalogue';
import * as THREE from 'three';
import { CONFIG } from '../config';
import { clamp, lerp, type Quat, type Vec3, len2, len3 } from '../core/math';
import { coupling, solveDriveline, type Coupling } from './driveline';
import { newEngine, overallRatio, radPerSec, stepClutch, stepEngine, toRpm } from './engine';
import { groundHeight, groundNormal, obstaclesNear, surfaceAt, surveyHeight, type Obstacle } from './terrain';
import { groundSoftness } from './weather';
import { waterAt, type WaterHere } from './water';
import { worksOf } from '../view/truck/works';

/** (The water at a point, filled in place: asked many times a step.) */
const WATER: WaterHere = { surface: 0, depth: 0, current: [0, 0] };
/** (The obstacles near her, reused each step.) */
const NEAR: Obstacle[] = [];
import type { DigMap } from './dig';
import { plankHit, plankTop, rampHit, rampHold, type PlankLine } from './kit';
import { bridgeLoad, deckHit, deckTop, type Bridge } from './bridges';
import { deckBearing, deckHit as lorryDeck, deckSurface } from './deck';
import { craneWorks, newWinch, stepWinch, winchEngineDrag, winchSpeed } from './winch';
import { floorUnder, stepLoad } from './hoist';
import { newSystems, restVolts } from './systems';
import type { Condition, TruckState, WheelState, Decay } from './world';
import { DEFAULT_SPEC, specOf, type VehicleSpec } from './specs';
import { applyDecay } from './decay';
import { goneAtStart, goneMass, placeOf, placesOf, pointGone, reachable } from './parts';

/**
 * The truck as a vehicle: one rigid chassis on four ray-cast wheels, with the engine and
 * driveline turning them and the ground (hard, soft or bog) pushing back. No physics engine:
 * everything she does is worked out here, in small fixed steps.
 *
 * Each step:
 *   1. Suspension. From each wheel's mounting point a ray goes straight down (in her own
 *      frame) to the ground. Where it lands gives the spring's length, and the spring and
 *      damper give the push of the ground on that wheel (its load). A wheel that has sunk
 *      into mud meets the ground that much lower.
 *   2. Driveline. Engine, clutch, gearbox, transfer box, differentials, brakes and the four
 *      tyres' grip are solved together (sim/driveline.ts), giving each wheel's spin and each
 *      tyre's drive or braking force.
 *   3. Tyres sideways, and the mud's drag, from how each contact patch is moving.
 *   4. All those forces, the winch cable's and gravity move the chassis.
 *   5. Wheels standing in soft ground settle, spinning ones dig in, rolling ones climb out.
 */
export const G = 9.81;

/** How far her handbrake is pulled, 0 off to 1 right up (a car's may be part way: `TruckState.handPull`). */
export const handPullOf = (t: { handbrake: boolean; handPull?: number | null }): number => (t.handbrake ? (t.handPull ?? 1) : 0);

/** The share of the handbrake's hold at a pull: none over the first of its travel, full from `brakes.bite[1]` (change set 285). */
export const handBite = (pull: number, bite: readonly number[]): number => {
  const [a, b] = bite;
  return clamp((pull - a) / (b - a), 0, 1);
};

interface Mount {
  /** The spring's top, in her own frame about the centre of mass. */
  p: THREE.Vector3;
  front: boolean;
  stiffness: number;
  damping: number;
}

/**
 * What is worked out once for each kind of vehicle from her description (sim/specs.ts): her
 * wheel radius and wheelbase, her centre of mass, a quarter of her weight (the "normal" load
 * on a wheel), where her springs are mounted, and the points of her that touch the ground,
 * posts and trees, all in her own frame about the centre of mass.
 */
export interface Kit {
  T: VehicleSpec;
  R: number;
  WHEELBASE: number;
  COM: THREE.Vector3;
  /** Her weight shared equally among her wheels: the "normal" load on one (a quarter of it on four wheels, a sixth on six). */
  QUARTER: number;
  /** The wheel load under which her tyre presses the ground as hard as the Ranger's does standing (N): a smaller tyre bears less. */
  BEARING: number;
  MOUNTS: Mount[];
  BODY_POINTS: THREE.Vector3[];
  /** A soft-bodied kind's chassis points and rub points at full size, for while her shell is not stepped (nobody near her: sim/softBody.ts `softActive`). */
  HARD_POINTS: THREE.Vector3[];
  HARD_BUMPERS: THREE.Vector3[];
  /**
   * A soft-bodied kind's tyres' outer faces, while her shell is stepped, reckoned as far out as her
   * shell's side at each wheel (m more): a real tyre's sidewall stands about flush with her body,
   * and on her side she lies on both. (Her shell alone holds her 7 cm off a Ranger's tyres, and she
   * teetered on its lower edge, at her centre of mass's height, and rocked for good in a burn.)
   */
  FACE_OUT: number[];
  /** Points round her bumpers and sides, at bumper height, that posts and trees stop. */
  BUMPER_POINTS: THREE.Vector3[];
  FAIRLEAD: THREE.Vector3;
  /** (W2) Her body's points for the water: each with its share of her buoyancy (N, wholly under) and the slab of height it stands for. */
  HULL: THREE.Vector3[];
  HULL_LIFT: number;
  HULL_SLAB: number;
  /** Her engine's air intake (from her centre of mass, her own frame). */
  INTAKE: THREE.Vector3;
  /** Her snorkel's head, where she has one made for her (the add-on part `snorkel`): with it on, her engine breathes there. */
  SNORKEL: THREE.Vector3 | null;
}
const kits = new Map<VehicleSpec, Kit>();
/** Each wheel's slot's name (`wheel0`...), made once: asked for every wheel in every small step. */
const WHEEL_SLOT: readonly string[] = Array.from({ length: 16 }, (_, i) => `wheel${i}`);

export function kitOf(T: VehicleSpec): Kit {
  let k = kits.get(T);
  if (k) return k;
  const R = T.wheel.radius;
  const WHEELBASE = T.axles.rear.z - T.axles.front.z;
  const COM = new THREE.Vector3(...(T.com as unknown as Vec3));
  const B = T.body.rub;
  const BUMPER_POINTS: THREE.Vector3[] = [];
  for (const z of B.ends) for (const x of [-1, -0.5, 0, 0.5, 1]) BUMPER_POINTS.push(new THREE.Vector3(x * B.half, B.y, z).sub(COM));
  // (Along each side about every 1.1 m: five on the Ranger, more on a long lorry.)
  const along = Math.max(2, Math.round(B.length / 1.1));
  for (const x of [-B.sides, B.sides]) for (let i = -along; i <= along; i++) BUMPER_POINTS.push(new THREE.Vector3(x, B.y, B.mid + (i / along) * B.length).sub(COM));
  k = {
    T,
    R,
    WHEELBASE,
    COM,
    QUARTER: (T.mass * G) / (T.track ? T.track.stations.length * 2 : T.axles.rear2 ? 6 : 4),
    // (Ground pressure: load over the tyre's footprint, which goes as its width times its radius.
    // A track bears along its whole run: a road wheel's share of ground is the track's width
    // times the wheels' pitch, against a tyre's patch about `TYRE_PATCH` of its radius long.)
    BEARING: ((CONFIG.truck.mass * G) / 4) * ((T.track ? T.track.width * stationPitch(T) : T.wheel.width * T.wheel.radius * TYRE_PATCH) / (CONFIG.truck.wheel.width * CONFIG.truck.wheel.radius * TYRE_PATCH)),
    MOUNTS: wheelMounts(T),
    BODY_POINTS: (T.body.points as unknown as Vec3[]).map((p) => softInset(T, new THREE.Vector3(...p), false).sub(COM)),
    BUMPER_POINTS: T.soft ? BUMPER_POINTS.map((p) => softInset(T, p.clone().add(COM), true).sub(COM)) : BUMPER_POINTS,
    HARD_POINTS: (T.body.points as unknown as Vec3[]).map((p) => new THREE.Vector3(...p).sub(COM)),
    HARD_BUMPERS: BUMPER_POINTS,
    FACE_OUT: wheelMounts(T).map((m) => {
      const st = CONFIG.damage.skins[T.id];
      if (!T.soft || !st?.length) return 0;
      const half = stationAt(st, m.p.z + COM.z)[1];
      return Math.max(0, half - (Math.abs(m.p.x + COM.x) + T.wheel.width / 2));
    }),
    FAIRLEAD: new THREE.Vector3(...(T.winch.fairlead as unknown as Vec3)).sub(COM),
    ...hullOf(T, COM),
  };
  kits.set(T, k);
  return k;
}

/**
 * A soft-bodied kind's chassis points (sim/softBody.ts, `truck.soft`): those her shell covers are
 * drawn in by `room` toward her middle at that station, so her shell takes the ground first and
 * they are only the hard stop behind its crumple. Those at or below her shell's lower edge (her
 * bumpers, her frame, her axle housings: solid steel, under the sheet metal) are left where they
 * are: drawn in too, a Ranger on her side stood only on her shell, whose lower edge runs at her
 * centre of mass's height along her cab and bed, and rolled off down any slope (measured).
 * `flat`: in across her only (her rub points, for trees and posts).
 */
function softInset(T: VehicleSpec, p: THREE.Vector3, flat: boolean): THREE.Vector3 {
  const S = T.soft;
  const st = CONFIG.damage.skins[T.id];
  if (!S || !st?.length) return p;
  const [top, , bottom] = stationAt(st, p.z);
  if (p.y <= bottom + S.room * 0.5) return p;
  const c = new THREE.Vector3(0, flat ? p.y : (top + bottom) / 2, clamp(p.z, st[0][0] + 0.6, st[st.length - 1][0] - 0.6));
  const d = p.clone().sub(c);
  const l = d.length();
  return l < 1e-6 ? p : p.addScaledVector(d, -Math.min(S.room, l * 0.5) / l);
}

/** (W2) Her body's points for the water: 2 across x 3 along x 3 up, between her bumpers' ends (CONFIG truck.water). */
function hullOf(T: VehicleSpec, COM: THREE.Vector3): Pick<Kit, 'HULL' | 'HULL_LIFT' | 'HULL_SLAB' | 'INTAKE' | 'SNORKEL'> {
  const WA = T.water;
  const B = T.body.rub;
  const HULL: THREE.Vector3[] = [];
  const slab = (WA.top - WA.bottom) / 3;
  for (let l = 0; l < 3; l++) for (let a = 0; a < 3; a++) for (const x of [-B.half * 0.8, B.half * 0.8]) HULL.push(new THREE.Vector3(x, WA.bottom + slab * (l + 0.5), B.ends[0] + ((B.ends[1] - B.ends[0]) * (a + 0.5)) / 3).sub(COM));
  return { HULL, HULL_LIFT: (WA.float * T.mass * G) / HULL.length, HULL_SLAB: slab, INTAKE: new THREE.Vector3(...(worksOf(T.id).engine.intake as unknown as Vec3)).sub(COM),
    SNORKEL: T.snorkel ? new THREE.Vector3(...(T.snorkel.head as unknown as Vec3)).sub(COM) : null,
  };
}

/** How long a tyre's patch on the ground is, as a share of its radius (for comparing a track's bearing with a tyre's). */
const TYRE_PATCH = 0.7;
/** How far apart a tracked vehicle's road wheels are along her (m). */
function stationPitch(T: VehicleSpec): number {
  const z = T.track!.stations;
  return (z[z.length - 1] - z[0]) / (z.length - 1);
}

/**
 * Where a tracked vehicle's road wheels' springs are mounted (CONFIG.truck.track): a spring
 * for each road wheel, left then right, from the front one back. Every spring is the same
 * (`suspension.rear`); the heights are worked out so that she stands level: her weight is
 * shared equally among the stations, tilted by just enough along her to balance about her
 * centre of mass (more on the rear wheels if she is tail-heavy).
 */
function trackMounts(T: VehicleSpec): Mount[] {
  const S = T.suspension;
  const TR = T.track!;
  const COM = new THREE.Vector3(...(T.com as unknown as Vec3));
  const n = TR.stations.length;
  const mid = TR.stations.reduce((a, z) => a + z, 0) / n;
  const spread = TR.stations.reduce((a, z) => a + (z - mid) * (z - mid), 0);
  // load(z) = W/2n x (1 + a (z - mid)), with the moment about the centre of mass nothing.
  const a = (-n * (mid - T.com[2])) / spread;
  const out: Mount[] = [];
  for (const z of TR.stations) {
    const load = ((T.mass * G) / (2 * n)) * (1 + a * (z - mid));
    const length = S.maxLength - load / S.rear.stiffness;
    for (const side of [-1, 1]) out.push({ p: new THREE.Vector3(side * TR.halfTrack, T.wheel.radius + length, z).sub(COM), front: false, stiffness: S.rear.stiffness, damping: S.rear.damping });
  }
  return out;
}

/**
 * Where the four springs are mounted. The heights are worked out so that at rest on firm
 * level ground she sits level with each axle one wheel radius up: each spring is squashed by
 * its share of her weight (more at the front, where the engine is).
 */
export function wheelMounts(T: VehicleSpec): Mount[] {
  if (T.track) return trackMounts(T);
  const S = T.suspension;
  const R = T.wheel.radius;
  const COM = new THREE.Vector3(...(T.com as unknown as Vec3));
  const WHEELBASE = T.axles.rear.z - T.axles.front.z;
  // The rear of a six-wheeler is a bogie of two axles sharing its load equally: her weight
  // divides between the front axle and the bogie's middle.
  const rears = T.axles.rear2 ? [T.axles.rear, T.axles.rear2] : [T.axles.rear];
  const bogie = rears.reduce((n, a) => n + a.z, 0) / rears.length;
  void WHEELBASE;
  const frontShare = (bogie - T.com[2]) / (bogie - T.axles.front.z);
  const out: Mount[] = [];
  // (In order: front left, front right, then each rear axle's left and right.)
  for (const axle of [T.axles.front, ...rears]) {
    const front = axle === T.axles.front;
    const spring = front ? S.front : S.rear;
    const load = (T.mass * G * (front ? frontShare : (1 - frontShare) / rears.length)) / 2;
    const length = S.maxLength - load / spring.stiffness;
    for (const side of [-1, 1]) {
      out.push({ p: new THREE.Vector3(side * axle.halfTrack, R + length, axle.z).sub(COM), front, stiffness: spring.stiffness, damping: spring.damping });
    }
  }
  return out;
}

/** Design-frame point -> her own frame about the centre of mass. */
export const fromDesign = (T: VehicleSpec, p: Vec3 | readonly number[], out = new THREE.Vector3()): THREE.Vector3 => out.set(p[0], p[1], p[2]).sub(kitOf(T).COM);

/** A spring's length at rest (m), front or rear. */
export function restLength(T: VehicleSpec, front: boolean): number {
  const { MOUNTS, COM, R } = kitOf(T);
  const m = MOUNTS[front ? 0 : 2];
  return m.p.y + COM.y - R;
}

function newWheel(T: VehicleSpec, front: boolean, length = restLength(T, front)): WheelState {
  return { pressure: 1, seized: 0, omega: 0, length, contact: true, load: kitOf(T).QUARTER, slip: 0, sink: 0, dug: 0, soft: 0, steer: 0, bx: 0, by: 0 };
}

/** A truck standing at (x, z) on the ground, facing `yaw` (rad about +y; 0 faces -z). */
export function newTruck(id: string, x: number, z: number, yaw: number, condition: Condition = 'healthy', roll = 0, decay?: Decay, spec: string = DEFAULT_SPEC): TruckState {
  const t = makeTruck(id, x, z, yaw, condition, roll, decay, spec);
  // (Her condition's faults: sim/faults.ts. Then her volts as her batteries now are.)
  faultsAtStart(t, condition);
  t.systems.volts = t.engine.running ? t.systems.volts : restVolts(specOf(t), t.systems);
  return t;
}

function makeTruck(id: string, x: number, z: number, yaw: number, condition: Condition, roll: number, decay: Decay | undefined, spec: string): TruckState {
  const T = specOf({ spec });
  const { COM } = kitOf(T);
  const systems = newSystems(T, condition);
  // (A truck with nothing wrong with her, the tests' and the first page's box, wears her age and keeps her water and oil.)
  if (decay && condition !== 'healthy') applyDecay(T, systems, decay);
  // Jump-started and left running: she is ticking over when the game begins.
  const jumped = condition === 'jumped';
  const engine = newEngine(condition === 'healthy' || jumped ? 1 : 0);
  if (jumped) Object.assign(engine, { running: true, rpm: T.engine.idleRpm });
  // Her heading, then (a truck found on her side) a roll about her own length: + lays her on her right side.
  const q = new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 1, 0), yaw).multiply(new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 0, 1), -roll));
  return {
    spec,
    id,
    // (On the surveyed ground under her middle: stood over the barn's pit, she stands on the floor either side of it.)
    pos: [x, surveyHeight(x, z) + COM.y + Math.abs(Math.sin(roll)) * 0.25, z],
    quat: [q.x, q.y, q.z, q.w],
    vel: [0, 0, 0],
    angVel: [0, 0, 0],
    driver: null,
    passenger: null,
    steer: 0,
    steerActual: 0,
    throttle: 0,
    brake: 0,
    handThrottle: 0,
    handbrake: true,
    gear: 0,
    range: 1,
    fourWD: false,
    diffLock: false,
    master: jumped,
    lights: false,
    starter: false,
    // Left standing, she was stopped by pulling the knob: it is still out.
    stop: condition !== 'healthy' && !jumped,
    winchLever: 0,
    ctis: 0,
    // (A panel or door that has gone is as good as open: what is behind it can be got at.)
    // (A cab that tips is never lost: for her, both sides open IS the cab tipped, and nobody could get in.)
    bonnet: decay && !T.cabTilt ? [decay.missing.panels[0], decay.missing.panels[1]] : [false, false],
    doors: decay ? [decay.missing.doors[0], decay.missing.doors[1]] : [false, false],
    gone: goneAtStart(spec, decay),
    unbolted: {},
    ...(decay ? { decay } : {}),
    pulled: null,
    snatch: null,
    jib: T.crane ? { slew: (T.crane.stowDeg * Math.PI) / 180, luff: (T.crane.startDeg * Math.PI) / 180, turn: 0, raise: 0, legs: [0, 0], brace: 0 } : null,
    ramps: false,
    carried: null,
    engine,
    systems,
    // As found she may be under a tarpaulin (`foundUnderTarp`; the tests' truck, and one left running, never are).
    parts: { locker: false, fuelCap: false, radCap: false, oilCap: false, tarp: T.foundUnderTarp && condition !== 'healthy' && !jumped },
    // (A wreck's tyres may be down and her rear brakes rusted on: sim/decay.ts.)
    wheels: kitOf(T).MOUNTS.map((m, i) => {
      // (A road wheel under a track: its own spring's length at rest; no tyre to be down, no brake of its own to rust on.)
      if (T.track) return newWheel(T, false, m.p.y + COM.y - T.wheel.radius);
      const w = newWheel(T, m.front);
      return decay && condition !== 'healthy' ? { ...w, pressure: decay.tyres[i] ?? 1, seized: i >= 2 && decay.brakes[i % 2] ? 1 : 0 } : w;
    }),
    speed: 0,
    winch: newWinch(T),
  };
}

// Scratch values (the step makes no garbage).
const pos = new THREE.Vector3();
const vel = new THREE.Vector3();
const angVel = new THREE.Vector3();
const quat = new THREE.Quaternion();
const right = new THREE.Vector3();
const up = new THREE.Vector3();
const fwd = new THREE.Vector3();
const force = new THREE.Vector3();
const torque = new THREE.Vector3();
const hp = new THREE.Vector3();
const arm = new THREE.Vector3();
const vPoint = new THREE.Vector3();
const STILL = new THREE.Vector3();
const tmp = new THREE.Vector3();
const tmp2 = new THREE.Vector3();
/** Where on a deck a truck's weight presses (sim/deck.ts): the loads' centre. */
const deckCentre = new THREE.Vector3();
const kerbQ = new THREE.Quaternion();
const kerbAxis = new THREE.Vector3();
const winchForce = new THREE.Vector3();
const hookForce = new THREE.Vector3();
const qInv = new THREE.Quaternion();
const dq = new THREE.Quaternion();
const nrm: [number, number, number] = [0, 1, 0];

const NO_TRACKS: readonly boolean[] = [false, false];
/** How much of a track's share of ground a bare road wheel bears on (its own narrow rim against the track's plates under it). */
const BARE_WHEEL = 0.25;

/**
 * A tracked vehicle's tracks coming off and going back on (run 4, H2; CONFIG.truck.track):
 *  - a track left SLACK and scrubbed sideways (a turn on the spot, a hard turn) for `throwTime`
 *    is THROWN: it rides off its sprocket;
 *  - a thrown track with its tensioner slack goes back on as her sprocket turns slowly with the
 *    steering near the middle: its teeth take the track up, `walkOn` m of it.
 * `sprocket`: each sprocket's speed (rad/s).
 */
function stepTracks(t: TruckState, TR: NonNullable<VehicleSpec['track']>, sprocket: [number, number], R: number, dt: number, emit: (kind: 'clunk') => void): void {
  const S = t.slack;
  if (!S) return;
  for (const s of [0, 1] as const) {
    const slot = s ? 'trackR' : 'trackL';
    if (!S.on[s]) {
      S.scrub[s] = 0;
      continue;
    }
    const thrown = faultIn(t, slot, 'thrown');
    const v = Math.abs(sprocket[s]) * R;
    if (thrown > 0) {
      if (faultIn(t, slot, 'broken') > 0) continue;
      if (v > 0.02 && v < TR.walkSpeed && Math.abs(t.steerActual) < TR.walkSteer) {
        const left = Math.max(0, thrown - (v * dt) / TR.walkOn);
        setFault(t, slot, 'thrown', left);
        if (left === 0) emit('clunk');
      }
      continue;
    }
    // On, but slack: how hard is it scrubbing? (Her ends' sideways speed, as she turns.)
    const scrub = Math.abs(t.angVel[1]) * Math.abs(TR.stations[0]);
    S.scrub[s] = scrub > TR.throwScrub && v > 0.05 ? S.scrub[s] + dt : Math.max(0, S.scrub[s] - dt);
    if (S.scrub[s] > TR.throwTime) {
      setFault(t, slot, 'thrown', 1);
      S.scrub[s] = 0;
      emit('clunk');
    }
  }
}

/** How fast a point of a truck (world) is moving: her own velocity and her turning about her centre of mass. */
export function velocityAt(b: TruckState, at: Vec3): Vec3 {
  const r: Vec3 = [at[0] - b.pos[0], at[1] - b.pos[1], at[2] - b.pos[2]];
  const w = b.angVel;
  return [b.vel[0] + w[1] * r[2] - w[2] * r[1], b.vel[1] + w[2] * r[0] - w[0] * r[2], b.vel[2] + w[0] * r[1] - w[1] * r[0]];
}

/** What the step works out for a wheel on the ground. */
interface Contact {
  on: boolean;
  point: THREE.Vector3;
  n: THREE.Vector3;
  f: THREE.Vector3;
  s: THREE.Vector3;
  vx: number;
  vy: number;
  load: number;
  mu: number;
  slipPeak: number;
  anglePeak: number;
  tyre: Coupling | null;
  /** The rut's slope across the wheel (depth per metre, positive deeper toward `s`), and how far the wheel is pressing fresh ground (m). */
  rut: number;
  plough: number;
  /** How far this wheel is down in a hole of its own dug in grass, below what the mud and turf alone would sink it (m): its wall must be climbed to get out (`turf.soil.wall`). */
  pit: number;
  /** The plank (or drive-up ramp) this wheel stands on (sim/kit.ts), if any. */
  plank: PlankLine | null;
  /** Touching a ramp's edge ahead of or behind its centre (sim/kit.ts `rampHold`): the way the ramp pushes on it; null for the ground straight below. */
  edge: THREE.Vector3 | null;
  /** The bridge's deck it stands on (sim/bridges.ts, W3), if any. */
  bridge: Bridge | null;
  /** The lorry whose deck or ramps it stands on (sim/deck.ts), if any. */
  deck: TruckState | null;
  /** The softness the tyre feels: the ground's, less where it has been pressed firm. */
  soft: number;
}
const contacts: Contact[] = Array.from({ length: 16 }, (_, i) => i).map(() => ({ on: false, point: new THREE.Vector3(), n: new THREE.Vector3(), f: new THREE.Vector3(), s: new THREE.Vector3(), vx: 0, vy: 0, load: 0, mu: 0, slipPeak: 0, anglePeak: 0, tyre: null, rut: 0, plough: 0, pit: 0, soft: 0, plank: null, edge: null, bridge: null, deck: null }));

/** Adds a force at a world point to the totals on the chassis. */
function push(f: THREE.Vector3, at: THREE.Vector3): void {
  force.add(f);
  torque.add(arm.subVectors(at, pos).cross(f));
}

/** The velocity of a point fixed to the chassis (world). */
function pointVelocity(at: THREE.Vector3, out: THREE.Vector3): THREE.Vector3 {
  return out.subVectors(at, pos).cross(angVel).negate().add(vel);
}

/** The road wheels' angles for a steering position (-1..1): the inner wheel turns more, so both roll round one centre. */
function steerAngles(T: VehicleSpec, WHEELBASE: number, steer: number): [number, number] {
  const max = (T.steering.maxDeg * Math.PI) / 180;
  const inner = Math.abs(steer) * max;
  if (inner < 1e-4) return [0, 0];
  const half = T.axles.front.halfTrack;
  // The turn's centre is `radius` from the inner front wheel, measured along the rear axle's line.
  const radius = WHEELBASE / Math.tan(inner);
  const outer = Math.atan(WHEELBASE / (radius + 2 * half));
  // Positive is to her right: turning right, the right wheel is the inner one.
  return steer > 0 ? [outer, inner] : [-inner, -outer];
}

/**
 * One small step of the truck (`dt` s: a fraction of the simulation's tick; see
 * Simulation.step). `emit` reports the engine starting, stalling and stopping.
 */
const NO_OTHERS: readonly { x: number; z: number; r: number }[] = [];

const NO_PLANKS: readonly PlankLine[] = [];
/** Each wheel's push from a ramp's edge (reused). */
const edgeN = Array.from({ length: 16 }, () => new THREE.Vector3());
/** The height of what is under a wheel at (x, z): the ground less the wheel's own sinkage, or a plank's top if one lies there higher. Sets `onPlank`. */
let onPlank: PlankLine | null = null;
let onBridge: Bridge | null = null;
let onLorry: TruckState | null = null;
/** Whose wheels are being read (a lorry's own wheels never stand on her own deck). */
let reading = '';
let onGap = 0;
function underWheel(x: number, z: number, sink: number, planks: readonly PlankLine[], dig: DigMap | null, mount: number): number {
  let g = groundHeight(x, z) - sink;
  onPlank = null;
  onBridge = null;
  onLorry = null;
  // (A bridge's deck, W3: where one stands over the point, higher than the ground under it.)
  const deck = deckTop(x, z);
  if (deck > g) {
    g = deck;
    onBridge = deckHit.bridge;
  }
  // (A transporter's ramps and deck, change set 154: where they stand over the point.)
  const rail = deckSurface(x, z, mount, reading);
  if (rail > g) {
    g = rail;
    onBridge = null;
    onLorry = lorryDeck.lorry;
  }
  for (const p of planks) {
    if (plankTop(p, x, z, dig) && plankHit.top > g) {
      g = plankHit.top;
      onPlank = p;
      onGap = plankHit.gap;
      onLorry = null;
    }
  }
  return g;
}

export function stepTruck(t: TruckState, dt: number, emit: (kind: 'start' | 'stall' | 'stop' | 'winchSlip' | 'click' | 'clunk' | 'knock' | 'overheat') => void, others: readonly { x: number; z: number; r: number }[] = NO_OTHERS, dig: DigMap | null = null, trucks: Record<string, TruckState> | null = null, planks: readonly PlankLine[] = NO_PLANKS): void {
  // (Her own numbers, and what is worked out from them: sim/specs.ts.)
  const kit = kitOf(specOf(t));
  const { T, R, WHEELBASE, COM, QUARTER, BEARING, MOUNTS, FAIRLEAD, HULL, HULL_LIFT, HULL_SLAB, INTAKE, SNORKEL } = kit;
  // (Her shell, a soft body, stepped only with someone near her: otherwise her chassis's points at full size, as before it.)
  const shell = !!T.soft && softActive(t);
  const BODY_POINTS = T.soft && !shell ? kit.HARD_POINTS : kit.BODY_POINTS;
  const BUMPER_POINTS = T.soft && !shell ? kit.HARD_BUMPERS : kit.BUMPER_POINTS;
  void COM;
  const DG = CONFIG.dig;
  const S = T.suspension;
  const TY = T.tyre;
  // (The mud is the ground's, not the vehicle's: the same whatever drives into it.)
  const M = CONFIG.truck.mud;
  pos.set(t.pos[0], t.pos[1], t.pos[2]);
  vel.set(t.vel[0], t.vel[1], t.vel[2]);
  angVel.set(t.angVel[0], t.angVel[1], t.angVel[2]);
  quat.set(t.quat[0], t.quat[1], t.quat[2], t.quat[3]);
  right.set(1, 0, 0).applyQuaternion(quat);
  up.set(0, 1, 0).applyQuaternion(quat);
  fwd.set(0, 0, -1).applyQuaternion(quat);
  // Her mass, less the parts that have come off her (sim/parts.ts).
  const own = T.mass - goneMass(t);
  force.set(0, -own * G, 0);
  torque.set(0, 0, 0);
  // The parts she carries (sim/cargo.ts): their weight where they lie on her floor (an engine in
  // her bed sits her down at the back), their mass added for getting going, stopping and turning.
  const cargo = t.cargo ?? 0;
  if (cargo > 0) {
    const c = t.cargoAt ?? [0, 1, 0];
    push(tmp.set(0, -cargo * G, 0), hp.set(c[0], c[1], c[2]).sub(COM).applyQuaternion(quat).add(pos));
  }
  // Another truck's winch cable on her (sim/winch.ts): its pull, where it is hooked.
  if (t.pulled) push(tmp.set(t.pulled.f[0], t.pulled.f[1], t.pulled.f[2]), hp.set(t.pulled.at[0], t.pulled.at[1], t.pulled.at[2]));
  // A DRAWBAR between a trailer and the truck that tows her (run 4, H3; CONFIG.truck.trailer): a
  // stiff rod from the trailer's turntable to the truck's rear hook, pushing as well as pulling.
  // Each of the two works the same rod out for herself and takes her own end of its force. The
  // trailer's front wheels steer to where the bar points.
  const mate = trucks ? (t.hitch ? trucks[t.hitch] : t.towing ? trucks[t.towing] : null) : null;
  if (mate) {
    const trailer = t.hitch ? t : mate;
    const tug = t.hitch ? mate : t;
    const TRL = specOf(trailer).trailer;
    const hook = (specOf(tug).towPoints as unknown as Record<string, Vec3>).rear;
    if (TRL && hook) {
      const a = designToWorld(trailer, TRL.pivot);
      const b = designToWorld(tug, hook);
      const va = velocityAt(trailer, a);
      const vb = velocityAt(tug, b);
      const dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
      const len = len3(dx, dy, dz) || 1;
      const closing = ((vb[0] - va[0]) * dx + (vb[1] - va[1]) * dy + (vb[2] - va[2]) * dz) / len;
      // (Along the bar, from the trailer toward the truck: positive draws the trailer on.)
      // (Just coupled, the bar's eye is still sliding home on the hook: its length for now is `hitchLen`.)
      const f = clamp(TRL.stiffness * (len - (trailer.hitchLen ?? TRL.bar)) + TRL.damping * closing, -3e6, 3e6) / len;
      if (t === trailer) {
        push(tmp.set(dx * f, dy * f, dz * f), hp.set(a[0], a[1], a[2]));
        // Her steering: where the bar points, in her own frame (to her right is positive).
        const along = dx * fwd.x + dy * fwd.y + dz * fwd.z;
        const across = dx * right.x + dy * right.y + dz * right.z;
        t.steer = clamp(Math.atan2(across, along) / ((T.steering.maxDeg * Math.PI) / 180), -1, 1);
      } else push(tmp.set(-dx * f, -dy * f, -dz * f), hp.set(b[0], b[1], b[2]));
    }
  }
  // A kinetic rope on her (sim/rope.ts).
  if (t.snatch) push(tmp.set(t.snatch.f[0], t.snatch.f[1], t.snatch.f[2]), hp.set(t.snatch.at[0], t.snatch.at[1], t.snatch.at[2]));
  // Hand winches' wires on her (sim/handWinch.ts).
  if (t.haul) for (const h of t.haul) push(tmp.set(h.f[0], h.f[1], h.f[2]), hp.set(h.at[0], h.at[1], h.at[2]));
  // A truck on her deck or ramps (sim/deck.ts): its weight presses down where it stands, and
  // its mass is added to her own for getting going, stopping and turning.
  let laden = own + cargo;
  if (T.deck && trucks) {
    for (const o of Object.values(trucks)) {
      if (o === t) continue;
      const O = specOf(o);
      if (o.carried?.by === t.id) {
        if (len2(o.pos[0] - t.pos[0], o.pos[2] - t.pos[2]) > 15) continue;
        // (All of it once both its axles are on the rails; in proportion while one is still on the ground.)
        // What of her is ON the lorry: the share of her length that has passed the top of the
        // ramps (the rest of her weight goes down the ramps to the ground, at their feet), and it
        // presses where that part of her stands. (Reckoned by her whole weight at her own middle
        // it tipped a trailer up by its tail as a tank's middle came over the ramps: run 4, H3.)
        const wb = O.axles.rear.z - O.axles.front.z;
        const lead = T.deck.rail[0][0] - o.carried.s;
        const top = T.deck.rail[1][0];
        const on = clamp((top - lead) / wb, 0, 1);
        const m = O.mass * on;
        if (m > 0) {
          const at = designToWorld(t, [0, T.deck.rail[1][1], (lead + Math.min(lead + wb, top)) / 2]);
          // (At her own height over that place, so a tall load still leans the lorry.)
          push(tmp.set(0, -m * G, 0), hp.set(at[0], o.pos[1], at[2]));
        }
        laden += m;
      } else if (!o.carried) {
        // A truck on her own wheels on the ramps or deck (change set 154): the share of her weight
        // that her wheels there bear, pressing where they stand.
        const b = deckBearing.get(o.id);
        if (!b || b.lorry !== t.id) continue;
        const m = O.mass * b.share;
        push(tmp.set(0, -m * G, 0), hp.set(b.at[0], b.at[1] + 0.6, b.at[2]));
        laden += m;
      }
    }
  }

  // The road wheels follow the steering wheel at their own pace.
  const steerStep = T.steering.rate * dt;
  t.steerActual += clamp(t.steer - t.steerActual, -steerStep, steerStep);
  const [steerL, steerR] = steerAngles(T, WHEELBASE, t.steerActual);

  /** How many wheels she has (four, or six; a tracked vehicle's road wheels). */
  const N = t.wheels.length;
  /** Her tracks' numbers, if she is on tracks (CONFIG.truck.track). */
  const TR = T.track;
  /** Which of her tracks are off her, thrown or parted (run 4, H2): those road wheels stand on the ground itself. */
  const trackOffNow = TR ? [0, 1].map((s) => faultIn(t, s ? 'trackR' : 'trackL', 'thrown') > 0 || faultIn(t, s ? 'trackR' : 'trackL', 'broken') > 0) : NO_TRACKS;

  // ---- 1. suspension: each wheel's ray, spring and load ----
  const RG = T.running;
  reading = t.id;
  let deckOn: TruckState | null = null;
  let kerbOver = 0;
  let kerbDir = 0;
  let deckLoad = 0;
  let allLoad = 0;
  const deckAt = deckCentre.set(0, 0, 0);
  for (let i = 0; i < N; i++) {
    const w = t.wheels[i];
    const m = MOUNTS[i];
    const c = contacts[i];
    // Her wheel as a part (run 2, P5; sim/catalogue.ts): off her altogether (her corner on its
    // brake drum); its tyre perished (it leaks down), gone, or the wheel broken (it holds no air).
    const slot = WHEEL_SLOT[i] ?? `wheel${i}`;
    const off = !!t.gone?.includes(slot);
    if (!off) {
      const perished = faultIn(t, slot, 'perished');
      if (perished > 0) w.pressure = Math.max(0, w.pressure - perished * RG.perishedLeak * dt);
      if (faultIn(t, slot, 'noTyre') > 0.5 || faultIn(t, slot, 'broken') > 0.5) w.pressure = 0;
    }
    c.on = false;
    c.tyre = null;
    w.steer = m.front ? (i === 0 ? steerL : steerR) : 0;
    hp.copy(m.p).applyQuaternion(quat).add(pos);
    // The ray points along her own "down". On her side or roof the wheels touch nothing: from
    // `T.suspension.sideways` of her up from the upright (cos of the tilt) a wheel's spring would
    // push her across the ground, not up, so it is off (a tyre's side on the ground is her body's).
    const down = -up.y;
    let len = Infinity;
    c.plank = null;
    c.bridge = null;
    c.deck = null;
    if (down < -T.suspension.sideways) {
      // Where the ray meets the ground (lowered by how far this wheel has sunk): two rounds
      // of "how far down is the ground under where I think I land" are plenty on ground this gentle.
      // (Or a plank's top, where one lies under the wheel: sim/kit.ts.)
      let ray = (hp.y - underWheel(hp.x, hp.z, w.sink, planks, dig, hp.y)) / -down;
      for (let k = 0; k < 2; k++) {
        c.point.copy(hp).addScaledVector(up, -ray);
        ray += (c.point.y - underWheel(c.point.x, c.point.z, w.sink, planks, dig, hp.y)) / -down;
      }
      c.point.copy(hp).addScaledVector(up, -ray);
      c.plank = onPlank;
      c.bridge = onPlank ? null : onBridge;
      c.deck = onPlank ? null : onLorry;
      c.edge = null;
      // (A tyre down on pressure stands that much lower on its rim; a wheel off her, on its drum.)
      const rWheel = off ? R * RG.drum : R - TY.flatDrop * (1 - w.pressure);
      // A drive-up ramp's edges met by the round tyre ahead of or behind its centre (sim/kit.ts
      // `rampHold`): where one holds the wheel higher than the ground straight below does, the
      // tyre touches there, and is pushed along the line from that edge to its centre.
      if (planks.length) {
        let ground = c.point.y + 0.002;
        let hold: PlankLine | null = null;
        for (const p of planks) {
          if (rampHold(p, hp.x, hp.z, rWheel, dig) && rampHit.ground > ground) {
            ground = rampHit.ground;
            hold = p;
            c.point.set(rampHit.p[0], rampHit.p[1], rampHit.p[2]);
            edgeN[i].set(rampHit.n[0], rampHit.n[1], rampHit.n[2]);
          }
        }
        if (hold) {
          ray = (hp.y - ground) / -down;
          c.plank = hold;
          c.bridge = null;
          c.deck = null;
          c.edge = edgeN[i];
          onGap = 0;
        }
      }
      len = ray - rWheel;
    }
    if (len >= S.maxLength) {
      // Hanging in the air at full droop.
      w.length = S.maxLength;
      w.contact = false;
      w.load = 0;
      // (What the ground remembers under it: a wheel hanging over its own hole has not climbed out of it.)
      if (dig && len < Infinity) w.dug = dig.depthAt(c.point.x, c.point.z);
      else if (len === Infinity) w.dug = 0;
      continue;
    }
    w.length = Math.max(S.minLength, len);
    // How fast the mounting point is coming down the ray (the spring closing).
    const closing = -pointVelocity(hp, vPoint).dot(up);
    let load = m.stiffness * (S.maxLength - w.length) + m.damping * closing;
    // Past the bump stop: the tyre and the rubber, much stiffer.
    if (len < S.minLength) load += S.bumpStiffness * (S.minLength - len) + S.bumpDamping * Math.max(0, closing);
    load = Math.max(0, load);
    w.contact = load > 0;
    w.load = load;
    if (!w.contact) continue;

    groundNormal(c.point.x, c.point.z, nrm);
    c.n.set(nrm[0], nrm[1], nrm[2]);
    // (Against a ramp's edge: the way it pushes, from the edge to the wheel's centre.)
    if (c.edge) c.n.copy(c.edge);
    // (On a transporter's ramps the surface's own tilt, change set 154.)
    if (c.deck) {
      deckSurface(c.point.x, c.point.z, hp.y, reading);
      c.n.set(lorryDeck.n[0], lorryDeck.n[1], lorryDeck.n[2]);
    }
    // The wheel's heading on the ground: her forward, turned by the steering, laid in the ground's plane.
    c.f.copy(fwd).multiplyScalar(Math.cos(w.steer)).addScaledVector(right, Math.sin(w.steer));
    c.f.addScaledVector(c.n, -c.f.dot(c.n)).normalize();
    c.s.crossVectors(c.f, c.n);
    pointVelocity(c.point, vPoint);
    c.vx = vPoint.dot(c.f);
    c.vy = vPoint.dot(c.s);
    c.load = load;
    c.on = true;
    // (As the weather has left it: sim/weather.ts. Exactly the designed softness when there is none.)
    w.soft = groundSoftness(c.point.x, c.point.z);
    // What the ground remembers (sim/dig.ts). Just AHEAD of the wheel, the way it is rolling:
    // ground this wheel has not yet pressed itself, so what is there was left by another
    // wheel or an earlier pass. (Standing still it keeps what it last read.)
    c.rut = 0;
    if (dig) {
      if (Math.abs(c.vx) > 0.05) {
        const a = Math.sign(c.vx) * DG.ahead;
        // (The deepest of three places across the tread: a wheel a hand's breadth off the
        // line of a rut is still in it.)
        const ax = c.point.x + c.f.x * a;
        const az = c.point.z + c.f.z * a;
        const b = DG.tread * 0.7;
        w.dug = Math.max(dig.depthAt(ax, az), dig.depthAt(ax + c.s.x * b, az + c.s.z * b), dig.depthAt(ax - c.s.x * b, az - c.s.z * b));
      }
      // And either side of it: the rut's walls. Positive: deeper toward the wheel's `s` side.
      const e = 0.25;
      c.rut = (dig.depthAt(c.point.x + c.s.x * e, c.point.z + c.s.z * e) - dig.depthAt(c.point.x - c.s.x * e, c.point.z - c.s.z * e)) / (2 * e);
    } else w.dug = 0;
    // Pressed ground carries a wheel at the rut's floor without being ploughed again, unless
    // it is bog, which is only stirred (`churnFrom`..`churnFull`). `plough` is how far this
    // wheel is having to press fresh ground down: what the mud's drag is reckoned on.
    const kept = 1 - clamp((w.soft - DG.churnFrom) / (DG.churnFull - DG.churnFrom), 0, 1);
    c.plough = Math.max(0, w.sink - w.dug * kept);
    // Pressed ground is also FIRMER under the tyre (again, not bog): the softness the tyre
    // feels is less by up to `compact`, once the rut is `compactDepth` deep.
    c.soft = w.soft * (1 - DG.compact * kept * clamp(w.dug / DG.compactDepth, 0, 1));
    // The ground here: softer means less grip, and grip that needs more slip to build.
    // (A tyre let down spreads over more ground: soft ground costs it less grip. Down on its rim, it has little.)
    // (A road wheel whose track is off stands on the ground itself: no spread at all.)
    const spread = TR ? (trackOffNow[i & 1] ? 1 : TR.spread) : 1 + TY.footprint * (1 - Math.max(w.pressure, TY.rim));
    const onRim = 1 - TY.flatGripLoss * clamp((TY.rim - w.pressure) / TY.rim, 0, 1);
    c.mu = off ? RG.drumGrip : Math.max(0.05, TY.mu - (M.muLoss * c.soft) / spread) * onRim;
    c.slipPeak = lerp(TY.slipPeak, M.slipPeakSoft, c.soft);
    c.anglePeak = lerp(TY.anglePeak, M.anglePeakSoft, c.soft);
    // A hole spun out of grass (`turf.soil`): how far she is down in it, below the rut ahead and
    // below what the turf and the mud alone would let her sink (so rolling on grass, or wet
    // ground's ordinary sinkage, is never a hole to climb).
    c.pit = 0;
    if (!TR && surfaceAt(c.point.x, c.point.z) === 0) {
      const digs = clamp((c.soft - M.digFrom) / (1 - M.digFrom), 0, 1);
      const base = Math.max(w.dug * kept, M.turf.tear, (M.maxSink * digs) / Math.sqrt(spread), M.staticSink * w.soft * 1.5);
      c.pit = Math.max(0, Math.min(R * 0.98, w.sink - base));
    }
    if (c.plank) {
      // On a plank: firm wood under the tyre, nothing to plough, no rut's walls; and the plank
      // feels the wheel's load (the most any wheel puts on it this tick; `full`: across a gap).
      const PL = CONFIG.kit.plank;
      w.soft = c.soft = c.plank.ramp ? 0 : PL.soft;
      c.rut = 0;
      c.plough = 0;
      c.pit = 0;
      // (A drive-up ramp's top is chequered steel: CONFIG.kit.ramp.mu.)
      c.mu = Math.min(TY.mu, c.plank.ramp ? CONFIG.kit.ramp.mu : PL.mu) * onRim;
      c.slipPeak = TY.slipPeak;
      c.anglePeak = TY.anglePeak;
      const k = c.plank.piece;
      if (load > k.load) {
        k.load = load;
        k.full = onGap > PL.gap;
      }
    }
    if (c.bridge) {
      // On a bridge's deck: firm timber and steel, nothing to plough; and the bridge bears the load (sim/bridges.ts).
      w.soft = c.soft = 0;
      c.rut = 0;
      c.plough = 0;
      c.mu = TY.mu * onRim;
      c.slipPeak = TY.slipPeak;
      c.anglePeak = TY.anglePeak;
      bridgeLoad.set(c.bridge.id, (bridgeLoad.get(c.bridge.id) ?? 0) + load * dt);
    }
    if (c.deck) {
      // On a transporter's steel: nothing to plough; the grip is the tyre's on chequer plate.
      w.soft = c.soft = 0;
      c.rut = 0;
      c.plough = 0;
      c.pit = 0;
      c.mu = TY.mu * T.deckGrip * onRim;
      c.slipPeak = TY.slipPeak;
      c.anglePeak = TY.anglePeak;
    }
    // The ground holds the wheel up.
    push(tmp.copy(c.n).multiplyScalar(load), c.point);
    if (c.deck) {
      // The ramps' kerbs: a wheel within `kerb` of the surface's edge is eased back (applied after her move, below).
      const over = Math.abs(lorryDeck.x) - (lorryDeck.span - T.deckKerb.kerb);
      if (over > kerbOver) {
        kerbOver = over;
        kerbDir = -Math.sign(lorryDeck.x);
        const q = c.deck.quat;
        kerbAxis.set(1, 0, 0).applyQuaternion(kerbQ.set(q[0], q[1], q[2], q[3]));
      }
    }
    // (What share of her weight is on a lorry's deck, for the lorry: change set 154.)
    if (c.deck) {
      deckOn = c.deck;
      deckLoad += load;
      deckAt.addScaledVector(c.point, load);
    }
    allLoad += load;
  }
  if (deckOn && allLoad > 0) {
    const was = deckBearing.get(t.id);
    const share = was && was.lorry === deckOn.id ? was.share + (deckLoad / allLoad - was.share) * 0.2 : deckLoad / allLoad;
    deckAt.multiplyScalar(1 / deckLoad);
    deckBearing.set(t.id, { lorry: deckOn.id, share, at: [deckAt.x, deckAt.y, deckAt.z] });
  } else if (deckBearing.has(t.id)) {
    // (Her wheels have left the deck: what is left of her weight on it fades.)
    const was = deckBearing.get(t.id)!;
    was.share *= 0.8;
    if (was.share < 0.02) deckBearing.delete(t.id);
  }

  // JACKS under her axle ends (run 2, P5; `TruckState.jacks`, CONFIG truck.running.jack): each a
  // stiff prop from the ground to the axle's underside, which sits at its spring's full droop
  // below her (a wheel jacked clear hangs there). Pumped up, it lifts her corner until the wheel
  // carries nothing and can come off; its foot holds her from sliding off it.
  if (t.jacks) {
    const J = RG.jack;
    for (const [k, lift] of Object.entries(t.jacks)) {
      const m = MOUNTS[Number(k)];
      if (!m) continue;
      // (The axle's underside at full droop, her design frame relative to her centre of mass.)
      hp.set(m.p.x, m.p.y - S.maxLength - J.foot, m.p.z).applyQuaternion(quat).add(pos);
      // Its head stands where that point is when she rests on her wheels, and `lift` higher.
      const head = groundHeight(hp.x, hp.z) + (m.p.y + COM.y - S.maxLength - J.foot) + lift;
      const d = head - hp.y;
      if (d <= 0) continue;
      pointVelocity(hp, vPoint);
      const up0 = Math.max(0, J.stiffness * own * G * d - J.damping * own * vPoint.y);
      push(tmp.set(0, up0, 0), hp);
      // Its foot's grip: no sliding off it sideways or along.
      tmp.set(-vPoint.x, 0, -vPoint.z).multiplyScalar(J.damping * own);
      const most = 0.8 * up0;
      if (tmp.length() > most) tmp.setLength(most);
      push(tmp, hp);
    }
  }

  // ---- 2. the driveline: engine, clutch, gears, differentials, brakes and the tyres' drive ----
  const e = t.engine;
  const engineOmega = radPerSec(e.rpm);
  // (A stripped gearbox, run 2 P6: the lever goes in, but its broken teeth carry nothing: the
  // engine is joined to no wheel in any gear, as in neutral.)
  // (And with no engine in her, run 2 P7, the gearbox has nothing to be joined to.)
  // (Nothing to the wheels with her gearbox stripped, or her engine or her gearbox out of her: run 2, P6 to P8.)
  const ratio = faultIn(t, 'gearbox', 'stripped') > 0 || t.gone?.includes('engine') || t.gone?.includes('gearbox') ? 0 : overallRatio(T, t.gear, t.range);
  const torques = stepEngine(t, dt, winchEngineDrag(t), emit);
  // The gearbox input turns `ratio` times the driven shafts' speed.
  // (Every rear wheel is driven; the front pair with the front axle engaged.)
  const rearWheels = t.wheels.map((_, i) => i).filter((i) => i >= 2);
  // (On tracks, every road wheel turns with its track, and both tracks are driven.)
  const driven = TR ? t.wheels.map((_, i) => i) : t.fourWD ? [0, 1, ...rearWheels] : rearWheels;
  let shaft = 0;
  for (const i of driven) shaft += t.wheels[i].omega / driven.length;
  const clutchCapacity = stepClutch(t, e.rpm - toRpm(shaft * ratio), dt);

  // (The things that turn: the crank, then each wheel. On tracks: the crank, the left track
  // and the right, each with all its road wheels; `spin` is which of them a wheel turns with.)
  // (A track that is OFF, thrown or broken: that side's road wheels roll free on the ground,
  // two more spinning things, and its sprocket turns nothing. Run 4, H2.)
  const trackOff = trackOffNow;
  const spin = (i: number): number => (TR ? (trackOff[i & 1] ? 3 + (i & 1) : 1 + (i & 1)) : i + 1);
  const NS = TR ? 5 : N + 1;
  const row = (): number[] => new Array(NS).fill(0);
  const loose = TR ? (T.wheel.inertia * N) / 2 : 0;
  const inertia = TR ? [T.engine.inertia, TR.inertia, TR.inertia, loose, loose] : [T.engine.inertia, ...t.wheels.map(() => T.wheel.inertia)];
  const omega = TR ? [engineOmega, trackOff[0] ? (t.sprockets?.[0] ?? 0) : t.wheels[0].omega, trackOff[1] ? (t.sprockets?.[1] ?? 0) : t.wheels[1].omega, t.wheels[0].omega, t.wheels[1].omega] : [engineOmega, ...t.wheels.map((w) => w.omega)];
  const steady = row();
  steady[0] = torques.drive;
  const couplings: Coupling[] = [];
  // Engine friction (and compression when she isn't firing): the crank against standing still.
  const crank = row();
  crank[0] = 1;
  couplings.push(coupling(crank, 0, 5000, torques.drag));
  let clutch: Coupling | null = null;
  if (ratio !== 0 && clutchCapacity > 0) {
    // The clutch: the crank against the gearbox input. Its torque reaches the driven wheels
    // multiplied by the gearing and shared equally (open differentials).
    const a = row();
    a[0] = 1;
    // (On tracks the gearbox drives the two SPROCKETS, which drive the tracks: a track that is off
    // leaves its sprocket turning nothing, and its bare road wheels are not driven.)
    if (TR) a[1] = a[2] = -ratio / 2;
    else for (const i of driven) a[spin(i)] -= ratio / driven.length;
    clutch = coupling(a, 0, 5000, clutchCapacity);
    couplings.push(clutch);
  }
  if (TR) {
    // THE STEERING LEVERS (change set 220; CONFIG.truck.track). In gear, a lever pulled back
    // SLOWS ITS OWN TRACK against the other: pulled by p, that track is held to (1 - p^`leverCurve`)
    // of the other's speed (the outer track drives on, the inner one is held back, the power it gives up
    // passed across to the outer, up to `steerTorque` N m at the sprockets). So she turns to the
    // side of the lever pulled, tighter the further it comes, pivoting on the inner track when it
    // is right back; and backing she swings as a car does (her tail goes to the lever's side),
    // because it is the track's own speed that is cut, whichever way it runs. With neither
    // pulled the same gear holds the tracks together: she runs straight. (`t.steerActual` is
    // right less left as the levers have got there.)
    // In NEUTRAL there is no drive to cut: the steering gear turns the tracks against each
    // other from the engine instead, by the pull x engine speed / `steerRatio`, so she turns on
    // the spot, faster with more revs (as the regenerative gearboxes of the later British tanks did).
    {
      const s = t.steerActual;
      const a = row();
      if (ratio === 0) {
        a[1] = 1;
        a[2] = -1;
        a[0] = -s / TR.steerRatio;
      } else {
        // (Right pulled: the right track held to (1 - s^curve) of the left's; left pulled, the other way.)
        const inner = s >= 0 ? 2 : 1;
        a[inner] = 1;
        a[3 - inner] = -(1 - Math.pow(Math.min(1, Math.abs(s)), TR.leverCurve));
      }
      couplings.push(coupling(a, 0, 400000, TR.steerTorque));
    }
    // A SEIZED ROAD WHEEL does not turn: its track is dragged over it.
    for (const s of [0, 1]) {
      const seized = trackOff[s] ? 0 : faultIn(t, s ? 'trackR' : 'trackL', 'seized');
      if (seized > 0) {
        const one = row();
        one[1 + s] = 1;
        couplings.push(coupling(one, 0, 1e8, seized * TR.wheelSeized));
      }
    }
    // Her final drives and gear train, turning in their oil: a drag on the tracks' mean speed.
    const both = row();
    both[1] = both[2] = 0.5;
    couplings.push(coupling(both, 0, TR.trainDrag / 0.05, TR.trainDrag));
    // Her brakes are on the two tracks.
    for (const k of [1, 2]) {
      const one = row();
      one[k] = 1;
      // (Both steering levers pulled together brake her too, by as far as the less pulled one has come.)
      const pulled = t.levers ? Math.min(t.levers[0], t.levers[1]) : 0;
      const brake = Math.max(t.brake, pulled) * TR.brake + (t.handbrake ? TR.hand : 0);
      if (brake > 0) couplings.push(coupling(one, 0, 1e8, brake));
    }
  }
  // Four-wheel drive: the transfer box locks the front and rear prop shafts together.
  if (!TR && t.fourWD) {
    const a = row();
    a[1] = a[2] = 0.5;
    for (const i of rearWheels) a[i + 1] = -1 / rearWheels.length;
    couplings.push(coupling(a, 0, 400000, Infinity));
  }
  // A six-wheeler's two rear axles are geared together (no differential between them): their shafts turn as one.
  if (!TR && N === 6) couplings.push(coupling([0, 0, 0, 0.5, 0.5, -0.5, -0.5], 0, 400000, Infinity));
  // The differential lock: the two wheels of each rear axle turn together; on a kind whose
  // lock is front and back (CONFIG.truck.diffLock.front), the front axle's two as well.
  if (!TR && t.diffLock) {
    for (let i = T.diffLock.front ? 0 : 2; i < N; i += 2) {
      const a = row();
      a[i + 1] = 1;
      a[i + 2] = -1;
      couplings.push(coupling(a, 0, 400000, Infinity));
    }
  }
  const handHold = t.handbrake ? (1 - faultIn(t, 'axleRear', 'slack')) * handBite(handPullOf(t), T.brakes.bite) : 0;
  for (let i = 0; i < N; i++) {
    const w = t.wheels[i];
    const c = contacts[i];
    const one = row();
    one[spin(i)] = 1;
    // Brakes: the foot brake on all four, the handbrake on the rear.
    // A brake rusted on holds its wheel too, and wears free as the wheel is dragged round.
    if (w.seized > 0) w.seized = Math.max(0, w.seized - (Math.abs(w.omega) * R * dt) / T.brakes.freeAfter);
    // (A wheel off her: her corner is on its brake drum, which does not turn: it skids.)
    // (A handbrake that does not hold, `slackHandbrake`: only what its worn shoes still grip.)
    const brake = t.gone?.includes(WHEEL_SLOT[i] ?? `wheel${i}`) ? 1e7 : t.brake * (i < 2 ? T.brakes.front : T.brakes.rear) + (t.handbrake && i >= 2 ? T.brakes.hand * handHold : 0) + w.seized * T.brakes.seized;
    // (Very stiff: a brake that can hold the wheel holds it still, it doesn't let it creep.)
    if (brake > 0 && !TR) couplings.push(coupling(one, 0, 1e8, brake));
    if (!c.on) continue;
    // Rolling resistance, and the work of turning a wheel in mud.
    // (A track presses the ground far less hard than a tyre, so soft ground costs it less to cross: by the root of its spread.)
    const lighter = TR ? 1 / Math.sqrt(TR.spread) : 1;
    const churn = c.load * R * (TY.rolling * (TR && trackOff[i & 1] ? TR.offRolling : 1) * (1 + TY.flatDrag * (1 - w.pressure) * (1 - w.pressure)) + M.churnSoft * c.soft * lighter + (M.churnSink * c.plough) / M.maxSink);
    couplings.push(coupling(one, 0, churn / 0.3, churn));
    // The tyre: tread speed against ground speed, up to its grip. At a standstill the
    // tread's "brush" (bx) adds a spring, so she can stand on a slope.
    const grip = c.mu * c.load;
    const k = grip / (c.slipPeak * Math.max(Math.abs(c.vx), TY.lowSpeed));
    const brush = (TY.bristleStiffness * c.load) / QUARTER;
    const a = row();
    a[spin(i)] = R;
    c.tyre = coupling(a, -c.vx + (brush * w.bx) / k, k, grip);
    couplings.push(c.tyre);
  }
  const next = solveDriveline(inertia, omega, steady, couplings, dt);
  e.rpm = toRpm(next[0]);
  e.torque = clutch ? clutch.out : 0;
  for (let i = 0; i < N; i++) t.wheels[i].omega = next[spin(i)];
  if (TR) {
    // (A track that is off: its sprocket's own speed is kept apart from its road wheels'.)
    if (trackOff[0] || trackOff[1]) t.sprockets = [next[1], next[2]];
    else if (t.sprockets) delete t.sprockets;
    stepTracks(t, TR, [next[1], next[2]], R, dt, emit);
  }

  // ---- 3. the tyres' forces on the chassis, and the mud's drag ----
  for (let i = 0; i < N; i++) {
    const w = t.wheels[i];
    const c = contacts[i];
    if (!c.on || !c.tyre) {
      w.slip = 0;
      w.bx = w.by = 0;
      continue;
    }
    const grip = c.mu * c.load;
    const brush = (TY.bristleStiffness * c.load) / QUARTER;
    const tread = w.omega * R;
    w.slip = tread - c.vx;
    // Along: what the driveline solve found.
    const fx = c.tyre.out;
    // Across: the same law, with whatever grip the drive has left (a spinning wheel slides sideways).
    // (A track slides sideways more easily than it slips along: its plates have no edge that way.)
    const sideGrip = Math.sqrt(Math.max(grip * grip - fx * fx, (TY.minSide * grip) ** 2)) * (TR ? TR.sideMu : 1);
    const ky = grip / (c.anglePeak * Math.max(Math.abs(c.vx), TY.lowSpeed));
    const fy = clamp(-ky * c.vy + brush * w.by, -sideGrip, sideGrip);
    // The brush: it stretches with the slip and lets go as the wheel rolls on.
    const roll = (Math.abs(c.vx) + Math.abs(tread)) / TY.bristleRelax;
    // (Stepped for its value at the END of the step: the letting go is `roll` a second, and above
    // 52 km/h (`roll` x dt past 2) a plain step overshot more each time, so the brush flapped
    // between its two limits and shoved each tyre sideways at random: every kind wove and lost
    // her tail at speed. Stepped this way it is steady at any speed.)
    const ease = 1 / (1 + roll * dt);
    w.bx = (w.bx + w.slip * dt) * ease;
    w.by = (w.by - c.vy * dt) * ease;
    const maxStretch = grip / Math.max(1, brush);
    w.bx = clamp(w.bx, -maxStretch, maxStretch);
    w.by = clamp(w.by, -maxStretch, maxStretch);
    tmp.copy(c.f).multiplyScalar(fx).addScaledVector(c.s, fy);
    // The mud piled against a sunk wheel resists her moving, along and (half as much) across.
    let drag = c.load * ((M.dragSoft * c.soft) / (TR ? Math.sqrt(TR.spread) : 1) + (M.dragSink * c.plough) / M.maxSink) * (1 + M.dragSpeed * Math.abs(c.vx));
    // Down in a hole of its own (`c.pit`), the wheel has the hole's wall to climb: a wheel of
    // radius R rolled against a step h high is held back by its load times sqrt(h(2R - h)) / (R - h)
    // (the tangent of where it touches the step's edge), softened by `wall` for soil that gives
    // and crumbles, and no more than `wallMost` of its load.
    if (c.pit > 0) {
      const SO = M.turf.soil;
      const h = c.pit;
      drag += c.load * Math.min(SO.wallMost, (SO.wall * Math.sqrt(h * (2 * R - h))) / Math.max(0.02 * R, R - h));
    }
    if (drag > 0) {
      // (Full strength by 5 cm/s: once she is beaten she all but stops, rather than creeping on.)
      const kd = drag / 0.05;
      tmp.addScaledVector(c.f, -clamp(kd * c.vx, -drag, drag));
      tmp.addScaledVector(c.s, -clamp(kd * c.vy, -drag * 0.5, drag * 0.5));
    }
    // The rut's walls push the wheel toward the deeper side.
    if (c.rut) tmp.addScaledVector(c.s, c.load * clamp(DG.hold * c.rut, -DG.holdMax, DG.holdMax));
    push(tmp, c.point);
  }

  // The chassis itself on the ground (rolled over, or grounded on a crest).
  // Each touching point grips where it landed (`t.scrape`, by point): a stiff spring back to that
  // spot and a drag, together no more than `mu` of what it presses with; past that it slides, its
  // spot dragged along behind it. So she stays put under a pull that cannot overcome her friction,
  // and slides under one that can.
  const scrape = t.scrape ?? (t.scrape = []);
  const gripK = T.mass * T.body.grip;
  // And, while she is over too far for her wheels' springs (above), each tyre's outer face: what a
  // truck on her side really lies on. Its lowest point: the face's middle, out along her axle, then
  // the tyre's radius toward the ground in the face's own plane.
  // (Only past that tilt: nearer upright the wheels' own rays carry her, as they always have.)
  const faces = T.track || up.y > T.suspension.sideways ? 0 : t.wheels.length;
  // And, upright, each axle's end just inside its wheel (`body.axleEnd`), where it rides with the
  // wheel's hub: a wheel dug down into its own hole brings its axle down onto the ground beside
  // it, which then carries her (grounded out on her axles: owner, 23 Nov 2026). Never a track.
  // (Their places in `scrape` come after the tyre faces', whether those are in use or not.)
  const AE = T.body.axleEnd;
  const axles = T.track || faces || !AE ? 0 : t.wheels.length;
  const wheelsN = t.wheels.length;
  const nb = BODY_POINTS.length;
  for (let i = nb + faces; i < scrape.length; i++) if (!axles || i < nb + wheelsN || i >= nb + 2 * wheelsN) scrape[i] = null;
  for (let i = 0; i < nb + wheelsN + axles; i++) {
    if (i >= nb + faces && i < nb + wheelsN) continue;
    if (i < nb) hp.copy(BODY_POINTS[i]).applyQuaternion(quat).add(pos);
    else if (i >= nb + wheelsN) {
      // The axle's end: the hub, `inboard` m in from the tyre's inner face, `tube` m below the hub's middle.
      const j = i - nb - wheelsN;
      const m = MOUNTS[j];
      const out = Math.sign(m.p.x + COM.x) || 1;
      hp.copy(m.p).applyQuaternion(quat).add(pos).addScaledVector(up, -t.wheels[j].length - AE!.tube).addScaledVector(right, -out * (T.wheel.width * 0.5 + AE!.inboard));
    } else {
      const j = i - BODY_POINTS.length;
      const wl = t.wheels[j];
      const m = MOUNTS[j];
      const out = Math.sign(m.p.x + COM.x) || 1;
      hp.copy(m.p).applyQuaternion(quat).add(pos).addScaledVector(up, -wl.length).addScaledVector(right, out * (T.wheel.width * 0.5 + (shell ? kit.FACE_OUT[j] : 0)));
      // (Down, less what of it lies along the axle: the way to the rim's lowest point.)
      tmp2.set(0, -1, 0).addScaledVector(right, right.y);
      const l = tmp2.length();
      if (l > 1e-3) hp.addScaledVector(tmp2, (T.wheel.radius * Math.min(1, l * 3)) / l);
    }
    // (The ground as the wheels have left it: between two deep ruts the ridge is still at its old height.)
    // (Or a transporter's ramps and deck, change set 154: her belly can ground on their break.)
    const depth = Math.max(groundHeight(hp.x, hp.z) + (dig ? dig.heightAt(hp.x, hp.z) : 0), deckSurface(hp.x, hp.z, hp.y + 0.5, t.id)) - hp.y;

    if (depth <= 0) {
      scrape[i] = null;
      continue;
    }
    pointVelocity(hp, vPoint);
    const push_ = Math.max(0, T.body.stiffness * depth - T.body.damping * vPoint.y);
    tmp.set(0, push_, 0);
    const spot = scrape[i] ?? (scrape[i] = [hp.x, hp.z]);
    const ex = hp.x - spot[0];
    const ez = hp.z - spot[1];
    let fx = -gripK * ex - 20000 * vPoint.x;
    let fz = -gripK * ez - 20000 * vPoint.z;
    const most = T.body.mu * push_;
    const f = len2(fx, fz);
    if (f > most) {
      // Sliding: the friction at its most, against the way it goes; the spot drawn after it.
      fx *= most / f;
      fz *= most / f;
      const e = len2(ex, ez);
      const hold = most / gripK;
      if (e > hold) {
        spot[0] = hp.x - (ex / e) * hold;
        spot[1] = hp.z - (ez / e) * hold;
      }
    }
    tmp.x += fx;
    tmp.z += fz;
    push(tmp, hp);
  }

  // Her shell as a soft body (sim/softBody.ts): its nodes against the ground and what is solid,
  // and their springs' pull on her. (Nothing for a kind without one.)
  if (shell) stepSoft(t, dt, { pos, quat, vel, angVel, com: COM }, dig, others, (f, at) => push(tmp.set(f[0], f[1], f[2]), hp.set(at[0], at[1], at[2])));

  // A wrecker's stabiliser legs (CONFIG.truck.crane.legs): each foot a stiff spring on the
  // ground, like the chassis's points but gripping. The jack runs down while its button is
  // held until the foot carries `set` (its relief valve), and holds there: her springs are
  // eased, and when the crane's load leans her over, the foot on that side takes it.
  const LG = T.crane?.legs;
  if (t.jib && LG) {
    for (let s = 0; s < 2; s++) {
      hp.set(...legFoot(t, s)).sub(COM).applyQuaternion(quat).add(pos);
      const depth = groundHeight(hp.x, hp.z) + (dig ? dig.heightAt(hp.x, hp.z) : 0) - hp.y;
      let load = 0;
      if (depth > 0) {
        pointVelocity(hp, vPoint);
        load = Math.max(0, LG.stiffness * depth - LG.damping * vPoint.y);
        tmp.set(0, load, 0);
        tmp2.set(vPoint.x, 0, vPoint.z);
        const slide = tmp2.length();
        if (slide > 1e-3) tmp.addScaledVector(tmp2, -Math.min(LG.mu * load, slide * 200000) / slide);
        push(tmp, hp);
      }
      // (The hydraulics: with the engine running. Out stops at the foot's set load, or the jack's end.)
      if (t.engine.running && t.jib.brace) {
        const most = LG.reach + LG.drop;
        const ext = t.jib.legs[s];
        if (t.jib.brace < 0) t.jib.legs[s] = Math.max(0, ext - LG.rate * dt);
        else if (load < LG.set) t.jib.legs[s] = Math.min(most, ext + LG.rate * dt);
      }
    }
  }

  // Posts and trees: solid. Her bumpers and sides are pushed back out of them.
  const near = obstaclesNear(pos.x, pos.z, 6, NEAR);
  for (let k = 0; k < near.length + others.length; k++) {
    const o = k < near.length ? near[k] : others[k - near.length];
    if (Math.abs(o.x - pos.x) > 6 || Math.abs(o.z - pos.z) > 6) continue;
    for (const bp of BUMPER_POINTS) {
      hp.copy(bp).applyQuaternion(quat).add(pos);
      const dx = hp.x - o.x;
      const dz = hp.z - o.z;
      const d = len2(dx, dz);
      if (d >= o.r || d < 1e-6) continue;
      pointVelocity(hp, vPoint);
      const closing = -(vPoint.x * dx + vPoint.z * dz) / d;
      const f = Math.max(0, T.body.stiffness * 2 * (o.r - d) + T.body.damping * closing);
      push(tmp.set((dx / d) * f, 0, (dz / d) * f), hp);
    }
  }

  // IN WATER (W2; CONFIG truck.water, sim/water.ts). Each point of her body under the water's
  // surface is buoyed up by its share (by how much of its slab is under), and dragged against
  // the water's own motion (the current): so deep water takes her weight off her wheels, and
  // with it her grip, and a current pushes her downstream. Her engine's air intake: how far
  // it is under the surface, or under the bow wave she pushes through it.
  t.wading = 0;
  {
    const WA = T.water;
    const wet = waterAt(pos.x, pos.z, WATER);
    // (A quick look round her first: most of the time she is nowhere near water.)
    if (wet || waterAt(pos.x + 4, pos.z, WATER) || waterAt(pos.x - 4, pos.z, WATER) || waterAt(pos.x, pos.z + 4, WATER) || waterAt(pos.x, pos.z - 4, WATER)) {
      const k = WA.drag / HULL.length;
      for (const p of HULL) {
        hp.copy(p).applyQuaternion(quat).add(pos);
        const w = waterAt(hp.x, hp.z, WATER);
        if (!w) continue;
        const under = clamp((w.surface - hp.y) / HULL_SLAB + 0.5, 0, 1);
        if (under <= 0) continue;
        pointVelocity(hp, vPoint);
        tmp2.set(vPoint.x - w.current[0], vPoint.y, vPoint.z - w.current[1]);
        const v = tmp2.length();
        tmp.set(0, HULL_LIFT * under, 0).addScaledVector(tmp2, -k * under * v);
        push(tmp, hp);
      }
      // (Where her engine takes its air: her snorkel's head with one bolted on, else her own intake under the bonnet.)
      hp.copy(SNORKEL && !t.gone?.includes('snorkel') ? SNORKEL : INTAKE).applyQuaternion(quat).add(pos);
      const w = waterAt(hp.x, hp.z, WATER);
      if (w) {
        const vx = vel.x - w.current[0];
        const vz = vel.z - w.current[1];
        // (The bow wave a truck pushes up is at most `bowDepth` times the water's depth: it cannot heap
        // up higher than the water there is to heap. Before, a Scout at 37 km/h through a ford 11 cm
        // deep threw a wave over a metre high and drowned.)
        const bow = Math.min(WA.bow * (vx * vx + vz * vz) * Math.min(1, w.depth / 0.4), WA.bowDepth * w.depth);
        t.wading = Math.max(0, w.surface + bow - hp.y);
      }
    }
  }

  // Air drag (small at her speeds).
  const speed = vel.length();
  if (speed > 0.1) force.addScaledVector(vel, -T.drag * speed);

  // The winch cable.
  // (A wrecker's cable leaves by the head of her jib, wherever that is now.)
  if (t.jib) hp.set(...jibHead(t)).sub(COM).applyQuaternion(quat).add(pos);
  else hp.copy(FAIRLEAD).applyQuaternion(quat).add(pos);
  const wasSlipping = t.winch.slipping;
  // (If the hook is on another truck: where on her, how fast that point moves, and her share of the pull.)
  // (Through a snatch block the hook may be back on her own tow hook: a double line.)
  const tow = t.winch.hook === 'anchored' && trucks ? towPointWorld(trucks, t.winch.anchor, t.winch.via ? undefined : t.id) : null;
  // (A truck on her own rails is part of her: the cable between them pulls on neither. sim/deck.ts moves it.)
  const riding = tow?.truck.carried?.by === t.id;
  if (riding) winchForce.set(0, 0, 0);
  // (A wrecker with a part hung on her hook, run 2 P7: it swings on the cable from her jib's head, sim/hoist.ts.)
  else if (t.jib && t.winch.load) {
    t.winch.slipping = false;
    // (A light hand crane's frame buzzes a little on her small wheels: the load is not flicked by it. Change set 222.)
    stepLoad(t, dt, hp, T.crane?.hand ? STILL.set(0, 0, 0) : pointVelocity(hp, vPoint), (x, z) => floorUnder(trucks ?? {}, x, z, t.id), craneWorks(t) ? winchSpeed(t) : 0, winchForce);
  } else stepWinch(t, dt, hp, pointVelocity(hp, vPoint), winchForce, tow, hookForce);
  if (winchForce.lengthSq() > 0) push(winchForce, hp);
  // What the hook's end pulls on: another truck (told for her own step), or this one.
  if (tow && !riding) {
    if (tow.truck === t) {
      if (t.winch.tension > 0) push(hookForce, hp.set(tow.at[0], tow.at[1], tow.at[2]));
    } else tow.truck.pulled = t.winch.tension > 0 ? { at: tow.at, f: [hookForce.x, hookForce.y, hookForce.z] } : null;
  }
  if (t.winch.slipping && !wasSlipping) emit('winchSlip');

  // ---- 4. move the chassis ----
  vel.addScaledVector(force, dt / laden);
  // Turning: in her own frame, where the moments of inertia are fixed numbers (a load on
  // her deck makes her that much slower to turn: the torque is shared with it).
  qInv.copy(quat).invert();
  tmp.copy(torque).applyQuaternion(qInv).multiplyScalar(own / laden);
  tmp2.copy(angVel).applyQuaternion(qInv);
  const I = T.inertia;
  // Euler's equations: I dw/dt = torque - w x (I w).
  const gx = (I.roll - I.yaw) * tmp2.y * tmp2.z;
  const gy = (I.pitch - I.roll) * tmp2.z * tmp2.x;
  const gz = (I.yaw - I.pitch) * tmp2.x * tmp2.y;
  tmp2.x += ((tmp.x - gx) / I.pitch) * dt;
  tmp2.y += ((tmp.y - gy) / I.yaw) * dt;
  tmp2.z += ((tmp.z - gz) / I.roll) * dt;
  angVel.copy(tmp2).applyQuaternion(quat);
  pos.addScaledVector(vel, dt);
  // (A wheel against a ramp's kerb: she is eased sideways off it, and goes no further out.)
  if (kerbOver > 0) {
    pos.addScaledVector(kerbAxis, kerbDir * kerbOver * Math.min(1, T.deckKerb.rate * dt));
    const out = vel.dot(kerbAxis) * kerbDir;
    if (out < 0) vel.addScaledVector(kerbAxis, -out * kerbDir);
  }
  const turn = angVel.length();
  if (turn > 1e-9) {
    dq.setFromAxisAngle(tmp.copy(angVel).multiplyScalar(1 / turn), turn * dt);
    quat.premultiply(dq).normalize();
  }

  // ---- 5. sinking, digging in and climbing out ----
  for (let i = 0; i < N; i++) {
    const w = t.wheels[i];
    const c = contacts[i];
    if (!c.on) {
      // In the air: it comes free, but no higher than the bottom of the hole it hangs over (`w.dug`, above).
      w.sink = Math.max(Math.min(w.sink, w.dug), w.sink - 0.5 * dt, 0);
      continue;
    }
    if (c.plank || c.bridge) {
      // On a plank (or a bridge) it neither digs nor marks the ground; rolling, its old sinkage is left behind.
      w.sink += (w.dug - w.sink) * Math.min(1, (Math.abs(c.vx) * dt) / M.recoverLength);
      continue;
    }
    const digs = clamp((c.soft - M.digFrom) / (1 - M.digFrom), 0, 1);
    // How far she simply settles: by how hard the tyre presses the ground (its load over its
    // footprint), against the Ranger's standing. A light vehicle on small tyres settles less.
    // (A tyre let down has a longer footprint: it presses the ground less, so settles and digs less.)
    // (A road wheel whose track is off stands on the ground itself: no spread at all.)
    const spread = TR ? (trackOffNow[i & 1] ? 1 : TR.spread) : 1 + TY.footprint * (1 - Math.max(w.pressure, TY.rim));
    const settled = M.staticSink * w.soft * clamp(c.load / ((TR && trackOffNow[i & 1] ? BEARING * BARE_WHEEL : BEARING) * spread), 0, 1.5);
    // On grass a spinning (or dragged) tyre tears the turf even where the ground is too firm to dig (`mud.turf`).
    const TF = M.turf;
    const grass = surfaceAt(c.point.x, c.point.z) === 0;
    const deepest = Math.max(settled, (M.maxSink * digs) / Math.sqrt(spread), grass ? (TR ? TR.tear : TF.tear) : 0);
    // Spinning (or dragged locked) digs.
    // (A track turning scrubs sideways over the ground at its ends: that tears it as wheelspin does.)
    // (The scrubbing shears the ground whatever she weighs on it: it is not eased by her spread.)
    const tearing = Math.abs(w.slip) / spread + (TR ? TR.scrub * Math.abs(c.vy) : 0);
    if (w.sink < deepest) w.sink = Math.min(deepest, w.sink + (M.digRate * digs + (grass ? TF.rate : 0)) * tearing * dt);
    // And under the turf, a tyre SPINNING (its tread outrunning the ground: not a locked skid)
    // throws the soil out from under itself, faster and deeper the wetter it is (`turf.soil`):
    // keep at it and she comes down on her axles. (Not a track: its own scrubbing, above.)
    if (grass && !TR) {
      const SO = TF.soil;
      const tread = w.omega * R;
      const spin = Math.abs(tread) > Math.abs(c.vx) ? Math.min(SO.spinMost, Math.abs(tread - c.vx)) : 0;
      // (Slower than `spinFrom`, the tread is only taking up the drive: nothing thrown out.)
      const wet = clamp(w.soft / SO.wet, 0, 1);
      const soilDeep = (lerp(SO.deep[0], SO.deep[1], wet) * R) / Math.sqrt(spread);
      // (Softer, it is mud, and the mud's own digging above takes over.)
      const grassy = 1 - clamp((w.soft - SO.mud[0]) / (SO.mud[1] - SO.mud[0]), 0, 1);
      if (spin > SO.spinFrom && grassy > 0 && w.sink < soilDeep) w.sink = Math.min(soilDeep, w.sink + (lerp(SO.rate[0], SO.rate[1], wet) * grassy * spin * dt) / spread);
    }
    // Rolling on brings it back toward where it would simply settle, or to the floor of the
    // rut already there, whichever is lower.
    const floor = Math.max(settled, w.dug);
    w.sink += (floor - w.sink) * Math.min(1, (Math.abs(c.vx) * dt) / M.recoverLength);
    // Standing still it settles in over about a second.
    if (w.sink < settled) w.sink += (settled - w.sink) * Math.min(1, dt / 0.8);
    // And the ground keeps the mark. Bog doesn't keep all of it: it slumps back into the hole
    // behind the wheel (`slump` of the depth, where the ground is soft enough to churn).
    // (On grass a rolling tyre flattens a track into it, `turf.press`, however firm.)
    const mark = Math.max(w.sink, grass && c.load > 0 ? TF.press : 0);
    if (dig && mark >= DG.from) {
      const churn = clamp((w.soft - DG.churnFrom) / (DG.churnFull - DG.churnFrom), 0, 1);
      const deep = mark * (1 - DG.slump * churn);
      if (TR) {
        // (A track's mark is as wide as its plates: pressed at `press` places across them.)
        for (let k = 0; k < TR.press; k++) {
          const o = ((k + 0.5) / TR.press - 0.5) * (TR.width - DG.tread);
          dig.press(c.point.x + c.s.x * o, c.point.z + c.s.z * o, deep);
        }
      } else dig.press(c.point.x, c.point.z, deep);
    }
  }

  t.pos = [pos.x, pos.y, pos.z];
  t.vel = [vel.x, vel.y, vel.z];
  t.angVel = [angVel.x, angVel.y, angVel.z];
  t.quat = [quat.x, quat.y, quat.z, quat.w];
  fwd.set(0, 0, -1).applyQuaternion(quat);
  t.speed = vel.dot(fwd);
}

/** Her pose as three.js values. */
export function truckPose(t: { pos: Vec3; quat: Quat }, outPos: THREE.Vector3, outQuat: THREE.Quaternion): void {
  outPos.set(t.pos[0], t.pos[1], t.pos[2]);
  outQuat.set(t.quat[0], t.quat[1], t.quat[2], t.quat[3]);
}

/** The centre of mass in the design frame (the model is drawn offset by this). */
/** A kind of vehicle's centre of mass in her design frame. */
export const comDesign = (T: VehicleSpec): Vec3 => {
  const { COM } = kitOf(T);
  return [COM.x, COM.y, COM.z];
};

const dw = new THREE.Vector3();
const dwq = new THREE.Quaternion();
/** A point given in the design frame, in the world, for the truck as she is now. */
/**
 * The head of a wrecker's jib (design frame): out from the king post's pivot along the jib,
 * which is slewed about the upright (0: straight aft) and raised above level.
 */
export function jibHead(t: { spec: string; jib: TruckState['jib'] }): Vec3 {
  const C = specOf(t).crane!;
  const j = t.jib!;
  const out = Math.cos(j.luff) * C.length;
  return [C.pivot[0] + Math.sin(j.slew) * out, C.pivot[1] + Math.sin(j.luff) * C.length, C.pivot[2] + Math.cos(j.slew) * out];
}

/**
 * Where a wrecker's stabiliser leg's foot is now (design frame): `side` 0 her left, 1 her
 * right. Run out first sideways on its beam (`legs.reach`), then down on its jack.
 */
export function legFoot(t: { spec: string; jib: TruckState['jib'] }, side: number): Vec3 {
  const L = specOf(t).crane!.legs;
  const ext = t.jib!.legs[side];
  const s = side === 0 ? -1 : 1;
  return [s * (L.at[0] + Math.min(ext, L.reach)), L.at[1] - Math.max(0, ext - L.reach), L.at[2]];
}

/** Where a truck's winch cable leaves her (design frame): the fairlead in her bumper, or the head of her jib. */
export function fairleadDesign(t: { spec: string; jib: TruckState['jib'] }): Vec3 {
  return t.jib ? jibHead(t) : (specOf(t).winch.fairlead as unknown as Vec3);
}

/**
 * Where her hook hangs when it is home (design frame). A wrecker's hangs under her jib's head
 * on as much cable as has been paid out (`hookDrop` at the least): her hoist lets it down.
 */
export function hookRestDesign(t: { spec: string; jib: TruckState['jib']; winch?: { cable: number } }): Vec3 {
  if (!t.jib) return specOf(t).winch.hookRest as unknown as Vec3;
  const h = jibHead(t);
  return [h[0], h[1] - craneHang(t), h[2]];
}

/** How far a wrecker's hook hangs below her jib's head while it is home (m): the cable paid out, `hookDrop` at the least. */
export function craneHang(t: { spec: string; winch?: { cable: number } }): number {
  return Math.max(specOf(t).crane!.hookDrop, t.winch?.cable ?? 0);
}

/** One tick of a wrecker's crane: the jib slews and luffs as it is being worked, with the engine running, within its limits. */
export function stepJib(t: TruckState, dt: number): void {
  const j = t.jib;
  const C = specOf(t).crane;
  // (Her hydraulics with the engine running; a workshop crane's by her hand pump.)
  if (!j || !C || (!t.engine.running && !C.hand)) return;
  const rad = Math.PI / 180;
  j.slew += j.turn * C.slewRate * rad * dt;
  // (Right round, or between her stops.)
  if (C.slewMaxDeg >= 180) j.slew = j.slew > Math.PI ? j.slew - 2 * Math.PI : j.slew <= -Math.PI ? j.slew + 2 * Math.PI : j.slew;
  else j.slew = clamp(j.slew, -C.slewMaxDeg * rad, C.slewMaxDeg * rad);
  j.luff = clamp(j.luff + j.raise * C.luffRate * rad * dt, C.luffDeg[0] * rad, C.luffDeg[1] * rad);
}

export function designToWorld(t: { pos: Vec3; quat: Quat; spec: string }, p: Vec3 | readonly number[]): Vec3 {
  const { COM } = kitOf(specOf(t));
  dwq.set(t.quat[0], t.quat[1], t.quat[2], t.quat[3]);
  dw.set(p[0], p[1], p[2]).sub(COM).applyQuaternion(dwq);
  return [t.pos[0] + dw.x, t.pos[1] + dw.y, t.pos[2] + dw.z];
}

/** `designToWorld` into a kept vector (`out`, returned), making nothing: for what runs every frame. */
export function designToWorldInto(t: { pos: Vec3; quat: Quat; spec: string }, x: number, y: number, z: number, out: THREE.Vector3): THREE.Vector3 {
  const { COM } = kitOf(specOf(t));
  dwq.set(t.quat[0], t.quat[1], t.quat[2], t.quat[3]);
  out.set(x, y, z).sub(COM).applyQuaternion(dwq);
  return out.set(t.pos[0] + out.x, t.pos[1] + out.y, t.pos[2] + out.z);
}

/** The other way: a point in the world, in the truck's design frame. */
export function worldToDesign(t: { pos: Vec3; quat: Quat; spec: string }, p: Vec3 | readonly number[]): Vec3 {
  const { COM } = kitOf(specOf(t));
  dwq.set(t.quat[0], t.quat[1], t.quat[2], t.quat[3]).invert();
  dw.set(p[0] - t.pos[0], p[1] - t.pos[1], p[2] - t.pos[2]).applyQuaternion(dwq).add(COM);
  return [dw.x, dw.y, dw.z];
}

/** Each wheel's spring mounting point in the design frame (FL, FR, RL, RR): the axle hangs `length` below it. */
/** Where a kind of vehicle's springs are mounted, in her design frame. */
/** (Worked out once per kind and kept: it is asked for each wheel each frame. Never change what it returns.) */
const MOUNTS_DESIGN = new WeakMap<VehicleSpec, Vec3[]>();
export const wheelMountsDesign = (T: VehicleSpec): Vec3[] => {
  let out = MOUNTS_DESIGN.get(T);
  if (!out) {
    const { MOUNTS, COM } = kitOf(T);
    out = MOUNTS.map((m) => [m.p.x + COM.x, m.p.y + COM.y, m.p.z + COM.z]);
    MOUNTS_DESIGN.set(T, out);
  }
  return out;
};

/**
 * A tow point named as `truck-2/rear` (CONFIG.truck.towPoints): which truck, where the point
 * is now (world) and how fast it is moving. Null if there is no such truck or point, or it is
 * `self`'s own (a winch can't pull its own truck by her own hook).
 */
export function towPointWorld(trucks: Record<string, TruckState>, ref: string | null, self?: string): { truck: TruckState; at: Vec3; vel: Vec3 } | null {
  if (!ref || !ref.includes('/')) return null;
  const [id, name] = ref.split('/');
  const b = trucks[id];
  // (A part's lifting eye is one too while it is in her, run 2 P7 and P8: her engine's, her gearbox's. A crane's hook on it lifts her by it until its bolts are out.)
  const eyed = b ? placeOf(b.spec, name) : undefined;
  // (A tow point on a part that has come off is gone with it: her roof's rails, change set 269.)
  const p = b ? (eyed?.eye ? (b.gone.includes(name) ? undefined : eyed.eye) : pointGone(b, name) ? undefined : (specOf(b).towPoints as unknown as Record<string, Vec3>)[name]) : undefined;
  if (!b || !p || id === self) return null;
  const at = designToWorld(b, p);
  // The point's velocity: her own, plus her turning about her centre of mass.
  const r: Vec3 = [at[0] - b.pos[0], at[1] - b.pos[1], at[2] - b.pos[2]];
  const w = b.angVel;
  return { truck: b, at, vel: [b.vel[0] + w[1] * r[2] - w[2] * r[1], b.vel[1] + w[2] * r[0] - w[0] * r[2], b.vel[2] + w[0] * r[1] - w[1] * r[0]] };
}

/** Every tow point on a truck, by its name for the hook (`truck-2/rear`) and where it is now (world). */
export function towPoints(t: TruckState): { id: string; at: Vec3 }[] {
  const out = Object.entries(specOf(t).towPoints as unknown as Record<string, Vec3>).filter(([name]) => !pointGone(t, name)).map(([name, p]) => ({ id: `${t.id}/${name}`, at: designToWorld(t, p) }));
  // (And each lifting eye of hers, once it can be got at: her engine's with her bonnet open, run 2 P7; her gearbox's with the engine out, P8.)
  for (const p of placesOf(t.spec)) if (p.eye && !t.gone.includes(p.id) && reachable(t, p)) out.push({ id: `${t.id}/${p.id}`, at: designToWorld(t, p.eye) });
  return out;
}
