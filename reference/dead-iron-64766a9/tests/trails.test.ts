import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { generate } from '../src/world/generate';

// Side trails (generate.ts stage 6): every estate gets some, they leave from a track, they are
// laid on their own random numbers (so all made before them is untouched), and nothing grows on them.
describe('side trails', () => {
  const seeds = [7, 1, 1234];
  const made = seeds.map((s) => generate(s));

  it('each estate has trails off its tracks, spurs and some shortcuts', () => {
    let shortcuts = 0;
    for (const m of made) {
      const tr = m.region.trails ?? [];
      expect(tr.length).toBeGreaterThanOrEqual(2);
      shortcuts += tr.filter((t) => t.kind === 'shortcut').length;
      for (const t of tr) {
        // It starts at a track.
        const [x, z] = t.pts[0];
        const near = Math.min(...m.ways.flat().map(([a, b]) => Math.hypot(a - x, b - z)));
        expect(near).toBeLessThan(40);
        expect(t.pts.length).toBeGreaterThan(100);
      }
    }
    expect(shortcuts).toBeGreaterThan(0);
  });

  it('is the same each time for the same seed', () => {
    const again = generate(seeds[0]);
    expect(JSON.stringify(again.region.trails)).toBe(JSON.stringify(made[0].region.trails));
  });

  it('nothing grows or stands on a trail', () => {
    for (const m of made) {
      const R = m.region;
      for (const t of R.trails ?? []) {
        const xs = t.pts.map((p) => p[0]);
        const zs = t.pts.map((p) => p[1]);
        const bushes = R.bushes.filter(([bx, bz]) => bx > Math.min(...xs) - 5 && bx < Math.max(...xs) + 5 && bz > Math.min(...zs) - 5 && bz < Math.max(...zs) + 5);
        for (let k = 0; k < t.pts.length; k += 2) {
          const [x, z] = t.pts[k];
          for (const [bx, bz] of bushes) expect(Math.hypot(bx - x, bz - z)).toBeGreaterThan(CONFIG.made.trails.clear - 1.3);
          // (But the cairn or shieling it goes to, at its end.)
          if (k < t.pts.length - 25) for (const b of R.buildings) expect(Math.hypot(b.x - x, b.z - z)).toBeGreaterThan(8);
        }
      }
    }
  });
});
