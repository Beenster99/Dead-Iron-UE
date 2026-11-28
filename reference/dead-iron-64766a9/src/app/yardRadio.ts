import * as THREE from 'three';
import { CONFIG } from '../config';
import { classOf } from '../sim/severity';
import { SPECS } from '../sim/specs';

/**
 * CALLING THE YARD (owner, 17 Nov 2026: "some kind of menu system ... where the player can
 * teleport back to the home base, where they can spawn in another vehicle ... I got stuck").
 *
 * Not a screen over the game but a card you call up, as a driver radios the yard: a small
 * painted card of what the yard can do for you.
 *
 *   VR       press Y (docs/CONTROLS_PLAN.md): the card stands in the air in front of you until
 *            Y again. Touch a line with your right hand (push into it), or on foot point at it
 *            and pull the right trigger (in the seat the trigger is a pedal, so only the touch).
 *            (The left wrist raised to the face opened it too, until the owner asked it not to.)
 *   desktop  N opens and shuts it. The number keys pick a line; or roll the wheel to a line and
 *            click (or Enter). Q or Escape shuts it.
 *   controller  Menu (Start) opens and shuts it; the D-pad moves, A picks, B shuts.
 *
 * What it offers: back to the yard (as the long hold of Backspace does), and a truck of any kind
 * sent out to you (sim/simulation.ts `callTruck`, CONFIG.call), to pull yours out with her winch;
 * and the scout's report on a truck in trouble (run 2, P6: sim/severity.ts): which class of job
 * she is, for the board to tell the others what to bring.
 * This class only draws the card and reads the hands and keys; the app does what is picked.
 */
export type YardChoice =
  | { kind: 'home' }
  | { kind: 'bench' }
  | { kind: 'call'; truck: string }
  | { kind: 'sendBack'; id: string }
  | { kind: 'report'; id: string; cls: number }
  | { kind: 'hint' }
  | { kind: 'listen' }
  | { kind: 'tip'; id: string }
  | { kind: 'plan' }
  | { kind: 'packUp'; truck: string }
  | { kind: 'help' }
  | { kind: 'setting'; id: string }
  | { kind: 'debug'; id: string };

/**
 * A line of the settings or debug pages, filled in by the app each frame (so it shows the
 * setting as it is now): picking it sends `{ kind: 'setting' | 'debug', id }` back, and the
 * card stays open unless `shut` (a debug line that takes you somewhere).
 */
export interface MenuLine {
  id: string;
  text: string;
  note?: string;
  shut?: boolean;
}

/** A truck in trouble, as the card lists her for a report (run 2, P6): the app fills these in. */
export interface YardJob {
  id: string;
  name: string;
  /** The class reported (0: none yet). */
  report: number;
  /** Whether a report may still be made (she lies where she was found). */
  open: boolean;
  /** (W3) How hard she is to reach, or to get home once reported (sim/access.ts `accessLine`). */
  access?: string;
}

interface Line {
  text: string;
  note?: string;
  pick: YardChoice | 'yard' | 'settings' | 'debug' | 'trucks' | 'goBack' | 'jobs' | 'weather' | 'tips' | 'back' | 'close' | 'stay' | { job: string };
  /** A kind of truck whose picture goes at the line's left (`YardRadio.thumbs`). */
  thumb?: string;
  /** A pick that leaves the card open (a setting changed, seen changed). */
  stay?: boolean;
}

/** The card's size in VR (m, wide and high) and on desktop. */
const SIZE = { vr: [0.2, 0.17], desk: [0.5, 0.42] } as const;

