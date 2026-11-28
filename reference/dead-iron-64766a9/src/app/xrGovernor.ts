/**
 * THE FOVEATION GOVERNOR (owner, 24 Nov 2026: the Quest runs a little under its frame rate, and
 * turning made it worse). When the headset cannot finish frames in time it halves the rate and
 * re-projects the last picture: your head's turning stays smooth but the truck and the world
 * stutter. So when frames run long for `slowWindows` half-seconds in a row, foveation (the
 * cheaper, blurrier edge of each eye's picture; WebXR lets it change while the session runs) is
 * raised a step, and it is eased back down only after a long calm spell (`calmWindows`).
 * It can help only where the headset's graphics chip is what is late; a processor-bound frame
 * is not helped. Pure arithmetic, no browser: tests/xrGovernor.test.ts.
 */
export interface GovernorSettings {
  on: boolean;
  /** The most foveation it may raise to (0..1). */
  max: number;
  /** How much each raise or ease adds or takes off. */
  raise: number;
  lower: number;
  /** A half-second window is slow when its average frame is over this many frame intervals. */
  slowFactor: number;
  /** A window counts as calm when it is under this many frame intervals. */
  calmFactor: number;
  slowWindows: number;
  calmWindows: number;
}

export class FoveationGovernor {
  level: number;
  private slow = 0;
  private calm = 0;

  constructor(readonly base: number, private readonly S: GovernorSettings) {
    this.level = base;
  }

  /** One window's average frame time and the headset's frame interval (s); returns the new level if it changed. */
  window(avgDt: number, interval: number): number | null {
    if (!this.S.on || !(avgDt > 0) || !(interval > 0)) return null;
    const ratio = avgDt / interval;
    if (ratio > this.S.slowFactor) {
      this.calm = 0;
      if (++this.slow >= this.S.slowWindows && this.level < this.S.max) {
        this.slow = 0;
        this.level = Math.min(this.S.max, this.level + this.S.raise);
        return this.level;
      }
    } else {
      this.slow = 0;
      if (ratio < this.S.calmFactor && ++this.calm >= this.S.calmWindows && this.level > this.base) {
        this.calm = 0;
        this.level = Math.max(this.base, this.level - this.S.lower);
        return this.level;
      }
    }
    return null;
  }
}
