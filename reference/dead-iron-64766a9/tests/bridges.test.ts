import { beforeAll, describe, expect, it } from 'vitest';

/**
 * BRIDGES (W3; sim/bridges.ts): an estate's river crossings bridged or forded; a deck the
 * wheels stand on, that holds what is within its limit and fails under too much.
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_SEED = '12345';
type Helpers = typeof import('./helpers');
let H: Helpers;
let V: typeof import('../src/sim/vehicle');
let B: typeof import('../src/sim/bridges');
let SP: typeof import('../src/sim/specs');

beforeAll(async () => {
  H = await import('./helpers');
  V = await import('../src/sim/vehicle');
  B = await import('../src/sim/bridges');
  SP = await import('../src/sim/specs');
});

/** The estate's lightest bridge. */
const lightest = () => [...B.BRIDGES].sort((a, b) => a.limit - b.limit)[0];

/** A truck of this kind standing in the middle of a bridge's deck, facing along it. */
function onDeck(kind: string, b: ReturnType<typeof lightest>, at = 0.5): ReturnType<Helpers['worldAt']> {
  const x = b.x0 + (b.x1 - b.x0) * at;
  const z = b.z0 + (b.z1 - b.z0) * at;
  const yaw = Math.atan2(-(b.x1 - b.x0), -(b.z1 - b.z0));
  const w = H.worldAt(x, z, yaw);
  const t = V.newTruck(w.truck().id, x, z, yaw, 'healthy', 0, undefined, kind);
  t.pos[1] = b.y0 + (b.y1 - b.y0) * at + SP.SPECS[kind].com[1] + 0.05;
  w.sim.state.trucks[t.id] = t;
  return w;
}
const deckY = (b: ReturnType<typeof lightest>, t: { pos: number[] }): number => {
  const u = ((t.pos[0] - b.x0) * (b.x1 - b.x0) + (t.pos[2] - b.z0) * (b.z1 - b.z0)) / ((b.x1 - b.x0) ** 2 + (b.z1 - b.z0) ** 2);
  return b.y0 + (b.y1 - b.y0) * u;
};

describe('bridges on a made estate', () => {
  it('estates have bridges over the river, each with a weight limit, and fords where there is none', async () => {
    const { generate } = await import('../src/world/generate');
    const { CONFIG } = await import('../src/config');
    let bridges = 0;
    const limits = new Set<number>();
    for (const seed of [1, 7, 42, 4242, 12345, 99]) {
      const m = generate(seed);
      // (Not the fallen old bridge at an old road's end, W5: it has no old ford.)
      for (const b of (m.region.bridges ?? []).filter((q) => !q.ruined)) {
        bridges++;
        limits.add(b.limit);
        expect(Math.hypot(b.x1 - b.x0, b.z1 - b.z0)).toBeLessThanOrEqual(CONFIG.made.bridges.span + 2);
        // (No ford under a bridge; its old ford beside it, clear of the deck.)
        const by = (m.region.fords ?? []).map((f) => Math.hypot(f.x - (b.x0 + b.x1) / 2, f.z - (b.z0 + b.z1) / 2));
        expect(by.some((d) => d < 8)).toBe(false);
        expect(by.some((d) => d < 25)).toBe(true);
      }
      expect(m.region.fords!.length).toBeGreaterThan(0);
    }
    expect(bridges).toBeGreaterThan(10);
    expect(limits.size).toBeGreaterThanOrEqual(3);
  }, 120_000);

  it('the deck holds a truck within its limit up over the river', () => {
    const b = lightest();
    expect(b.limit).toBeLessThan(8);
    const w = onDeck('ranger', b);
    w.set('handbrake', 1);
    w.run(4);
    const t = w.truck();
    expect(w.sim.state.bridges?.[b.id]?.down ?? false).toBe(false);
    // On the deck, not dropped through it to the river bed below.
    expect(t.pos[1] - deckY(b, t)).toBeGreaterThan(SP.SPECS.ranger.com[1] - 0.4);
  });

  it('fails under a truck far over its limit, at once: she drops into the river', () => {
    const b = lightest();
    const w = onDeck('drover', b);
    w.set('handbrake', 1);
    w.run(4);
    const t = w.truck();
    expect(w.sim.state.bridges?.[b.id]?.down).toBe(true);
    expect(w.sim.state.events.some((e) => e.kind === 'crack' && e.mag === 3)).toBe(true);
    expect(t.pos[1] - deckY(b, t)).toBeLessThan(SP.SPECS.drover.com[1] - 1);
  });

  it('a little over its limit, it strains and holds a while before it goes', () => {
    const b = lightest();
    const w = onDeck('surveyor', b);
    w.set('handbrake', 1);
    w.run(2);
    const st = w.sim.state.bridges?.[b.id];
    expect(st?.down).toBe(false);
    expect(st!.strain).toBeGreaterThan(0.1);
    w.run(10);
    expect(w.sim.state.bridges?.[b.id]?.down).toBe(true);
  });

  it('a Ranger driven across stays up on the deck the whole way', () => {
    const b = lightest();
    // Start on the approach a few metres before the deck, driving toward its far end.
    const w = onDeck('ranger', b, -0.25);
    const t = w.truck();
    const lowest = { d: Infinity };
    H.startEngine(w);
    w.set('handbrake', 0);
    w.set('fourWD', 1);
    w.set('range', 0);
    w.set('gear', 1);
    w.set('throttle', 0.6);
    const far: [number, number] = [b.x1 + (b.x1 - b.x0) * 0.4, b.z1 + (b.z1 - b.z0) * 0.4];
    w.run(60, (tt) => {
      const want = Math.atan2(-(far[0] - tt.pos[0]), -(far[1] - tt.pos[2]));
      let e = want - H.heading(tt);
      e = Math.atan2(Math.sin(e), Math.cos(e));
      w.set('steer', Math.max(-1, Math.min(1, -e * 3)));
      const u = ((tt.pos[0] - b.x0) * (b.x1 - b.x0) + (tt.pos[2] - b.z0) * (b.z1 - b.z0)) / ((b.x1 - b.x0) ** 2 + (b.z1 - b.z0) ** 2);
      if (u > 0.2 && u < 0.8) lowest.d = Math.min(lowest.d, tt.pos[1] - deckY(b, tt));
    });
    const u = ((t.pos[0] - b.x0) * (b.x1 - b.x0) + (t.pos[2] - b.z0) * (b.z1 - b.z0)) / ((b.x1 - b.x0) ** 2 + (b.z1 - b.z0) ** 2);
    const L = Math.hypot(b.x1 - b.x0, b.z1 - b.z0);
    console.log('END u', u, 'across', ((t.pos[0] - b.x0) * (b.z1 - b.z0) - (t.pos[2] - b.z0) * (b.x1 - b.x0)) / L, 'speed', t.speed, 'wheels', JSON.stringify(t.wheels.map((q) => [q.load.toFixed(0), q.sink.toFixed(2), q.contact])), 'gear', t.gear, 'rpm', t.engine.rpm, 'pitch', H.noseDown(t));
    expect(u, 'she got across').toBeGreaterThan(1);
    expect(lowest.d, 'never below the deck').toBeGreaterThan(SP.SPECS.ranger.com[1] - 0.4);
    expect(w.sim.state.bridges?.[b.id]?.down ?? false).toBe(false);
  });
});
