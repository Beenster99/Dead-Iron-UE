import { CONFIG } from '../config';
import { placesOf, type PartPlace } from '../sim/parts';
import { specOf } from '../sim/specs';
import { surfaceAt } from '../sim/terrain';
import type { TruckState } from '../sim/world';
import { len3 } from '../core/math';

/**
 * What the rest of the truck sounds like, worked out from her state (change set 245; settings
 * `CONFIG.audio.chassis`). Pure: it reads her wheels, springs and driveline each frame and says
 * what happened (the blows) and how much of each continuous noise there is now (the feel);
 * audio/groundProcessor.js (through audio/chassisSound.ts) turns those into sound. Nothing here is a script: a blow is a spring
 * going up against its rubber, a wheel landing, a tyre meeting a stone, the driveline's slack
 * taken up, the springs creaking, all from the model's own numbers.
 */
export type BlowKind = 'bump' | 'landing' | 'knock' | 'topout' | 'lash' | 'groan';

export interface Blow {
  kind: BlowKind;
  /** How hard, 0..1.5 (1 is a hard one). */
  mag: number;
  /** Which wheel (the driveline's lash has none: -1). */
  wheel: number;
}

/** What she is on, as shares that sum to 1 (sim/terrain.ts `surfaceAt`). */
export interface Ground {
  grass: number;
  gravel: number;
  earth: number;
  tarmac: number;
}

/**
 * How things stand with her this frame, as physical amounts (not loudness: audio/groundProcessor.js
 * makes the sound of each, and CONFIG.audio.chassis.levels says how loud).
 */
export interface Feel {
  blows: Blow[];
  /** How fast she goes over the ground (m/s), and what share of her wheels are on it. */
  speed: number;
  on: number;
  /** What she is on, eased from one ground to the next. */
  ground: Ground;
  /** Her tyres letting go, 0 gripping .. 1 right away: the worse of the tread's slip (wheelspin, a locked wheel) and her travel across her own heading (a drift). */
  slide: number;
  /** Soft ground under the tread, 0 firm .. 1 bog (only while she moves or spins). */
  squelch: number;
  /** How rough the ground is under her, 0..1: the springs' average speed. */
  rough: number;
  /** Loose things shaking, 0..1: the roughness once she is moving. */
  rattle: number;
  /** Her body or axles dragging, 0..1. */
  scrape: number;
  /** The air going past, 0..1. */
  wind: number;
  /**
   * Her leaf springs working (m/s, positive compressing): the front axle's and the rear's (the bogie's), each the
   * spring on it moving fastest, eased over a few hundredths of a second. Slow working is what makes a leaf spring
   * and its shackles creak (audio/groundProcessor.js `creaks`); 0 for a tank (torsion bars, no leaves).
   */
  leafF: number;
  leafR: number;
  /** The load on each end's springs now, against her standing weight there (1 standing; 0 that end in the air). What presses the leaves together: a pressed corner creaks, a hanging one hardly. */
  loadF: number;
  loadR: number;
  /** Her frame twisting (m/s): how fast the front axle's tilt against the rear's changes, the articulation's rate. */
  twist: number;
  /** How worn and dry her joints are, 0 new .. 1 a wreck (her decay record's age, from `creak.wear`). */
  wear: number;
  /** 1 when she carries parts on her load floor that a hard hit can throw about (`samples.cargoKg`), else 0. */
  cargo: number;
  /** How much of her is on but not bolted down, 0..1 (change set 296, `samples.loose`): it rattles and clunks as she goes. */
  loose: number;
}

const clamp = (v: number, lo: number, hi: number): number => Math.min(hi, Math.max(lo, v));

/** The ground a truck rolls on, as weights summing to 1 (the surface under her: 0 grass, 1 gravel, 2 tarmac, 3 a track's bare earth). */
export function surfaceWeights(surface: number): Ground {
  return { grass: surface === 0 ? 1 : 0, gravel: surface === 1 ? 1 : 0, tarmac: surface === 2 ? 1 : 0, earth: surface === 3 ? 1 : 0 };
}

