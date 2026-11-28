import * as THREE from 'three';
import { CONFIG } from '../config';
import { groundHeight } from '../sim/terrain';
import { nearestSea, nearestWater, type WaterNear } from '../sim/water';
import { coverAt } from '../sim/weather';
import { biomeAmbience, birdRate, burnFar, burnLevel, owlRate, pickBird, shoreLevel, treeHiss, windLevel, type AmbientEnv, type Bird } from './ambienceModel';
import NATURE_SOURCE from './natureProcessor.js?raw';
import type { AudioWorld } from './spatial';

/**
 * The world's own sound (settings CONFIG.audio.ambience; how much of each from
 * audio/ambienceModel.ts): the wind and the trees in it, the burn you can hear before you see,
 * a tarn's lapping or the sea, and the birds. All on the ambient bus, all computed, none
 * recorded, and none of it listened to by its author.
 *
 * The wind, the trees and the water are computed in the audio thread by
 * audio/natureProcessor.js (turbulent gusts, leaves as grains, water as bubbles, waves that
 * break): see its header for what is modelled. The birds are made here, each call a run of
 * notes: a note is a pipe's tone (a little of its overtones) whose pitch follows a curve and
 * whose loudness swells and dies as a breath does, never a tone switched on and off. Each call
 * comes from a place round you, loses its top with distance, and carries the place's echo (a
 * computed one: a second or so of dying, darkening reflections), more of it the further off.
 *
 * It follows the listener: the nearest water is placed where its edge is, so a burn is heard
 * from the side it is on.
 */

/** What the game says each frame. */
export interface AmbienceNow {
  /** The listener (the camera). */
  pos: THREE.Vector3;
  hour: number;
  daylight: number;
  rain: number;
  cloud: number;
  fog: number;
  flood: number;
  biome: string;
  /** In a cab: the world is heard through glass and a roof. */
  inCab: boolean;
  /** How much of the place's trees are conifers, 0..1 (they sigh; broadleaves rustle). */
  needles: number;
}

/** The processor, given to each sound context once. */
const natureReady = new WeakMap<BaseAudioContext, Promise<void>>();

/** A note of a bird's call: how long (s), its pitch through it (`at` 0..1 → Hz), how loud (0..1 of the call's), and how its loudness moves if not a plain breath. */
interface Note {
  dur: number;
  hz: (u: number) => number;
  level?: number;
  /** A tremble in its loudness: times a second, and how deep (0..1). */
  trem?: [number, number];
  /** How much of the note its attack takes (0..1; a soft coo more, a sharp pipe less). */
  attack?: number;
}

export class Ambience {
  private readonly ctx: BaseAudioContext;
  private readonly mix: GainNode;
  private readonly cabFilter: BiquadFilterNode;
  private nature: AudioWorkletNode | null = null;
  private readonly windGain: GainNode;
  private readonly burn: { gain: GainNode; panner: PannerNode };
  private readonly shore: { gain: GainNode; panner: PannerNode };
  private readonly echo: ConvolverNode;
  private readonly pipe: PeriodicWave;
  private readonly flute: PeriodicWave;
  private sample = 0;
  // What the last sample found.
  private cover = 0;
  private crest = 0;
  private burnNear: WaterNear | null = null;
  private shoreNear: (WaterNear & { sea: boolean }) | null = null;
  private nextBird = 6;
  private nextOwl = 15;
  /** The levels as set last frame (for the tests and the readout). */
  readonly levels = { wind: 0, leaves: 0, burn: 0, shore: 0, birds: 0, calls: 0 };

