/**
 * The drone's flight (Workboat World's, from its `next` branch: the owner asked for "the handheld
 * drone with the same functionality as in the boat game"; CONFIG.drone): plain numbers, no
 * drawing (that's drone.ts), stepped by the game of whoever flies it (it's theirs, as their body
 * is: the other players see it from their pose).
 *
 * What's modelled: a small quadcopter flown as a camera drone is, not as a racing quad. It holds
 * its place when the sticks are let go (its satellite fix), and the sticks ask for a velocity:
 * forward and sideways in its own heading, up and down, and a turn. It gets to that velocity at
 * a limited acceleration (it tips into the move to make it: up to `tiltDeg`), so its starts,
 * stops and turns are eased; cine mode is slower and gentler still, for the shots. The ground
 * is a floor it won't go below (and `maxAltM` over the ground under it a ceiling), its radio's reach a fence round you, its battery a
 * clock. Coming home it flies itself to your hand.
 *
 * Its camera sits on a gimbal: level whatever the drone's tipped to; its pan follows the drone's
 * heading and its tilt the tilt asked for, both eased (more in cine) so a shot glides.
 *
 * Axes: the world's (x east, y up, z south); its heading `yaw` turns about y the way a camera's
 * does (0 looks along -z, north), so ahead is (-sin yaw, 0, -cos yaw), right (cos yaw, 0, -sin yaw).
 */
import { CONFIG } from '../config';
import { len2, len3 } from '../core/math';

export type Vec3 = [number, number, number];

export interface DroneState {
  pos: Vec3;
  vel: Vec3;
  /** Its heading (rad) and how fast it's turning (rad/s, + to the right: its heading falls). */
  yaw: number;
  yawRate: number;
  /** Your hand (home) a step ago, and how fast it's going (m/s, world): riding in the truck it comes home to you as she goes. */
  lastHome?: Vec3;
  homeVel?: Vec3;
  /** The camera's pan (rad, eased after `yaw`) and tilt (rad, + up). */
  camYaw: number;
  camTilt: number;
  /** How it's tipped into its move (rad): nose down + (going forward), right side down + (going right). */
  pitch: number;
  roll: number;
  /** Its battery, 1 full .. 0 empty. */
  battery: number;
  /** Flown by you, or flying itself home. */
  mode: 'flying' | 'home';
  /** Said already (each once a flight): its battery low, at its radio's reach. */
  toldLow: boolean;
  toldRange: boolean;
}

/** The sticks (each -1..1): ahead, right, up, turn right; and the camera's tilt asked for (rad). */
export interface DroneInput {
  fwd: number;
  right: number;
  up: number;
  turn: number;
  tilt: number;
  sport: boolean;
  cine: boolean;
}

/** What it flies over and toward: the lowest it may go at (x, z) (the sea's or the ground's top), and your hand (home). */
export interface DroneEnv {
  floor(x: number, z: number): number;
  home: Vec3;
}

export type DroneEvent = { type: 'low' } | { type: 'empty' } | { type: 'range' } | { type: 'home' };

const D2R = Math.PI / 180;

/** A drone just launched from your hand at `at`, heading `yaw`, its camera level. */
export function launchDrone(at: Vec3, yaw: number): DroneState {
  return { pos: [...at], vel: [0, 1.5, 0], yaw, yawRate: 0, camYaw: yaw, camTilt: 0, pitch: 0, roll: 0, battery: 1, mode: 'flying', toldLow: false, toldRange: false };
}

const clamp = (v: number, lo: number, hi: number) => Math.max(lo, Math.min(hi, v));
const wrap = (a: number) => Math.atan2(Math.sin(a), Math.cos(a));

