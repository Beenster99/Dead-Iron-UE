import { expect, it } from 'vitest';
import type { Intent } from '../../src/core/intents';
import type { TruckState } from '../../src/sim/world';

/**
 * THE LONG ROUTE, DRIVEN (beside validate.ts, which measures it): the starting truck is driven
 * by a simple driver (steering at a point ahead on the line, low range, all wheels driven and
 * locked, a speed kept) along each way through each gate and each branch of ONE seed, in the
 * game's own vehicle model. It says how far she got on each, how far she leaned, how deep she
 * went and whether her engine still ran. No winching is done: a bog is expected to stop her.
 *
 * `LONG_SEED=7919 LONG_KIND=scout npm run drive:long`
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_BIOME = 'long';
env.DEAD_IRON_SEED = env.LONG_SEED || '7919';
const KIND = env.LONG_KIND || 'scout';
type P2 = [number, number];

it(`the long route ${env.DEAD_IRON_SEED}, driven in a ${KIND}`, async () => {
  const { Simulation, TRUCK_ID } = await import('../../src/sim/simulation');
  const { newTruck } = await import('../../src/sim/vehicle');
  const { MADE } = await import('../../src/world/region');
  const { waterDepth } = await import('../../src/sim/water');
  const L = MADE!.long!;
  const drive = (name: string, pts: P2[], seconds: number, speed = 3): { name: string; done: number; lean: number; deep: number; runs: boolean; time: number } => {
    const sim = new Simulation();
    const yaw = Math.atan2(-(pts[6][0] - pts[0][0]), -(pts[6][1] - pts[0][1]));
    sim.state.trucks[TRUCK_ID] = newTruck(TRUCK_ID, pts[2][0], pts[2][1], yaw, 'healthy', 0, undefined, KIND);
    sim.addPlayer('p1', 'Tester');
    const pending: Intent[] = [];
    const set = (control: string, value: number) => void pending.push({ playerId: 'p1', targetId: TRUCK_ID, control, value });
    const t = (): TruckState => sim.state.trucks[TRUCK_ID];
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
    let deep = 0;
    let time = 0;
    let ended: boolean | null = null;
    run(seconds, () => {
      const p = t().pos;
      // (At the line's end she is stopped, and how her engine was then is what counts.)
      if (at >= pts.length - 14) {
        if (ended === null) ended = t().engine.running;
        set('throttle', 0);
        set('brake', 1);
        return;
      }
      time += 1 / 60;
      for (let i = at; i < Math.min(pts.length, at + 30); i++) if (Math.hypot(pts[i][0] - p[0], pts[i][1] - p[2]) < Math.hypot(pts[at][0] - p[0], pts[at][1] - p[2])) at = i;
      const [tx, tz] = pts[Math.min(pts.length - 1, at + 7)];
      const q = t().quat;
      const head = Math.atan2(2 * (q[0] * q[2] + q[3] * q[1]), 1 - 2 * (q[0] ** 2 + q[1] ** 2));
      let err = Math.atan2(-(tx - p[0]), -(tz - p[2])) - head;
      err = Math.atan2(Math.sin(err), Math.cos(err));
      set('steer', Math.max(-1, Math.min(1, -err * 2.2)));
      set('throttle', t().speed < speed ? 1 : 0.15);
      // (How far she leans: her up axis against the world's.)
      lean = Math.max(lean, (Math.acos(Math.max(-1, Math.min(1, 1 - 2 * (q[0] ** 2 + q[2] ** 2)))) * 180) / Math.PI);
      deep = Math.max(deep, waterDepth(p[0], p[2]));
    });
    return { name, done: Math.min(1, at / (pts.length - 14)), lean, deep, runs: ended ?? t().engine.running, time };
  };
  const rows = [
    ...L.gates.flatMap((g, i) => g.lanes.map((l) => drive(`gate ${i + 1} ${g.kind}: ${l.kind}`, l.pts, 150))),
    ...L.branches.map((b) => drive(`branch: ${b.kind}`, b.pts, 320)),
    drive('the open track, 1500 m', MADE!.route.slice(3600, 5100), 420, 7),
  ];
  for (const r of rows) console.log(`${r.name.padEnd(28)} ${(r.done * 100).toFixed(0).padStart(3)} % in ${r.time.toFixed(0).padStart(3)} s  lean ${r.lean.toFixed(0)} deg  water ${r.deep.toFixed(2)} m  engine ${r.runs ? 'running' : 'STOPPED'}`);
  expect(rows.length).toBeGreaterThan(0);
});
