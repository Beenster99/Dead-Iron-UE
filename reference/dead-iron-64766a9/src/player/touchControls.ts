import { PAD, type PadButton } from './gamepad';
import { KEYS, type KeyAction } from '../core/keybindings';
import type { Keyboard } from '../core/keyboard';
import { len2 } from '../core/math';

/**
 * Touchscreen controls (owner, 12 Nov 2026: "so I can play this on my iPad. The full game
 * should be playable on a touchscreen"). Nothing new is played through here: the screen
 * stands in for a game controller and a few keys, which already play the whole game.
 *
 *   - A STICK under the left thumb is the controller's left stick: it walks on foot, steers
 *     in the seat, works a lever a hand is on, flies the drone.
 *   - DRAGGING a finger over the picture looks round (as the mouse does).
 *   - TAPPING a thing in the picture turns you to face it and uses it, as a click on it at
 *     the reticle would: a switch, a lever, a bonnet panel, a tool's place, the hook.
 *     PRESSING and holding does the same and keeps hold (the starter button, pouring a can,
 *     the foot pump) until the finger lifts.
 *   - BUTTONS for the rest, different on foot, in the seat and flying the drone. Each is a
 *     controller button or a key (`PadButton` or a key's code), so the scheme stays the one
 *     in App.ts and keybindings.ts. In the seat two tall PEDALS under the right thumb are the
 *     triggers: the higher up one is touched, the further down it is pressed.
 *
 * The controls appear the first time the screen is touched, so a laptop with a touchscreen
 * that is never touched sees nothing of them.
 */
export type TouchMode = 'foot' | 'seat' | 'drone' | 'yard' | 'hidden';

interface Def {
  label: string;
  /** What it presses: a controller button, a key action's key (core/keybindings.ts: so a key moved there moves here), or a key by its code (the drone's own). */
  pad?: PadButton;
  action?: KeyAction;
  key?: string;
  /** Pressed once it stays down until pressed again (crouch, the map held up). */
  toggle?: boolean;
  /** A pedal: how far it is pressed goes by how high up it is touched. */
  pedal?: boolean;
  modes: TouchMode[];
  /** Where: a corner group, and its row and column in it. */
  at: 'left' | 'right' | 'top';
  row: number;
  col: number;
  wide?: boolean;
  /** Only shown when the game has ended (the "again" button). */
  ended?: boolean;
}

