import { beforeAll, describe, expect, it } from 'vitest';

/**
 * Digging in on a made estate's grass (owner, 23 Nov 2026: "Trucks should be able to dig in
 * wherever they are in the maps on the grass"; `CONFIG.truck.mud.turf.soil`). The game reads its
 * place as it loads, so this file asks for a made estate by its seed first.
 *
 * A Ranger is driven into a tree standing alone on level grass, and kept at it: her wheels spin,
 * dig down, and she grounds out and cannot back out. On the same grass driven past the tree,
 * she rolls on.
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_SEED = '12345';
type Helpers = typeof import('./helpers');
let H: Helpers;
let T: typeof import('../src/sim/terrain');
let C: typeof import('../src/config');
let Wt: typeof import('../src/sim/water');
/** The tree, and where she stands facing it (north, -z) with her bumper just short of it. */
let spot: { x: number; z: number; tree: { x: number; z: number; r: number } } | null = null;

beforeAll(async () => {
  H = await import('./helpers');
  T = await import('../src/sim/terrain');
  C = await import('../src/config');
  Wt = await import('../src/sim/water');
  const near: { x: number; z: number; r: number }[] = [];
  const n = [0, 1, 0] as [number, number, number];
  // A tree with open, level grass for 12 m south of it, and nothing else solid near.
  for (let gz = -1200; gz <= 1200 && !spot; gz += 23) {
    for (let gx = -1200; gx <= 1200 && !spot; gx += 23) {
      for (const o of [...T.obstaclesNear(gx, gz, 12, near)]) {
        if (o.r > 0.6) continue;
        const z = o.z + 3.35 + o.r + 0.25;
        let ok = T.obstaclesNear(o.x, z + 4, 11, near).length === 1;
        for (let dz = -3; ok && dz <= 12; dz += 1)
          for (const dx of [-1.5, 0, 1.5]) {
            const px = o.x + dx;
            const pz = z + dz;
            T.groundNormal(px, pz, n);
            if (T.surfaceAt(px, pz) !== 0 || T.softnessAt(px, pz) > 0.45 || n[1] < 0.985 || Wt.waterAt(px, pz)) ok = false;
          }
        if (ok) spot = { x: o.x, z, tree: o };
      }
    }
  }
});

const deepest = (t: { wheels: { sink: number }[] }): number => Math.max(...t.wheels.map((x) => x.sink));

describe('digging in on a made estate', () => {
  it('there is a lone tree on level grass to drive into', () => {
    expect(spot).not.toBeNull();
  });

  for (const lock of [0, 1]) {
    it(`spinning against the tree she digs down onto her axles, and cannot back out (${lock ? 'the diff lock in throughout' : 'open differentials'})`, () => {
      const w = H.worldAt(spot!.x, spot!.z, 0);
      H.startEngine(w);
      const y0 = w.truck().pos[1];
      for (const [c, v] of [['handbrake', 0], ['fourWD', 1], ['range', 0], ['diffLock', lock], ['gear', 2], ['throttle', 1]] as const) w.set(c, v);
      w.run(40);
      const t = w.truck();
      expect(Math.abs(t.pos[2] - spot!.z)).toBeLessThan(1.5);
      expect(deepest(t)).toBeGreaterThan(C.CONFIG.truck.mud.turf.soil.deep[0] * C.CONFIG.truck.wheel.radius * 0.9);
      // Lower, and resting on an axle's end (her chassis's touching points after her body's and tyre faces').
      expect(y0 - t.pos[1]).toBeGreaterThan(0.06);
      expect((t.scrape ?? []).slice(C.CONFIG.truck.body.points.length + t.wheels.length).filter(Boolean).length).toBeGreaterThan(0);
      // Back the way she came, flat out: she stays where she is.
      const z0 = t.pos[2];
      w.set('throttle', 0);
      w.run(1);
      w.set('gear', -1);
      w.set('throttle', 1);
      w.run(20);
      expect(Math.abs(w.truck().pos[2] - z0)).toBeLessThan(1);
    });
  }

  it('driven across the same grass, she rolls on', () => {
    // From 12 m south of the spot, northward but off to one side of the tree.
    const w = H.worldAt(spot!.x + 4, spot!.z + 10, 0);
    H.startEngine(w);
    for (const [c, v] of [['handbrake', 0], ['fourWD', 1], ['gear', 2], ['throttle', 0.6]] as const) w.set(c, v);
    let most = 0;
    for (let s = 0; s < 5; s += 0.25) {
      w.run(0.25);
      most = Math.max(most, deepest(w.truck()));
    }
    expect(spot!.z + 10 - w.truck().pos[2]).toBeGreaterThan(8);
    expect(most).toBeLessThan(0.15);
  });
});
