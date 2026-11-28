import { describe, expect, it } from 'vitest';

// On a made estate: every grown tree of the plantation takes the winch and the strap (owner, 17 Nov 2026).
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_SEED = '12345';

describe('every tree takes the winch', () => {
  it('a plantation tree is an anchor, found near it, and solid', async () => {
    const { REGION } = await import('../src/world/region');
    const { CONFIG } = await import('../src/config');
    const { anchorById, anchorsNear, obstaclesNear } = await import('../src/sim/terrain');
    const i = REGION.trees.findIndex((t) => t[2] >= CONFIG.scenery.plantAnchorSize);
    expect(i).toBeGreaterThanOrEqual(0);
    const [x, z] = REGION.trees[i];
    const a = anchorById(`plant-${i}`);
    expect(a).toMatchObject({ kind: 'tree', x, z });
    expect(anchorsNear(x + 3, z - 2, 10).some((n) => n.id === `plant-${i}`)).toBe(true);
    expect(obstaclesNear(x, z, 1).some((o) => o.x === x && o.z === z)).toBe(true);
  });

  it('the young trees round a wreck in the bushes are not', async () => {
    const { REGION } = await import('../src/world/region');
    const { CONFIG } = await import('../src/config');
    const { anchorById } = await import('../src/sim/terrain');
    REGION.trees.forEach((t, i) => {
      if (t[2] < CONFIG.scenery.plantAnchorSize) expect(anchorById(`plant-${i}`)).toBeNull();
    });
  });
});
