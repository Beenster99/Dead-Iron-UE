import { beforeAll, describe, expect, it } from 'vitest';
import type { TruckState } from '../src/sim/world';

/**
 * The tank on a made estate (run 4, H2; world/generate.ts, CONFIG.made.jobs.tank): a Torridon
 * Thane left out on open ground far from every built way, who will not start as she stands and
 * has something wrong with a track. The game reads its place as it loads, so this file asks for
 * its estate first.
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_SEED = '7';
let S: typeof import('../src/sim/simulation');
let W: typeof import('../src/world/region');
let G: typeof import('../src/world/generate');
let F: typeof import('../src/sim/faults');
let C: typeof import('../src/config');

beforeAll(async () => {
  C = await import('../src/config');
  S = await import('../src/sim/simulation');
  W = await import('../src/world/region');
  G = await import('../src/world/generate');
  F = await import('../src/sim/faults');
});

describe('the tank on an estate', () => {
  it('lies well off every built way, far from the yard, on five estates; and the other jobs are where they were', () => {
    const K = () => C.CONFIG.made.jobs.tank;
    for (const seed of [7, 11, 4242, 90210, 31337]) {
      const r = G.generate(seed).region;
      const tank = r.jobs.find((j) => j.kind === 'tank');
      expect(tank, `estate ${seed}: a tank`).toBeDefined();
      // (No point of any built way within the nearest distance she may lie from one.)
      let nearest = Infinity;
      for (const way of r.ways ?? []) for (const p of way) nearest = Math.min(nearest, Math.hypot(p[0] - tank!.x, p[1] - tank!.z));
      expect(nearest, `estate ${seed}: off the ways`).toBeGreaterThan(K().off[0] - 15);
      expect(Math.hypot(tank!.x - r.start.x, tank!.z - r.start.z), `estate ${seed}: far from the yard`).toBeGreaterThan(K().fromYard - 60);
      expect(r.jobs.filter((j) => j.kind !== 'tank' && j.kind !== 'depot' && j.kind !== 'fell').map((j) => j.id)).toEqual(['truck-bogged', 'truck-rolled']);
    }
  }, 120000);

  it('is a Thane who will not start as she stands, with one track fault; put right, she starts and drives', () => {
    const sim = new S.Simulation('healthy');
    sim.addPlayer('p1', 'Recovery');
    const job = W.REGION.jobs.find((j) => j.kind === 'tank')!;
    const t: TruckState = sim.state.trucks[job.id];
    expect(t.spec).toBe('thane');
    const faults = F.faultsOf(t);
    expect(faults.filter((f) => C.CONFIG.severity.tank.includes(f)).length, faults.join()).toBeGreaterThanOrEqual(1);
    expect(faults).toContain('seizedStop');
    const act = (control: string, value = 1, args?: number[]) => ({ playerId: 'p1', targetId: t.id, control, value, ...(args ? { args } : {}) });
    const run = (s: number, intents: ReturnType<typeof act>[] = []): void => {
      for (let i = 0, n = Math.round(s * 60); i < n; i++) sim.step(i === 0 ? intents : [], 1 / 60);
    };
    run(0.2, [act('board')]);
    run(8, [act('master'), act('stop', 0), act('starter')]);
    expect(t.engine.running, 'she will not start').toBe(false);
    run(0.2, [act('starter', 0)]);
    // Everything wrong with her put right (each fault's own fix is tests/faultModel.test.ts's): then she goes.
    t.systems = { ...sim.state.trucks[S.TRUCK_ID].systems };
    t.fit = {};
    t.stop = false;
    run(8, [act('stop', 0), act('starter')]);
    expect(t.engine.running, 'she starts').toBe(true);
    const from = [...t.pos];
    run(8, [act('starter', 0), act('handbrake', 0), act('gear', 1), act('throttle', 1)]);
    expect(Math.hypot(t.pos[0] - from[0], t.pos[2] - from[2])).toBeGreaterThan(5);
  });
});