const DEFS: Def[] = [
  // ---- on foot: under the right thumb ----
  { label: 'USE', pad: 'a', modes: ['foot'], at: 'right', row: 0, col: 0, wide: true },
  { label: 'Get in', pad: 'y', modes: ['foot'], at: 'right', row: 1, col: 0 },
  { label: 'Put back', pad: 'b', modes: ['foot'], at: 'right', row: 1, col: 1 },
  { label: 'Tag', action: 'tag', modes: ['foot'], at: 'right', row: 1, col: 2 },
  { label: 'Pack', key: 'Tab', modes: ['foot'], at: 'right', row: 2, col: 2 },
  { label: 'Tool ◀', pad: 'lb', modes: ['foot'], at: 'right', row: 2, col: 0 },
  { label: 'Tool ▶', pad: 'rb', modes: ['foot'], at: 'right', row: 2, col: 1 },
  // ---- on foot: over the stick ----
  { label: 'Crouch', action: 'crouch', modes: ['foot'], at: 'left', row: 0, col: 0 },
  { label: 'Run', action: 'fast', toggle: true, modes: ['foot'], at: 'left', row: 0, col: 1 },
  { label: 'Jump', action: 'jump', modes: ['foot'], at: 'left', row: 1, col: 0 },
  { label: 'Lie down', action: 'lie', modes: ['foot'], at: 'left', row: 2, col: 0 },
  { label: 'Drone', action: 'drone', modes: ['foot'], at: 'left', row: 1, col: 1 },
  // ---- in the seat: under the right thumb ----
  { label: 'BRAKE', pad: 'lt', pedal: true, modes: ['seat'], at: 'right', row: 0, col: 0 },
  { label: 'GO', pad: 'rt', pedal: true, modes: ['seat'], at: 'right', row: 0, col: 1 },
  { label: 'Gear ▼', pad: 'lb', modes: ['seat'], at: 'right', row: 2, col: 0 },
  { label: 'Gear ▲', pad: 'rb', modes: ['seat'], at: 'right', row: 2, col: 1 },
  { label: 'Starter', action: 'starter', modes: ['seat'], at: 'right', row: 3, col: 0 },
  { label: 'Handbrake', pad: 'b', modes: ['seat'], at: 'right', row: 3, col: 1 },
  // ---- in the seat: over the stick ----
  { label: 'Low / high', pad: 'up', modes: ['seat'], at: 'left', row: 0, col: 0 },
  { label: '4WD', pad: 'left', modes: ['seat'], at: 'left', row: 0, col: 1 },
  { label: 'Diff lock', pad: 'right', modes: ['seat'], at: 'left', row: 0, col: 2 },
  { label: 'Winch in', pad: 'x', modes: ['seat'], at: 'left', row: 1, col: 0 },
  { label: 'Winch out', pad: 'down', modes: ['seat'], at: 'left', row: 1, col: 1 },
  { label: 'Master', action: 'master', modes: ['seat'], at: 'left', row: 2, col: 0 },
  { label: 'Stop knob', action: 'stop', modes: ['seat'], at: 'left', row: 2, col: 1 },
  { label: 'Lamps', action: 'lights', modes: ['seat'], at: 'left', row: 2, col: 2 },
  { label: 'Horn', action: 'horn', modes: ['seat'], at: 'left', row: 3, col: 0 },
  // ---- flying the drone ----
  { label: 'Up', key: 'Space', modes: ['drone'], at: 'right', row: 0, col: 1 },
  { label: 'Down', key: 'KeyC', modes: ['drone'], at: 'right', row: 0, col: 0 },
  { label: 'Photo', key: 'KeyN', modes: ['drone'], at: 'right', row: 1, col: 0 },
  { label: 'Fast', key: 'ShiftLeft', toggle: true, modes: ['drone'], at: 'right', row: 1, col: 1 },
  { label: 'My eyes', key: 'Digit4', modes: ['drone'], at: 'left', row: 0, col: 0 },
  { label: 'Home', key: 'Digit0', modes: ['drone'], at: 'left', row: 0, col: 1 },
  // ---- the yard's card (app/yardRadio.ts): up, down, this one, shut ----
  // (The menu has the yard, the old mechanic, settings, the controls and debug: docs/CONTROLS_PLAN.md.)
  { label: 'Menu', action: 'menu', modes: ['foot', 'seat'], at: 'top', row: 0, col: 4 },
  { label: '▲', pad: 'up', modes: ['yard'], at: 'right', row: 0, col: 0 },
  { label: '▼', pad: 'down', modes: ['yard'], at: 'right', row: 1, col: 0 },
  { label: 'This one', pad: 'a', modes: ['yard'], at: 'right', row: 0, col: 1 },
  { label: 'Shut', action: 'menu', modes: ['yard'], at: 'right', row: 1, col: 1 },
  // ---- along the top, always ----
  { label: 'Let go / out', pad: 'y', modes: ['seat'], at: 'top', row: 0, col: 0 },
  { label: 'View', pad: 'back', modes: ['seat'], at: 'top', row: 0, col: 1 },
  { label: 'View', action: 'view', modes: ['foot'], at: 'top', row: 0, col: 1 },
  { label: 'Lean out', pad: 'ls', toggle: true, modes: ['seat'], at: 'top', row: 0, col: 2 },
  { label: 'Map', action: 'map', modes: ['foot', 'seat'], at: 'top', row: 0, col: 3 },
  { label: 'Help', action: 'toggleHelp', modes: ['drone'], at: 'top', row: 0, col: 5 },
  { label: 'To yard (hold)', action: 'recover', modes: ['foot', 'seat'], at: 'top', row: 1, col: 0 },
  { label: 'Again', key: 'Enter', modes: ['foot', 'seat'], at: 'top', row: 0, col: 6, ended: true },
];

