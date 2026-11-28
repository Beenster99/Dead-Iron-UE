import { CONFIG } from '../config';
import { incline, gaugeReadings } from '../sim/gauges';
import { specOf } from '../sim/specs';
import { isPetrol } from '../sim/ignition';
import type { TruckState } from '../sim/world';
import { workTakesHeadlamps } from '../view/truck/workLights';

/**
 * THE DRIVING HUD (owner, 22 Nov 2026: "a nice graphical HUD for the non-VR player ... clearer
 * visuals of the gear, speed, RPM, pitch, roll, everything else that's important").
 *
 * Desktop and touchscreen only, never in VR (there the cab's own dials are the instruments).
 * Drawn in the corner of the screen while you sit in a truck, as SVG and a few lines of HTML,
 * made once and only changed where a reading has moved (`CONFIG.hud.rate` times a second):
 *
 *   - the rev counter, with her own green, amber and red bands (spec.dash), the gear in big
 *     figures in its middle and the range under it;
 *   - the speed;
 *   - the inclinometer: ROLL (her from behind) and PITCH (her from the side), the figures in
 *     degrees, red past `CONFIG.truck.dash.inclineRed`, read from the same `incline` as the cab's;
 *   - small bars: fuel, water temperature, volts (and the tyres on a big truck with AIR);
 *   - lamps that light: 4WD, DIFF LOCK, HANDBRAKE, MASTER, LAMPS, the winch, and the warnings
 *     (HOT, OIL, NO CHARGE) as the cab's warning lamps show them.
 *
 * Everything it shows is what the cab's instruments and levers show: nothing the model would not
 * tell a driver (no fault named). Shown by default only in the views from outside the cab (the
 * view from behind, the seat's outside cameras); the menu's Settings can make it always or off
 * (`deadiron.hud`).
 */
export type HudMode = 'always' | 'outside' | 'off';

const NS = 'http://www.w3.org/2000/svg';
const KEY = 'deadiron.hud';

/** The rev counter's sweep: 240 degrees, from 210 (lower left) clockwise to -30 (lower right), measured from straight up. */
const SWEEP = 240;
const START = -120;

export class DrivingHud {
  readonly root: HTMLDivElement;
  /** By default only in the views from outside the cab (owner, 22 Nov 2026: "only for when you're in external view"): in the cab the dials are there to read. */
  mode: HudMode = 'outside';
  private shown = false;
  private last = 0;
  private kind = '';
  private readonly svg: SVGSVGElement;
  private readonly needle: SVGLineElement;
  private readonly bands: SVGGElement;
  private readonly gear: SVGTextElement;
  private readonly range: SVGTextElement;
  private readonly rpmText: SVGTextElement;
  private readonly speed: HTMLDivElement;
  private readonly roll: { svg: SVGSVGElement; shape: SVGGElement; text: SVGTextElement };
  private readonly pitch: { svg: SVGSVGElement; shape: SVGGElement; text: SVGTextElement };
  private readonly bars: Record<'fuel' | 'temp' | 'volts' | 'tyres', { row: HTMLDivElement; fill: HTMLDivElement; text: HTMLSpanElement }>;
  private readonly lamps: Record<string, HTMLSpanElement> = {};

