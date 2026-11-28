import { beforeAll, describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';

/**
 * PLACES WORTH FINDING, AND WRECKS WITH A STORY (the richer-worlds run, W5; world/generate.ts
 * stage 7): an old depot, viewpoints, an old road behind a field gate down to a fallen bridge;
 * a truck left at the depot, and one in the river under the old bridge.
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_SEED = '4242';
let G: typeof import('../src/world/generate');
let R: typeof import('../src/world/region');
let S: typeof import('../src/sim/simulation');
let C: typeof import('../src/sim/catalogue');
let B: typeof import('../src/sim/bridges');
let V: typeof import('../src/sim/vehicle');
let H: typeof import('./helpers');
let CONFIG: typeof import('../src/config').CONFIG;

beforeAll(async () => {
  G = await import('../src/world/generate');
  R = await import('../src/world/region');
  S = await import('../src/sim/simulation');
  C = await import('../src/sim/catalogue');
  B = await import('../src/sim/bridges');
  V = await import('../src/sim/vehicle');
  H = await import('./helpers');
  CONFIG = (await import('../src/config')).CONFIG;
});

describe('places worth finding', () => {
  it('every estate has an old depot, two viewpoints, and an old road behind a gate to a fallen bridge', () => {
    for (const seed of [1, 7, 4242, 12345, 2024]) {
      const r = G.generate(seed).region;
      const kinds = (r.pois ?? []).map((p) => p.kind);
      expect(kinds, `estate ${seed}`).toContain('depot');
      expect(kinds.filter((k) => k === 'viewpoint').length, `estate ${seed}`).toBe(2);
      expect(kinds, `estate ${seed}`).toContain('oldbridge');
      expect(r.fieldGates?.length, `estate ${seed}`).toBe(1);
      expect(r.bridges?.some((b) => b.ruined), `estate ${seed}`).toBe(true);
      expect(r.oldRoads?.length, `estate ${seed}`).toBe(1);
      // The depot: a shed and a hut on a concrete yard; each viewpoint a cairn; on the map.
      const depot = r.pois!.find((p) => p.kind === 'depot')!;
      expect(r.buildings.filter((b) => Math.hypot(b.x - depot.x, b.z - depot.z) < depot.r).map((b) => b.kind).sort()).toEqual(['barn', 'hut']);
      for (const v of r.pois!.filter((p) => p.kind === 'viewpoint')) expect(r.buildings.some((b) => b.kind === 'cairn' && Math.hypot(b.x - v.x, b.z - v.z) < 16)).toBe(true);
      for (const name of ['The old depot', 'Viewpoint', 'The old bridge (down)']) expect(r.places.some((p) => p.name === name), `${seed}: ${name}`).toBe(true);
      // And the wrecks with a story.
      expect(r.jobs.map((j) => j.kind)).toEqual(expect.arrayContaining(['depot', 'fell']));
    }
  }, 120_000);

  it('the fallen old bridge carries nothing', () => {
    const b = B.BRIDGES.find((q) => q.ruined)!;
    expect(B.deckTop((b.x0 + b.x1) / 2, (b.z0 + b.z1) / 2)).toBe(-Infinity);
  });

  it('a wreck with a story: the one in the river lies on her side with her engine drowned; the one at the depot stands abandoned', () => {
    const sim = new S.Simulation([], [], 1);
    const fell = sim.state.trucks['truck-fell'];
    const depot = sim.state.trucks['truck-depot'];
    expect(fell && depot).toBeTruthy();
    const up = (t: typeof fell): number => 1 - 2 * (t.quat[0] * t.quat[0] + t.quat[2] * t.quat[2]);
    expect(up(fell)).toBeLessThan(0.3);
    expect(C.faultIn(fell, 'engine', 'water')).toBeGreaterThanOrEqual(CONFIG.truck.engine.drown.lockAt);
    expect(up(depot)).toBeGreaterThan(0.9);
    // Each a job of some class, and in the yard radio's list.
    for (const t of [fell, depot]) expect(t.found?.cls).toBeGreaterThanOrEqual(1);
  });

  it('finding a place pays, once', () => {
    const sim = new S.Simulation([], [], 1);
    sim.addPlayer('p1', 'Tester');
    const depot = R.REGION.pois!.find((p) => p.kind === 'depot')!;
    sim.setPose('p1', { position: [depot.x, 0, depot.z], head: [depot.x, 1.7, depot.z, 0, 0, 0, 1], left: null, right: null });
    const was = sim.state.rewards!.total;
    for (let i = 0; i < 60; i++) sim.step([], 1 / 60);
    expect(sim.state.rewards!.got).toContain('found:The old depot');
    expect(sim.state.rewards!.total - was).toBe(CONFIG.rewards.found);
  });
});

describe('the field gate', () => {
  it('shut, it stops a truck driven at it; opened, she goes through', () => {
    const g = R.REGION.fieldGates![0];
    const road = R.REGION.oldRoads![0];
    // Her on the old road's start, a few metres before the gate, facing along the road.
    const [x0, z0] = road[0];
    const yaw = g.yaw;
    const run = (open: boolean): number => {
      const w = H.worldAt(x0, z0, yaw);
      w.sim.state.trucks[w.truck().id] = V.newTruck(w.truck().id, x0, z0, yaw, 'healthy');
      if (open) w.sim.step([{ playerId: 'p1', targetId: g.id, ref: g.id, control: 'fieldGate', value: 1 } as Intent], 1 / 60);
      H.startEngine(w);
      w.set('handbrake', 0);
      w.set('fourWD', 1);
      w.set('range', 0);
      w.set('gear', 1);
      w.set('throttle', 0.5);
      w.run(40);
      // How far along the road beyond the gate she got.
      const t = w.truck();
      const ux = -Math.sin(yaw);
      const uz = -Math.cos(yaw);
      return (t.pos[0] - g.x) * ux + (t.pos[2] - g.z) * uz;
    };
    expect(run(false), 'shut: held at it').toBeLessThan(0);
    expect(run(true), 'open: through it').toBeGreaterThan(5);
  });
});
