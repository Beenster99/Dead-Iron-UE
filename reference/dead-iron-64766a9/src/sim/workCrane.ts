import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import type { Vec3 } from '../core/math';
import { looseMass } from './parts';
import { specOf } from './specs';
import { designToWorld } from './vehicle';
import type { TruckState, WorldState } from './world';
import { len2 } from '../core/math';

/**
 * THE WORKSHOP CRANE, PUSHED BY HAND (change set 222; CONFIG.workCrane, CONFIG.vehicles.kelso;
 * tests/workCrane.test.ts). An engine crane rolls on small wheels: you take her handle and walk
 * her where she is wanted, her legs under a truck's front, her boom over its engine.
 *
 * What is modelled: she goes where her handle is taken, as a trolley does. Her far end (her
 * legs' wheels) trails behind the handle on the line from it, so walking round turns her, and
 * pushing straight drives her along her legs. She is not pushed by forces through her wheels:
 * she is light, her wheels roll any way under a hand, and on a workshop floor that is what one
 * sees. So her position is set each tick while she is held (the model's own springs still carry
 * her weight and lean her); she goes no faster than a walk, slower with a load hung, and stops
 * where her mast would go into another truck. Let go, she stands (her wheels' brakes on).
 */

/** Whether a truck is a workshop crane worked by hand (CONFIG.vehicles.kelso). */
export function isWorkCrane(t: { spec: string }): boolean {
  return !!specOf(t).crane?.hand;
}

/** Where her handle is now (world). */
export function handleOf(t: TruckState): Vec3 {
  return designToWorld(t, CONFIG.workCrane.handle);
}

/**
 * A player's hand on her handle wanting it at (x, z) (world). Taken only within reach of the
 * handle and from close by; held by one player at a time. `x` NaN lets go.
 */
export function pushCrane(s: WorldState, t: TruckState, player: EntityId, x: number, z: number): boolean {
  if (!isWorkCrane(t)) return false;
  if (!Number.isFinite(x + z)) {
    if (t.push?.by === player) t.push = null;
    return false;
  }
  if (t.push && t.push.by !== player && t.push.until > s.time) return false;
  const W = CONFIG.workCrane;
  const h = handleOf(t);
  // (From where the player stands: no pushing her from across the barn.)
  const pose = s.players[player]?.pose;
  if (pose && len2(pose.position[0] - h[0], pose.position[2] - h[2]) > W.reach + 0.8) return false;
  if (!t.push && len2(x - h[0], z - h[2]) > W.reach) return false;
  t.push = { by: player, at: [x, z], until: s.time + W.hold };
  return true;
}

/**
 * Each tick, before the trucks are stepped: every crane held by her handle moves toward where
 * the hand wants it, as far as a walk takes her in the tick. Returns the ids of those moved.
 */
export function stepPushes(s: WorldState, dt: number): EntityId[] {
  const W = CONFIG.workCrane;
  const moved: EntityId[] = [];
  for (const t of Object.values(s.trucks)) {
    if (!t.push) continue;
    if (t.push.until < s.time || !s.players[t.push.by]) {
      t.push = null;
      continue;
    }
    const h = handleOf(t);
    let dx = t.push.at[0] - h[0];
    let dz = t.push.at[1] - h[2];
    const d = len2(dx, dz);
    if (d < 0.005) continue;
    // (No faster than a walk; a load hung on her hook slows her: a third of a tonne swinging.)
    const load = t.winch.load ? (s.parts[t.winch.load.part] ? looseMass(s.parts[t.winch.load.part]) : t.winch.load.mass) : 0;
    const most = (W.pace / (1 + load / W.loadPace)) * dt;
    if (d > most) {
      dx *= most / d;
      dz *= most / d;
    }
    const to: [number, number] = [h[0] + dx, h[2] + dz];
    // Her far end trails behind the handle: her new heading is from the handle to where her far end was.
    const far = designToWorld(t, [0, W.handle[1], W.handle[2] + W.trail]);
    const yaw = Math.atan2(far[0] - to[0], far[2] - to[1]);
    const was = Math.atan2(2 * (t.quat[3] * t.quat[1] + t.quat[0] * t.quat[2]), 1 - 2 * (t.quat[1] * t.quat[1] + t.quat[2] * t.quat[2]));
    const turn = yaw - was;
    const next = turned(t, turn);
    // (Where her handle would be, turned, before she is moved: she is moved so it is at `to`.)
    const nh = designToWorld(next, W.handle);
    next.pos = [t.pos[0] + to[0] - nh[0], t.pos[1], t.pos[2] + to[1] - nh[2]];
    // She stops where her mast would go into another truck (her legs go under it).
    const mast = designToWorld(next, [0, 1, 0]);
    const blocked = Object.values(s.trucks).some((o) => {
      if (o === t || isWorkCrane(o) || o.carried) return false;
      const B = specOf(o).body;
      return B.posts.some((z) => {
        const p = designToWorld(o, [0, 1, z]);
        return len2(p[0] - mast[0], p[2] - mast[2]) < B.postRadius + W.mast;
      });
    });
    if (blocked) continue;
    t.pos = next.pos;
    t.quat = next.quat;
    t.vel = [0, t.vel[1], 0];
    t.angVel = [0, 0, 0];
    moved.push(t.id);
  }
  return moved;
}

/** Her pose turned `a` rad about the upright (her lean kept). */
function turned(t: TruckState, a: number): { pos: Vec3; quat: TruckState['quat']; spec: string } {
  const c = Math.cos(a / 2);
  const sn = Math.sin(a / 2);
  // (A turn about world y, laid before her own: q' = qy * q.)
  const [x, y, z, w] = t.quat;
  const quat: TruckState['quat'] = [c * x + sn * z, c * y + sn * w, c * z - sn * x, c * w - sn * y];
  return { pos: [...t.pos] as Vec3, quat, spec: t.spec };
}
