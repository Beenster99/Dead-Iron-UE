import { CONFIG } from '../config';

/**
 * A game controller (an Xbox pad, or anything the browser gives the standard layout), for
 * playing on desktop without mouse and keys (owner, Nov 2026: "good Xbox controls for my mates
 * who are playing on desktop"). Read once a frame; the app decides what each button does
 * (app/App.ts; the scheme is in README.md and on F1).
 *
 * In the seat: left stick steers, right trigger accelerates, left trigger brakes, and
 * everything else a driver needs is on the buttons and the D-pad. On foot: sticks walk and
 * look, A uses what you look at.
 *
 * THE MODIFIER (owner, 22 Nov 2026: "use modifiers, just like Farming Simulator does ... start
 * the engine might be like left bumper and A"): LB held turns the other buttons into a second
 * set. Read as `combo(b)` / `comboDown(b)` while LB is down, they are NOT also seen as their own
 * (`pressed`, `down`, `released` say nothing of them then), so a combo never does the plain
 * button's job too. LB on its own keeps its plain job, but as a TAP: `pressed('lb')` is true when
 * it is let go within `CONFIG.gamepad.tap` s with no other button pressed meanwhile (gear down in
 * the seat, the last tool on foot). The triggers and sticks are never changed by it.
 */
export const PAD = { a: 0, b: 1, x: 2, y: 3, lb: 4, rb: 5, lt: 6, rt: 7, back: 8, start: 9, ls: 10, rs: 11, up: 12, down: 13, left: 14, right: 15 } as const;
export type PadButton = keyof typeof PAD;

/** The buttons LB makes a second set of (not the triggers, which are pedals, nor LB itself). */
const COMBO: readonly PadButton[] = ['a', 'b', 'x', 'y', 'rb', 'back', 'start', 'ls', 'rs', 'up', 'down', 'left', 'right'];

export class Gamepad {
  /** A pad is connected and has been touched (so its sticks may steer and look). */
  active = false;
  private now: number[] = [];
  private before: number[] = [];
  private axes: number[] = [0, 0, 0, 0];
  /** A second controller that is not a real one: the touchscreen's (player/touchControls.ts). Read together with any real pad. */
  virtual: { axes: number[]; buttons: number[] } | null = null;

  /** When it was last used (s, the page's clock). */
  lastUsed = -1;
  /** LB: held since (s, the page's clock), and whether a combo was pressed while it was down; its tap this frame. */
  private modSince = 0;
  private modUsed = false;
  private tapped = false;

  /** Each frame, before anything reads it. `now`: the page's clock (s; the tests give their own). */
  update(now = performance.now() / 1000): void {
    this.readPad();
    // (When it was last touched: which device you are using, for the prompts. Not the touchscreen's: that is its own.)
    if (this.now.some((v, i) => v > 0.5 && i !== PAD.lt && i !== PAD.rt) || this.axes.some((v) => Math.abs(v) > 0.5) || this.value('rt') > 0.3 || this.value('lt') > 0.3) this.lastUsed = now;
    // The modifier: a combo pressed while LB is held spends it; LB let go quickly and unspent is a tap.
    const raw = (b: PadButton, arr: number[]): boolean => (arr[PAD[b]] ?? 0) > 0.5;
    const lbNow = raw('lb', this.now);
    const lbBefore = raw('lb', this.before);
    if (lbNow && !lbBefore) {
      this.modSince = now;
      this.modUsed = false;
    }
    if (lbNow && COMBO.some((b) => raw(b, this.now) && !raw(b, this.before))) this.modUsed = true;
    this.tapped = !lbNow && lbBefore && !this.modUsed && now - this.modSince <= CONFIG.gamepad.tap;
  }

  /** LB is held: the other buttons are its combos. */
  get mod(): boolean {
    return (this.now[PAD.lb] ?? 0) > 0.5;
  }

  /** LB held and this button went down this frame. */
  combo(b: PadButton): boolean {
    return this.mod && (this.now[PAD[b]] ?? 0) > 0.5 && !((this.before[PAD[b]] ?? 0) > 0.5);
  }

  /** LB held and this button held. */
  comboDown(b: PadButton): boolean {
    return this.mod && (this.now[PAD[b]] ?? 0) > 0.5;
  }

  private readPad(): void {
    const pads = typeof navigator !== 'undefined' && navigator.getGamepads ? navigator.getGamepads() : [];
    let pad: globalThis.Gamepad | null = null;
    for (const p of pads) if (p && p.connected && p.mapping === 'standard') pad ??= p;
    for (const p of pads) if (p && p.connected) pad ??= p;
    this.before = this.now;
    const v = this.virtual;
    if (!pad && !v) {
      this.now = [];
      this.axes = [0, 0, 0, 0];
      this.active = false;
      return;
    }
    // (Whichever is pressed further, the real pad or the screen.)
    const real = pad ? pad.buttons.map((b) => b.value || (b.pressed ? 1 : 0)) : [];
    this.now = Array.from({ length: Math.max(real.length, v ? v.buttons.length : 0) }, (_, i) => Math.max(real[i] ?? 0, v?.buttons[i] ?? 0));
    this.axes = [0, 1, 2, 3].map((i) => {
      const a = pad?.axes[i] ?? 0;
      const b = v?.axes[i] ?? 0;
      return Math.abs(b) > Math.abs(a) ? b : a;
    });
    if (v) this.active = true;
    if (this.now.some((v) => v > 0.3) || this.axes.some((v) => Math.abs(v) > 0.4)) this.active = true;
  }

  /** How far a button or trigger is pressed, 0..1. */
  value(b: PadButton): number {
    return this.now[PAD[b]] ?? 0;
  }
  /** Held (a button LB makes a combo of: not while LB is held; LB itself: always). */
  down(b: PadButton): boolean {
    if (this.mod && COMBO.includes(b)) return false;
    return this.value(b) > 0.5;
  }
  /** Went down this frame (not as a combo); LB: tapped, let go this frame (the modifier). */
  pressed(b: PadButton): boolean {
    if (b === 'lb') return this.tapped;
    return this.down(b) && !((this.before[PAD[b]] ?? 0) > 0.5);
  }
  /** Let go this frame (a combo's button let go while LB is still held is not seen here; let go after LB, it is). */
  released(b: PadButton): boolean {
    return this.value(b) <= 0.5 && (this.before[PAD[b]] ?? 0) > 0.5;
  }

  /** A stick, with the slack round its middle taken out: x right, y FORWARD (up the pad), each -1..1. */
  stick(which: 'left' | 'right'): { x: number; y: number } {
    const i = which === 'left' ? 0 : 2;
    const dead = CONFIG.gamepad.deadzone;
    const shape = (v: number): number => (Math.abs(v) < dead ? 0 : (Math.sign(v) * (Math.abs(v) - dead)) / (1 - dead));
    return { x: shape(this.axes[i]), y: -shape(this.axes[i + 1]) };
  }
}