  constructor(private readonly audio: AudioWorld) {
    const ctx = (this.ctx = audio.ctx);
    const A = CONFIG.audio.ambience;
    // Everything is heard through one gain and one filter, so a cab can shut the world out at once.
    this.mix = ctx.createGain();
    this.cabFilter = ctx.createBiquadFilter();
    this.cabFilter.type = 'lowpass';
    this.cabFilter.frequency.value = 20000;
    this.cabFilter.Q.value = 0.6;
    this.mix.connect(this.cabFilter).connect(audio.bus('ambient'));

    const gain = (v = 0): GainNode => {
      const g = ctx.createGain();
      g.gain.value = v;
      return g;
    };
    this.windGain = gain();
    this.windGain.connect(this.mix);
    this.burn = { gain: gain(), panner: this.panned() };
    this.burn.gain.connect(this.burn.panner);
    this.shore = { gain: gain(), panner: this.panned() };
    this.shore.gain.connect(this.shore.panner);

    let ready = natureReady.get(ctx);
    if (!ready) {
      ready = ctx.audioWorklet.addModule(URL.createObjectURL(new Blob([NATURE_SOURCE], { type: 'application/javascript' })));
      natureReady.set(ctx, ready);
    }
    ready
      .then(() => {
        this.nature = new AudioWorkletNode(ctx, 'world-nature', { numberOfInputs: 0, numberOfOutputs: 3, outputChannelCount: [2, 1, 1], processorOptions: { gust: A.wind.gust, seed: (Math.random() * 4294967295) >>> 0 } });
        this.nature.connect(this.windGain, 0);
        this.nature.connect(this.burn.gain, 1);
        this.nature.connect(this.shore.gain, 2);
      })
      .catch((err) => console.warn("The world's sound did not load; no wind or water.", err));

    // The birds' voices: a pipe's tone (a small bird's whistle: nearly pure, a little of two overtones) and a flute's (a
    // pigeon's and an owl's: rounder, with a hollow second overtone).
    this.pipe = ctx.createPeriodicWave(new Float32Array([0, 0, 0, 0, 0]), new Float32Array([0, 1, 0.16, 0.06, 0.02]));
    this.flute = ctx.createPeriodicWave(new Float32Array([0, 0, 0, 0, 0, 0]), new Float32Array([0, 1, 0.32, 0.05, 0.07, 0.01]));
    // The place's echo: computed, not recorded. A short wait, a few single returns (a hillside, the wood's edge), then
    // a dying wash that darkens as it goes (the air and the leaves take the top off each further reflection).
    {
      const len = Math.round(ctx.sampleRate * A.birds.echoTime);
      const ir = ctx.createBuffer(2, len, ctx.sampleRate);
      for (let c = 0; c < 2; c++) {
        const d = ir.getChannelData(c);
        let lp = 0;
        const wait = Math.round(0.03 * ctx.sampleRate);
        for (let i = wait; i < len; i++) {
          const u = i / len;
          // (The smoothing grows with time: later reflections are duller.)
          const k = 0.5 * Math.pow(1 - u, 2) + 0.03;
          lp += ((Math.random() * 2 - 1) - lp) * k;
          d[i] = lp * Math.exp(-5.5 * u) * (i < wait * 3 ? (i - wait) / (wait * 2) : 1);
        }
        for (let e = 0; e < 5; e++) {
          const at = Math.round((0.05 + 0.2 * Math.random()) * ctx.sampleRate);
          if (at < len) d[at] += (0.5 + 0.5 * Math.random()) * (Math.random() < 0.5 ? -1 : 1) * 0.6;
        }
        let sum = 0;
        for (let i = 0; i < len; i++) sum += d[i] * d[i];
        const norm = 1 / Math.sqrt(sum || 1);
        for (let i = 0; i < len; i++) d[i] *= norm;
      }
      this.echo = ctx.createConvolver();
      this.echo.normalize = false;
      this.echo.buffer = ir;
      this.echo.connect(this.mix);
    }
  }

  /** A panner into the mix that only places a sound (its level is worked out by hand: the water's distance is its edge's, not its middle's). */
  private panned(): PannerNode {
    const p = this.ctx.createPanner();
    p.panningModel = 'equalpower';
    p.distanceModel = 'linear';
    p.rolloffFactor = 0;
    p.connect(this.mix);
    return p;
  }

