import * as THREE from 'three';
import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import type { Intent } from '../core/intents';
import type { PlanBoard, WorldState } from '../sim/world';
import { blankNote, drawGrid, drawTableOverlay, groundToSheet, marksOf, sheetToGround, type PendingLine, type PlanBoardView, type PlanButton, type TruckPose } from '../view/planBoardView';
import { mostOf, stepOf } from '../sim/planBoard';
import { measureWords } from '../sim/routeMeasure';
import { len2 } from '../core/math';
import { REGION } from '../world/region';
import { MapDetail, type WorldRect } from '../view/mapDetail';

const Z = () => CONFIG.mapTable.zoom;

/**
 * THE PLAN BOARD IN YOUR HANDS (docs/PLAN_BOARD_PLAN.md PB1; the rules are sim/planBoard.ts, the
 * sheet view/planBoardView.ts).
 *
 * `PlanPen` is the drawing itself, the same whichever hand holds the pen: a line is begun, points
 * are added as the pen moves (each `step` m of ground from the last), and they go to the host a
 * few at a time (intent `planDraw`, every `send` s), the line numbered by the drawer so it can be
 * drawn at once (`pending`) before the host's copy comes back.
 *
 * VR (`PlanPen.vr`): the controller's tip on the sheet, or its pointer on it within `ray` m, and the
 * trigger held draws; the trigger on a button at the sheet's foot presses it.
 *
 * Desktop (`PlanDesk`): the sheet looked at and clicked, you lean over it: it fills the screen and
 * the mouse (or a finger) draws on it. Shift held as a line begins makes it straight, its length in
 * metres shown: a cable's run. 1 to 4 the pens, Z undo, Esc (or the board's key) to stand up again.
 */
const P = CONFIG.plan;

type Send = (control: string, value: number, extra?: Partial<Intent>) => void;

export class PlanPen {
  /** The pen chosen (0..3). */
  pen = 0;
  /** The line being drawn, shown at once. */
  pending: PendingLine | null = null;
  private n = 0;
  private unsent: number[] = [];
  private sinceSend = 0;
  /** A straight line: from where it began. */
  private from: [number, number] | null = null;
  /** Kept a moment after it ends, until the host's copy has it. */
  private keepUntil = 0;

  constructor(
    private readonly me: () => EntityId,
    private readonly send: Send,
  ) {}

  /** The board's own spacing and most points (the map table's are its map's: sim/planBoard.ts `stepOf`). */
  private step: number = P.step;
  private most: number = P.most;
  /** Counts the presses of each map table's NEXT LINE, by board (its view moves its choice on each). */
  readonly nexts = new Map<string, number>();

  begin(board: string, x: number, z: number, straight = false, b?: PlanBoard): void {
    this.end();
    this.step = b ? stepOf(b) : P.step;
    this.most = b ? mostOf(b) : P.most;
    this.n++;
    this.pending = { board, id: `${this.me()}#${this.n}`, pen: this.pen, pts: [x, z] };
    this.from = straight ? [x, z] : null;
    this.unsent = straight ? [] : [x, z];
    this.sinceSend = P.send;
  }

  /** The pen moved to (x, z) on the ground, still down. */
  move(x: number, z: number): void {
    const p = this.pending;
    if (!p) return;
    if (this.from) {
      p.pts = [this.from[0], this.from[1], x, z];
      return;
    }
    const n = p.pts.length;
    if (len2(x - p.pts[n - 2], z - p.pts[n - 1]) < this.step) return;
    if (n >= this.most * 2) return;
    p.pts = [...p.pts, x, z];
    this.unsent.push(x, z);
  }

  /** The pen lifted. */
  end(): void {
    const p = this.pending;
    if (!p) return;
    if (this.from) {
      if (p.pts.length >= 4) this.send('planLine', p.pen, { ref: p.board, args: [this.n, ...p.pts] });
      this.from = null;
    } else this.flush(p);
    this.keepUntil = performance.now() / 1000 + 1.5;
    this.drawing = false;
  }

  /** True between `begin` and `end`. */
  drawing = false;

