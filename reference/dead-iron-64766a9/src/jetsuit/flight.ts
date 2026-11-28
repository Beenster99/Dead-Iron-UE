/**
 * THE JET SUIT'S FLIGHT (docs/JET_SUIT_PLAN.md; CONFIG.jetSuit): plain numbers, no drawing,
 * stepped by the game of whoever wears it (their body is theirs, as the drone is: the others see
 * them from their pose). Runs in Node for the tests.
 *
 * What's modelled:
 *   - the pilot as a point mass, standing upright (in VR your own body is the attitude: tipping
 *     the view with the thrust would make you ill), weighing pilot + suit + the diesel left;
 *   - three groups of small turbines (left arm, right arm, back), each a spool that follows its
 *     throttle with lag (first order, quicker running down than up), lit up over `startFor` s and
 *     running down over `stopFor` s once shut down or out of fuel. Thrust goes nearly as the
 *     square of the spool's speed above idle;
 *   - each arm's thrust along the reverse of where its exhaust points (your hand's pointing), the
 *     back's straight up; the back follows the mean of the two arms' throttles;
 *   - drag on the body (a bigger area sideways than up or down) and gravity;
 *   - TURNING (owner, 28 Nov 2026: "one forward, one back, and twist... full thrust vectoring"):
 *     each arm's thrust acts where that hand is, so the two arms' sideways pushes make a twisting
 *     moment about the vertical (r x F, its upright part); the pilot turns against a body's yaw
 *     inertia and a damping (the body and limbs dragging through the air, and the pilot's own
 *     stiffening), to at most `yaw.most`. Only in the air: on the ground your feet hold you;
 *   - the fuel burnt by thrust, and a little at idle;
 *   - the ground: you stand on it until the thrust lifts you, and land on it; tree trunks within
 *     `trunk` m of the ground are solid.
 *
 * Axes: the world's (x east, y up, z south). A heading `yaw` 0 looks along -z (north); ahead is
 * (-sin yaw, 0, -cos yaw), right (cos yaw, 0, -sin yaw).
 */
import { CONFIG } from '../config';
import { len2, len3 } from '../core/math';

export type Vec3 = [number, number, number];

export interface JetState {
  pos: Vec3;
  vel: Vec3;
  /** Each group's spool, 0..1 of full speed: left arm, right arm, back. */
  spool: [number, number, number];
  /** Each group's thrust now (N), for the flames and the readout. */
  thrust: [number, number, number];
  /** Shut down, lighting up (for `litFor` s), or running. */
  lit: 'off' | 'starting' | 'running';
  litFor: number;
  /** Diesel in its tank (litres), and how much has been burnt since last sent to the host. */
  fuel: number;
  burnt: number;
  /** Off the ground. */
  airborne: boolean;
  /** Turning rate about the vertical (rad/s, + to the left as seen from above), and the turn made since last taken (rad). */
  yawRate: number;
  turned: number;
}

/** Each frame: the two triggers (0..1), and where each pod's exhaust points (world, unit). */
export interface JetInput {
  throttle: [number, number];
  aim: [Vec3, Vec3];
  /** Where each pod is from the body's middle (world, m), for the twisting moment; none: no twist. */
  arm?: [Vec3, Vec3];
}

/** What it flies over: the ground's height at (x, z), and the trunks near (x, z) (centre, radius). */
export interface JetEnv {
  ground(x: number, z: number): number;
  trunks?(x: number, z: number): readonly { x: number; z: number; r: number }[];
}

export type JetEvent = { type: 'lit' } | { type: 'flameout' } | { type: 'liftoff' } | { type: 'landed'; speed: number };

/** A suit just put on at `at` (your feet), with `fuel` litres in it, shut down. */
export function newJet(at: Vec3, fuel: number): JetState {
  return { pos: [...at], vel: [0, 0, 0], spool: [0, 0, 0], thrust: [0, 0, 0], lit: 'off', litFor: 0, fuel, burnt: 0, airborne: false, yawRate: 0, turned: 0 };
}

const clamp = (v: number, lo: number, hi: number) => Math.max(lo, Math.min(hi, v));