export class YardRadio {
  readonly mesh: THREE.Mesh;
  private readonly canvas = document.createElement('canvas');
  private readonly texture: THREE.CanvasTexture;
  private page: 'main' | 'yard' | 'settings' | 'debug' | 'trucks' | 'goBack' | 'jobs' | 'classes' | 'weather' | 'tips' = 'main';
  /** Each kind's picture (the shop board's, made by App.shopThumb), for the truck lists. */
  thumbs: Record<string, HTMLCanvasElement> = {};
  /** The trucks the yard has sent out, and why one cannot go back now (null: she can), set by the app each frame (sim/shop.ts `cannotSendBack`). */
  called: { id: string; kind: string; why: string | null; refund: boolean }[] = [];
  /** The settings and debug pages' lines (set by the app each frame: App.menuLines). */
  settings: MenuLine[] = [];
  debug: MenuLine[] = [];
  /** VR: opened by the Y button (not the wrist), stood in the air where it opened (world). */
  private vrButton = false;
  private readonly vrAt = new THREE.Vector3();
  /** The job being reported on (the 'classes' page). */
  private job: string | null = null;
  /** The trucks in trouble in this game, for the scout's report (set by the app each frame). */
  jobs: YardJob[] = [];
  /**
   * The forecast (run 3, W1; sim/weather.ts `forecast`), set by the app each frame: each
   * spell's line ("14:00 heavy rain") and a note; `summary` for the first page. Empty: none.
   */
  forecast: { text: string; note: string }[] = [];
  summary = '';
  /**
   * THE RADIO (change set 275; sim/rumours.ts): on a real place, word of wrecks lying out. `radioOn`:
   * this place has them; `radioNote`: whether you can listen here, and how many tips are out; `tips`:
   * what has been heard, set by the app each frame.
   */
  radioOn = false;
  radioNote = '';
  tips: { id: string; title: string; found: boolean }[] = [];
  /** Your plan board is rolled out (the line rolls it up then): set by the app each frame. */
  planOut = false;
  /** The truck beside you that carries kit, and how many of her pieces out would come home or stay (K2 pack up; set by the app each frame). */
  packUp: { truck: string; name: string; home: number; stay: number } | null = null;
  private hover = 0;
  private drawn = '';
  /** Open on desktop (toggled), or in VR (by the Y button). */
  private deskOpen = false;
  private vrOpen = false;
  /** The right hand was in front of the card's face last frame (a push through it picks). */
  private wasInFront = false;

  constructor() {
    this.canvas.width = 512;
    this.canvas.height = 436;
    this.texture = new THREE.CanvasTexture(this.canvas);
    this.texture.colorSpace = THREE.SRGBColorSpace;
    this.mesh = new THREE.Mesh(new THREE.PlaneGeometry(1, 1), new THREE.MeshBasicMaterial({ map: this.texture, transparent: true, depthTest: false, depthWrite: false, fog: false, toneMapped: false }));
    this.mesh.renderOrder = 25;
    this.mesh.visible = false;
    this.mesh.userData.noInk = true;
    this.mesh.name = 'yardRadio';
  }

  get open(): boolean {
    return this.deskOpen || this.vrOpen;
  }