/** One truck's memory between frames: her springs' last lengths and loads, how long each wheel has been in the air, when each kind of blow last sounded. */
export class ChassisTracker {
  private length: number[] = [];
  private contact: boolean[] = [];
  private air: number[] = [];
  /** A slow average of each wheel's load (N): her weight on it, to see a jump against. */
  private share: number[] = [];
  private lastTorque = 0;
  private lastAt: Record<string, number> = {};
  private clock = 0;
  private rough = 0;
  private leafF = 0;
  private leafR = 0;
  private twist = 0;
  private lastTwist = 0;
  private loadF = 1;
  private loadR = 1;
  private ready = false;
  private readonly lastPos: [number, number, number] = [0, 0, 0];
  private ground = { grass: 1, gravel: 0, earth: 0, tarmac: 0 };

  /** Forgets everything (she was moved: nothing of the last frame says anything about this one). */
  reset(): void {
    this.ready = false;
  }

  /** One frame, `dt` s after the last. `surface`: what she is on (sim/terrain.ts `surfaceAt`: 0 grass, 1 gravel, 2 tarmac, 3 earth). */
  update(t: TruckState, dt: number, surface: number = surfaceAt(t.pos[0], t.pos[2])): Feel {
    const K = CONFIG.audio.chassis;
    const S = specOf(t).suspension;
    const n = t.wheels.length;
    const blows: Blow[] = [];
    const moved = len3(t.pos[0] - this.lastPos[0], t.pos[1] - this.lastPos[1], t.pos[2] - this.lastPos[2]);
    this.lastPos[0] = t.pos[0];
    this.lastPos[1] = t.pos[1];
    this.lastPos[2] = t.pos[2];
    // (Moved a long way in a step, or a long frame: a teleport, a pause. No blows from that.)
    if (dt <= 0 || dt > 0.25 || moved > 3 || this.length.length !== n) this.ready = false;
    const first = !this.ready;
    if (first) {
      this.length = t.wheels.map((w) => w.length);
      this.contact = t.wheels.map((w) => w.contact);
      this.air = t.wheels.map(() => 0);
      this.share = t.wheels.map((w) => w.load);
      this.lastTorque = t.engine.torque;
      this.lastTwist = articulation(t);
      this.leafF = this.leafR = this.twist = 0;
      this.loadF = this.loadR = 1;
      this.ready = true;
    }
    const step = Math.max(dt, 1e-3);
    this.clock += dt > 0 && dt < 0.25 ? dt : 0;
    const may = (kind: string): boolean => {
      if (first || this.clock - (this.lastAt[kind] ?? -9) < K.cool) return false;
      this.lastAt[kind] = this.clock;
      return true;
    };
    let work = 0;
    let leafF = 0;
    let leafR = 0;
    let onF = 0;
    let onR = 0;
    let standF = 0;
    let standR = 0;
    for (let i = 0; i < n; i++) {
      const w = t.wheels[i];
      const len = w.length;
      const was = this.length[i] ?? len;
      // How fast the spring is going up against its stop (m/s): positive compressing.
      const comp = (was - len) / step;
      work += Math.abs(comp);
      // In the air: the spring hanging (no contact). The time is kept to know a landing from a touch.
      if (!w.contact) this.air[i] = (this.air[i] ?? 0) + dt;
      const aired = this.air[i] ?? 0;
      const share = this.share[i] ?? w.load;
      const onStop = len <= S.minLength + K.hit.stop;
      const loud = (v: number): number => clamp(v / K.hit.full, 0.08, 1.5);
      if (!first) {
        if (w.contact && !this.contact[i] && aired >= K.hit.air) {
          // A wheel coming back down: the harder for the time it fell (v = g t, a good part of it taken by the spring).
          const v = Math.max(comp, 9.81 * Math.min(aired, 0.8) * 0.5);
          if (v > K.hit.from && may('landing')) blows.push({ kind: 'landing', mag: loud(v) * (onStop ? 1.25 : 1), wheel: i });
        } else if (w.contact && comp > K.hit.from && onStop) {
          if (may('bump')) blows.push({ kind: 'bump', mag: loud(comp), wheel: i });
        } else if (w.contact && comp > K.hit.from && share > 500 && w.load - share > K.hit.step * share) {
          // A tyre meeting a stone: its load leaps while the spring moves fast, short of the stop.
          if (may('knock')) blows.push({ kind: 'knock', mag: loud(comp), wheel: i });
        } else if (-comp > K.topout.from && len >= S.maxLength - 0.015) {
          if (may('topout')) blows.push({ kind: 'topout', mag: loud(-comp), wheel: i });
        }
        // (The leaves: the spring on each end of her working fastest, with its sense.)
        if (w.contact || this.contact[i]) {
          if (i < 2) {
            if (Math.abs(comp) > Math.abs(leafF)) leafF = comp;
          } else if (Math.abs(comp) > Math.abs(leafR)) leafR = comp;
        }
      }
      if (i < 2) {
        onF += w.contact ? w.load : 0;
        standF += share;
      } else {
        onR += w.contact ? w.load : 0;
        standR += share;
      }
      if (w.contact) this.air[i] = 0;
      this.length[i] = len;
      this.contact[i] = w.contact;
      this.share[i] = share + (w.load - share) * Math.min(1, dt / 1.2);
    }
    // The leaves and the frame working: eased (a frame's difference of lengths is a rough measure of a speed), and
    // nothing from a tank's torsion bars. Her frame's twist is how fast one axle's tilt changes against the other's.
    const tw = articulation(t);
    const twistRate = first ? 0 : (tw - this.lastTwist) / step;
    this.lastTwist = tw;
    const C = K.creak;
    const leaves = specOf(t).track ? 0 : 1;
    const easeC = Math.min(1, dt / C.ease);
    this.leafF += (clamp(leafF, -3, 3) * leaves - this.leafF) * easeC;
    this.leafR += (clamp(leafR, -3, 3) * leaves - this.leafR) * easeC;
    this.loadF += (clamp(standF > 100 ? onF / standF : 1, 0, 3) - this.loadF) * easeC;
    this.loadR += (clamp(standR > 100 ? onR / standR : 1, 0, 3) - this.loadR) * easeC;
    this.twist += (clamp(twistRate, -3, 3) * (specOf(t).track ? C.hull : 1) - this.twist) * easeC;
    // The driveline's slack: the torque through the clutch jumping (taking up and letting go) is a clunk.
    const jump = Math.abs(t.engine.torque - this.lastTorque);
    this.lastTorque = t.engine.torque;
    if (!first && t.engine.locked && jump > K.lash.from && may('lash')) blows.push({ kind: 'lash', mag: clamp((jump - K.lash.from) / (K.lash.full - K.lash.from), 0.1, 1.2), wheel: -1 });

    // How rough: the springs' average speed, slowly following (a rough patch rattles on after the blow).
    const avg = n > 0 ? work / n : 0;
    this.rough += (clamp(avg / 0.6, 0, 1) - this.rough) * Math.min(1, dt / (avg / 0.6 > this.rough ? 0.08 : 0.4));
    const v = Math.abs(t.speed);
    const moving = clamp((v - K.rattle.speed) / 2, 0, 1);
    const rattle = this.rough > K.rattle.from ? clamp((this.rough - K.rattle.from) / (1 - K.rattle.from), 0, 1) * moving : 0;

    // The tyres: by what she is on (the ground under her, eased over from one to the next), and how many are down.
    const goal = surfaceWeights(surface);
    const ease = Math.min(1, dt / 0.35);
    this.ground.grass += (goal.grass - this.ground.grass) * ease;
    this.ground.gravel += (goal.gravel - this.ground.gravel) * ease;
    this.ground.earth += (goal.earth - this.ground.earth) * ease;
    this.ground.tarmac += (goal.tarmac - this.ground.tarmac) * ease;
    let down = 0;
    let soft = 0;
    for (const w of t.wheels) {
      if (!w.contact) continue;
      down++;
      soft += w.soft;
    }
    const on = n > 0 ? down / n : 0;
    // Sliding: the tread going faster or slower than the ground under it (wheelspin, a locked wheel) and the truck's travel
    // across her own heading (a drift); the worse of the two, from where a tyre starts to give.
    let spin = 0;
    for (const w of t.wheels) if (w.contact) spin = Math.max(spin, Math.abs(w.slip));
    const [qx, qy, qz, qw] = t.quat;
    const side = t.vel[0] * (1 - 2 * (qy * qy + qz * qz)) + t.vel[1] * 2 * (qx * qy + qw * qz) + t.vel[2] * 2 * (qx * qz - qw * qy);
    const lateral = v > 1.5 || Math.abs(side) > 1.2 ? Math.abs(side) : 0;
    const slide = on * Math.max(clamp((spin - K.slide.from) / K.slide.full, 0, 1), clamp((lateral - K.slide.from) / K.slide.full, 0, 1));
    // (Soft ground is heard only as the tread works in it: rolling, or spinning on the spot.)
    const working = clamp((Math.max(v, spin) - 0.2) / 1.3, 0, 1);
    const squelch = down > 0 ? clamp((soft / down - 0.4) / 0.5, 0, 1) * working : 0;

    // Her body dragging: the points that have gripped the ground, as she moves along it.
    let touching = 0;
    for (const s of t.scrape ?? []) if (s) touching++;
    const scrape = clamp(touching / 3, 0, 1) * clamp(v / 2.5, 0, 1);

    return {
      blows,
      speed: v < 0.25 ? 0 : v,
      on,
      ground: { grass: this.ground.grass * on, gravel: this.ground.gravel * on, earth: this.ground.earth * on, tarmac: this.ground.tarmac * on },
      slide,
      squelch,
      rough: this.rough,
      rattle,
      scrape,
      wind: clamp((v - K.wind.from) / (K.wind.full - K.wind.from), 0, 1) ** 2,
      leafF: this.leafF,
      leafR: this.leafR,
      loadF: this.loadF,
      loadR: this.loadR,
      twist: this.twist,
      wear: C.wear[0] + (C.wear[1] - C.wear[0]) * clamp(jointAge(t), 0, 1),
      cargo: (t.cargo ?? 0) >= K.samples.cargoKg ? 1 : 0,
      loose: looseness(t),
    };
  }
}