  /** Each frame. */
  update(dt: number, w: AmbienceNow): void {
    const A = CONFIG.audio.ambience;
    const now = this.ctx.currentTime;
    this.sample -= dt;
    // The land and the water round you, a few times a second.
    if (this.sample <= 0) {
      this.sample = 0.25;
      const { x, z } = w.pos;
      this.cover = coverAt(x, z);
      let around = 0;
      for (let k = 0; k < 8; k++) around += groundHeight(x + Math.cos((k * Math.PI) / 4) * 60, z + Math.sin((k * Math.PI) / 4) * 60);
      this.crest = groundHeight(x, z) - around / 8;
      const near = nearestWater(x, z, A.burn.range);
      this.burnNear = near.burn;
      const sea = nearestSea(x, z, A.shore.range);
      const still = near.still;
      this.shoreNear = sea && (!still || sea.d < still.d) ? { ...sea, sea: true } : still ? { ...still, sea: false } : null;
    }
    const env: AmbientEnv = { hour: w.hour, daylight: w.daylight, rain: w.rain, cloud: w.cloud, fog: w.fog, biome: w.biome, cover: this.cover, crest: this.crest };
    // A cab keeps most of it out and takes the highs off the rest.
    this.mix.gain.setTargetAtTime(w.inCab ? A.cab.gain : 1, now, 0.25);
    this.cabFilter.frequency.setTargetAtTime(w.inCab ? A.cab.cut : 20000, now, 0.2);

    const wind = windLevel(env);
    const leaves = treeHiss(env, wind);
    let burn = 0;
    let shore = 0;
    const P = this.nature?.parameters;
    const set = (name: string, v: number): void => void P?.get(name)?.setTargetAtTime(Number.isFinite(v) ? v : 0, now, 0.1);
    // The wind and what it does in the trees (the processor makes the gusts: this is only how hard it blows).
    set('wind', wind);
    set('cover', Math.min(1, this.cover * A.trees.gain));
    set('needles', w.needles);
    this.windGain.gain.setTargetAtTime(A.wind.gain * (w.inCab ? A.wind.cab : 1), now, 0.3);
    // Running water, from the edge of the nearest burn: busier the swifter, bigger and louder in spate, only its wash from far off.
    if (this.burnNear) {
      const b = this.burnNear;
      burn = A.burn.gain * burnLevel(b.d, b.current, b.width, w.flood, w.biome);
      this.audio.place(this.burn.panner, [b.x, b.y, b.z]);
      set('swift', Math.min(1, b.current / A.burn.current));
      set('spate', Math.min(1, w.flood));
      set('far', burnFar(b.d));
    }
    set('burn', burn > 0.0005 ? 1 : 0);
    this.burn.gain.gain.setTargetAtTime(burn, now, 0.35);
    // The shore: a tarn's lapping or the sea's waves.
    if (this.shoreNear) {
      const s = this.shoreNear;
      shore = A.shore.gain * shoreLevel(s.d, w.biome) * (s.sea ? 1 : 0.6);
      this.audio.place(this.shore.panner, [s.x, s.y, s.z]);
      set('sea', s.sea ? 1 : 0);
    }
    set('shore', shore > 0.0005 ? 1 : 0);
    this.shore.gain.gain.setTargetAtTime(shore, now, 0.5);

    // Birds, and at night owls: calls come at their rate, each from somewhere round you.
    const rate = birdRate(env);
    const owl = owlRate(env);
    this.nextBird -= dt;
    this.nextOwl -= dt;
    if (this.nextBird <= 0) {
      this.nextBird = rate > 0.01 ? -Math.log(1 - Math.random()) * (60 / rate) + 1.5 : 5;
      if (rate > 0.01) this.call(pickBird(env, Math.random()), w.pos);
    }
    if (this.nextOwl <= 0) {
      this.nextOwl = owl > 0.01 ? -Math.log(1 - Math.random()) * (60 / owl) + 6 : 8;
      if (owl > 0.01) this.call(biomeAmbience(w.biome).owl === 'horned' ? 'horned' : 'owl', w.pos);
    }
    Object.assign(this.levels, { wind, leaves, burn, shore, birds: rate, calls: owl });
  }

