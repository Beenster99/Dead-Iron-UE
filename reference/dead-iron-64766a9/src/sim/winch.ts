import { specOf, type VehicleSpec } from './specs';
import * as THREE from 'three';
import { clamp, len2 } from '../core/math';
import { anchorById, anchorPoint, groundHeight } from './terrain';
import type { Vec3 } from '../core/math';
import type { TruckState, WinchState } from './world';

/**
 * The front winch (CONFIG.truck.winch): a drum driven from the engine, a cable out through
 * the bumper, and a hook you carry to something solid.
 *
 * The cable is a spring that only pulls: once the hook is on an anchor and the cable out is
 * shorter than the distance to it, it pulls the truck's nose toward the anchor. Winding in
 * shortens the cable, so the pull builds; at the winch's limit its safety clutch slips and
 * the cable creeps back out, so the winch alone can't always shift her: the wheels have to
 * help. Winding is done by the engine, faster with more revs, and it loads the engine.
 *
 * The hook can also go on ANOTHER TRUCK (her tow hooks, her sides, her roof's edges): then
 * the same cable pulls her as hard as it pulls this one, the other way. That is towing, and
 * it is how a truck lying on her side is pulled back onto her wheels.
 *
 * And the cable can run THROUGH A SNATCH BLOCK on a strapped tree (sim/kit.ts, `WinchState.via`):
 * fairlead - block - hook, at one tension all along. The fairlead is pulled toward the block
 * and so is the hook. Hook back on her own tow hook and two lines pull her (twice the pull;
 * and since the drum shortens the whole run, at half the speed).
 */
const RPM = 30 / Math.PI;
/** A wrecker's hook lying on the ground is lifted to hang from her jib again once it has been drawn within this (m, across) of under the head. */
const CRANE_LIFT = 0.6;
const a = new THREE.Vector3();
const u = new THREE.Vector3();
const b = new THREE.Vector3();
const u2 = new THREE.Vector3();

export function newWinch(T: VehicleSpec): WinchState {
  const W = T.winch;
  return { cable: W.minCable, hook: 'home', hookPos: null, holder: null, anchor: null, via: null, tension: 0, slipping: false };
}

/** How fast the drum winds now (m/s): nothing with the engine stopped. */
export function winchSpeed(t: TruckState): number {
  const W = specOf(t).winch;
  // (A workshop crane's chain is pulled by hand: its own speed, no engine. Change set 222.)
  if (specOf(t).crane?.hand) return W.speed;
  return t.engine.running ? (W.speed * t.engine.rpm) / W.speedRpm : 0;
}

/** Whether her winch or crane has power to work: her engine running, or worked by hand (a workshop crane's pump and chain: `crane.hand`). */
export function craneWorks(t: TruckState): boolean {
  return t.engine.running || !!specOf(t).crane?.hand;
}

/** The torque winding takes off the crank (N m): the cable's pull times the line speed, over the engine's speed. */
export function winchEngineDrag(t: TruckState): number {
  const W = specOf(t).winch;
  // (Hooked on, or lifting a crane's load: run 2, P7.)
  if (t.winchLever <= 0 || !t.engine.running || (t.winch.hook !== 'anchored' && !t.winch.load)) return 0;
  return (t.winch.tension * W.speed * RPM) / (W.speedRpm * W.efficiency);
}

/**
 * One step. `fairlead`: where the cable leaves the truck (world) and how fast that point is
 * moving. `out`: the cable's force on the truck there (N). `towed`: when the hook is on another
 * truck, where on her it is now (world) and how fast that point is moving (sim/vehicle.ts
 * finds it, and gives her the equal and opposite pull).
 */
