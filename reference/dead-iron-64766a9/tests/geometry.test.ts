import { describe as group, expect, it } from 'vitest';
import { audit, describe } from './geometryAudit';

/**
 * Every kind's drawing, checked for what the owner saw (21 Nov 2026): flickering where parts lie
 * flush (z-fighting), tyres through the bodywork, and buttons covered by other parts. The audit
 * itself is tests/geometryAudit.ts; `describe` there prints each finding on one line (run with
 * a failing kind to read them).
 */
const KINDS = ['ranger', 'surveyor', 'carrier', 'drover', 'scout', 'wayfarer', 'colossus', 'sixty', 'thane', 'kelso'];
/** A flicker smaller than this is let be (m²: 5 cm², a sliver at a small control's corner). */
const FLICKER = 5e-4;
/**
 * How far a tyre may brush the frame at the two extremes at once, full lock on a fully closed
 * spring (m): the Carrier and the Drover, with their long locks, touch their rails by a couple
 * of centimetres there, as a real one would come up against its lock stop.
 */
const BRUSH = 0.025;

group('the vehicles as drawn', () => {
  for (const kind of KINDS) {
    it(`${kind}: no flicker, no tyre through her, no button covered`, async () => {
      const a = await audit(kind);
      const lines = describe(a);
      const flicker = a.fights.filter((f) => f.area >= FLICKER);
      const through = a.wheels.filter((w) => w.depth > (w.pose.startsWith('bumpLock') ? BRUSH : 0.006));
      expect(flicker.length + through.length + a.covered.length, lines.join('\n')).toBe(0);
    }, 120000);
  }
});
