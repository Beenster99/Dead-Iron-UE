import { CELL, FIELD_X, FIELD_Z, gridHeight } from '../sim/terrain';

/**
 * The ground as a smooth curve through the survey's heights (Catmull-Rom, both ways), for
 * DRAWING only: the wheels run on the survey's flat triangles (sim/terrain.ts groundHeight),
 * which this differs from by under 1.5 cm in nine places out of ten (measured, change set 198).
 * Its slope is what the ground is lit by, so its light changes smoothly instead of in the
 * survey's 2.5 m facets: the near tiles' finer drawing (view/terrainView.ts) and the rutted
 * patch round you (view/groundPatch.ts) both take their facing from it.
 */
const cr = (p0: number, p1: number, p2: number, p3: number, t: number): number => 0.5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t * t * t);

/** The smooth height at grid coordinates (`fc`, `fr`: columns and rows of the survey, fractional). */
export function smoothAtGrid(fc: number, fr: number): number {
  const c = Math.floor(fc);
  const r = Math.floor(fr);
  const u = fc - c;
  const v = fr - r;
  if (u === 0 && v === 0) return gridHeight(c, r);
  const row = (rr: number): number => cr(gridHeight(c - 1, rr), gridHeight(c, rr), gridHeight(c + 1, rr), gridHeight(c + 2, rr), u);
  return cr(row(r - 1), row(r), row(r + 1), row(r + 2), v);
}

/** The smooth ground's slope at world (x, z): [d height / dx, d height / dz], over half a survey step either side. */
export function smoothSlope(x: number, z: number, out: [number, number] = [0, 0]): [number, number] {
  const fc = (x + FIELD_X / 2) / CELL;
  const fr = (z + FIELD_Z / 2) / CELL;
  out[0] = (smoothAtGrid(fc + 0.5, fr) - smoothAtGrid(fc - 0.5, fr)) / CELL;
  out[1] = (smoothAtGrid(fc, fr + 0.5) - smoothAtGrid(fc, fr - 0.5)) / CELL;
  return out;
}
