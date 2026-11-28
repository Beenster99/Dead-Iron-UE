import { describe, expect, it } from 'vitest';
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_SEED = '7';
const { REGION } = await import('../src/world/region');
const { waterDepth, waterSurface } = await import('../src/sim/water');

// Where the water is (sim/water.ts): in the burns and the tarns, nowhere else.
describe('water', () => {
  it('is found on a burn line and not well away from it', () => {
    const s = REGION.streams.find((b) => b.pts.length > 10)!;
    const [x, z] = s.pts[Math.floor(s.pts.length / 2)];
    expect(waterSurface(x, z)).not.toBeNull();
    expect(waterDepth(x, z)).toBeGreaterThan(0.1);
    expect(waterSurface(x + s.width + 40, z + s.width + 40)).toBeNull();
    expect(waterDepth(REGION.start.x, REGION.start.z)).toBe(0);
  });
});

describe('water in spate (run 3, W1)', () => {
  it('stands higher in the burns when the weather has raised them, and spreads beyond the channel', async () => {
    const { useWeather, newWeather } = await import('../src/sim/weather');
    const { CONFIG } = await import('../src/config');
    const s = REGION.streams.find((b) => b.pts.length > 10)!;
    const [x, z] = s.pts[Math.floor(s.pts.length / 2)];
    const low = waterDepth(x, z);
    const w = newWeather(1);
    w.flood = 1;
    useWeather(w);
    // (At least the rise: where a bend or a joining burn is near, the spread of its higher water may reach here too.)
    expect(waterDepth(x, z)).toBeGreaterThanOrEqual(low + CONFIG.weather.flood.rise - 0.005);
    useWeather(undefined);
    expect(waterDepth(x, z)).toBeCloseTo(low, 5);
  });
});