  /** Each frame: sends what is due; lets go of the drawn line once the host has it. */
  update(dt: number, s: WorldState): void {
    const p = this.pending;
    if (!p) return;
    if (this.drawing) {
      this.sinceSend += dt;
      if (this.sinceSend >= P.send) this.flush(p);
      return;
    }
    const there = s.plans?.[p.board]?.lines.find((l) => l.id === p.id);
    if ((there && there.pts.length >= (this.from ? 4 : p.pts.length)) || performance.now() / 1000 > this.keepUntil) this.pending = null;
  }

  private flush(p: PendingLine): void {
    this.sinceSend = 0;
    if (!this.unsent.length) return;
    this.send('planDraw', p.pen, { ref: p.board, args: [this.n, ...this.unsent] });
    this.unsent = [];
  }

  /** The length (m on the ground) of the line being drawn, if it is straight. */
  get straightLength(): number | null {
    const p = this.pending;
    if (!p || !this.from || p.pts.length < 4) return null;
    return len2(p.pts[2] - p.pts[0], p.pts[3] - p.pts[1]);
  }

  /** A button pressed on a board. */
  press(b: PlanBoard, button: PlanButton): void {
    if (button.startsWith('pen')) this.pen = Number(button.slice(3));
    else if (button === 'undo') this.send('planUndo', 0, { ref: b.id });
    else if (button === 'clear') this.send('planClear', 0, { ref: b.id });
    else if (button === 'next') this.nexts.set(b.id, (this.nexts.get(b.id) ?? 0) + 1);
    else if (button === 'roll') this.send('planRoll', 0, { ref: b.id });
  }

  /**
   * VR: each hand's tip and pointer against the boards. Returns the hands that are on a board (their
   * trigger is the board's this frame) and where the pen hovers, for the ring on the sheet.
   */
  vr(
    view: PlanBoardView,
    s: WorldState,
    hands: { hand: 'left' | 'right'; tracked: boolean; tip: THREE.Vector3; ray: THREE.Ray | null; triggerDown: boolean; triggerPressed: boolean }[],
  ): { used: Set<'left' | 'right'>; hover: { board: string; x: number; z: number } | null } {
    const used = new Set<'left' | 'right'>();
    let hover: { board: string; x: number; z: number } | null = null;
    let drew = false;
    for (const h of hands) {
      if (!h.tracked) continue;
      const hit = view.near(h.tip, P.touch) ?? (h.ray ? view.hit(h.ray, P.ray) : null);
      // (Still drawing with this hand: the line goes on while the trigger is held, even off the photo for a moment.)
      if (this.drawHand === h.hand && this.drawing) {
        used.add(h.hand);
        if (!h.triggerDown) {
          this.end();
          this.drawHand = null;
        } else if (hit?.ground && hit.board === this.pending?.board) this.move(...hit.ground);
        if (hit) hover = { board: hit.board, x: hit.x, z: hit.z };
        drew = true;
        continue;
      }
      if (!hit) continue;
      used.add(h.hand);
      if (!hover) hover = { board: hit.board, x: hit.x, z: hit.z };
      const b = s.plans?.[hit.board];
      if (!b || !h.triggerPressed || drew) continue;
      if (hit.button) this.press(b, hit.button);
      else if (hit.ground) {
        this.begin(b.id, hit.ground[0], hit.ground[1], false, b);
        this.drawing = true;
        this.drawHand = h.hand;
        drew = true;
      }
    }
    return { used, hover };
  }
  private drawHand: 'left' | 'right' | null = null;
}

/**
 * The desktop's lean over the board: a square sheet as big as the window allows, the photo, the
 * grid, the lines and the live marks drawn into it each frame, the buttons beside it.
 */
