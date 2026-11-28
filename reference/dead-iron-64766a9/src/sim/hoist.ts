import * as THREE from 'three';
import { CONFIG } from '../config';
import type { Vec3 } from '../core/math';
import type { EntityId } from '../core/ids';
import { detachPart, fitsOn, loose, looseMass, placeOf, reachable, seatPart } from './parts';
import { specOf } from './specs';
import { groundHeight } from './terrain';
import { designToWorld, fairleadDesign, worldToDesign } from './vehicle';
import type { HungLoad, LoosePart, TruckState, WorldState } from './world';
import { len2, len3 } from '../core/math';

/**
 * A CRANE'S LOAD (run 2, PLAN.md piece P7; CONFIG.hoist, tests/hoist.test.ts): the engine swap.
 *
 * An engine is far too heavy for hands (`CONFIG.parts.handMost`). It has a LIFTING EYE on top
 * (`PartPlace.eye`), and a wrecker's hook goes on it:
 *   - IN A TRUCK, the hook on her engine's eye is a point of hers (`towPointWorld`'s `engine`):
 *     with its mounting bolts still in, the hoist lifts HER by it. With all four out and her
 *     bonnet open (a cab-over's tipped), the pull lifts the engine out of her (`freeEngines`):
 *     her engine bay is empty and the engine hangs on the hook.
 *   - LYING on the ground or carried on a truck's load floor, the hook on its eye (`hookPart`)
 *     takes it as it lies.
 * HUNG (`WinchState.load`), it is a pendulum on the cable from her jib's head (`stepLoad`, run in
 * her winch's step): it swings as the jib slews, the hoist winds it up or lets it down, and its
 * weight pulls on her jib's head. Let down, it rests on the ground or on a truck's load floor; a
 * guiding hand pushes it about (`guideLoad`). Let down onto an empty engine bay it fits, eye to
 * eye, it SEATS there (`seatLoads`), loose: its bolts go in with the spanner. Resting, the hook
 * is taken off it (`unhook`): it lies there, or rides on that truck's floor.
 */

const g = 9.81;
const P = new THREE.Vector3();
const V = new THREE.Vector3();
const D = new THREE.Vector3();

/** (x, z) turned by `yaw` about the upright, as Three.js turns a thing. */
function turn(x: number, z: number, yaw: number): [number, number] {
  const c = Math.cos(yaw);
  const s = Math.sin(yaw);
  return [x * c + z * s, -x * s + z * c];
}

/** How far below its eye a part's foot is (m): its place's eye over its foot (as drawn). */
export function eyeDrop(o: { kind: string; place: string }): number {
  const p = placeOf(o.kind, o.place);
  return p?.eye ? Math.max(0.2, p.eye[1] - (p.foot ?? p.grip[1] - 0.3)) : 0.5;
}

/** Where a loose part's lifting eye is now (world), lying on the ground or carried on a truck; null for one without an eye, or held. */
export function eyeOf(s: WorldState, o: LoosePart): Vec3 | null {
  const p = placeOf(o.kind, o.place);
  if (!p?.eye) return null;
  // (The eye's offset from the part's grip, turned as the part lies.)
  const [ox, oz] = turn(p.eye[0] - p.grip[0], p.eye[2] - p.grip[2], o.yaw);
  if (o.where === 'lying') {
    const x = o.at[0] + ox;
    const z = o.at[1] + oz;
    return [x, groundHeight(x, z) + eyeDrop(o), z];
  }
  if (o.where === 'carried' && o.on) {
    const t = s.trucks[o.on];
    const F = t ? specOf(t).loadFloor : null;
    if (!t || !F) return null;
    return designToWorld(t, [o.at[0] + ox, F.y + (o.lift ?? 0) + eyeDrop(o), o.at[1] + oz]);
  }
  if (o.where === 'hook' && o.on) return s.trucks[o.on]?.winch.load?.pos ?? null;
  return null;
}

/** The parts lying or carried that a hook could go on (their lifting eyes): `part:<id>` and where (world). */
export function partEyes(s: WorldState): { id: string; at: Vec3 }[] {
  const out: { id: string; at: Vec3 }[] = [];
  for (const o of Object.values(s.parts)) {
    if (o.where !== 'lying' && o.where !== 'carried') continue;
    const at = eyeOf(s, o);
    if (at) out.push({ id: `part:${o.id}`, at });
  }
  return out;
}

