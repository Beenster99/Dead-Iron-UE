/**
 * Small pieces of motion for the hand tools (stage T2 of docs/TOOLS_REVIEW.md): easing curves
 * and a spring. Drawn only: nothing here changes what a tool does to the truck.
 */

/** Smooth start and finish, 0..1 to 0..1 (a pull that eases in and out). */
export function easeInOut(x: number): number {
  const t = Math.min(1, Math.max(0, x));
  return t * t * (3 - 2 * t);
}

/** Comes up quickly and settles past the end and back (a tool coming up into view), 0..1. */
export function easeOutBack(x: number, over = 1.6): number {
  const t = Math.min(1, Math.max(0, x)) - 1;
  return 1 + t * t * ((over + 1) * t + over);
}

/**
 * A needle on a spring with a damper (a meter's movement, a gauge's): pulled toward its
 * target at `hz` cycles a second when free, and `zeta` of the damping that would stop it
 * without overshoot. Below 1 it swings past and settles, as a real moving-coil needle does.
 */
export class Spring {
  x = 0;
  v = 0;
  constructor(
    private readonly hz: number,
    private readonly zeta: number,
  ) {}
  step(target: number, dt: number): number {
    const w = 2 * Math.PI * this.hz;
    // (In small steps so a slow frame can't throw it off.)
    const n = Math.max(1, Math.ceil(dt / 0.008));
    const h = dt / n;
    for (let i = 0; i < n; i++) {
      this.v += (w * w * (target - this.x) - 2 * this.zeta * w * this.v) * h;
      this.x += this.v * h;
    }
    return this.x;
  }
  /** A knock (a stroke of the pump): a sudden speed. */
  kick(speed: number): void {
    this.v += speed;
  }
}
