import { CONFIG } from '../config';

/**
 * THE INSPECTION PIT (change set 284; CONFIG.made.barn.pit): a walk-in pit in the barn's floor
 * down the middle of one bay, with steps at its back end. Laid out here in the barn's own frame
 * (world/barnPlan.ts: x across, z back from the middle), so the ground the wheels and feet read
 * (sim/terrain.ts `groundHeight`) and the drawing (view/sceneryView.ts) agree.
 *
 *     back wall
 *        [steps]   <- `to`: the top tread is one rise below the floor
 *        |     |
 *        | pit |   `width` across, `depth` deep
 *        |     |
 *        +-----+   <- `from`
 *     open front
 */
export interface PitPlan {
  /** Its middle across the barn (barn frame x), and half its width (m). */
  x: number;
  half: number;
  /** Its front and back ends (barn frame z, m). */
  from: number;
  to: number;
  /** How deep its floor is below the barn's floor, how many treads climb out, each tread's length and rise (m). */
  depth: number;
  steps: number;
  run: number;
  rise: number;
}

/** The barn's pit, or null where there is none. */
export function pitPlan(): PitPlan | null {
  const B = CONFIG.made.barn;
  const P = B.pit;
  if (!P.on) return null;
  return {
    x: -B.width / 2 + 1.4 + B.bayWidth * (P.bay + 0.5),
    half: P.width / 2,
    from: P.from,
    to: P.to,
    depth: P.depth,
    steps: P.steps,
    run: P.run,
    rise: P.depth / (P.steps + 1),
  };
}

/** Whether a point of the barn's frame is over the pit's mouth. */
export function overPit(p: PitPlan, lx: number, lz: number): boolean {
  return lx > p.x - p.half && lx < p.x + p.half && lz > p.from && lz < p.to;
}

/** How far below the barn's floor the ground is at a point of the barn's frame: 0 off the pit, a tread's depth on the steps, else its floor's. */
export function pitDrop(p: PitPlan, lx: number, lz: number): number {
  if (!overPit(p, lx, lz)) return 0;
  // (Tread 0 is the top one, at the pit's back end.)
  const k = Math.floor((p.to - lz) / p.run);
  return k < p.steps ? (k + 1) * p.rise : p.depth;
}
