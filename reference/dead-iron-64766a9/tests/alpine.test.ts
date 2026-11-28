import { beforeAll, describe, expect, it } from 'vitest';
import type { TruckState } from '../src/sim/world';

/**
 * The first overlanding place: the Alpine Loop's Engineer Pass road (src/world/alpine.json, from
 * the USGS 1 m survey and the mapped tracks; change set 278). The game's code reads its place
 * when it loads, so this file asks for it first.
 */
(globalThis as unknown as { process: { env: Record<string, string> } }).process.env.DEAD_IRON_PLACE = 'alpine';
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
  route = (await import('../src/world/alpine.json')).default.route as [number, number][];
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

describe('The Alpine Loop', () => {
  it('is real mountain ground: a corridor, the 1 m survey where it is rough, and the road climbing 450 m to the pass', () => {
    expect(REGION.id).toBe('alpine');
    expect(REGION.sizeZ).toBeGreaterThan(REGION.sizeX); // a corridor along the route, not a square
    expect(REGION.cell).toBe(4);
    expect(REGION.fine?.cell).toBe(1);
    const held = REGION.fine!.tiles.filter((t) => t).length;
    expect(held).toBeGreaterThan(500);
    expect(REGION.barn).not.toBeNull();
    expect(REGION.jobs).toHaveLength(0); // no wreck placed: they are to be found by rumour
    const [ax, az] = route[1];
    const [bx, bz] = route[route.length - 2];
    expect(T.groundHeight(bx, bz) - T.groundHeight(ax, az)).toBeGreaterThan(400);
    // A bench: across the road the ground is nearly level, on a mountainside of 30 degrees and more.
    let worst = 0;
    const across: number[] = [];
    for (let i = 10; i < route.length - 10; i += 3) {
      const [x, z] = route[i];
      const [nx, nz] = route[i + 1];
      const l = Math.hypot(nx - x, nz - z);
      const px = (-(nz - z) / l) * 1.2;
      const pz = ((nx - x) / l) * 1.2;
      const fall = Math.abs(T.groundHeight(x + px, z + pz) - T.groundHeight(x - px, z - pz));
      across.push(fall);
      worst = Math.max(worst, fall);
    }
    across.sort((a, b) => a - b);
    expect(across[Math.floor(across.length * 0.9)]).toBeLessThan(0.35); // (a real road leans and is rutted here and there)
    expect(T.softnessAt(route[20][0], route[20][1])).toBeLessThan(0.1);
  });

  it('she sits level in the yard and holds on the handbrake', () => {
    const s = REGION.start;
    const w = H.worldAt(s.x, s.z, s.yaw);
    w.run(4);
    const a = [...w.truck().pos];
    w.run(10);
    expect(Math.hypot(w.truck().pos[0] - a[0], w.truck().pos[2] - a[2])).toBeLessThan(0.02);
  });

  it('in low range and four-wheel drive she climbs the first one and a half kilometres of the pass road, keeping to it', () => {
    const s = REGION.start;
    const w = H.worldAt(s.x, s.z, s.yaw);
    H.startEngine(w);
    w.set('handbrake', 0);
    w.set('range', 0);
    w.set('fourWD', 1);
    w.set('gear', 4);
    w.set('throttle', 1);
    let worstOff = 0;
    w.run(650, (t) => {
      follow(w)(t);
      const p = progress(t);
      if (p.along < 1450) worstOff = Math.max(worstOff, p.off);
      if (p.along > 1550) w.set('throttle', 0), w.set('brake', 1);
    });
    expect(progress(w.truck()).along).toBeGreaterThan(1500);
    expect(worstOff).toBeLessThan(3.5);
    expect(w.truck().engine.running).toBe(true);
  }, 120_000);
});
