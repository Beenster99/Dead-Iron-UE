import { beforeAll, describe, expect, it } from 'vitest';

/** The nearest water, on a made estate (the game reads its place as it loads, so this file asks for one first). */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_SEED = '12345';

describe('where the water is (a made estate)', () => {
  let nearestWater: typeof import('../src/sim/water').nearestWater;
  let streams: typeof import('../src/world/region').REGION.streams;
  beforeAll(async () => {
    nearestWater = (await import('../src/sim/water')).nearestWater;
    streams = (await import('../src/world/region')).REGION.streams;
  });

  it('finds a burn from nearby, its edge, and none from far off', () => {
    const s = streams.find((b) => b.pts.length > 3)!;
    const [px, pz] = s.pts[Math.floor(s.pts.length / 2)];
    const near = nearestWater(px + 14, pz, 60).burn;
    expect(near).not.toBeNull();
    expect(near!.d).toBeLessThanOrEqual(14);
    expect(near!.d).toBeGreaterThan(0);
    expect(nearestWater(px, pz, 60).burn!.d).toBe(0);
    expect(nearestWater(1e5, 1e5, 60).burn).toBeNull();
  });
});

