import { beforeAll, describe, expect, it } from 'vitest';
import type { TruckState } from '../src/sim/world';

/**
 * The second overlanding place: the Rubicon Trail (src/world/rubicon.json, from the USGS 1 m
 * survey of the Sierra Nevada and the mapped trail; change set 287). The game's code reads its
 * place when it loads, so this file asks for it first.
 */
(globalThis as unknown as { process: { env: Record<string, string> } }).process.env.DEAD_IRON_PLACE = 'rubicon';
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
  route = (await import('../src/world/rubicon.json')).default.route as [number, number][];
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

describe('The Rubicon Trail', () => {
  it('is real granite country: a wide field, the 1 m survey where the trail is rough, and 17 km of trail', () => {
    expect(REGION.id).toBe('rubicon');
    expect(REGION.sizeX).toBeGreaterThan(9000);
    expect(REGION.cell).toBe(5);
    expect(REGION.fine?.cell).toBe(1);
    expect(REGION.fine!.tiles.filter((t) => t).length).toBeGreaterThan(400);
    expect(REGION.barn).not.toBeNull();
    expect(REGION.jobs).toHaveLength(0); // wrecks are found by rumour
    expect(route.length * 5).toBeGreaterThan(16000);
    expect(REGION.trees.length).toBeGreaterThan(20000);
    expect(T.softnessAt(route[20][0], route[20][1])).toBeLessThan(0.15);
  });

  it('she sits level in the yard and holds on the handbrake', () => {
    const s = REGION.start;
    const w = H.worldAt(s.x, s.z, s.yaw);
    w.run(4);
    const a = [...w.truck().pos];
    w.run(10);
    expect(Math.hypot(w.truck().pos[0] - a[0], w.truck().pos[2] - a[2])).toBeLessThan(0.02);
  });

  // (Beyond about 2.8 km the real granite begins: a truck driven on by this simple driver hangs on her belly
  // there, and has to be winched or picked through. That is the trail, and is not tested.)
  it('in low range and four-wheel drive she drives the first one and a half kilometres, keeping to the trail', () => {
    const s = REGION.start;
    const w = H.worldAt(s.x, s.z, s.yaw);
    H.startEngine(w);
    w.set('handbrake', 0);
    w.set('range', 0);
    w.set('fourWD', 1);
    w.set('gear', 3);
    w.set('throttle', 1);
    let worstOff = 0;
    w.run(640, (t) => {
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