/** What the pilot and suit weigh now (kg). */
export function jetMass(s: JetState): number {
  const J = CONFIG.jetSuit;
  return J.pilot + J.dry + Math.max(0, s.fuel) * J.density;
}

/** Full thrust of each group (N): left arm, right arm, back. */
export function fullThrust(): [number, number, number] {
  const J = CONFIG.jetSuit;
  return [J.arm, J.arm, J.back];
}

/** A group's thrust at spool `n` while lit (N): as the square of its speed above idle, and a little at idle. */
export function thrustAt(n: number, full: number): number {
  const J = CONFIG.jetSuit;
  const i2 = J.idle * J.idle;
  const above = clamp((n * n - i2) / (1 - i2), 0, 1);
  const idle = J.idleThrust * clamp(n / J.idle, 0, 1);
  return full * (idle + (1 - J.idleThrust) * above);
}

/** Litres a second burnt with each group at these thrusts (all six lit). */
export function burnRate(thrust: readonly number[]): number {
  const J = CONFIG.jetSuit;
  const full = fullThrust();
  const total = full[0] + full[1] + full[2];
  let share = 0;
  for (let g = 0; g < 3; g++) share += (full[g] / total) * (J.idleBurn + (1 - J.idleBurn) * clamp(thrust[g] / full[g], 0, 1));
  return (J.burn / 60) * share;
}

/** Light it up (off: starts; lighting or running: shuts it down). A dry tank will not light. */
export function toggleLit(s: JetState): void {
  if (s.lit === 'off') {
    if (s.fuel <= 0) return;
    s.lit = 'starting';
    s.litFor = 0;
  } else s.lit = 'off';
}

/** Desktop and a controller: both exhausts swung from straight down by `fwd` (back, so you go forward) and `right` (left, so you go right), each -1..1, `deg` at the most. */
export function deskAim(yaw: number, fwd: number, right: number, deg: number, out: Vec3): Vec3 {
  const a = (deg * Math.PI) / 180;
  const f = clamp(fwd, -1, 1) * Math.sin(a);
  const r = clamp(right, -1, 1) * Math.sin(a);
  // (Exhaust: down, and back from ahead, and left from right.)
  const ax = -Math.sin(yaw);
  const az = -Math.cos(yaw);
  const rx = Math.cos(yaw);
  const rz = -Math.sin(yaw);
  out[0] = -f * ax - r * rx;
  out[2] = -f * az - r * rz;
  out[1] = -Math.sqrt(Math.max(0.05, 1 - out[0] * out[0] - out[2] * out[2]));
  return out;
}

const STEP = 1 / 120;
const DIR: Vec3 = [0, 0, 0];

/** One step of `dt` seconds (taken in steps of at most 1/120 s). */
export function stepJet(s: JetState, input: JetInput, env: JetEnv, dt: number, events: JetEvent[] = []): JetEvent[] {
  let left = Math.min(dt, 0.25);
  while (left > 1e-6) {
    const h = Math.min(STEP, left);
    left -= h;
    stepOnce(s, input, env, h, events);
  }
  return events;
}