/** One step of `dt` seconds. */
export function stepDrone(s: DroneState, input: DroneInput, env: DroneEnv, dt: number): DroneEvent[] {
  const c = CONFIG.drone;
  const events: DroneEvent[] = [];
  const cine = input.cine && s.mode === 'flying';
  // ── The velocity asked for ──
  const fx = -Math.sin(s.yaw);
  const fz = -Math.cos(s.yaw);
  const rx = Math.cos(s.yaw);
  const rz = -Math.sin(s.yaw);
  let want: Vec3;
  let turn = clamp(input.turn, -1, 1);
  // How fast home's going (you riding in the truck), from where it was a step ago (eased: a step's
  // jitter isn't a speed).
  const hv = s.homeVel ?? [0, 0, 0];
  if (s.lastHome && dt > 0) for (let i = 0; i < 3; i++) hv[i] += ((env.home[i] - s.lastHome[i]) / dt - hv[i]) * Math.min(1, dt * 4);
  s.homeVel = hv;
  s.lastHome = [env.home[0], env.home[1], env.home[2]];
  if (s.mode === 'home') {
    // Home: straight for your hand, quick, slowing as it gets there; turned to face its way. In
    // a truck under way, her speed added (owner, 7 Nov 2026: else it closed to where its slowing
    // matched her speed, a few metres astern, and hung there).
    const dx = env.home[0] - s.pos[0];
    const dy = env.home[1] - s.pos[1];
    const dz = env.home[2] - s.pos[2];
    const d = len3(dx, dy, dz);
    if (d < c.arriveM) {
      events.push({ type: 'home' });
      return events;
    }
    const v = Math.min(c.sportMs, d * 1.2) / d;
    want = [hv[0] + dx * v, clamp(hv[1] + dy * v, -c.climbMs - Math.abs(hv[1]), c.climbMs + Math.abs(hv[1])), hv[2] + dz * v];
    // (Turning to its way: + turn is to the right, its heading falling.)
    if (len2(dx, dz) > 2) turn = clamp(-wrap(Math.atan2(-dx, -dz) - s.yaw) * 1.5, -1, 1);
    else turn = 0;
  } else {
    const across = cine ? c.cineMs : input.sport ? c.sportMs : c.speedMs;
    const f = clamp(input.fwd, -1, 1) * across;
    const r = clamp(input.right, -1, 1) * across;
    want = [fx * f + rx * r, clamp(input.up, -1, 1) * (cine ? c.cineClimbMs : c.climbMs), fz * f + rz * r];
  }
  // ── Got to at a limited acceleration (the eased start, stop and turn) ──
  const accel = cine ? c.cineAccelMs2 : c.accelMs2;
  const dv: Vec3 = [want[0] - s.vel[0], want[1] - s.vel[1], want[2] - s.vel[2]];
  const need = len3(dv[0], dv[1], dv[2]);
  const k = need > accel * dt ? (accel * dt) / need : 1;
  for (let i = 0; i < 3; i++) s.vel[i] += dv[i] * k;
  // Tipped into the move: nose down to go ahead (or brake from going back), its side down to go sideways.
  const aF = (dv[0] * fx + dv[2] * fz) * k / Math.max(dt, 1e-6);
  const aR = (dv[0] * rx + dv[2] * rz) * k / Math.max(dt, 1e-6);
  const tip = c.tiltDeg * D2R;
  const ease = Math.min(1, dt * 6);
  s.pitch += (clamp((aF / accel) * tip, -tip, tip) - s.pitch) * ease;
  s.roll += (clamp((aR / accel) * tip, -tip, tip) - s.roll) * ease;
  // ── Its heading: the turn eased in and out (+ to the right: its heading falls, as a camera's
  // yaw does turning right; owner, 7 Nov 2026: the stick right turned it left) ──
  const yawMax = (cine ? c.cineYawDegS : c.yawDegS) * D2R;
  s.yawRate += (turn * yawMax - s.yawRate) * Math.min(1, dt * (cine ? 2.5 : 6));
  s.yaw = wrap(s.yaw - s.yawRate * dt);
  // ── Where it goes: never into the sea or the ground, nor too high, nor out of reach ──
  for (let i = 0; i < 3; i++) s.pos[i] += s.vel[i] * dt;
  const floor = env.floor(s.pos[0], s.pos[2]) + c.minAltM;
  if (s.pos[1] < floor) {
    s.pos[1] = floor;
    if (s.vel[1] < 0) s.vel[1] = 0;
  }
  // (Its ceiling is measured from the ground under it: these estates climb 500 m.)
  const ceiling = floor - c.minAltM + c.maxAltM;
  if (s.pos[1] > ceiling) {
    s.pos[1] = ceiling;
    if (s.vel[1] > 0) s.vel[1] = 0;
  }
  const ox = s.pos[0] - env.home[0];
  const oz = s.pos[2] - env.home[2];
  const out = len2(ox, oz);
  if (out > c.rangeM) {
    s.pos[0] = env.home[0] + (ox * c.rangeM) / out;
    s.pos[2] = env.home[2] + (oz * c.rangeM) / out;
    // (Its velocity outward taken off: it slides along the fence.)
    const along = (s.vel[0] * ox + s.vel[2] * oz) / out;
    if (along > 0) {
      s.vel[0] -= (along * ox) / out;
      s.vel[2] -= (along * oz) / out;
    }
    if (!s.toldRange) {
      s.toldRange = true;
      events.push({ type: 'range' });
    }
  } else if (out < c.rangeM * 0.9) s.toldRange = false;
  // ── The gimbal: level, its pan after the heading and its tilt after the stick, eased ──
  const g = Math.min(1, dt / (cine ? c.cineGimbalS : c.gimbalS));
  s.camYaw = wrap(s.camYaw + wrap(s.yaw - s.camYaw) * g);
  const tilt = clamp(input.tilt, c.gimbalMinDeg * D2R, c.gimbalMaxDeg * D2R);
  s.camTilt += (tilt - s.camTilt) * g;
  // ── Its battery ──
  s.battery = Math.max(0, s.battery - dt / c.batteryS);
  if (!s.toldLow && s.battery < c.lowShare) {
    s.toldLow = true;
    events.push({ type: 'low' });
  }
  if (s.battery <= 0 && s.mode === 'flying') {
    s.mode = 'home';
    events.push({ type: 'empty' });
  }
  return events;
}

/** Its speed over the ground (m/s). */
export function groundSpeed(s: DroneState): number {
  return len2(s.vel[0], s.vel[2]);
}

/**
 * The sticks turned to where your head faces (VR goggles; owner, 8 Nov 2026: on a swivel chair,
 * turned in the room, the stick's forward should stay your forward): `fwd` and `right` as you
 * push them, `rel` your head's turn from the drone's heading (rad, + to the left). Back in the
 * drone's own ahead and right.
 */
export function headRelative(fwd: number, right: number, rel: number): { fwd: number; right: number } {
  return { fwd: fwd * Math.cos(rel) + right * Math.sin(rel), right: right * Math.cos(rel) - fwd * Math.sin(rel) };
}
