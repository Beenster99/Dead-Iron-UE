import type { Intent } from '../src/core/intents';
import { Simulation, TRUCK_ID } from '../src/sim/simulation';
import { newTruck } from '../src/sim/vehicle';
import type { TruckState } from '../src/sim/world';

/** (For the trial ground's test and tools: load the place first, then this.) */
/** A simple driver along a line in low range, all wheels driven and locked: how far along she got (0..1). */
export function driveAlong(kind: string, pts: [number, number][], seconds: number): { done: number; lean: number; at: number } {
  const sim = new Simulation();
  const id = TRUCK_ID;
  const yaw = Math.atan2(-(pts[6][0] - pts[0][0]), -(pts[6][1] - pts[0][1]));
  sim.state.trucks[id] = newTruck(id, pts[1][0], pts[1][1], yaw, 'healthy', 0, undefined, kind);
  sim.addPlayer('p1', 'Tester');
  const pending: Intent[] = [];
  const set = (control: string, value: number) => void pending.push({ playerId: 'p1', targetId: id, control, value });
  const t = (): TruckState => sim.state.trucks[id];
  const run = (s: number, each?: () => void) => {
    for (let i = 0; i < Math.round(s * 60); i++) {
      sim.step(pending.splice(0), 1 / 60);
      each?.();
    }
  };
  set('master', 1);
  set('starter', 1);
  run(3);
  set('starter', 0);
  run(1.5);
  for (const [c, v] of [['handbrake', 0], ['range', 0], ['fourWD', 1], ['diffLock', 1], ['gear', 3]] as [string, number][]) set(c, v);
  let at = 0;
  let lean = 0;
  run(seconds, () => {
    const p = t().pos;
    if (at >= pts.length - 4) return set('throttle', 0);
    for (let i = at; i < Math.min(pts.length, at + 20); i++) if (Math.hypot(pts[i][0] - p[0], pts[i][1] - p[2]) < Math.hypot(pts[at][0] - p[0], pts[at][1] - p[2])) at = i;
    const [tx, tz] = pts[Math.min(pts.length - 1, at + 6)];
    const q = t().quat;
    const head = Math.atan2(2 * (q[0] * q[2] + q[3] * q[1]), 1 - 2 * (q[0] ** 2 + q[1] ** 2));
    let err = Math.atan2(-(tx - p[0]), -(tz - p[2])) - head;
    err = Math.atan2(Math.sin(err), Math.cos(err));
    set('steer', Math.max(-1, Math.min(1, -err * 2.2)));
    set('throttle', t().speed < 1.8 ? 1 : 0.1);
    lean = Math.max(lean, (Math.acos(Math.max(-1, Math.min(1, 1 - 2 * (q[0] ** 2 + q[2] ** 2)))) * 180) / Math.PI);
  });
  return { done: Math.min(1, at / (pts.length - 4)), lean, at };
}