function stepOnce(s: JetState, input: JetInput, env: JetEnv, h: number, events: JetEvent[]): void {
  const J = CONFIG.jetSuit;
  const full = fullThrust();
  // 1. The turbines.
  if (s.lit !== 'off' && s.fuel <= 0) {
    s.lit = 'off';
    events.push({ type: 'flameout' });
  }
  if (s.lit === 'starting') {
    s.litFor += h;
    for (let g = 0; g < 3; g++) s.spool[g] = Math.min(J.idle, s.spool[g] + (J.idle / J.startFor) * h);
    if (s.litFor >= J.startFor) {
      s.lit = 'running';
      events.push({ type: 'lit' });
    }
  } else if (s.lit === 'running') {
    const tl = clamp(input.throttle[0], 0, 1);
    const tr = clamp(input.throttle[1], 0, 1);
    const want = [tl, tr, (tl + tr) / 2];
    for (let g = 0; g < 3; g++) {
      const target = J.idle + (1 - J.idle) * want[g];
      const tau = target > s.spool[g] ? J.tauUp : J.tauDown;
      s.spool[g] += (target - s.spool[g]) * Math.min(1, h / tau);
    }
  } else for (let g = 0; g < 3; g++) s.spool[g] = Math.max(0, s.spool[g] - h / J.stopFor);
  const lit = s.lit !== 'off';
  for (let g = 0; g < 3; g++) s.thrust[g] = lit ? thrustAt(s.spool[g], full[g]) : 0;
  if (lit) {
    const used = Math.min(s.fuel, burnRate(s.thrust) * h);
    s.fuel -= used;
    s.burnt += used;
  }

  // 2. The forces on the pilot.
  const m = jetMass(s);
  let fx = 0;
  let fy = -m * J.gravity;
  let fz = 0;
  for (let g = 0; g < 2; g++) {
    const a = input.aim[g];
    const n = len3(a[0], a[1], a[2]) || 1;
    fx -= (s.thrust[g] * a[0]) / n;
    fy -= (s.thrust[g] * a[1]) / n;
    fz -= (s.thrust[g] * a[2]) / n;
  }
  fy += s.thrust[2];
  // The twisting moment of the two arms about the vertical (N m): (r x F)'s upright part, r z F x - r x F z.
  let tq = 0;
  if (input.arm)
    for (let g = 0; g < 2; g++) {
      const a = input.aim[g];
      const n = len3(a[0], a[1], a[2]) || 1;
      const r = input.arm[g];
      tq += r[2] * ((-s.thrust[g] * a[0]) / n) - r[0] * ((-s.thrust[g] * a[2]) / n);
    }
  if (s.airborne) {
    const Y = J.yaw;
    s.yawRate += ((tq - Y.damp * s.yawRate) / Y.inertia) * h;
    const most = (Y.most * Math.PI) / 180;
    s.yawRate = clamp(s.yawRate, -most, most);
    s.turned += s.yawRate * h;
  } else s.yawRate = 0;
  const v = s.vel;
  const vh = len2(v[0], v[2]);
  fx -= 0.5 * J.rho * J.cdA * vh * v[0];
  fz -= 0.5 * J.rho * J.cdA * vh * v[2];
  fy -= 0.5 * J.rho * J.cdAUp * Math.abs(v[1]) * v[1];

  // 3. On the ground: it holds you up until the thrust lifts you; your feet hold you in place.
  const p = s.pos;
  const ground = env.ground(p[0], p[2]);
  if (!s.airborne) {
    if (fy > 0) {
      s.airborne = true;
      events.push({ type: 'liftoff' });
    } else {
      v[0] = v[1] = v[2] = 0;
      p[1] = ground;
      return;
    }
  }
  v[0] += (fx / m) * h;
  v[1] += (fy / m) * h;
  v[2] += (fz / m) * h;
  p[0] += v[0] * h;
  p[1] += v[1] * h;
  p[2] += v[2] * h;

  // 4. Trunks: low down, you are pushed off one, and lose your speed into it.
  if (env.trunks && p[1] - ground < J.trunk) {
    for (const o of env.trunks(p[0], p[2])) {
      const dx = p[0] - o.x;
      const dz = p[2] - o.z;
      const d = len2(dx, dz);
      const min = o.r + 0.35;
      if (d >= min || d < 1e-4) continue;
      DIR[0] = dx / d;
      DIR[2] = dz / d;
      p[0] = o.x + DIR[0] * min;
      p[2] = o.z + DIR[2] * min;
      const into = v[0] * DIR[0] + v[2] * DIR[2];
      if (into < 0) {
        v[0] -= into * DIR[0];
        v[2] -= into * DIR[2];
      }
    }
  }

  // 5. Touching down.
  const g2 = env.ground(p[0], p[2]);
  if (p[1] <= g2) {
    p[1] = g2;
    const speed = Math.max(0, -v[1]);
    v[0] = v[1] = v[2] = 0;
    s.airborne = false;
    events.push({ type: 'landed', speed });
  }
}