  constructor() {
    try {
      const m = localStorage.getItem(KEY);
      if (m === 'always' || m === 'outside' || m === 'off') this.mode = m;
    } catch {
      /* none */
    }
    this.root = document.createElement('div');
    this.root.id = 'drivingHud';
    this.root.style.cssText =
      'position:fixed;right:14px;bottom:14px;display:none;pointer-events:none;z-index:6;font:13px system-ui,sans-serif;color:#efeadb;' +
      'background:linear-gradient(180deg,rgba(18,22,17,0.78),rgba(10,12,10,0.86));border:1px solid rgba(207,230,176,0.28);border-radius:14px;padding:10px 12px;box-shadow:0 4px 18px rgba(0,0,0,0.45)';

    // Top: the rev counter (with the gear inside) and, to its right, the speed and the inclinometer.
    const top = div('display:flex;gap:12px;align-items:center');
    this.svg = el('svg', { width: 170, height: 150, viewBox: '-85 -80 170 150' }) as SVGSVGElement;
    this.svg.appendChild(el('circle', { r: 74, fill: '#0c0e0b', stroke: 'rgba(207,230,176,0.35)', 'stroke-width': 2 }));
    this.bands = el('g', {}) as SVGGElement;
    this.svg.appendChild(this.bands);
    this.needle = el('line', { x1: 0, y1: 10, x2: 0, y2: -62, stroke: '#f6e9b8', 'stroke-width': 3.5, 'stroke-linecap': 'round' }) as SVGLineElement;
    this.svg.appendChild(this.needle);
    this.svg.appendChild(el('circle', { r: 6, fill: '#3a3f35', stroke: '#f6e9b8', 'stroke-width': 1.5 }));
    this.gear = text(0, 34, '#ffffff', 36, 800);
    this.range = text(0, 54, '#cfe6b0', 12, 700);
    this.rpmText = text(0, -10, '#b9b39c', 10, 600);
    this.svg.append(this.gear, this.range, this.rpmText);
    top.appendChild(this.svg);

    const right = div('display:flex;flex-direction:column;gap:6px;align-items:center');
    this.speed = div('font:800 34px/1 system-ui,sans-serif;letter-spacing:-1px;text-align:center;min-width:110px');
    right.appendChild(this.speed);
    const dials = div('display:flex;gap:8px');
    this.roll = tiltDial('ROLL', true);
    this.pitch = tiltDial('PITCH', false);
    dials.append(this.roll.svg, this.pitch.svg);
    right.appendChild(dials);
    top.appendChild(right);
    this.root.appendChild(top);

    // The small bars.
    const barBox = div('display:grid;grid-template-columns:1fr 1fr;gap:4px 14px;margin-top:6px');
    const bar = (label: string) => {
      const row = div('display:flex;align-items:center;gap:6px');
      const name = document.createElement('span');
      name.textContent = label;
      name.style.cssText = 'width:38px;color:#b9b39c;font-size:11px;font-weight:700;letter-spacing:0.5px';
      const track = div('flex:1;height:7px;border-radius:4px;background:rgba(255,255,255,0.12);overflow:hidden;min-width:70px');
      const fill = div('height:7px;border-radius:4px;width:0');
      track.appendChild(fill);
      const val = document.createElement('span');
      val.style.cssText = 'width:44px;text-align:right;font-size:11px;color:#e8e2cc';
      row.append(name, track, val);
      barBox.appendChild(row);
      return { row, fill, text: val };
    };
    this.bars = { fuel: bar('FUEL'), temp: bar('WATER'), volts: bar('VOLTS'), tyres: bar('TYRES') };
    this.root.appendChild(barBox);

    // The lamps.
    const lampRow = div('display:flex;flex-wrap:wrap;gap:4px;margin-top:8px;max-width:330px');
    for (const id of ['MASTER', 'LAMPS', 'WORK', '4WD', 'DIFF', 'HANDBRAKE', 'WINCH', 'HOT', 'OIL', 'CHARGE']) {
      const s = document.createElement('span');
      s.textContent = id;
      s.style.cssText = 'padding:2px 6px;border-radius:5px;font-size:10.5px;font-weight:800;letter-spacing:0.5px;border:1px solid rgba(255,255,255,0.14);color:rgba(239,234,219,0.28)';
      lampRow.appendChild(s);
      this.lamps[id] = s;
    }
    this.root.appendChild(lampRow);
    document.body.appendChild(this.root);
  }

  /** Change the setting (the menu's Settings), and keep it in this browser. */
  setMode(m: HudMode): void {
    this.mode = m;
    try {
      localStorage.setItem(KEY, m);
    } catch {
      /* not kept */
    }
  }