export class PlanDesk {
  private readonly root: HTMLDivElement;
  private readonly canvas: HTMLCanvasElement;
  private readonly g: CanvasRenderingContext2D;
  private readonly note: HTMLDivElement;
  private readonly penButtons: HTMLButtonElement[] = [];
  private readonly rollButton: HTMLButtonElement;
  private readonly nextButton: HTMLButtonElement;
  private readonly title: HTMLDivElement;
  /** The map table's chosen line, measured (the same as on its card). */
  private readonly measure: HTMLDivElement;
  /** The board leant over, or null: shut. */
  board: string | null = null;
  private down = false;
  /** The pointer's place on the sheet (0..1 across), for the straight line's length label. */
  private at: [number, number] | null = null;
  private measureKey = '';
  /** Shut by the player this frame (the app gives the mouse back to the view). */
  closed = false;
  /**
   * The zoom and pan (change set 288): `zoom` times the whole sheet, looking at the sheet's point
   * (`cx`, `cy`: 0..1 across and down). The wheel or + and - zoom about the pointer; the right or
   * middle button dragged, the arrow keys, or two fingers pan; 0 shows the whole sheet again.
   */
  private zoom = 1;
  private cx = 0.5;
  private cy = 0.5;
  /** The part in view printed again from the ground (the map table only). */
  private readonly detail = new MapDetail();
  /** Pointers down for panning (by id: where each is on the screen), and the pan's start. */
  private readonly panners = new Map<number, [number, number]>();
  private pinch: { gap: number; mid: [number, number] } | null = null;
  private readonly zoomLabel: HTMLSpanElement;
  /** The pointer drawing, and where it last was on the screen. */
  private drawId = -1;
  private drawAt: [number, number] | null = null;