  /**
   * Somewhere round the listener for a call to come from, `near` to `far` m off and `high` m up:
   * where a call's notes feed. The air takes the top off it with distance, and the further it is
   * the more of what you hear is the place's echo of it.
   */
  private perch(at: THREE.Vector3, near: number, far: number, high: number, dur: number): AudioNode {
    const ctx = this.ctx;
    const A = CONFIG.audio.ambience.birds;
    const d = near + (far - near) * Math.pow(Math.random(), 0.7);
    const a = Math.random() * Math.PI * 2;
    const p = ctx.createPanner();
    p.panningModel = 'equalpower';
    p.distanceModel = 'inverse';
    p.refDistance = 10;
    p.rolloffFactor = 0.8;
    const x = at.x + Math.cos(a) * d;
    const z = at.z + Math.sin(a) * d;
    const y = Math.max(groundHeight(x, z) + high * (0.5 + Math.random()), at.y + 1);
    if (p.positionX) {
      p.positionX.value = x;
      p.positionY.value = y;
      p.positionZ.value = z;
    } else p.setPosition(x, y, z);
    const air = ctx.createBiquadFilter();
    air.type = 'lowpass';
    air.frequency.value = 14000 / (1 + d / 120);
    air.Q.value = 0.5;
    const send = ctx.createGain();
    send.gain.value = A.echo * (0.35 + 0.65 * Math.min(1, d / A.far));
    air.connect(p).connect(this.mix);
    p.connect(send).connect(this.echo);
    window.setTimeout(
      () => {
        try {
          p.disconnect();
          send.disconnect();
          air.disconnect();
        } catch {
          // Gone already.
        }
      },
      (dur + CONFIG.audio.ambience.birds.echoTime + 0.5) * 1000,
    );
    return air;
  }

  /**
   * Sings a run of notes into `to`, the first at `t0`, each after the last by its `gap` (s).
   * A note's pitch follows its curve with a little unsteadiness (no bird holds a note dead
   * still); its loudness rises as a breath does and dies away, never switched on or off.
   */
  private sing(to: AudioNode, t0: number, notes: (Note & { gap?: number })[], level: number, wave: PeriodicWave): number {
    const ctx = this.ctx;
    let t = t0;
    for (const n of notes) {
      t += n.gap ?? 0;
      const steps = Math.max(8, Math.min(96, Math.round(n.dur * 220)));
      const hz = new Float32Array(steps);
      const amp = new Float32Array(steps);
      const attack = n.attack ?? 0.18;
      const lv = level * (n.level ?? 1) * (0.8 + 0.4 * Math.random());
      let wobble = 0;
      for (let i = 0; i < steps; i++) {
        const u = i / (steps - 1);
        wobble += (Math.random() - 0.5) * 0.004 - wobble * 0.2;
        hz[i] = Math.max(40, n.hz(u) * (1 + wobble));
        // A breath: up over the attack (half a cosine), then down to nothing over the rest (a slower one).
        const env = u < attack ? 0.5 - 0.5 * Math.cos((Math.PI * u) / attack) : 0.5 + 0.5 * Math.cos((Math.PI * (u - attack)) / (1 - attack));
        const trem = n.trem ? 1 - n.trem[1] * (0.5 - 0.5 * Math.cos(2 * Math.PI * n.trem[0] * u * n.dur)) : 1;
        amp[i] = lv * Math.pow(env, 0.8) * trem;
      }
      amp[0] = 0;
      amp[steps - 1] = 0;
      const o = ctx.createOscillator();
      o.setPeriodicWave(wave);
      const g = ctx.createGain();
      g.gain.value = 0;
      o.frequency.setValueCurveAtTime(hz, t, n.dur);
      g.gain.setValueCurveAtTime(amp, t, n.dur);
      o.connect(g).connect(to);
      o.start(t);
      o.stop(t + n.dur + 0.02);
      t += n.dur;
    }
    return t - t0;
  }