/** How old her joints are: her decay record's age, or her restored shell's if that is younger (a truck done up is tight again). */
export function jointAge(t: TruckState): number {
  const age = t.decay?.age ?? 0;
  const shell = t.looks?.shell?.age;
  return shell === undefined ? age : Math.min(age, shell);
}

/**
 * How much of her is on but not bolted down (`samples.loose`): for each part on her with bolts out, the share of its
 * bolts out times its mass over `kg`, summed, to 1. (Only the places with bolts out are looked at: no array is made.)
 */
export function looseness(t: TruckState): number {
  const u = t.unbolted;
  if (!u) return 0;
  const kg = CONFIG.audio.chassis.samples.loose.kg;
  let places: readonly PartPlace[] | null = null;
  let sum = 0;
  for (const id in u) {
    const mask = u[id];
    if (!mask) continue;
    if (t.gone && t.gone.includes(id)) continue;
    places ??= placesOf(t.spec);
    let p: PartPlace | null = null;
    for (const q of places) if (q.id === id) { p = q; break; }
    if (!p || p.bolts.length === 0) continue;
    let out = 0;
    for (let m = mask; m; m &= m - 1) out++;
    sum += (Math.min(out, p.bolts.length) / p.bolts.length) * Math.min(1, p.mass / kg);
  }
  return Math.min(1, sum);
}

/**
 * How twisted her frame is (m): the front axle's tilt (left spring less right) less the rear's (the bogie's mean).
 * The springs' lengths say it: when one corner rises and the diagonal one does too, the frame between them winds up.
 */
export function articulation(t: TruckState): number {
  const w = t.wheels;
  if (w.length < 4) return 0;
  let rear = 0;
  let axles = 0;
  for (let i = 2; i + 1 < w.length; i += 2) {
    rear += w[i].length - w[i + 1].length;
    axles++;
  }
  return w[0].length - w[1].length - rear / axles;
}