  constructor(
    private readonly pen: PlanPen,
    private readonly view: PlanBoardView,
    private readonly renderer: THREE.WebGLRenderer,
    private readonly ctx: () => { s: WorldState; me: EntityId; truckPose: TruckPose; colour: (id: EntityId) => number; key: string },
  ) {
    this.root = document.createElement('div');
    this.root.id = 'planDesk';
    this.root.style.cssText = 'position:fixed;inset:0;display:none;z-index:22;background:rgba(10,12,9,0.72);font:14px system-ui,sans-serif;color:#e8ead8;align-items:center;justify-content:center;gap:14px;flex-wrap:wrap;touch-action:none';
    this.canvas = document.createElement('canvas');
    this.canvas.style.cssText = 'background:#e9e2cd;border-radius:6px;box-shadow:0 8px 30px rgba(0,0,0,0.6);cursor:crosshair;touch-action:none';
    this.g = this.canvas.getContext('2d')!;
    const side = document.createElement('div');
    side.style.cssText = 'display:flex;flex-direction:column;gap:8px;min-width:150px;max-width:280px';
    const title = document.createElement('div');
    title.style.cssText = 'font-weight:800;letter-spacing:1px';
    title.textContent = 'THE PLAN BOARD';
    this.title = title;
    side.appendChild(title);
    const pens = document.createElement('div');
    pens.style.cssText = 'display:flex;gap:6px';
    P.pens.forEach((c, k) => {
      const b = button('', () => (this.pen.pen = k));
      b.style.cssText += `;width:34px;height:34px;padding:0;background:#${c.toString(16).padStart(6, '0')}`;
      b.title = `Pen ${k + 1} (key ${k + 1})`;
      this.penButtons.push(b);
      pens.appendChild(b);
    });
    side.appendChild(pens);
    const act = (label: string, what: PlanButton) => side.appendChild(button(label, () => this.act(what)));
    act('Undo my last line  (Z)', 'undo');
    act('Clear the sheet', 'clear');
    const zoomRow = document.createElement('div');
    zoomRow.style.cssText = 'display:flex;gap:6px;align-items:center';
    const zb = (label: string, title: string, on: () => void): HTMLButtonElement => {
      const b = button(label, on);
      b.style.cssText += ';min-width:38px;text-align:center;font-weight:700';
      b.title = title;
      return b;
    };
    this.zoomLabel = document.createElement('span');
    this.zoomLabel.style.cssText = 'color:#b9b39c;font-size:12.5px;min-width:34px';
    zoomRow.append(zb('+', 'Zoom in (+, or the mouse wheel)', () => this.zoomBy(Z().step)), zb('\u2212', 'Zoom out (-)', () => this.zoomBy(1 / Z().step)), zb('Whole map', 'The whole sheet again (0)', () => this.zoomTo(1, 0.5, 0.5)), this.zoomLabel);
    side.appendChild(zoomRow);
    this.rollButton = button('Roll it up', () => {
      this.act('roll');
      this.close();
    });
    side.appendChild(this.rollButton);
    this.nextButton = button('Measure the next line  (N)', () => this.act('next'));
    side.appendChild(this.nextButton);
    side.appendChild(button('Done  (Esc)', () => this.close()));
    this.note = document.createElement('div');
    this.note.style.cssText = 'color:#b9b39c;font-size:12.5px;line-height:1.4';
    side.appendChild(this.note);
    this.measure = document.createElement('div');
    this.measure.style.cssText = 'font-size:12.5px;line-height:1.35;background:rgba(239,232,211,0.95);color:#2a2f3a;border-radius:6px;padding:8px 9px;display:none';
    side.appendChild(this.measure);
    this.root.append(this.canvas, side);
    document.body.appendChild(this.root);

    const ground = (e: PointerEvent): [number, number] | null => {
      const b = this.boardNow();
      if (!b) return null;
      const r = this.canvas.getBoundingClientRect();
      const su = (e.clientX - r.left) / r.width;
      const sv = (e.clientY - r.top) / r.height;
      this.at = [su, sv];
      if (su < 0 || su > 1 || sv < 0 || sv > 1) return null;
      const [u, v] = this.onSheet(su, sv);
      return sheetToGround(b, (u - 0.5) * P.size, (v - 0.5) * P.size);
    };
    this.canvas.addEventListener('pointerdown', (e) => {
      // The right or middle button pans; so does a second finger (with a pinch to zoom), which stops the line.
      const second = e.pointerType === 'touch' && this.panners.size + (this.down ? 1 : 0) >= 1;
      if (e.button === 1 || e.button === 2 || second || this.panners.size > 0) {
        e.preventDefault();
        this.canvas.setPointerCapture(e.pointerId);
        if (second && this.down) {
          // (The first finger was drawing: it becomes a panning finger too.)
          this.down = false;
          this.pen.end();
          if (this.drawAt) this.panners.set(this.drawId, this.drawAt);
        }
        this.panners.set(e.pointerId, [e.clientX, e.clientY]);
        this.pinch = null;
        return;
      }
      const p = ground(e);
      if (!p || !this.board) return;
      [this.drawId, this.drawAt] = [e.pointerId, [e.clientX, e.clientY]];
      e.preventDefault();
      this.canvas.setPointerCapture(e.pointerId);
      this.down = true;
      this.pen.begin(this.board, p[0], p[1], e.shiftKey, this.boardNow() ?? undefined);
      this.pen.drawing = true;
    });
    this.canvas.addEventListener('pointermove', (e) => {
      if (this.panners.has(e.pointerId)) {
        this.panners.set(e.pointerId, [e.clientX, e.clientY]);
        this.panMove();
        return;
      }
      if (e.pointerId === this.drawId) this.drawAt = [e.clientX, e.clientY];
      const p = ground(e);
      if (this.down && p) this.pen.move(p[0], p[1]);
    });
    const up = (e: PointerEvent) => {
      if (this.panners.delete(e.pointerId) || this.panners.size > 0) {
        this.pinch = null;
        return;
      }
      if (!this.down) return;
      this.down = false;
      this.pen.end();
    };
    this.canvas.addEventListener('pointerup', up);
    this.canvas.addEventListener('pointercancel', up);
    this.canvas.addEventListener('pointerleave', () => (this.at = null));
    this.canvas.addEventListener('contextmenu', (e) => e.preventDefault());
    this.canvas.addEventListener(
      'wheel',
      (e) => {
        e.preventDefault();
        const r = this.canvas.getBoundingClientRect();
        // (A trackpad's pinch comes as a wheel with Ctrl: finer steps.)
        const notches = Math.max(-4, Math.min(4, -e.deltaY / (e.deltaMode === 1 ? 3 : 100)));
        this.zoomBy(Math.pow(Z().step, notches), (e.clientX - r.left) / r.width, (e.clientY - r.top) / r.height);
      },
      { passive: false },
    );
    // While it is open every key is the board's (as the key panel: app/keyMapPanel.ts).
    window.addEventListener(
      'keydown',
      (e) => {
        if (!this.board) return;
        e.preventDefault();
        e.stopImmediatePropagation();
        if (e.repeat && !/^(Arrow|Equal|Minus|Numpad(Add|Subtract))/.test(e.code)) return;
        if (e.code === 'Escape' || e.code === this.ctx().key) this.close();
        else if (/^Digit[1-4]$/.test(e.code)) this.pen.pen = Number(e.code.slice(5)) - 1;
        else if (e.code === 'KeyZ') this.act('undo');
        else if (e.code === 'KeyN' && this.boardNow()?.table) this.act('next');
        else if (e.code === 'Equal' || e.code === 'NumpadAdd') this.zoomBy(Z().step);
        else if (e.code === 'Minus' || e.code === 'NumpadSubtract') this.zoomBy(1 / Z().step);
        else if (e.code === 'Digit0' || e.code === 'Numpad0' || e.code === 'Home') this.zoomTo(1, 0.5, 0.5);
        else if (e.code.startsWith('Arrow')) {
          const d = 0.25 / this.zoom;
          const [dx, dy] = { ArrowLeft: [-d, 0], ArrowRight: [d, 0], ArrowUp: [0, -d], ArrowDown: [0, d] }[e.code] ?? [0, 0];
          this.zoomTo(this.zoom, this.cx + dx, this.cy + dy);
        }
      },
      { capture: true },
    );
  }