/** Sizes (CSS pixels): a button, the gap between two, the stick's ring and how far its knob travels. */
const B = { w: 86, h: 54, gap: 8, stick: 150, travel: 52, edge: 18, pedalH: 150 };
/** A finger that has moved less than this (px) in less than `TAP_MS` was a tap; held still for `HOLD_MS`, a press and hold. */
const TAP_PX = 14;
const TAP_MS = 320;
const HOLD_MS = 380;
/** Radians of look for each pixel dragged. */
const LOOK = 0.0052;

export class TouchControls {
  /** The screen has been touched: the controls are up, and the view is yours to aim. */
  active = false;
  /** The controller the screen stands in for (player/gamepad.ts reads it with any real one). */
  readonly pad = { axes: [0, 0, 0, 0], buttons: new Array<number>(16).fill(0) };
  /** Look dragged since last read (rad): taken by `takeLook`. */
  private lookYaw = 0;
  private lookPitch = 0;
  /** A tap or a press on the picture, waiting for the app: where (-1..1 across and up the screen), and whether the finger is still down. */
  private press: { x: number; y: number; hold: boolean } | null = null;
  /** The finger of a press-and-hold is still down. */
  holding = false;

  private readonly root: HTMLDivElement;
  private readonly knob: HTMLDivElement;
  private readonly ring: HTMLDivElement;
  private readonly buttons: { def: Def; el: HTMLDivElement; on: boolean }[] = [];
  private mode: TouchMode = 'hidden';
  private readonly flyKeys = new Set<string>();
  private ended = false;
  private stickId: number | null = null;
  private readonly stickAt = { x: 0, y: 0 };
  /** The finger looking round (or about to be a tap): where it went down, when, and whether it has moved off. */
  private look: { id: number; x0: number; y0: number; x: number; y: number; t0: number; moved: boolean; held: boolean } | null = null;

  constructor(
    private readonly canvas: HTMLCanvasElement,
    private readonly keyboard: Keyboard,
  ) {
    this.root = document.createElement('div');
    this.root.id = 'touch';
    this.root.style.cssText = 'position:fixed;inset:0;display:none;z-index:6;pointer-events:none;user-select:none;-webkit-user-select:none;-webkit-touch-callout:none;touch-action:none;font:600 13px system-ui,sans-serif;color:#f2eee4';
    this.ring = document.createElement('div');
    this.ring.style.cssText = `position:absolute;left:${B.edge}px;bottom:${B.edge}px;width:${B.stick}px;height:${B.stick}px;border-radius:50%;border:2px solid rgba(255,255,255,0.4);background:rgba(20,22,18,0.28);pointer-events:auto;touch-action:none`;
    this.knob = document.createElement('div');
    this.knob.style.cssText = 'position:absolute;left:50%;top:50%;width:64px;height:64px;margin:-32px 0 0 -32px;border-radius:50%;background:rgba(240,236,224,0.55);pointer-events:none';
    this.ring.appendChild(this.knob);
    this.root.appendChild(this.ring);
    for (const def of DEFS) {
      const el = document.createElement('div');
      el.textContent = def.label;
      el.style.cssText = `position:absolute;display:none;align-items:center;justify-content:center;text-align:center;box-sizing:border-box;border-radius:10px;border:2px solid rgba(255,255,255,0.4);background:rgba(20,22,18,0.42);pointer-events:auto;touch-action:none;text-shadow:0 1px 2px #000`;
      const b = { def, el, on: false };
      this.place(b.def, el);
      this.bind(b);
      this.buttons.push(b);
      this.root.appendChild(el);
    }
    document.body.appendChild(this.root);

    // The stick.
    this.ring.addEventListener('pointerdown', (e) => {
      if (e.pointerType === 'mouse') return;
      e.preventDefault();
      this.ring.setPointerCapture(e.pointerId);
      this.stickId = e.pointerId;
      this.moveStick(e);
    });
    this.ring.addEventListener('pointermove', (e) => e.pointerId === this.stickId && this.moveStick(e));
    const stickUp = (e: PointerEvent) => {
      if (e.pointerId !== this.stickId) return;
      this.stickId = null;
      this.stickAt.x = this.stickAt.y = 0;
      this.knob.style.transform = '';
    };
    this.ring.addEventListener('pointerup', stickUp);
    this.ring.addEventListener('pointercancel', stickUp);

    // The picture: a finger looks round; a tap, or a press held still, uses what is under it.
    canvas.style.touchAction = 'none';
    canvas.addEventListener('pointerdown', (e) => {
      if (e.pointerType === 'mouse') return;
      this.wake();
      if (this.look || this.mode === 'hidden') return;
      canvas.setPointerCapture(e.pointerId);
      this.look = { id: e.pointerId, x0: e.clientX, y0: e.clientY, x: e.clientX, y: e.clientY, t0: performance.now(), moved: false, held: false };
    });
    canvas.addEventListener('pointermove', (e) => {
      const l = this.look;
      if (!l || e.pointerId !== l.id) return;
      if (!l.moved && len2(e.clientX - l.x0, e.clientY - l.y0) > TAP_PX) {
        l.moved = true;
        // (A press that then moves was a drag all along: what it took hold of is let go.)
        if (l.held) {
          l.held = false;
          this.holding = false;
        }
      }
      if (l.moved) {
        this.lookYaw -= (e.clientX - l.x) * LOOK;
        this.lookPitch -= (e.clientY - l.y) * LOOK;
      }
      l.x = e.clientX;
      l.y = e.clientY;
    });
    const lookUp = (e: PointerEvent) => {
      const l = this.look;
      if (!l || e.pointerId !== l.id) return;
      this.look = null;
      if (l.held) this.holding = false;
      else if (!l.moved && e.type === 'pointerup' && performance.now() - l.t0 < TAP_MS) this.press = { ...this.ndc(l.x0, l.y0), hold: false };
    };
    canvas.addEventListener('pointerup', lookUp);
    canvas.addEventListener('pointercancel', lookUp);
    // (The page itself never scrolls, zooms or selects under the fingers.)
    document.addEventListener('touchmove', (e) => this.active && e.preventDefault(), { passive: false });
    document.addEventListener('gesturestart', (e) => this.active && e.preventDefault());
    window.addEventListener('blur', () => this.releaseAll());
  }