  /** Whether it is wanted now: in a seat, not in VR, and by the setting (`outside`: only in the views from outside the cab). */
  wanted(seated: boolean, inXR: boolean, outsideView: boolean): boolean {
    return seated && !inXR && (this.mode === 'always' || (this.mode === 'outside' && outsideView));
  }

  /** Each frame; `on` from `wanted`. `now`: the page's clock (s). */
  update(t: TruckState | null, on: boolean, now: number): void {
    if (!on || !t) {
      if (this.shown) this.root.style.display = 'none';
      this.shown = false;
      return;
    }
    if (!this.shown) {
      this.root.style.display = 'block';
      this.shown = true;
      this.last = 0;
    }
    if (now - this.last < 1 / CONFIG.hud.rate) return;
    this.last = now;
    const T = specOf(t);
    const D = T.dash;
    if (this.kind !== t.spec) {
      this.kind = t.spec;
      this.drawBands(D);
    }
    const g = gaugeReadings(t);
    // The rev counter: a share of her `revMax`, eased by nothing (it is read a dozen times a second).
    const share = Math.min(1, g.rpm / D.revMax);
    this.needle.setAttribute('transform', `rotate(${START + share * SWEEP})`);
    this.rpmText.textContent = `${Math.round(g.rpm / 10) * 10} rpm`;
    const gearText = t.gear < 0 ? 'R' : t.gear === 0 ? 'N' : String(t.gear);
    if (this.gear.textContent !== gearText) this.gear.textContent = gearText;
    this.gear.setAttribute('fill', t.gear < 0 ? '#f0a35a' : t.gear === 0 ? '#cfe6b0' : '#ffffff');
    this.range.textContent = T.track ? 'TRACKS' : t.range >= 1 ? 'HIGH' : 'LOW';
    this.range.setAttribute('fill', T.track || t.range >= 1 ? '#cfe6b0' : '#f2d36b');
    this.speed.innerHTML = `${Math.abs(t.speed * 3.6).toFixed(0)}<span style="font-size:13px;font-weight:600;color:#b9b39c;margin-left:4px">km/h</span>`;
    // The inclinometer.
    const a = incline(t);
    const red = CONFIG.truck.dash.inclineRed;
    // (Her right side down turns the truck seen from behind clockwise; her nose up turns the side view, facing right, anticlockwise.)
    setTilt(this.roll, a.roll, Math.abs(a.roll), red.roll);
    setTilt(this.pitch, -a.pitch, Math.abs(a.pitch), red.pitch);
    // The bars (with the master off the electric gauges read nothing, as in the cab).
    const setBar = (b: { fill: HTMLDivElement; text: HTMLSpanElement }, v: number, label: string, colour: string) => {
      b.fill.style.width = `${Math.round(Math.max(0, Math.min(1, v)) * 100)}%`;
      b.fill.style.background = colour;
      b.text.textContent = label;
    };
    setBar(this.bars.fuel, g.fuel, t.master ? `${Math.round(g.fuel * 100)}%` : '—', g.fuel < 0.12 ? '#d0703a' : '#9fbf6a');
    setBar(this.bars.temp, (g.coolant - 40) / 80, t.master ? `${Math.round(g.coolant)}°C` : '—', g.coolant >= D.tempWarn ? '#d0453a' : g.coolant > 90 ? '#d9a02b' : '#7fb3d0');
    setBar(this.bars.volts, (g.volts - 16) / 16, t.master ? `${g.volts.toFixed(1)} V` : '—', g.volts < 22 ? '#d9a02b' : '#9fbf6a');
    const ctis = !!T.ctis;
    this.bars.tyres.row.style.visibility = ctis ? 'visible' : 'hidden';
    if (ctis) {
      const bar = (t.wheels.reduce((s, w) => s + w.pressure, 0) / t.wheels.length) * D.tyreBar;
      setBar(this.bars.tyres, bar / 4, `${bar.toFixed(1)} bar${t.ctis < 0 ? ' ↓' : t.ctis > 0 ? ' ↑' : ''}`, bar < 1 ? '#d9a02b' : '#9fbf6a');
    }
    // The lamps: lit when on (green for a switch, amber for something to mind, red for a warning).
    const lamp = (id: string, on: boolean, colour: string, text?: string) => {
      const s = this.lamps[id];
      if (text !== undefined && s.textContent !== text) s.textContent = text;
      s.style.color = on ? '#10130e' : 'rgba(239,234,219,0.28)';
      s.style.background = on ? colour : 'transparent';
      s.style.borderColor = on ? colour : 'rgba(255,255,255,0.14)';
    };
    // (A tank has no front axle or differential lock to show, a truck with no winch no winch lamp.)
    this.lamps['4WD'].style.display = this.lamps.DIFF.style.display = T.track ? 'none' : '';
    this.lamps.WINCH.style.display = T.noWinch ? 'none' : '';
    this.lamps.WORK.style.display = T.workLights ? '' : 'none';
    lamp('MASTER', t.master, '#9fbf6a', isPetrol(T) ? 'IGNITION' : 'MASTER');
    lamp('LAMPS', t.lights && t.master && !workTakesHeadlamps(t), '#e8e2a0');
    lamp('WORK', !!t.workLights && t.master, '#e8e2a0');
    lamp('4WD', !T.track && t.fourWD, '#9fbf6a');
    lamp('DIFF', !T.track && t.diffLock, '#f2d36b', 'DIFF LOCK');
    lamp('HANDBRAKE', t.handbrake, '#d0703a');
    lamp('WINCH', !T.noWinch && t.winchLever !== 0, '#f2d36b', t.winchLever > 0 ? 'WINCH IN' : t.winchLever < 0 ? 'WINCH OUT' : 'WINCH');
    lamp('HOT', g.lamps.temp, '#d0453a');
    lamp('OIL', g.lamps.oil && t.master, '#d0453a');
    lamp('CHARGE', g.lamps.charge && t.master, '#d0453a', 'NO CHARGE');
  }