  private lines(): Line[] {
    if (this.page === 'main')
      return [
        { text: 'Ask the old mechanic', note: 'What he thinks is most in the way (the cheat)', pick: { kind: 'hint' } },
        { text: this.planOut ? 'Roll up your map' : 'Roll out your map', note: this.planOut ? 'Standing by it' : 'Where you look, as a table to plan a route on (or take the map in hand and aim it at the ground)', pick: { kind: 'plan' } },
        ...(this.packUp && this.packUp.home + this.packUp.stay > 0
          ? [
              {
                // (The count in the line itself: a long page drops the notes.)
                text: this.packUp.home ? `Pack up her kit: ${this.packUp.home} back on her` + (this.packUp.stay ? `, ${this.packUp.stay} working` : '') : `Pack up her kit: ${this.packUp.stay} still working`,
                note: this.packUp.home
                  ? `The ${this.packUp.name}'s kit: ${this.packUp.home} ${this.packUp.home === 1 ? 'piece' : 'pieces'} within ${CONFIG.kit.packUp.near} m back on her` + (this.packUp.stay ? `; ${this.packUp.stay} doing work ${this.packUp.stay === 1 ? 'stays' : 'stay'}: take ${this.packUp.stay === 1 ? 'it' : 'them'} off by hand` : '')
                  : `${this.packUp.stay} doing work: take ${this.packUp.stay === 1 ? 'it' : 'them'} off by hand first`,
                pick: this.packUp.home ? ({ kind: 'packUp', truck: this.packUp.truck } as YardChoice) : ('stay' as const),
              },
            ]
          : []),
        ...(this.radioOn ? [{ text: 'The radio…', note: 'Word of old trucks lying out there (in the barn, or any cab)', pick: 'tips' as const }] : []),
        { text: 'Call the yard…', note: 'Back to the yard, a truck sent out, the forecast, the jobs', pick: 'yard' },
        { text: 'Settings…', note: 'Your view, sound, turning, quality', pick: 'settings' },
        { text: 'The controls', note: 'Every key and button, for where you are', pick: { kind: 'help' } },
        { text: 'Debug…', note: 'For testing: the readout, the frame-rate check, places, the clock', pick: 'debug' },
        { text: 'Nothing, thanks', pick: 'close' },
      ];
    if (this.page === 'settings' || this.page === 'debug')
      return [
        ...(this.page === 'settings' ? this.settings : this.debug).map((l) => ({ text: l.text, note: l.note, pick: { kind: this.page === 'settings' ? 'setting' : 'debug', id: l.id } as YardChoice, stay: !l.shut })),
        { text: '‹ Back', pick: 'back' as const },
      ];
    if (this.page === 'yard')
      return [
        { text: 'Back to the yard', note: 'In the driving seat: with your truck. On foot: just you.', pick: { kind: 'home' } },
        { text: 'Send a truck out to me…', note: `To pull yours out with her winch. £${CONFIG.call.cost} a call.`, pick: 'trucks' },
        ...(this.called.length ? [{ text: 'Send a truck back…', note: 'One the yard sent out: the wrong one, or done with', pick: 'goBack' as const }] : []),
        ...(this.forecast.length ? [{ text: 'The forecast…', note: this.summary, pick: 'weather' as const }] : []),
        ...(this.jobs.length ? [{ text: 'Report on a job…', note: 'What one in trouble will take: the board tells the others what to bring', pick: 'jobs' as const }] : []),
        { text: '‹ Back', pick: 'back' },
      ];
    if (this.page === 'jobs')
      return [
        ...this.jobs.map((j) => ({
          text: j.name[0].toUpperCase() + j.name.slice(1),
          note: (j.report ? `Reported: ${classOf(j.report)?.name.toLowerCase()}` : 'Not reported yet') + (j.open ? '' : ' (she has been moved: it stands)') + (j.access ? `. ${j.access}` : ''),
          pick: { job: j.id },
        })),
        { text: '‹ Back', pick: 'back' },
      ];
    if (this.page === 'tips')
      return [
        { text: 'Listen in', note: this.radioNote, pick: { kind: 'listen' } as YardChoice },
        // (The newest first; picking one hears it again.)
        ...this.tips
          .slice()
          .reverse()
          .slice(0, 6)
          .map((t) => ({ text: t.title, note: t.found ? 'Found' : 'Not found yet: pick to hear it again', pick: { kind: 'tip', id: t.id } as YardChoice })),
        { text: '‹ Back', pick: 'back' as const },
      ];
    if (this.page === 'weather') return [...this.forecast.map((f) => ({ text: f.text, note: f.note, pick: 'stay' as const })), { text: '‹ Back', pick: 'back' }];
    if (this.page === 'classes') {
      const id = this.job ?? '';
      return [
        ...CONFIG.severity.classes.map((c, k) => ({ text: c.name, note: c.short, pick: { kind: 'report', id, cls: k + 1 } as YardChoice })),
        { text: 'Not sure yet', note: 'Take the report back', pick: { kind: 'report', id, cls: 0 } as YardChoice },
        { text: '‹ Back', pick: 'back' },
      ];
    }
    if (this.page === 'goBack')
      return [
        ...this.called.map((c) => ({
          text: `The ${(SPECS[c.kind] as { name?: string }).name ?? c.kind}`,
          note: c.why ? `Not now: ${c.why}` : c.refund ? `Back to the yard: your £${CONFIG.call.cost} back` : 'Back to the yard (no fee back now)',
          pick: c.why ? ('stay' as const) : ({ kind: 'sendBack', id: c.id } as YardChoice),
          thumb: c.kind,
        })),
        { text: '‹ Back', pick: 'back' as const },
      ];
    const out: Line[] = Object.keys(SPECS).map((k) => ({ text: (SPECS[k] as { name?: string }).name ?? k, note: NOTES[k] ?? '', pick: { kind: 'call', truck: k } as YardChoice, thumb: k }));
    out.push({ text: '‹ Back', pick: 'back' });
    return out;
  }

  /** Shut it (and back to its first page). */
  close(): void {
    this.deskOpen = false;
    this.vrOpen = false;
    this.vrButton = false;
    this.page = 'main';
    this.hover = 0;
    this.mesh.visible = false;
  }