  get open(): boolean {
    return this.board !== null;
  }

  private boardNow(): PlanBoard | null {
    const b = this.board ? this.ctx().s.plans?.[this.board] : null;
    return b && !b.rolled ? b : null;
  }

  private act(what: PlanButton): void {
    const b = this.boardNow();
    if (b) this.pen.press(b, what);
  }

  /** A point on the canvas (0..1 across and down) as a point on the sheet (0..1), through the zoom. */
  private onSheet(su: number, sv: number): [number, number] {
    return [this.cx + (su - 0.5) / this.zoom, this.cy + (sv - 0.5) / this.zoom];
  }

  /** Zoom and look at (`cx`, `cy`), kept on the sheet. */
  private zoomTo(zoom: number, cx: number, cy: number): void {
    this.zoom = Math.max(1, Math.min(Z().most, zoom));
    const half = 0.5 / this.zoom;
    this.cx = Math.max(half, Math.min(1 - half, cx));
    this.cy = Math.max(half, Math.min(1 - half, cy));
  }

  /** Zoom by `k`, keeping the sheet's point under (`su`, `sv`) on the canvas (its middle by default) where it is. */
  private zoomBy(k: number, su = 0.5, sv = 0.5): void {
    const [u, v] = this.onSheet(su, sv);
    const z = Math.max(1, Math.min(Z().most, this.zoom * k));
    this.zoomTo(z, u - (su - 0.5) / z, v - (sv - 0.5) / z);
  }

  /**
   * Past `zoom.from` on the map table: the part in view printed again from the ground (view/mapDetail.ts),
   * laid over the printed sheet within the field, with the grid drawn again over it.
   */
  private printDetail(b: PlanBoard, W: number, toPx: (x: number, z: number) => [number, number], g: CanvasRenderingContext2D): void {
    const R = REGION;
    const half = 0.5 / this.zoom;
    const [ax, az] = sheetToGround(b, (this.cx - half - 0.5) * P.size, (this.cy - half - 0.5) * P.size);
    const [bx, bz] = sheetToGround(b, (this.cx + half - 0.5) * P.size, (this.cy + half - 0.5) * P.size);
    const rect: WorldRect = [Math.max(-R.sizeX / 2, ax), Math.max(-R.sizeZ / 2, az), Math.min(R.sizeX / 2, bx), Math.min(R.sizeZ / 2, bz)];
    if (rect[2] <= rect[0] || rect[3] <= rect[1]) return;
    // (As many pixels across as it covers of the canvas, at most `zoom.pixels`, in steps of 32 so a pan does not change it.)
    const share = (rect[2] - rect[0]) / (bx - ax);
    const pixels = Math.min(Z().pixels, Math.max(64, Math.round((W * share) / 32) * 32));
    this.detail.want(rect, pixels);
    this.detail.step();
    const at = (x: number, z: number) => toPx(...groundToSheet(b, x, z));
    this.detail.draw(g, at);
    // The grid again: kilometre squares, and hundred-metre ones once they are far enough apart to read.
    const perScreenPx = (bx - ax) / W;
    const steps = [R.sizeX > 1500 ? 1000 : 100];
    if (steps[0] > 100 && 100 / perScreenPx > 60) steps.push(100);
    g.save();
    for (const step of steps) {
      g.strokeStyle = step === steps[0] ? 'rgba(42,47,58,0.4)' : 'rgba(42,47,58,0.16)';
      g.lineWidth = 1.2 / this.zoom;
      g.beginPath();
      for (let x = -R.sizeX / 2; x <= R.sizeX / 2 + 1; x += step) {
        if (x < rect[0] || x > rect[2]) continue;
        g.moveTo(...at(x, rect[1]));
        g.lineTo(...at(x, rect[3]));
      }
      for (let z = R.sizeZ / 2; z >= -R.sizeZ / 2 - 1; z -= step) {
        if (z < rect[1] || z > rect[3]) continue;
        g.moveTo(...at(rect[0], z));
        g.lineTo(...at(rect[2], z));
      }
      g.stroke();
    }
    g.restore();
  }

