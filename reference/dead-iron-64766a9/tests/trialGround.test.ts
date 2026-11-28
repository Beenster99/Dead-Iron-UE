import { beforeAll, describe, expect, it } from 'vitest';

/**
 * The trial ground (world/trialGround.ts): a quarry with three trial sections on ground held
 * every half metre. The game reads its place as it loads, so this file asks for it first.
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'trial';
let W: typeof import('../src/world/region');
let T: typeof import('../src/sim/terrain');
let D: typeof import('./trialDrive');

beforeAll(async () => {
  W = await import('../src/world/region');
  T = await import('../src/sim/terrain');
  D = await import('./trialDrive');
});

describe('the trial ground', () => {
  it('is a quarry on a half-metre grid, with three sections of numbered gates', () => {
    const R = W.REGION;
    expect(R.id).toBe('trial');
    expect(R.cell).toBe(0.5);
    // (The road, then the three sections.)
    expect(R.ways?.length).toBe(4);
    const numbered = R.gates.filter((g) => /^[0-9]+$/.test(g.label ?? ''));
    expect(numbered.length).toBeGreaterThanOrEqual(18);
  });

  it('has ground shaped at the size of a wheel: holes, ledges and humps under one wheel at a time', () => {
    // Somewhere on each section the ground changes by 25 cm or more within half a metre (a ledge, a hole's edge, a log).
    for (const pts of W.REGION.ways!.slice(1)) {
      let sharpest = 0;
      for (const [x, z] of pts) for (const [dx, dz] of [[0.5, 0], [0, 0.5]]) sharpest = Math.max(sharpest, Math.abs(T.groundHeight(x + dx, z + dz) - T.groundHeight(x, z)));
      expect(sharpest).toBeGreaterThan(0.25);
    }
  });

  it('the easiest section can be driven through by the Scout, in low range with the lock in', () => {
    const r = D.driveAlong('scout', W.REGION.ways![1], 220);
    expect(r.done).toBeGreaterThan(0.97);
  }, 120000);
});