  /** A bird's call (or the owl's), in the way that kind of bird has. */
  call(kind: Bird | 'owl' | 'horned', at: THREE.Vector3): void {
    const A = CONFIG.audio.ambience.birds;
    const t0 = this.ctx.currentTime + 0.05;
    const L = A.gain;
    const r = Math.random;
    /** A glide from `a` to `b` Hz, bent (`bend` above 1: late; below 1: early). */
    const glide = (a: number, b: number, bend = 1) => (u: number): number => a * Math.pow(b / a, Math.pow(u, bend));
    /** Up to a top and down again. */
    const arch = (a: number, top: number, b: number, where = 0.4) => (u: number): number => (u < where ? a * Math.pow(top / a, Math.sin((Math.PI / 2) * (u / where))) : top * Math.pow(b / top, 1 - Math.cos((Math.PI / 2) * ((u - where) / (1 - where)))));
    switch (kind) {
      case 'chaffinch': {
        // A run of quick down-slurred notes that tumbles down the scale, quickening, and ends in a flourish.
        const notes: (Note & { gap?: number })[] = [];
        let hz = 4700 + 900 * r();
        const n = 8 + Math.floor(r() * 5);
        for (let i = 0; i < n; i++) {
          notes.push({ dur: 0.06 - 0.0015 * i, hz: glide(hz * 1.12, hz * 0.84, 0.7), gap: i === 0 ? 0 : 0.045 - 0.002 * i, level: 0.55 + 0.45 * (i / n), attack: 0.25 });
          hz *= 0.955 - 0.02 * r();
        }
        notes.push({ dur: 0.13, hz: arch(hz * 0.85, hz * 1.5, hz * 0.7, 0.45), gap: 0.03, level: 1 });
        notes.push({ dur: 0.07, hz: glide(hz * 1.3, hz * 0.8), gap: 0.015, level: 0.7 });
        this.sing(this.perch(at, A.near, A.far, 7, 1.6), t0, notes, L * 0.7, this.pipe);
        break;
      }
      case 'blackbird': {
        // A slow, mellow phrase: a few rounded notes that slide between pitches, ending in a quiet high twitter.
        const notes: (Note & { gap?: number })[] = [];
        let hz = 1900 + 500 * r();
        const n = 3 + Math.floor(r() * 3);
        for (let i = 0; i < n; i++) {
          const next = Math.min(3100, Math.max(1500, hz * (0.75 + 0.6 * r())));
          const dur = 0.16 + 0.22 * r();
          notes.push(r() < 0.5 ? { dur, hz: glide(hz, next, 0.5 + r()), gap: i === 0 ? 0 : 0.05 + 0.08 * r() } : { dur, hz: arch(hz, Math.max(hz, next) * 1.08, next), gap: i === 0 ? 0 : 0.05 + 0.08 * r() });
          hz = next;
        }
        const tw = 4200 + 1400 * r();
        notes.push({ dur: 0.07, hz: glide(tw, tw * 1.25), gap: 0.09, level: 0.3 });
        notes.push({ dur: 0.09, hz: arch(tw * 1.2, tw * 1.5, tw * 0.9), gap: 0.03, level: 0.28 });
        this.sing(this.perch(at, A.near * 1.5, A.far, 9, 2.4), t0, notes, L, this.pipe);
        break;
      }
      case 'pigeon': {
        // A wood pigeon: five soft, low coos in its own rhythm (the second long and strong), said two or three times.
        const base = 440 + 50 * r();
        const coo = (dur: number, level: number, gap: number): Note & { gap?: number } => ({ dur, hz: arch(base * 0.93, base * 1.05, base * 0.9, 0.35), level, gap, attack: 0.35 });
        const notes: (Note & { gap?: number })[] = [];
        const times = 2 + Math.floor(r() * 2);
        for (let k = 0; k < times; k++) notes.push(coo(0.3, 0.7, k === 0 ? 0 : 0.5), coo(0.52, 1, 0.1), coo(0.3, 0.8, 0.12), coo(0.24, 0.65, 0.22), coo(0.26, 0.7, 0.08));
        this.sing(this.perch(at, A.near * 2, A.far, 10, 7), t0, notes, L * 1.5, this.flute);
        break;
      }
      case 'cuckoo': {
        // Two notes, the second a third below, over and over, from far off.
        const hi = 650 + 40 * r();
        const notes: (Note & { gap?: number })[] = [];
        const times = 3 + Math.floor(r() * 6);
        for (let k = 0; k < times; k++) {
          notes.push({ dur: 0.2, hz: arch(hi * 0.97, hi, hi * 0.985, 0.3), gap: k === 0 ? 0 : 0.62, attack: 0.25 });
          notes.push({ dur: 0.3, hz: arch(hi * 0.79, hi * 0.8, hi * 0.77, 0.25), gap: 0.11, attack: 0.25, level: 0.9 });
        }
        this.sing(this.perch(at, A.far * 0.8, A.far * 2.5, 12, 9), t0, notes, L * 2.2, this.flute);
        break;
      }
      case 'curlew': {
        // The moor's own: slow rising whistles, "cur-lee", then a bubbling trill that quickens, peaks and falls away.
        const notes: (Note & { gap?: number })[] = [];
        const base = 1050 + 150 * r();
        const calls = 2 + Math.floor(r() * 2);
        for (let i = 0; i < calls; i++) notes.push({ dur: 0.5 + 0.1 * r(), hz: glide(base, base * 1.75, 2.2), gap: i === 0 ? 0 : 0.2, attack: 0.3 });
        let gap = 0.075;
        let hz = base * 1.45;
        for (let i = 0; i < 18; i++) {
          const k = i / 17;
          notes.push({ dur: 0.06, hz: glide(hz * 0.92, hz * 1.1, 1.5), gap: i === 0 ? 0.25 : gap, level: 0.5 + 0.5 * Math.sin(Math.PI * k), attack: 0.3 });
          gap = k < 0.5 ? gap * 0.9 : gap * 1.1;
          hz *= k < 0.4 ? 1.012 : 0.985;
        }
        this.sing(this.perch(at, A.near * 3, A.far * 2.2, 25, 4.5), t0, notes, L * 1.3, this.pipe);
        break;
      }
      case 'oystercatcher': {
        // By the shore: sharp, loud piping notes, a run that quickens.
        const notes: (Note & { gap?: number })[] = [];
        const hz = 3100 + 400 * r();
        const n = 5 + Math.floor(r() * 8);
        let gap = 0.16;
        for (let i = 0; i < n; i++) {
          notes.push({ dur: 0.09, hz: arch(hz * 0.86, hz * 1.1, hz * 0.8, 0.3), gap: i === 0 ? 0 : gap, attack: 0.12 });
          gap = Math.max(0.05, gap * 0.87);
        }
        this.sing(this.perch(at, A.near * 3, A.far * 2, 12, 3.5), t0, notes, L * 1.5, this.pipe);
        break;
      }
      case 'chickadee': {
        // A mountain chickadee: three or four clear whistles, the first highest and the rest a step down, "fee-bee-bee".
        const hi = 3700 + 300 * r();
        const n = 3 + Math.floor(r() * 2);
        const notes: (Note & { gap?: number })[] = [{ dur: 0.28, hz: arch(hi * 0.99, hi, hi * 0.97, 0.3), attack: 0.2 }];
        for (let i = 1; i < n; i++) notes.push({ dur: 0.2, hz: arch(hi * 0.83, hi * 0.85, hi * 0.82, 0.3), gap: 0.07, level: 0.85, attack: 0.2 });
        this.sing(this.perch(at, A.near, A.far, 7, 1.6), t0, notes, L * 0.8, this.pipe);
        break;
      }
      case 'thrush': {
        // A hermit thrush (in the Andes' cloud forest a thrush of its own kind): one long pure note, then a fluty
        // phrase that tumbles up and down above it; the next song pitched elsewhere.
        const base = 1900 + 1300 * r();
        const notes: (Note & { gap?: number })[] = [{ dur: 0.45, hz: arch(base * 0.98, base, base * 0.99, 0.3), attack: 0.3 }];
        let hz = base * 1.35;
        for (let i = 0; i < 6; i++) {
          notes.push({ dur: 0.07, hz: glide(hz, hz * (i % 2 ? 1.18 : 0.86)), gap: i === 0 ? 0.02 : 0.012, level: 0.7 - 0.06 * i, attack: 0.15 });
          hz *= i % 2 ? 1.08 : 0.97;
        }
        this.sing(this.perch(at, A.near * 1.5, A.far, 8, 2.5), t0, notes, L, this.flute);
        break;
      }
      case 'warbler': {
        // A yellow-rumped warbler: a loose, quick trill of sweet notes that rises or falls at the end.
        const hz = 3600 + 700 * r();
        const up = r() < 0.5;
        const notes: (Note & { gap?: number })[] = [];
        const n = 7 + Math.floor(r() * 5);
        for (let i = 0; i < n; i++) {
          const k = i / (n - 1);
          const at2 = hz * (1 + (up ? 0.25 : -0.2) * k * k);
          notes.push({ dur: 0.05, hz: arch(at2 * 0.9, at2 * 1.08, at2 * 0.95, 0.4), gap: i === 0 ? 0 : 0.035, level: 0.6 + 0.3 * k, attack: 0.2 });
        }
        this.sing(this.perch(at, A.near, A.far, 9, 1.8), t0, notes, L * 0.6, this.pipe);
        break;
      }
      case 'tinamou': {
        // A tinamou in the cloud forest's floor: one tremulous, mournful whistle that slides up and then down, said two or three times.
        const base = 1100 + 250 * r();
        const notes: (Note & { gap?: number })[] = [];
        const times = 2 + Math.floor(r() * 2);
        for (let k = 0; k < times; k++) notes.push({ dur: 0.9, hz: (u) => arch(base * 0.92, base * 1.12, base * 0.88, 0.45)(u) * (1 + 0.01 * Math.sin(2 * Math.PI * 7 * u)), gap: k === 0 ? 0 : 1.6 + r(), trem: [7, 0.3], attack: 0.35 });
        this.sing(this.perch(at, A.near * 3, A.far * 2, 2, 7), t0, notes, L * 1.6, this.flute);
        break;
      }
      case 'horned': {
        // A great horned owl in the dark, as in the woods of the American West: deep, soft hoots in its own rhythm, "hoo, h-hoo, hoo, hoo".
        const hz = 280 + 30 * r();
        const hoot = (dur: number, gap: number, level = 1): Note & { gap?: number } => ({ dur, hz: arch(hz * 0.96, hz * 1.03, hz * 0.92, 0.3), gap, level, attack: 0.3 });
        const notes: (Note & { gap?: number })[] = [hoot(0.45, 0), hoot(0.14, 0.25, 0.7), hoot(0.35, 0.06), hoot(0.5, 0.35), hoot(0.5, 0.3, 0.85)];
        this.sing(this.perch(at, 40, A.far * 2.5, 9, 6), t0, notes, L * 2.6, this.flute);
        break;
      }
      case 'owl': {
        // A tawny owl in the dark: a long hoot, a wait, a short one, then the long quavering one.
        const hz = 350 + 50 * r();
        const notes: (Note & { gap?: number })[] = [
          { dur: 0.6, hz: arch(hz * 0.9, hz * 1.06, hz * 0.97, 0.25), attack: 0.2 },
          { dur: 0.14, hz: arch(hz * 0.95, hz * 1.02, hz * 0.95), gap: 1.5 + 0.8 * r(), level: 0.6, attack: 0.3 },
          { dur: 1.0, hz: (u) => hz * (1.04 - 0.1 * u) * (1 + 0.012 * Math.sin(2 * Math.PI * 8 * u)), gap: 0.16, trem: [8.5, 0.6], attack: 0.12 },
        ];
        this.sing(this.perch(at, 40, A.far * 2.5, 9, 5), t0, notes, L * 2.4, this.flute);
        break;
      }
    }
  }
}