  private ndc(x: number, y: number): { x: number; y: number } {
    const r = this.canvas.getBoundingClientRect();
    return { x: ((x - r.left) / r.width) * 2 - 1, y: -(((y - r.top) / r.height) * 2 - 1) };
  }

  private wake(): void {
    if (this.active) return;
    this.active = true;
    this.root.style.display = 'block';
  }

  private place(def: Def, el: HTMLDivElement): void {
    const w = def.wide ? B.w * 2 + B.gap : B.w;
    const h = def.pedal ? B.pedalH : B.h;
    el.style.width = `${w}px`;
    el.style.height = `${h}px`;
    const step = (n: number, size: number) => n * (size + B.gap);
    if (def.at === 'right') {
      // From the bottom right corner: rows up, columns leftward from the second column (so column 1 is the outer one).
      el.style.right = `${B.edge + step(1 - def.col, B.w) - (def.wide ? 0 : 0)}px`;
      // (In the seat the pedals fill the first two rows.)
      const pedals = def.modes.includes('seat');
      el.style.bottom = `${B.edge + (pedals && def.row >= 2 ? B.pedalH + B.gap + step(def.row - 2, B.h) : step(def.row, B.h))}px`;
      if (def.wide) el.style.right = `${B.edge}px`;
    } else if (def.at === 'left') {
      el.style.left = `${B.edge + step(def.col, B.w)}px`;
      el.style.bottom = `${B.edge + B.stick + 14 + step(def.row, B.h)}px`;
    } else {
      el.style.right = `${B.edge + step(def.col, B.w)}px`;
      el.style.top = `${B.edge + def.row * (42 + B.gap)}px`;
      el.style.height = '42px';
    }
  }

  private set(b: { def: Def; el: HTMLDivElement; on: boolean }, on: boolean, value = 1): void {
    b.on = on;
    b.el.style.background = on ? 'rgba(232,224,190,0.5)' : 'rgba(20,22,18,0.42)';
    if (b.def.pad) this.pad.buttons[PAD[b.def.pad]] = on ? value : 0;
    const key = b.def.action ? KEYS[b.def.action].codes[0] : b.def.key;
    if (key) this.keyboard.inject(key, on);
  }