function newLoad(o: LoosePart, at: Vec3, vel: Vec3, rest: boolean, on: EntityId | null): HungLoad {
  return { part: o.id, mass: looseMass(o), drop: eyeDrop(o), pos: [...at], vel: [...vel], rest, on, guide: null, guideT: 0 };
}

/**
 * The hook in `player`'s hand onto a part's eye (`ref` `part:<id>`), on a crane (only a wrecker
 * lifts: a winch on a bumper drags). The hook is then hers again, the part hung on it as it lies.
 */
export function hookPart(s: WorldState, crane: TruckState, player: EntityId, ref: string): boolean {
  const w = crane.winch;
  if (!crane.jib || w.hook !== 'held' || w.holder !== player || !w.hookPos || w.load) return false;
  const o = s.parts[ref.slice('part:'.length)];
  if (!o || (o.where !== 'lying' && o.where !== 'carried')) return false;
  const eye = eyeOf(s, o);
  if (!eye || len3(eye[0] - w.hookPos[0], eye[1] - w.hookPos[1], eye[2] - w.hookPos[2]) > CONFIG.hoist.eyeReach) return false;
  const head = designToWorld(crane, fairleadDesign(crane));
  const on = o.where === 'carried' ? (o.on ?? null) : null;
  w.load = newLoad(o, eye, [0, 0, 0], true, on);
  Object.assign(o, { where: 'hook', on: crane.id, holder: null });
  w.hook = 'home';
  w.holder = null;
  w.anchor = null;
  w.hookPos = [...eye];
  w.cable = Math.min(specOf(crane).winch.maxCable, len3(eye[0] - head[0], eye[1] - head[1], eye[2] - head[2]) + 0.05);
  return true;
}

/**
 * Each tick, after the trucks have moved: a crane pulling on a part's lifting eye (her engine's,
 * her gearbox's: run 2, P7 and P8) whose bolts are all out, nothing in its way, lifts it out of her.
 */
export function freeEngines(s: WorldState): EntityId[] {
  const freed: EntityId[] = [];
  for (const c of Object.values(s.trucks)) {
    const w = c.winch;
    if (!c.jib || w.hook !== 'anchored' || !w.anchor?.includes('/') || w.tension <= 0) continue;
    const [bid, name] = w.anchor.split('/');
    const b = s.trucks[bid];
    const p = b ? placeOf(b.spec, name) : undefined;
    if (!b || !p?.eye || b.gone.includes(p.id) || !loose(b, p) || !reachable(b, p)) continue;
    const eye = designToWorld(b, p.eye);
    const id = detachPart(s, b, p.id, { where: 'hook', holder: null, hand: 0, on: c.id });
    w.load = newLoad(s.parts[id], eye, [...b.vel], false, null);
    w.hook = 'home';
    w.anchor = null;
    w.hookPos = [...eye];
    freed.push(b.id);
  }
  return freed;
}

/**
 * One step of a crane's load (from her winch's step, sim/winch.ts): `head` her jib's head (world)
 * and how fast it moves; `floorAt` the height it would rest on at a place (the ground, or a truck's
 * load floor, and whose); `speed` the hoist's drum speed (m/s), `lever` which way it is worked.
 * Returns the cable's pull on her jib's head (N, world) in `out`, and its tension.
 */
