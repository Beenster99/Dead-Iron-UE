import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { mirrorGlass } from '../src/view/truck/cab';

/**
 * The working door mirror (view/mirror.ts): the Ranger's glass is turned so that her driver,
 * sitting at her driver's eye, sees back down her left side in her left mirror, not out over the
 * moor or into her own cab. (What the picture shows was looked at in headless Chromium; this
 * holds the aim when the cab or the toe is changed.)
 */
describe('the door mirror', () => {
  const g = mirrorGlass();
  // (Her left mirror: the cab draws her right one, the left is its mirror image.)
  const centre = [-g.centre[0], g.centre[1], g.centre[2]];
  const n = [-g.normal[0], g.normal[1], g.normal[2]];
  const eye: number[] = [...CONFIG.truck.driverEye];

  it('faces the driver', () => {
    const to = eye.map((v, i) => v - centre[i]);
    const len = Math.hypot(...to);
    const cos = to.reduce((s, v, i) => s + v * n[i], 0) / len;
    expect(cos).toBeGreaterThan(0.85);
  });

  it('shows the driver the way back down her left side', () => {
    // The ray from the eye to the glass's middle, reflected in it.
    const d = centre.map((v, i) => v - eye[i]);
    const len = Math.hypot(...d);
    const u = d.map((v) => v / len);
    const dot = u.reduce((s, v, i) => s + v * n[i], 0);
    const r = u.map((v, i) => v - 2 * dot * n[i]);
    // Backward (+z), a little outward (-x) at most, never across her (+x).
    expect(r[2]).toBeGreaterThan(0.97);
    expect(r[0]).toBeLessThan(0.02);
    expect(r[0]).toBeGreaterThan(-0.2);
  });
});