  /** Her rev counter's bands, by her own numbers (spec.dash: green, amber, red), and its figures. */
  private drawBands(D: { revMax: number; revGreen: readonly number[]; revAmber: number; revRed: number }): void {
    this.bands.replaceChildren();
    const arc = (r0: number, r1: number, colour: string, width: number) => {
      const a0 = ((START + (r0 / D.revMax) * SWEEP) * Math.PI) / 180;
      const a1 = ((START + (r1 / D.revMax) * SWEEP) * Math.PI) / 180;
      const R = 64;
      const p = (a: number) => `${(Math.sin(a) * R).toFixed(1)} ${(-Math.cos(a) * R).toFixed(1)}`;
      this.bands.appendChild(el('path', { d: `M ${p(a0)} A ${R} ${R} 0 ${a1 - a0 > Math.PI ? 1 : 0} 1 ${p(a1)}`, fill: 'none', stroke: colour, 'stroke-width': width }));
    };
    arc(0, D.revMax, 'rgba(255,255,255,0.16)', 3);
    arc(D.revGreen[0], D.revGreen[1], '#5fa35a', 6);
    arc(D.revAmber, D.revRed, '#d9a02b', 6);
    arc(D.revRed, D.revMax, '#c8321f', 6);
    // Figures every 500 rpm (in hundreds), a tick at each.
    for (let r = 0; r <= D.revMax + 1; r += 500) {
      const a = ((START + (r / D.revMax) * SWEEP) * Math.PI) / 180;
      const s = Math.sin(a);
      const c = -Math.cos(a);
      this.bands.appendChild(el('line', { x1: s * 56, y1: c * 56, x2: s * 70, y2: c * 70, stroke: '#e8e2cc', 'stroke-width': r % 1000 === 0 ? 2.5 : 1.2 }));
      if (r % 1000 === 0) this.bands.appendChild(text(s * 44, c * 44 + 4, '#e8e2cc', 11, 700, String(r / 100)));
    }
  }
}