  /**
   * Desktop and controller, each frame: `toggle` (N or Menu), `digit` (1..9 pressed, or 0),
   * `move` (+1 / -1: the wheel or the D-pad), `pick` (a click, Enter or A), `shut` (Q, Escape or B).
   * Returns what was picked, if anything.
   */
  updateDesk(camera: THREE.Camera, f: { toggle: boolean; digit: number; move: number; pick: boolean; shut: boolean; point?: number }): YardChoice | null {
    if (f.toggle) {
      if (this.deskOpen) this.close();
      else {
        this.deskOpen = true;
        this.page = 'main';
        this.hover = 0;
        this.deskPointer = this.rowMiddle(0, this.lines().length);
      }
    } else if (this.deskOpen && f.shut) this.close();
    if (!this.deskOpen) return null;
    const lines = this.lines();
    // The mouse picks (owner, 21 Nov 2026: "you should be able to just use the mouse to pick
    // things, not have to scroll up and down and click"): while the card is open the mouse's
    // up and down (`point`, pixels) moves a pointer down the card instead of your view, and the
    // line it is on is the one a click picks. The wheel and the D-pad still step a line.
    if (f.move) {
      this.hover = (this.hover + f.move + lines.length) % lines.length;
      this.deskPointer = this.rowMiddle(this.hover, lines.length);
    } else if (f.point) {
      const top = 0.5 - HEAD;
      const bottom = -0.5 + FOOT;
      this.deskPointer = Math.min(top - 0.001, Math.max(bottom + 0.001, this.deskPointer - f.point * CONFIG.yard.deskPointer));
      const row = this.rowAt(this.deskPointer, lines.length);
      if (row >= 0) this.hover = row;
    }
    if (this.hover >= lines.length) this.hover = lines.length - 1;
    let chosen = -1;
    if (f.digit >= 1 && f.digit <= lines.length) chosen = f.digit - 1;
    else if (f.pick) chosen = this.hover;
    if (this.mesh.parent !== camera) camera.add(this.mesh);
    this.mesh.position.set(0, 0.02, -0.75);
    this.mesh.quaternion.identity();
    this.mesh.scale.set(SIZE.desk[0], SIZE.desk[1], 1);
    const out = chosen >= 0 ? this.choose(lines[chosen]) : null;
    if (this.deskOpen) this.draw();
    this.mesh.visible = this.deskOpen;
    return out;
  }

  /**
   * VR, each frame: the left hand (where it is), the right hand (where it is, which way it points,
   * its trigger pressed this frame, and whether the trigger may pick: not in the driving seat),
   * the eyes and which way they look; `scene` to hang the card in. Returns what was picked.
   */
  updateXR(
    scene: THREE.Object3D,
    f: { left: THREE.Vector3 | null; right: THREE.Vector3 | null; rightDir: THREE.Vector3 | null; trigger: boolean; triggerPicks: boolean; eye: THREE.Vector3; look: THREE.Vector3; dt: number; toggle?: boolean },
  ): YardChoice | null {
    const Y = CONFIG.yard;
    // The Y button (docs/CONTROLS_PLAN.md 4): the card stood in the air in front of you, where it
    // stays until Y again, a pick that shuts it, or you walk away from it.
    if (f.toggle) {
      if (this.vrOpen) this.close();
      else {
        const flat = new THREE.Vector3(f.look.x, 0, f.look.z);
        if (flat.lengthSq() < 1e-6) flat.set(0, 0, -1);
        flat.normalize();
        this.vrAt.copy(f.eye).addScaledVector(flat, Y.buttonAhead).add(new THREE.Vector3(0, -Y.buttonBelow, 0));
        this.vrOpen = true;
        this.vrButton = true;
        this.page = 'main';
        this.hover = -1;
      }
    }
    if (this.vrButton && this.vrOpen && f.eye.distanceTo(this.vrAt) > Y.buttonLeave) this.close();
    // (The wrist no longer opens it: owner, 23 Nov 2026, "now that the Y button opens the menu, I
    // don't want the VR menu to open when the hand gets close to my head". Y only.)
    if (!this.vrOpen || (!f.left && !this.vrButton)) {
      if (!this.deskOpen) this.mesh.visible = false;
      return null;
    }
    // Hung just over the wrist, facing the eyes.
    if (this.mesh.parent !== scene) scene.add(this.mesh);
    if (this.vrButton) this.mesh.position.copy(this.vrAt);
    else this.mesh.position.copy(f.left!).add(new THREE.Vector3(0, Y.above, 0));
    this.mesh.lookAt(f.eye);
    const big = this.vrButton ? Y.buttonScale : 1;
    this.mesh.scale.set(SIZE.vr[0] * big, SIZE.vr[1] * big, 1);
    this.mesh.updateMatrixWorld(true);
    const lines = this.lines();
    // The right hand on a line: touching it, or (on foot) pointing at it.
    let row = -1;
    let inFront = false;
    if (f.right) {
      const p = this.mesh.worldToLocal(f.right.clone());
      // (Local units: the card is 1 x 1; its face's normal is +z, and 1 local z is a metre's scale of 1: the scale is only in x and y.)
      if (Math.abs(p.x) < 0.5 && Math.abs(p.y) < 0.5 && p.z > -Y.touchDepth && p.z < Y.touchDepth) {
        row = this.rowAt(p.y, lines.length);
        inFront = p.z > 0;
      }
      if (row < 0 && f.rightDir && f.triggerPicks) {
        const ray = new THREE.Ray(f.right.clone(), f.rightDir.clone());
        const plane = new THREE.Plane().setFromNormalAndCoplanarPoint(this.mesh.getWorldDirection(new THREE.Vector3()), this.mesh.position);
        const hit = ray.intersectPlane(plane, new THREE.Vector3());
        if (hit && hit.distanceTo(f.right) < Y.pointReach) {
          const q = this.mesh.worldToLocal(hit);
          if (Math.abs(q.x) < 0.5 && Math.abs(q.y) < 0.5) row = this.rowAt(q.y, lines.length);
        }
      }
    }
    this.hover = row;
    let chosen = -1;
    // A push through the card picks the line it went through; on foot, a pull of the trigger.
    if (row >= 0 && this.wasInFront && !inFront && f.right && Math.abs(this.mesh.worldToLocal(f.right.clone()).z) < Y.touchDepth) chosen = row;
    if (row >= 0 && f.trigger && f.triggerPicks) chosen = row;
    this.wasInFront = row >= 0 ? inFront : false;
    const out = chosen >= 0 ? this.choose(lines[chosen]) : null;
    if (this.vrOpen) this.draw();
    this.mesh.visible = this.vrOpen;
    return out;
  }

