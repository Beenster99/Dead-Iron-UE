import { beforeAll, describe, expect, it } from 'vitest';
import type { TruckState } from '../src/sim/world';

/**
 * The third overlanding place: the old Yungas road, Bolivia (src/world/yungas.json, from the
 * Copernicus 30 m surface model and the mapped road; change set 287). The game's code reads its
 * place when it loads, so this file asks for it first.
 */
(globalThis as unknown as { process: { env: Record<string, string> } }).process.env.DEAD_IRON_PLACE = 'yungas';
type Helpers = typeof import('./helpers');
type Terrain = typeof import('../src/sim/terrain');
let H: Helpers;
let T: Terrain;
let REGION: (typeof import('../src/world/region'))['REGION'];
let route: [number, number][];

beforeAll(async () => {
  H = await import('./helpers');
  T = await import('../src/sim/terrain');
  REGION = (await import('../src/world/region')).REGION;
  route = (await import('../src/world/yungas.json')).default.route as [number, number][];
});

/** How far along the route (m) the truck is, and how far off its line. */
function progress(t: TruckState): { along: number; off: number } {
  let best = 1e9;
  let at = 0;
  route.forEach(([x, z], i) => {
    const d = Math.hypot(t.pos[0] - x, t.pos[2] - z);
    if (d < best) [best, at] = [d, i];
  });
  return { along: at * 5, off: best };
}

/** A driver who follows the road: steers at a point 5 m ahead on the route (the hairpins are tight). */
function follow(w: ReturnType<Helpers['worldAt']>): (t: TruckState) => void {
  return (t) => {
    const i = Math.min(route.length - 1, Math.round(progress(t).along / 5) + 1);
    const [tx, tz] = route[i];
    const want = Math.atan2(-(tx - t.pos[0]), -(tz - t.pos[2]));
    let err = want - H.heading(t);
    err = Math.atan2(Math.sin(err), Math.cos(err));
    w.set('steer', Math.max(-1, Math.min(1, -err * 2.2)));
  };
}

describe('The Yungas road', () => {
  it('is a ledge cut into a valley wall: nearly level across the road, the mountain falling away beside it', () => {
    expect(REGION.id).toBe('yungas');
    expect(REGION.cell).toBe(2.5);
    expect(REGION.barn).not.toBeNull();
    expect(REGION.jobs).toHaveLength(0);
    expect(route.length * 5).toBeGreaterThan(10000);
    const [ax, az] = route[1];
    const [bx, bz] = route[route.length - 2];
    expect(T.groundHeight(ax, az) - T.groundHeight(bx, bz)).toBeGreaterThan(700); // down 800 m into the forest
    const across: number[] = [];
    const wall: number[] = [];
    for (let i = 10; i < route.length - 10; i += 3) {
      const [x, z] = route[i];
      const [nx, nz] = route[i + 1];
      const l = Math.hypot(nx - x, nz - z);
      const px = -(nz - z) / l;
      const pz = (nx - x) / l;
      across.push(Math.abs(T.groundHeight(x + px * 1.2, z + pz * 1.2) - T.groundHeight(x - px * 1.2, z - pz * 1.2)));
      wall.push(Math.abs(T.groundHeight(x + px * 8, z + pz * 8) - T.groundHeight(x - px * 8, z - pz * 8)));
    }
    across.sort((a, b) => a - b);
    wall.sort((a, b) => a - b);
    expect(across[Math.floor(across.length * 0.9)]).toBeLessThan(0.4);
    expect(wall[Math.floor(wall.length / 2)]).toBeGreaterThan(5); // 16 m across, the wall rises and falls more than 5 m at the middle
  });

  it('she sits level in the yard and holds on the handbrake', () => {
    const s = REGION.start;
    const w = H.worldAt(s.x, s.z, s.yaw);
    w.run(4);
    const a = [...w.truck().pos];
    w.run(10);
    expect(Math.hypot(w.truck().pos[0] - a[0], w.truck().pos[2] - a[2])).toBeLessThan(0.02);
  });

  it('in low second she goes the first 900 m down the ledge and does not go over the edge', () => {
    const s = REGION.start;
    const w = H.worldAt(s.x, s.z, s.yaw);
    H.startEngine(w);
    w.set('handbrake', 0);
    w.set('range', 0);
    w.set('fourWD', 1);
    w.set('gear', 2);
    w.set('throttle', 1);
    let worstOff = 0;
    w.run(620, (t) => {
      follow(w)(t);
      const p = progress(t);
      if (p.along < 880) worstOff = Math.max(worstOff, p.off);
      if (p.along > 920) w.set('throttle', 0), w.set('brake', 1);
    });
    expect(progress(w.truck()).along).toBeGreaterThan(900);
    expect(worstOff).toBeLessThan(3);
    expect(w.truck().engine.running).toBe(true);
  }, 120_000);
});
