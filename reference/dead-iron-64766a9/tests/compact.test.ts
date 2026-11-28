import { beforeAll, describe, expect, it } from 'vitest';

/**
 * The compact glen (world/compact.ts; docs/COMPACT_ESTATES_PLAN.md): a small estate on a 1 m grid
 * with 0.5 m ground where its technical pitches lie, and three classes of route: the estate road
 * (lorries and trailers), the truck tracks, and the scouts' lines. The game reads its place as it
 * loads, so this file asks for it first.
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'glen';
let W: typeof import('../src/world/region');
let T: typeof import('../src/sim/terrain');
let C: typeof import('../src/world/compact');
let D: typeof import('./trialDrive');
let K: typeof import('../src/config').CONFIG.compact;

beforeAll(async () => {
  W = await import('../src/world/region');
  T = await import('../src/sim/terrain');
  C = await import('../src/world/compact');
  D = await import('./trialDrive');
  K = (await import('../src/config')).CONFIG.compact;
});

const route = (id: string) => C.COMPACT_ROUTES.find((r) => r.id === id)!;

describe('the compact glen', () => {
  it('is a small estate on a 1 m grid with a barn, three trucks to recover and all three classes of route', () => {
    const R = W.REGION;
    expect(R.id).toBe('glen');
    expect(R.cell).toBe(1);
    expect(R.sizeX).toBeLessThanOrEqual(1500);
    expect(R.barn).toBeTruthy();
    expect(R.lost).toBeTruthy();
    expect(R.jobs.map((j) => j.id).sort()).toEqual(['truck-bogged', 'truck-rolled']);
    const classes = C.COMPACT_ROUTES.map((r) => r.cls);
    for (const cls of ['road', 'track', 'line']) expect(classes).toContain(cls);
    // (The built ways are the road and the tracks; the scouts' lines are trails: two wheel marks.)
    expect(R.ways!.length).toBe(classes.filter((c) => c !== 'line').length);
    expect(R.trails!.length).toBe(classes.filter((c) => c === 'line').length);
  });

  it('keeps each class to its own steepest climb: the road for a trailer, a line for a scout', () => {
    for (const r of C.COMPACT_ROUTES) {
      let steepest = 0;
      for (let i = 5; i < r.pts.length; i++) steepest = Math.max(steepest, Math.abs(r.profile[i] - r.profile[i - 5]) / 5);
      expect(steepest, r.id).toBeLessThanOrEqual(K[r.cls].grade + 0.005);
    }
    // The road is the long way round: longer than any track or line.
    const road = route('road').pts.length;
    for (const r of C.COMPACT_ROUTES) if (r.id !== 'road') expect(r.pts.length).toBeLessThan(road);
  });

  it('has no technical ground on the road, and wheel-sized shapes on every track and line', () => {
    expect(C.COMPACT_PITCHES.some((p) => p.cls === 'road')).toBe(false);
    for (const r of C.COMPACT_ROUTES) {
      if (r.cls === 'road') continue;
      const pitches = C.COMPACT_PITCHES.filter((p) => p.route === r.id);
      expect(pitches.length, r.id).toBeGreaterThan(0);
      // A line's pitches are harder than a track's.
      for (const p of pitches) expect(p.hard).toBeLessThanOrEqual(K[r.cls].hard[1] + 1e-6);
    }
    // In a scout line's hardest pitch the ground under one wheel line steps by 10 cm or more within half a metre.
    const hardest = C.COMPACT_PITCHES.filter((p) => p.cls === 'line' && p.kind !== 'camber').sort((a, b) => b.hard - a.hard)[0];
    const pts = route(hardest.route).pts;
    let sharpest = 0;
    for (let i = hardest.from; i < hardest.to; i++) for (const [dx, dz] of [[0.5, 0], [0, 0.5], [-0.5, 0], [0, -0.5]]) sharpest = Math.max(sharpest, Math.abs(T.groundHeight(pts[i][0] + dx, pts[i][1] + dz) - T.groundHeight(pts[i][0], pts[i][1])));
    expect(sharpest).toBeGreaterThan(0.1);
  });

  it('reads the fine ground and the grid alike where they share a point, and without a step at a fine tile\'s edge', () => {
    const R = W.REGION;
    const F = R.fine!;
    const per = Math.round(R.cell / F.cell);
    let tiles = 0;
    for (let k = 0; k < F.tiles.length; k++) {
      const t = F.tiles[k];
      if (!t) continue;
      tiles++;
      const tc = k % F.across;
      const tr = Math.floor(k / F.across);
      const side = F.tile * per + 1;
      for (let r = 0; r <= F.tile; r += 7)
        for (let c = 0; c <= F.tile; c += 7) {
          const gc = tc * F.tile + c;
          const gr = tr * F.tile + r;
          if (gc >= R.nx || gr >= R.nz) continue;
          expect(t[r * per * side + c * per]).toBeCloseTo(R.heights[gr * R.nx + gc], 3);
        }
      // Across its west edge: the ground just inside and just outside differ by no more than a gentle slope allows.
      const x = -R.sizeX / 2 + tc * F.tile * R.cell;
      for (let r = 3; r < F.tile; r += 9) {
        const z = -R.sizeZ / 2 + (tr * F.tile + r + 0.25) * R.cell;
        expect(Math.abs(T.groundHeight(x + 0.02, z) - T.groundHeight(x - 0.02, z))).toBeLessThan(0.08);
      }
    }
    expect(tiles).toBeGreaterThan(20);
    // Fine ground only where it is wanted: most of the estate is on the 1 m grid alone.
    expect(tiles).toBeLessThan(F.tiles.length * 0.25);
  });

  it('puts the bogged truck in the moss and the rolled one on a slope below the shelf', () => {
    const R = W.REGION;
    const bog = R.jobs.find((j) => j.id === 'truck-bogged')!;
    expect(T.softnessAt(bog.x, bog.z)).toBeGreaterThan(0.8);
    const rolled = R.jobs.find((j) => j.id === 'truck-rolled')!;
    expect(Math.abs(rolled.roll ?? 0)).toBeGreaterThan(1);
    // No tree stands on a way: every tree is clear of every route's lane.
    for (const r of C.COMPACT_ROUTES) {
      const clear = K[r.cls].clear - 1;
      let nearest = Infinity;
      for (const [x, z] of R.trees) for (let i = 0; i < r.pts.length; i += 2) nearest = Math.min(nearest, (x - r.pts[i][0]) ** 2 + (z - r.pts[i][1]) ** 2);
      expect(Math.sqrt(nearest), r.id).toBeGreaterThanOrEqual(clear);
    }
  });

  it('a Scout gets up a scouts\' line and a Ranger along a truck track, in low range with the lock in', () => {
    const line = D.driveAlong('scout', route('burn').pts as [number, number][], 300);
    expect(line.done).toBeGreaterThan(0.97);
    const track = D.driveAlong('ranger', route('tarn').pts as [number, number][], 420);
    expect(track.done).toBeGreaterThan(0.97);
  }, 240000);
});