function el(name: string, attrs: Record<string, string | number>): SVGElement {
  const e = document.createElementNS(NS, name);
  for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, String(v));
  return e;
}
function text(x: number, y: number, fill: string, size: number, weight: number, body = ''): SVGTextElement {
  const t = el('text', { x, y, fill, 'font-size': size, 'font-weight': weight, 'text-anchor': 'middle', 'font-family': 'system-ui, sans-serif' }) as SVGTextElement;
  t.textContent = body;
  return t;
}
function div(css: string): HTMLDivElement {
  const d = document.createElement('div');
  d.style.cssText = css;
  return d;
}

/** One of the HUD's tilt dials: a truck from behind (`rear`) or from the side, which turns, over a fixed horizon and scale, with the degrees under. */
function tiltDial(label: string, rear: boolean): { svg: SVGSVGElement; shape: SVGGElement; text: SVGTextElement } {
  const svg = el('svg', { width: 64, height: 76, viewBox: '-32 -32 64 76' }) as SVGSVGElement;
  svg.appendChild(el('circle', { r: 30, fill: '#0c0e0b', stroke: 'rgba(207,230,176,0.35)', 'stroke-width': 1.5 }));
  // The scale: a tick every 10 degrees to 40 each way across the top.
  for (let d = -40; d <= 40; d += 10) {
    const a = (d * Math.PI) / 180;
    svg.appendChild(el('line', { x1: Math.sin(a) * 23, y1: -Math.cos(a) * 23, x2: Math.sin(a) * 28, y2: -Math.cos(a) * 28, stroke: d === 0 ? '#f6e9b8' : '#8a8672', 'stroke-width': d === 0 ? 2 : 1 }));
  }
  svg.appendChild(el('line', { x1: -26, y1: 10, x2: 26, y2: 10, stroke: 'rgba(207,230,176,0.25)', 'stroke-width': 1, 'stroke-dasharray': '3 3' }));
  const shape = el('g', {}) as SVGGElement;
  const box = (x: number, y: number, w: number, h: number) => shape.appendChild(el('rect', { x: x - w / 2, y: y - h / 2, width: w, height: h, rx: 1.5, fill: '#f6e9b8' }));
  const wheel = (x: number, y: number, r: number) => shape.appendChild(el('circle', { cx: x, cy: y, r, fill: '#f6e9b8' }));
  if (rear) {
    box(0, 2, 28, 9);
    box(0, -6, 18, 8);
    wheel(-10, 9, 4);
    wheel(10, 9, 4);
  } else {
    box(-5, 3, 20, 7);
    box(7, 0, 9, 10);
    box(14, 4, 8, 5);
    wheel(-10, 9, 4);
    wheel(12, 9, 4);
  }
  // The pointer up to the scale.
  box(0, -16, 1.4, 12);
  svg.appendChild(shape);
  const t = el('text', { x: 0, y: 42, fill: '#e8e2cc', 'font-size': 11, 'font-weight': 800, 'text-anchor': 'middle', 'font-family': 'system-ui, sans-serif' }) as SVGTextElement;
  t.textContent = label;
  svg.appendChild(t);
  return { svg, shape, text: t };
}

/** Turn a tilt dial's truck (`deg` as drawn: + is clockwise on screen) and write its figure, red past `red`. */
function setTilt(d: { shape: SVGGElement; text: SVGTextElement }, deg: number, abs: number, red: number): void {
  d.shape.setAttribute('transform', `rotate(${deg.toFixed(1)})`);
  const label = d.text.textContent?.split(' ')[0] ?? '';
  d.text.textContent = `${label} ${abs.toFixed(0)}°`;
  d.text.setAttribute('fill', abs >= red ? '#ff6a52' : abs >= red * 0.66 ? '#f2d36b' : '#e8e2cc');
}