  /** A scale bar in the canvas's corner for the zoom (the printed one is the whole sheet's). */
  private scaleBar(g: CanvasRenderingContext2D, W: number, b: PlanBoard): void {
    const perPx = b.span / (W * this.zoom);
    const want = perPx * W * 0.22;
    const nice = [1, 2, 5].flatMap((k) => [1, 10, 100, 1000].map((p) => k * p)).filter((m) => m <= want).pop() ?? 1;
    const len = nice / perPx;
    const x = W * 0.04;
    const y = W - W * 0.045;
    g.save();
    g.fillStyle = 'rgba(244,240,224,0.88)';
    g.fillRect(x - W * 0.012, y - W * 0.04, len + W * 0.09, W * 0.055);
    g.strokeStyle = '#2a2f3a';
    g.lineWidth = Math.max(2, W / 400);
    g.beginPath();
    g.moveTo(x, y - W * 0.012);
    g.lineTo(x, y);
    g.lineTo(x + len, y);
    g.lineTo(x + len, y - W * 0.012);
    g.stroke();
    g.fillStyle = '#2a2f3a';
    g.font = `bold ${Math.round(W / 45)}px sans-serif`;
    g.textAlign = 'left';
    g.textBaseline = 'bottom';
    g.fillText(nice >= 1000 ? `${nice / 1000} km` : `${nice} m`, x + len + W * 0.012, y + W * 0.004);
    g.restore();
  }

  /** The panning pointers moved: one drags the sheet; two drag and pinch. */
  private panMove(): void {
    const pts = [...this.panners.values()];
    const r = this.canvas.getBoundingClientRect();
    if (!pts.length || r.width <= 0) return;
    const mid: [number, number] = [pts.reduce((a, p) => a + p[0], 0) / pts.length, pts.reduce((a, p) => a + p[1], 0) / pts.length];
    const gap = pts.length > 1 ? len2(pts[0][0] - pts[1][0], pts[0][1] - pts[1][1]) : 0;
    if (this.pinch) {
      if (gap > 0 && this.pinch.gap > 0) this.zoomBy(gap / this.pinch.gap, (mid[0] - r.left) / r.width, (mid[1] - r.top) / r.height);
      this.zoomTo(this.zoom, this.cx - (mid[0] - this.pinch.mid[0]) / r.width / this.zoom, this.cy - (mid[1] - this.pinch.mid[1]) / r.height / this.zoom);
    }
    this.pinch = { gap, mid };
  }

  show(board: string): void {
    if (board !== this.board) this.zoomTo(1, 0.5, 0.5);
    this.board = board;
    this.root.style.display = 'flex';
    try {
      document.exitPointerLock?.();
    } catch {
      /* none */
    }
  }

  close(): void {
    if (!this.board) return;
    if (this.down) {
      this.down = false;
      this.pen.end();
    }
    this.board = null;
    this.root.style.display = 'none';
    this.closed = true;
  }