  /** Which line is at height `y` on the card (-0.5 its foot, 0.5 its head), or -1. */
  /** Desktop: where the mouse's pointer is down the card (card height 1, its middle 0). */
  private deskPointer = 0;

  /** The middle of line `k` of `n`, down the card. */
  private rowMiddle(k: number, n: number): number {
    return 0.5 - HEAD - ((k + 0.5) * (1 - HEAD - FOOT)) / n;
  }

  private rowAt(y: number, n: number): number {
    const top = 0.5 - HEAD;
    const k = Math.floor((top - y) / ((1 - HEAD - FOOT) / n));
    return k >= 0 && k < n ? k : -1;
  }

  private choose(line: Line): YardChoice | null {
    if (line.pick === 'yard' || line.pick === 'settings' || line.pick === 'debug') {
      this.page = line.pick;
      this.hover = 0;
      return null;
    }
    if (line.stay && typeof line.pick === 'object' && 'kind' in line.pick) return line.pick;
    if (line.pick === 'trucks' || line.pick === 'goBack') {
      this.page = line.pick;
      this.hover = 0;
      return null;
    }
    if (line.pick === 'stay') return null;
    if (line.pick === 'weather') {
      this.page = 'weather';
      this.hover = 0;
      return null;
    }
    if (line.pick === 'tips') {
      this.page = 'tips';
      this.hover = 0;
      return null;
    }
    if (line.pick === 'jobs') {
      this.page = 'jobs';
      this.hover = 0;
      return null;
    }
    if (line.pick === 'back') {
      this.page = this.page === 'classes' ? 'jobs' : this.page === 'trucks' || this.page === 'goBack' || this.page === 'jobs' || this.page === 'weather' ? 'yard' : 'main';
      this.hover = 0;
      return null;
    }
    if (typeof line.pick === 'object' && 'job' in line.pick) {
      const j = this.jobs.find((x) => x.id === (line.pick as { job: string }).job);
      // (One that has been moved: the report stands, so the page stays.)
      if (j?.open) {
        this.job = j.id;
        this.page = 'classes';
        this.hover = 0;
      }
      return null;
    }
    const pick = line.pick;
    this.close();
    return pick === 'close' ? null : pick;
  }