export function stepWinch(t: TruckState, dt: number, fairlead: THREE.Vector3, fairleadVel: THREE.Vector3, out: THREE.Vector3, towed: { at: Vec3; vel: Vec3 } | null = null, outHook: THREE.Vector3 | null = null): void {
  const W = specOf(t).winch;
  const w = t.winch;
  out.set(0, 0, 0);
  outHook?.set(0, 0, 0);
  w.tension = 0;
  w.slipping = false;
  const speed = winchSpeed(t);
  if (w.hook === 'home' || !w.hookPos) {
    w.via = null;
    if (!t.jib) {
      w.cable = W.minCable;
      return;
    }
    // A wrecker's hook hangs from her jib's head: the hoist lets it down on its cable and winds
    // it back up. Let down to the ground, it lies there (and is picked up or dragged as any).
    const C = specOf(t).crane!;
    // (It hangs `hookDrop` below the head at the least: sim/vehicle.ts `craneHang`.)
    // (Empty, it goes at `hookSpeed`, or the drum's speed if that is faster: owner, 19 Nov 2026, it took two minutes at tick-over.)
    const empty = craneWorks(t) ? Math.max(speed, C.hookSpeed) : 0;
    if (t.winchLever > 0) w.cable = Math.max(Math.min(w.cable, C.hookDrop), w.cable - empty * dt);
    else if (t.winchLever < 0) w.cable = Math.min(W.maxCable, Math.max(w.cable, C.hookDrop) + empty * dt);
    const floor = groundHeight(fairlead.x, fairlead.z) + 0.06;
    if (fairlead.y - Math.max(C.hookDrop, w.cable) <= floor) {
      w.hook = 'ground';
      w.hookPos = [fairlead.x, floor, fairlead.z];
      w.cable = Math.min(W.maxCable, fairlead.y - floor);
    }
    return;
  }
  if (w.hook === 'anchored') {
    const anchor = anchorById(w.anchor);
    if (anchor) w.hookPos = anchorPoint(anchor);
    else if (towed) w.hookPos = [towed.at[0], towed.at[1], towed.at[2]];
    else {
      // What it was on has gone (another truck, in a new game): it falls to the ground.
      w.hook = 'ground';
      w.anchor = null;
    }
  }
  // (A hook lying loose is not held in a snatch block: the cable has run out of it.)
  if (w.hook === 'ground') w.via = null;
  a.set(w.hookPos[0], w.hookPos[1], w.hookPos[2]);
  // The cable's run: straight to the hook, or by way of a snatch block (fairlead - block -
  // hook). `u`: the way it leaves the fairlead. `u2`: the way it leaves the hook. `d`: its length.
  let d: number;
  if (w.via) {
    b.set(w.via.at[0], w.via.at[1], w.via.at[2]);
    u.subVectors(b, fairlead);
    const d1 = u.length();
    if (d1 > 1e-6) u.multiplyScalar(1 / d1);
    u2.subVectors(b, a);
    const d2 = u2.length();
    if (d2 > 1e-6) u2.multiplyScalar(1 / d2);
    d = d1 + d2;
  } else {
    u.subVectors(a, fairlead);
    d = u.length();
    if (d > 1e-6) u.multiplyScalar(1 / d);
    u2.copy(u).negate();
  }

  if (w.hook === 'held') {
    // Carried: the drum runs free, the cable follows you.
    w.cable = clamp(d, W.minCable, W.maxCable);
    return;
  }
  // (A wrecker's hook lying loose is empty: her hoist takes it up or pays out at the empty hook's speed.)
  const run = t.jib && w.hook === 'ground' && craneWorks(t) ? Math.max(speed, specOf(t).crane!.hookSpeed) : speed;
  if (t.winchLever > 0) w.cable = Math.max(W.minCable, w.cable - run * dt);
  else if (t.winchLever < 0) w.cable = Math.min(W.maxCable, w.cable + run * dt);

  if (w.hook === 'ground') {
    // A wrecker's, wound in from under her jib's head: once the cable would lift it, it hangs from the head again.
    if (t.jib && t.winchLever > 0 && d > w.cable) {
      const p = a.copy(fairlead).addScaledVector(u, w.cable);
      if (len2(p.x - fairlead.x, p.z - fairlead.z) < CRANE_LIFT && p.y > groundHeight(p.x, p.z) + 0.06) {
        w.hook = 'home';
        w.hookPos = null;
        w.cable = Math.max(W.minCable, fairlead.y - p.y);
        return;
      }
    }
    // Lying loose: a shortening cable (winding in, or the truck driving off) drags it along.
    if (d > w.cable) {
      a.copy(fairlead).addScaledVector(u, w.cable);
      a.y = groundHeight(a.x, a.z) + 0.06;
      w.hookPos = [a.x, a.y, a.z];
    }
    // Wound right in: it's home.
    if (w.cable <= W.minCable + 0.02 && t.winchLever > 0) {
      w.hook = 'home';
      w.hookPos = null;
    }
    return;
  }

  // Hooked on: the cable pulls once it is taut.
  const stretch = d - w.cable;
  if (stretch <= 0) return;
  // How fast its run is growing: the hook's end moving away (an anchor stands still; a towed
  // truck may be moving), and the fairlead's.
  const opening = -(towed ? towed.vel[0] * u2.x + towed.vel[1] * u2.y + towed.vel[2] * u2.z : 0) - fairleadVel.dot(u);
  let tension = Math.max(0, W.stiffness * stretch + W.damping * opening);
  if (tension > W.pull) {
    // The safety clutch slips: cable is given back until the pull is at the limit.
    tension = W.pull;
    w.cable = Math.min(W.maxCable, Math.max(w.cable, d - W.pull / W.stiffness));
    w.slipping = true;
  }
  w.tension = tension;
  out.copy(u).multiplyScalar(tension);
  outHook?.copy(u2).multiplyScalar(tension);
  // The block carries both lines: their pulls added as vectors (twice the tension side by side, less as they open).
  if (w.via) w.via.load = Math.max(w.via.load, tension * b.copy(u).add(u2).length());
}