  /** Each frame while open: the sheet drawn again (cheap: a 2D picture). Shuts itself if the board has gone. */
  update(): void {
    if (!this.board) return;
    const b = this.boardNow();
    if (!b) {
      this.close();
      return;
    }
    const c = this.ctx();
    const want = Math.floor(Math.min(window.innerWidth - (b.table ? 320 : 260), window.innerHeight - 40, 1100));
    const side = Math.max(240, want);
    const dpr = Math.min(2, window.devicePixelRatio || 1);
    if (this.canvas.width !== Math.round(side * dpr)) {
      this.canvas.width = this.canvas.height = Math.round(side * dpr);
      this.canvas.style.width = this.canvas.style.height = `${side}px`;
    }
    const W = this.canvas.width;
    const g = this.g;
    const px = W / P.size; // pixels a metre of sheet
    g.fillStyle = '#e9e2cd';
    g.fillRect(0, 0, W, W);
    const zm = this.zoom;
    // (Everything on the sheet is drawn through the zoom: the sheet's own pixels, scaled and moved.)
    g.save();
    g.setTransform(zm, 0, 0, zm, W * (0.5 - this.cx * zm), W * (0.5 - this.cy * zm));
    const toPx = (x: number, z: number): [number, number] => [(x / P.size + 0.5) * W, (z / P.size + 0.5) * W];
    const img = this.view.photoImage(b.id, this.renderer);
    if (img) g.drawImage(img, 0, 0, W, W);
    if (b.table) {
      if (zm >= Z().from) this.printDetail(b, W, toPx, g);
      else this.detail.clear();
      drawTableOverlay(g, W, b, c.s, this.view.measuredOf(b.id), zm);
    } else {
      drawGrid(g, 0, 0, W, b.span);
      if (!b.shot) blankNote(g, 0, 0, W);
    }
    // The live marks.
    const m = marksOf(b, c.s, c.truckPose);
    for (const t of m.trucks) {
      poly(g, t.body.map(([x, z]) => toPx(x, z)), 'rgba(43,43,38,0.85)');
      poly(g, t.nose.map(([x, z]) => toPx(x, z)), '#f4f0e0');
    }
    for (const p of m.players) {
      const [x, y] = toPx(...p.at);
      g.fillStyle = '#111';
      g.beginPath();
      g.arc(x, y, (0.011 * px) / zm, 0, Math.PI * 2);
      g.fill();
      g.fillStyle = `#${c.colour(p.id).toString(16).padStart(6, '0')}`;
      g.beginPath();
      g.arc(x, y, (0.008 * px) / zm, 0, Math.PI * 2);
      g.fill();
    }
    // The lines (the host's, and yours as you draw it).
    g.lineCap = g.lineJoin = 'round';
    g.lineWidth = Math.max(2, P.width * px) / zm;
    const pend = this.pen.pending?.board === b.id ? this.pen.pending : null;
    const stroke = (pts: number[], scale: number, pen: number) => {
      g.strokeStyle = `#${(P.pens[pen] ?? P.pens[0]).toString(16).padStart(6, '0')}`;
      g.beginPath();
      for (let i = 0; i + 1 < pts.length; i += 2) {
        const [x, y] = toPx(...groundToSheet(b, pts[i] * scale, pts[i + 1] * scale));
        if (i === 0) g.moveTo(x, y);
        else g.lineTo(x, y);
      }
      if (pts.length === 2) g.lineTo(...(toPx(...groundToSheet(b, pts[0] * scale + 0.01, pts[1] * scale)) as [number, number]));
      g.stroke();
    };
    for (const l of b.lines) if (!pend || l.id !== pend.id || l.pts.length >= pend.pts.length) stroke(l.pts, 0.01, l.pen);
    if (pend && !b.lines.some((l) => l.id === pend.id && l.pts.length >= pend.pts.length)) stroke(pend.pts, 1, pend.pen);
    g.restore();
    if (zm > 1) this.scaleBar(g, W, b);
    this.zoomLabel.textContent = zm > 1.01 ? `\u00d7${zm < 10 ? zm.toFixed(1) : Math.round(zm)}` : '';
    // A straight line's length, by the pen.
    const len = this.pen.straightLength;
    if (len !== null && this.at) {
      const [u, v] = this.at;
      const text = `${len.toFixed(1)} m`;
      g.font = `bold ${Math.round(W / 40)}px sans-serif`;
      g.textAlign = 'left';
      g.textBaseline = 'bottom';
      const tw = g.measureText(text).width;
      g.fillStyle = 'rgba(244,240,224,0.92)';
      g.fillRect(u * W + 12, v * W - W / 28 - 8, tw + 12, W / 28 + 6);
      g.fillStyle = '#111';
      g.fillText(text, u * W + 18, v * W - 6);
    }
    this.penButtons.forEach((el, k) => (el.style.outline = k === this.pen.pen ? '3px solid #f2d36b' : 'none'));
    const mine = b.owner === c.me;
    this.rollButton.style.display = mine ? '' : 'none';
    this.rollButton.textContent = b.table ? 'Roll your map up' : 'Roll it up';
    this.nextButton.style.display = b.table ? '' : 'none';
    const whose = b.table && b.owner ? (mine ? 'YOUR MAP' : `${(c.s.players[b.owner]?.name ?? 'SOMEONE').toUpperCase()}'S MAP`) : null;
    this.title.textContent = whose ?? (b.table ? 'THE MAP TABLE' : 'THE PLAN BOARD');
    if (b.table) {
      this.note.textContent = `The whole map, north at the top. Everyone at ${whose ? 'it' : 'the table'} draws on it. Rumours are the numbered rings and wedges. The newest line is measured, graded for each truck: draw a way and lift the pen. Wheel or + and -: zoom (closer in it is printed again from the ground). Right drag or arrows: move about. 0: the whole map.`;
      const m = this.view.measuredOf(b.id);
      const key = m ? `${m.line.id}:${m.line.pts.length}` : '';
      if (key !== this.measureKey) {
        this.measureKey = key;
        this.measure.style.display = m ? '' : 'none';
        if (m) {
          const colour: Record<string, string> = { easy: '#2e7d32', fair: '#7c8f1e', hard: '#c77700', 'very hard': '#c0392b', extreme: '#6d1b1b' };
          const by = c.s.players[m.line.by]?.name ?? 'someone';
          this.measure.innerHTML = `<b>${esc(by)}'s line</b><br>${measureWords(m.m).map(esc).join('<br>')}<table style="margin-top:5px;border-collapse:collapse;width:100%">${m.m.grades.map((k) => `<tr><td style="padding:1px 4px 1px 0">${esc(k.name.replace(/^\S+ /, ''))}</td><td style="color:${colour[k.rating] ?? '#333'};font-weight:700;padding:1px 4px">${k.rating}</td><td style="color:#6b604a;font-size:11.5px">${esc(k.why)}</td></tr>`).join('')}</table>`;
        }
      }
    } else {
      this.measure.style.display = 'none';
      this.note.textContent = `${Math.round(b.span)} m across, north at the top.${b.shot ? '' : ' No photo yet: fly the drone over the site, camera straight down, and take one.'} Draw with the mouse (or a finger). Hold Shift as you start for a straight line, with its length. 1 to 4: the pens. Wheel or + and -: zoom; right drag or arrows: move about; 0: the whole board.`;
    }
  }
}

function esc(t: string): string {
  return t.replace(/[&<>"]/g, (ch) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[ch] ?? ch);
}

function poly(g: CanvasRenderingContext2D, pts: [number, number][], fill: string): void {
  g.fillStyle = fill;
  g.beginPath();
  pts.forEach(([x, y], i) => (i ? g.lineTo(x, y) : g.moveTo(x, y)));
  g.closePath();
  g.fill();
}

function button(label: string, on: () => void): HTMLButtonElement {
  const b = document.createElement('button');
  b.textContent = label;
  b.style.cssText = 'padding:7px 10px;border-radius:7px;border:1px solid rgba(207,230,176,0.45);background:rgba(255,255,255,0.08);color:#e8ead8;font:13px system-ui,sans-serif;cursor:pointer;text-align:left';
  b.addEventListener('click', (e) => {
    e.preventDefault();
    on();
  });
  return b;
}