export function stepLoad(t: TruckState, dt: number, head: THREE.Vector3, headVel: THREE.Vector3, floorAt: (x: number, z: number) => { y: number; on: EntityId | null }, speed: number, out: THREE.Vector3): number {
  const H = CONFIG.hoist;
  const W = specOf(t).winch;
  const C = specOf(t).crane!;
  const w = t.winch;
  const L = w.load!;
  out.set(0, 0, 0);
  // The hoist: the cable wound in or paid out at the drum's speed (a load does not go up faster than the drum winds).
  if (t.winchLever > 0) w.cable = Math.max(C.hookDrop, w.cable - speed * dt);
  else if (t.winchLever < 0) w.cable = Math.min(W.maxCable, w.cable + speed * dt);
  P.set(...L.pos);
  V.set(...L.vel);
  const m = Math.max(1, L.mass);
  // Its weight, a guiding hand, the air.
  V.y -= g * dt;
  if (L.guide && L.guideT > 0) {
    D.set(L.guide[0] - P.x, L.guide[1] - P.y, L.guide[2] - P.z).multiplyScalar(H.guideStiff).addScaledVector(V, -H.guideDamp);
    if (D.length() > H.guideMost) D.setLength(H.guideMost);
    V.addScaledVector(D, dt / m);
    L.guideT -= dt;
  }
  V.multiplyScalar(Math.exp(-H.swingDamp * dt));
  P.addScaledVector(V, dt);
  // Resting on what is under it: the ground, or a truck's floor.
  const under = floorAt(P.x, P.z);
  L.rest = false;
  L.on = null;
  if (P.y - L.drop <= under.y) {
    P.y = under.y + L.drop;
    if (V.y < 0) V.y = 0;
    const k = Math.exp(-H.groundGrip * dt);
    V.x *= k;
    V.z *= k;
    L.rest = true;
    L.on = under.on;
  }
  // The cable: it holds the eye within its length of the head. Taut, the pull is what keeps it
  // there: what it has to take out of the load's speed along it each step (its weight, and
  // more while it is being lifted), and what swinging round the head takes.
  D.subVectors(P, head);
  const d = D.length();
  let tension = 0;
  if (d > w.cable && d > 1e-6) {
    const n = D.multiplyScalar(1 / d);
    P.copy(head).addScaledVector(n, w.cable);
    const rel = V.clone().sub(headVel);
    const radial = rel.dot(n);
    if (radial > 0) V.addScaledVector(n, -radial);
    const across = rel.addScaledVector(n, -radial).lengthSq();
    // (Its weight is already in the speed the cable has just taken out of it: `radial`.)
    tension = Math.max(0, m * (radial / dt + across / Math.max(0.3, w.cable)));
    // (Its weight only while it hangs: resting, the cable takes what lifting it would.)
    // (A hand crane's chain block has no slipping clutch: it is simply too heavy for it when the
    // load's weight is more than its rating; a jolt of her light frame is not a slip. Change set 222.)
    // (On a light hand crane a jolt of the chain is taken by the chain's stretch and her own spring, not passed to her whole: at most `hoist.jolt` times the load's weight.)
    if (C.hand && m * g <= W.pull) tension = Math.min(tension, W.pull, m * g * CONFIG.hoist.jolt);
    else if (tension > W.pull) {
      // Too heavy: the safety clutch slips, and the cable is given back.
      tension = W.pull;
      w.cable = Math.min(W.maxCable, w.cable + 0.02);
      w.slipping = true;
    }
    // (On her jib's head: toward the load. A hand crane's frame feels the pull through the chain's
    // stretch: smoothed, so a tick's spike from her own bob does not kick her again. Change set 243.)
    if (C.hand) {
      L.pull = (L.pull ?? tension) + (tension - (L.pull ?? tension)) * Math.min(1, dt / CONFIG.hoist.stretch);
      out.copy(n).multiplyScalar(L.pull);
    } else out.copy(n).multiplyScalar(tension);
    if (L.rest && P.y - L.drop > under.y + 0.01) L.rest = false;
  }
  // (Slack, the chain pulls nothing on her: its stretch lets go.)
  if (tension === 0 && C.hand) L.pull = 0;
  L.pos = [P.x, P.y, P.z];
  L.vel = [V.x, V.y, V.z];
  w.hookPos = [P.x, P.y, P.z];
  w.tension = tension;
  return tension;
}

/** A guiding hand on a hung load: it is pushed toward `at` (world) for a moment (`CONFIG.hoist.guideFor`). */
export function guideLoad(crane: TruckState, at: Vec3): boolean {
  const L = crane.winch.load;
  if (!L || !at.every(Number.isFinite)) return false;
  // (Only within arm's reach of it: a hand on it.)
  if (len3(at[0] - L.pos[0], at[1] - L.pos[1] + L.drop / 2, at[2] - L.pos[2]) > 2) return false;
  L.guide = [...at];
  L.guideT = CONFIG.hoist.guideFor;
  return true;
}