  private draw(): void {
    const lines = this.lines();
    const key = `${this.page}|${this.hover}|${this.deskOpen}|${this.page === 'settings' || this.page === 'debug' ? lines.map((l) => l.text + l.note).join() : ''}|${this.page === 'jobs' ? this.jobs.map((j) => `${j.id}${j.report}${j.open}${j.access}`).join() : ''}|${this.page === 'goBack' ? this.called.map((c) => `${c.id}${c.why}${c.refund}`).join() : ''}|${Object.keys(this.thumbs).length}|${this.page === 'weather' ? this.forecast.map((f) => f.text + f.note).join() : this.page === 'tips' ? this.radioNote + this.tips.map((t) => t.id + t.found).join() : this.page === 'main' ? this.summary + this.planOut + JSON.stringify(this.packUp) : ''}`;
    if (key === this.drawn) return;
    this.drawn = key;
    this.texture.needsUpdate = true;
    const g = this.canvas.getContext('2d');
    if (!g) return;
    const W = this.canvas.width;
    const H = this.canvas.height;
    g.clearRect(0, 0, W, H);
    // A clipboard's card: dark edge, cream face, the yard's name across the head.
    g.fillStyle = '#1d2a1c';
    g.beginPath();
    g.roundRect(2, 2, W - 4, H - 4, 18);
    g.fill();
    g.fillStyle = '#ece4cb';
    g.beginPath();
    g.roundRect(10, 10, W - 20, H - 20, 12);
    g.fill();
    g.fillStyle = '#1d2a1c';
    g.font = '900 30px "Arial Black", Impact, system-ui, sans-serif';
    g.textAlign = 'center';
    g.textBaseline = 'middle';
    const titles = { main: 'MENU', yard: 'CALL THE YARD', settings: 'SETTINGS', debug: 'DEBUG', trucks: 'SEND A TRUCK OUT', goBack: 'SEND A TRUCK BACK', jobs: 'REPORT ON A JOB', classes: 'WHAT WILL SHE TAKE?', weather: 'THE FORECAST', tips: 'THE RADIO' };
    g.fillText(titles[this.page], W / 2, H * HEAD * 0.55 + 6);
    const rowH = (H * (1 - HEAD - FOOT)) / lines.length;
    // (A long page has no room for the small notes under each line: they are left off.)
    const notes = rowH >= 44;
    lines.forEach((l, k) => {
      const note = notes ? l.note : undefined;
      const y = H * HEAD + k * rowH;
      if (k === this.hover) {
        g.fillStyle = '#f2d36b';
        g.fillRect(18, y + 2, W - 36, rowH - 4);
      }
      g.textAlign = 'left';
      g.fillStyle = '#a3261a';
      g.font = 'bold 22px system-ui, sans-serif';
      if (this.deskOpen) g.fillText(String(k + 1), 28, y + rowH / 2);
      // Her picture at the line's left (the shop board's, once it has been made).
      let x0 = 56;
      if (l.thumb) {
        const th = Math.min(rowH - 6, 56);
        const tw = Math.round(th * 1.6);
        const ty = y + (rowH - th) / 2;
        g.fillStyle = '#1b261d';
        g.fillRect(x0, ty, tw, th);
        const img = this.thumbs[l.thumb];
        if (img) g.drawImage(img, x0, ty, tw, th);
        x0 += tw + 12;
      }
      g.fillStyle = '#1d2a1c';
      g.font = `bold ${note ? 22 : rowH < 40 ? 21 : 24}px system-ui, sans-serif`;
      g.fillText(l.text, x0, y + (note ? rowH * 0.36 : rowH / 2));
      if (note) {
        g.font = '15px system-ui, sans-serif';
        g.fillStyle = '#4d5a48';
        g.fillText(note, x0, y + rowH * 0.72);
      }
    });
    g.textAlign = 'center';
    g.font = '15px system-ui, sans-serif';
    g.fillStyle = '#4d5a48';
    g.fillText(this.deskOpen ? 'the mouse to a line and click (or its number)  ·  N: shut' : this.vrButton ? 'push a line, or point and pull the trigger  ·  Y: shut' : 'push a line with your right hand  ·  lower this hand: shut', W / 2, H * (1 - FOOT * 0.5));
  }
}

/** The card's head and foot, as shares of its height. */
const HEAD = 0.13;
const FOOT = 0.08;

/** A line on what each kind is good for, on the card. */
const NOTES: Record<string, string> = {
  ranger: 'The 4x4: 150 hp, a 45 m winch on her bumper',
  surveyor: 'Six wheels, slow and heavy: a 60 m winch',
  carrier: 'A lorry with a deck: winch a truck up onto it',
  drover: 'The wrecker: a crane that lifts and turns',
  scout: 'The little one: light, quick, a small winch',
  wayfarer: 'The wagon: fast on the tracks, a small winch',
  thane: 'The tank: 55 tons on tracks, no winch',
  sixty: 'The low trailer: sixty tons on her deck, towed by any truck',
  colossus: 'The heavy tractor: 20 tons, the pull for the trailer and a tank',
};
