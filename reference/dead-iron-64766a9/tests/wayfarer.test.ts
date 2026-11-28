import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { Simulation } from '../src/sim/simulation';
import { SPECS } from '../src/sim/specs';
import { groundHeight } from '../src/sim/terrain';
import { designToWorld } from '../src/sim/vehicle';
import type { TruckState } from '../src/sim/world';

/** The Kintail Wayfarer (CONFIG.vehicles.wayfarer): a four-door wagon 4x4 with a V8 diesel, on her own layout. */
const DT = 1 / 60;
const W = SPECS.wayfarer;

function world(kind = 'wayfarer', x = 90, z = 160) {
  const sim = new Simulation(['healthy'], [kind]);
  sim.addPlayer('p1', 'Driver');
  const t = sim.state.trucks['truck-1'];
  t.pos = [x, groundHeight(x, z) + t.pos[1] - groundHeight(t.pos[0], t.pos[2]), z];
  const act = (control: string, value = 1): Intent => ({ playerId: 'p1', targetId: 'truck-1', control, value });
  /** Steps the world; `hold`: a driver who keeps her on the line x = 90, pointing north. */
  const run = (s: number, intents: Intent[] = [], hold = false): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) {
      if (hold) {
        const [qx, qy, qz, qw] = t.quat;
        const heading = Math.atan2(2 * (qx * qz + qw * qy), 1 - 2 * (qx * qx + qy * qy));
        t.steer = Math.max(-1, Math.min(1, (90 - t.pos[0]) * 0.5 + heading * 2.5));
      }
      sim.step(i === 0 ? intents : [], DT);
    }
  };
  return { sim, t, act, run };
}

describe('the wayfarer', () => {
  it("is laid out to the real proportions of her kind (the big early-80s wagons: 2.73 m wheelbase, about 4.75 m long, 1.8 m wide), on her own numbers, with a V8", () => {
    expect(W.axles.rear.z - W.axles.front.z).toBeCloseTo(2.73, 6);
    expect(W.axles.front.halfTrack * 2).toBeGreaterThan(1.42);
    expect(W.axles.front.halfTrack * 2).toBeLessThan(1.5);
    expect(W.body.rub.ends[1] - W.body.rub.ends[0]).toBeGreaterThan(4.6);
    expect(W.body.rub.ends[1] - W.body.rub.ends[0]).toBeLessThan(4.9);
    expect(Math.max(...W.body.points.map((p) => p[1]))).toBeGreaterThan(1.75);
    expect(Math.max(...W.body.points.map((p) => p[1]))).toBeLessThan(1.9);
    expect(W.mass).toBeGreaterThan(1700);
    expect(W.mass).toBeLessThan(2100);
    expect(W.engine.cylinders).toBe(8);
    // Not the Scout or the Ranger with another name.
    expect(W.axles.front.z).not.toBe(SPECS.scout.axles.front.z);
    expect(W.axles.front.z).not.toBe(SPECS.ranger.axles.front.z);
  });

  it('stands level on her four wheels with her weight on them', () => {
    const w = world();
    w.run(3);
    expect(w.t.wheels.length).toBe(4);
    expect(w.t.wheels.every((x) => x.contact)).toBe(true);
    const foot = designToWorld(w.t, [0, 0, 0]);
    expect(Math.abs(foot[1] - groundHeight(foot[0], foot[2]))).toBeLessThan(0.04);
    const load = w.t.wheels.reduce((n, x) => n + x.load, 0);
    expect(load / (W.mass * 9.81)).toBeGreaterThan(0.95);
    expect(load / (W.mass * 9.81)).toBeLessThan(1.05);
  });

  it('her bonnet is one lid', () => {
    const w = world();
    w.run(DT, [w.act('bonnetLid', 1)]);
    expect(w.t.bonnet).toEqual([true, true]);
  });

  it('starts, and is quicker through the gears than the Scout', () => {
    const away = (kind: string): number => {
      const w = world(kind);
      w.run(3, [w.act('board'), w.act('master'), w.act('starter')]);
      w.run(1, [w.act('starter', 0)]);
      expect(w.t.engine.running).toBe(true);
      w.run(DT, [w.act('handbrake', 0), w.act('throttle', 1)]);
      for (const [gear, s] of [[1, 2.5], [2, 4], [3, 6], [4, 7]] as [number, number][]) w.run(s, [w.act('gear', gear)], true);
      const up = (t: TruckState): number => 1 - 2 * (t.quat[0] ** 2 + t.quat[2] ** 2);
      expect(up(w.t)).toBeGreaterThan(0.98);
      return w.t.speed * 3.6;
    };
    const wayfarer = away('wayfarer');
    const scout = away('scout');
    expect(wayfarer).toBeGreaterThan(scout + 3);
    expect(wayfarer).toBeLessThan(130);
  });
});