/** Each tick: a load let down onto an empty bay it fits (an engine's, a gearbox's), eye to eye and nearly still, seats there (loose); the hook stays on its eye. */
export function seatLoads(s: WorldState): EntityId[] {
  const H = CONFIG.hoist;
  const seated: EntityId[] = [];
  for (const c of Object.values(s.trucks)) {
    const L = c.winch.load;
    const o = L ? s.parts[L.part] : undefined;
    // (Only while it is being let down: never the moment it has been lifted out.)
    if (!L || !o || c.winchLever >= 0) continue;
    if (len3(L.vel[0], L.vel[1], L.vel[2]) > H.seatSpeed) continue;
    for (const b of Object.values(s.trucks)) {
      if (b === c || b.carried) continue;
      const p = placeOf(b.spec, o.place);
      // (And nothing in its way: a gearbox goes in only with her engine still out. Run 2, P8.)
      if (!p?.eye || !fitsOn(o, b) || !reachable(b, p)) continue;
      const eye = designToWorld(b, p.eye);
      if (len3(eye[0] - L.pos[0], eye[1] - L.pos[1], eye[2] - L.pos[2]) > H.seatReach) continue;
      seatPart(s, o, b);
      const w = c.winch;
      w.load = null;
      w.hook = 'anchored';
      w.anchor = `${b.id}/${o.place}`;
      w.hookPos = eye;
      // (A little slack, so she is not lifted by it again at once.)
      const head = designToWorld(c, fairleadDesign(c));
      w.cable = Math.min(specOf(c).winch.maxCable, len3(eye[0] - head[0], eye[1] - head[1], eye[2] - head[2]) + 0.05);
      seated.push(b.id);
      break;
    }
  }
  return seated;
}

/** The hook taken off a load that rests (a hanging one would drop: no). It lies where it rests, or rides on that truck's floor. */
export function unhook(s: WorldState, crane: TruckState): boolean {
  const L = crane.winch.load;
  if (!L) return true;
  if (!L.rest) return false;
  const o = s.parts[L.part];
  crane.winch.load = null;
  if (!o) return true;
  const p = placeOf(o.kind, o.place);
  const t = L.on ? s.trucks[L.on] : null;
  // (Its grip, from its eye as it hangs, turned as it is.)
  const [ox, oz] = p?.eye ? turn(p.eye[0] - p.grip[0], p.eye[2] - p.grip[2], o.yaw) : [0, 0];
  const gx = L.pos[0] - ox;
  const gz = L.pos[2] - oz;
  if (t && specOf(t).loadFloor) {
    const at = worldToDesign(t, [gx, L.pos[1], gz]);
    const yaw = o.yaw - Math.atan2(2 * (t.quat[3] * t.quat[1] + t.quat[0] * t.quat[2]), 1 - 2 * (t.quat[1] * t.quat[1] + t.quat[2] * t.quat[2]));
    Object.assign(o, { where: 'carried', on: t.id, holder: null, at: [at[0], at[2]], yaw, lift: 0 });
  } else Object.assign(o, { where: 'lying', on: null, holder: null, at: [gx, gz] });
  return true;
}

/** The height a load would rest on at (x, z): the ground, or the load floor of a truck it is over (and whose). */
export function floorUnder(trucks: Record<string, TruckState>, x: number, z: number, self: EntityId): { y: number; on: EntityId | null } {
  let best = { y: groundHeight(x, z), on: null as EntityId | null };
  for (const t of Object.values(trucks)) {
    if (t.id === self) continue;
    const F = specOf(t).loadFloor;
    if (!F || len2(t.pos[0] - x, t.pos[2] - z) > 8) continue;
    const d = worldToDesign(t, [x, t.pos[1], z]);
    if (Math.abs(d[0]) > F.x || d[2] < F.z[0] || d[2] > F.z[1]) continue;
    const y = designToWorld(t, [d[0], F.y, d[2]])[1];
    if (y > best.y) best = { y, on: t.id };
  }
  return best;
}