  private bind(b: { def: Def; el: HTMLDivElement; on: boolean }): void {
    const how = (e: PointerEvent): number => {
      if (!b.def.pedal) return 1;
      const r = b.el.getBoundingClientRect();
      return Math.min(1, Math.max(0.3, 0.3 + (0.7 * (r.bottom - e.clientY)) / (r.height * 0.8)));
    };
    b.el.addEventListener('pointerdown', (e) => {
      if (e.pointerType === 'mouse') return;
      e.preventDefault();
      b.el.setPointerCapture(e.pointerId);
      if (b.def.toggle) this.set(b, !b.on);
      else this.set(b, true, how(e));
    });
    b.el.addEventListener('pointermove', (e) => {
      if (b.def.pedal && b.on) this.set(b, true, how(e));
    });
    const up = () => {
      if (!b.def.toggle) this.set(b, false);
    };
    b.el.addEventListener('pointerup', up);
    b.el.addEventListener('pointercancel', up);
  }

  private moveStick(e: PointerEvent): void {
    const r = this.ring.getBoundingClientRect();
    let dx = e.clientX - (r.left + r.width / 2);
    let dy = e.clientY - (r.top + r.height / 2);
    const d = len2(dx, dy);
    if (d > B.travel) {
      dx *= B.travel / d;
      dy *= B.travel / d;
    }
    this.stickAt.x = dx / B.travel;
    this.stickAt.y = dy / B.travel;
    this.knob.style.transform = `translate(${dx}px, ${dy}px)`;
  }

  private releaseAll(): void {
    for (const b of this.buttons) if (b.on) this.set(b, false);
    this.stickAt.x = this.stickAt.y = 0;
    this.knob.style.transform = '';
    this.stickId = null;
    this.look = null;
    this.holding = false;
  }

  /** Each frame, before the controller is read: which set of controls is up. */
  update(mode: TouchMode, ended: boolean): void {
    if (!this.active) return;
    if (mode !== this.mode || ended !== this.ended) {
      // (What was held in the last set is let go: its buttons are gone from under the fingers.)
      for (const b of this.buttons) if (b.on && !b.def.modes.includes(mode)) this.set(b, false);
      this.mode = mode;
      this.ended = ended;
      this.root.style.display = mode === 'hidden' ? 'none' : 'block';
      for (const b of this.buttons) b.el.style.display = b.def.modes.includes(mode) && (!b.def.ended || ended) ? 'flex' : 'none';
    }
    this.pad.axes[0] = this.stickAt.x;
    this.pad.axes[1] = this.stickAt.y;
    // Flying the drone, the stick is its W A S D (its keys are its own: drone/).
    const fly = mode === 'drone';
    const keys: [string, boolean][] = [['KeyW', fly && this.stickAt.y < -0.35], ['KeyS', fly && this.stickAt.y > 0.35], ['KeyA', fly && this.stickAt.x < -0.35], ['KeyD', fly && this.stickAt.x > 0.35]];
    // (Only when one changes: a real keyboard's own W A S D are left alone.)
    for (const [code, on] of keys) {
      if (on !== this.flyKeys.has(code)) this.keyboard.inject(code, on);
      if (on) this.flyKeys.add(code);
      else this.flyKeys.delete(code);
    }
    if (fly) this.pad.axes[0] = this.pad.axes[1] = 0;
    // A finger down and still long enough: a press and hold.
    const l = this.look;
    if (l && !l.moved && !l.held && performance.now() - l.t0 > HOLD_MS) {
      l.held = true;
      this.holding = true;
      this.press = { ...this.ndc(l.x0, l.y0), hold: true };
    }
  }

  /** The look dragged since last asked (rad): yaw to the left +, pitch up +. */
  takeLook(): { yaw: number; pitch: number } {
    const out = { yaw: this.lookYaw, pitch: this.lookPitch };
    this.lookYaw = this.lookPitch = 0;
    return out;
  }

  /** A tap or press on the picture since last asked: where on the screen (-1..1 across, and up), and whether it is held. */
  takePress(): { x: number; y: number; hold: boolean } | null {
    const p = this.press;
    this.press = null;
    return p;
  }
}
