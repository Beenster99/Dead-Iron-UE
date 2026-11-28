import { CONFIG } from '../config';
import { beatShare } from './engineBeat';
import type { EngineState } from '../sim/world';

/**
 * The engine's voice, from recordings of real engines (owner: "it has to sound like a big
 * diesel... computed sound might not work here").
 *
 * The recordings are steady stretches of real diesels at different speeds, cut into loops that
 * turn over without a seam (tools/audio/make_loops.py; public/audio/CREDITS.md says where each
 * came from). Nothing is a canned sequence: every frame the engine model says how fast she is
 * turning and how much fuel the governor is giving her, and that sets
 *   - each loop's speed: a loop recorded at 900 rpm, played 10 % faster, is the engine at
 *     990 rpm (its beat and its pitch rise together, as a real engine's do);
 *   - which loops are heard: the two recorded nearest her present revs, crossfaded, so no
 *     loop is ever stretched far from the speed it was recorded at;
 *   - a "working hard" layer and a brighter tone as the governor opens the rack (load);
 *   - the starter's loop while she is cranked, turning as fast as the model is turning her, so
 *     a labouring starter sounds it.
 * So starting, catching, running up, lugging down and stalling all come out of the model: the
 * catch is the starter fading as the idle loop climbs from cranking speed.
 */

/**
 * The loops, with their lengths in s as cut by tools/audio/make_loops.py. (`low` and `mid` set
 * to the sample, 19 Nov 2026: decoded, their seams fell a sample off where the sound carries on,
 * a small click each time round, 3.5 and 1.9 times a normal sample's step; at the sample found by
 * matching the ends, 0.8 and 0.3. Measured on the files decoded at 44.1 kHz.)
 */
const LOOPS = {
  idle: 9.9278,
  low: 537284 / 44100 - 0.25,
  mid: 450990 / 44100 - 0.25,
  high: 4.2085,
  load: 10.9913,
  starter: 0.9012,
} as const;
/** One-shot sounds. */
const SHOTS = ['starterOff', 'gear1', 'gear2', 'gear3', 'gear4'] as const;
/** Each loop's file holds this much of the loop again before its start and after its end. */
const PAD = 0.25;

type LoopName = keyof typeof LOOPS;
type ShotName = (typeof SHOTS)[number];

interface Voice {
  src: AudioBufferSourceNode;
  gain: GainNode;
}

const recordings = new WeakMap<AudioContext, Promise<Map<string, AudioBuffer>>>();

export class EngineVoice {
  private readonly voices = new Map<LoopName, Voice>();
  private readonly shots = new Map<ShotName, AudioBuffer>();
  private readonly tone: BiquadFilterNode;
  private wasCranking = false;
  /** True once the recordings are loaded and playing (silently until the engine turns). */
  ready = false;

  /** Loads the recordings; rejects if any is missing or won't decode (the caller falls back). */
  static async load(ctx: AudioContext, out: AudioNode): Promise<EngineVoice> {
    // (Fetched and decoded once, however many trucks there are.)
    let loading = recordings.get(ctx);
    if (!loading) {
      const base = `${import.meta.env.BASE_URL}audio/`;
      const names = [...(Object.keys(LOOPS) as LoopName[]), ...SHOTS];
      loading = Promise.all(
        names.map(async (n) => {
          const res = await fetch(`${base}${n}.mp3`);
          if (!res.ok) throw new Error(`audio/${n}.mp3: ${res.status}`);
          return [n, await ctx.decodeAudioData(await res.arrayBuffer())] as [string, AudioBuffer];
        }),
      ).then((pairs) => new Map(pairs));
      recordings.set(ctx, loading);
    }
    return new EngineVoice(ctx, out, await loading);
  }

  private constructor(
    private readonly ctx: AudioContext,
    out: AudioNode,
    buffers: Map<string, AudioBuffer>,
  ) {
    const A = CONFIG.audio.engine;
    // The old film recordings are thin below 60 Hz: lift what bass they have.
    const bass = ctx.createBiquadFilter();
    bass.type = 'lowshelf';
    bass.frequency.value = A.bass.hz;
    bass.gain.value = A.bass.db;
    // The tone opens with the load (update).
    this.tone = ctx.createBiquadFilter();
    this.tone.type = 'lowpass';
    this.tone.frequency.value = A.tone.light;
    this.tone.Q.value = 0.5;
    bass.connect(this.tone).connect(out);
    for (const name of Object.keys(LOOPS) as LoopName[]) {
      const src = ctx.createBufferSource();
      src.buffer = buffers.get(name)!;
      src.loop = true;
      src.loopStart = PAD;
      src.loopEnd = PAD + LOOPS[name];
      const gain = ctx.createGain();
      gain.gain.value = 0;
      // The starter is its own sound, not the engine's: it skips the engine's tone control.
      src.connect(gain).connect(name === 'starter' ? out : bass);
      // Each loop starts somewhere else in its turn, so two never pulse together.
      src.start(0, PAD + Math.random() * LOOPS[name]);
      this.voices.set(name, { src, gain });
    }
    for (const s of SHOTS) this.shots.set(s, buffers.get(s)!);
    this.out = out;
    this.ready = true;
  }
  private readonly out: AudioNode;

  /**
   * Every frame, from the engine's state. `share`: how much of the recordings is heard (less
   * than 1 when the computed pipes carry her voice and these lie under them), `roar` the same
   * for the "working hard" layer. The starter is never turned down.
   */
  update(e: EngineState, withBeat: boolean, idleRpm: number, share = 1, roar = 1, piped = false): void {
    const A = CONFIG.audio.engine;
    // Above the fastest recording's speed (a small engine's top revs: the Scout's 3,400) a
    // loop would be played half again as fast, and its short turn heard going round. With the
    // computed pipes under her (`piped`), the recordings step back there and the pipes carry
    // her voice (owner, 17 Nov 2026: "the sample kind of is looping badly").
    if (piped) {
      const top = A.loops[A.loops.length - 1].rpm;
      const F = A.highFade;
      const hi = clamp((Math.abs(e.rpm) / top - F.from) / (F.to - F.from), 0, 1);
      share *= 1 - hi * (1 - F.keep);
      roar *= 1 - hi * (1 - F.keep);
    }
    const E = { idleRpm };
    const now = this.ctx.currentTime;
    const rpm = Math.abs(e.rpm);
    /**
     * How much of her voice there is. Running: all of it, louder with the fuel. Not firing but
     * turning (on the starter, or running down after the stop control or a stall): what is
     * left is compression and the gear train, fading with her speed.
     */
    // A cylinder that misses is a beat missing from her voice: the stumble from cold and the
    // hunting with air in the fuel are heard as the model does them.
    const beat = e.running && !e.hit ? 1 - A.missDip : 1;
    const alive = (e.running ? A.light + (1 - A.light) * e.fuel : A.motored * Math.min(1, rpm / E.idleRpm)) * beat;
    const weights = loopWeights(rpm, A.loops);
    // With the computed beat laid over them, the loops step back a little where it is heard.
    const room = withBeat && e.running ? 1 - A.beat.duck * (beatShare(rpm, A.beat) - A.beat.atSpeed) / (1 - A.beat.atSpeed) : 1;
    for (let i = 0; i < A.loops.length; i++) {
      const L = A.loops[i];
      const v = this.voices.get(L.name)!;
      v.gain.gain.setTargetAtTime(A.volume * share * L.gain * alive * room * weights[i], now, beat < 1 ? 0.012 : 0.04);
      v.src.playbackRate.setTargetAtTime(clamp(rpm / L.rpm, A.rate.min, A.rate.max), now, 0.03);
    }
    // Working hard: the roar that comes with fuel. Mostly noise, so its pitch follows the revs
    // only part of the way.
    const load = this.voices.get('load')!;
    load.gain.gain.setTargetAtTime(e.running ? A.volume * roar * A.load.gain * Math.pow(e.fuel, A.load.curve) : 0, now, 0.08);
    load.src.playbackRate.setTargetAtTime(clamp(Math.pow(Math.max(rpm, 1) / A.load.rpm, A.load.follow), 0.6, 1.6), now, 0.05);
    this.tone.frequency.setTargetAtTime(A.tone.light + (A.tone.full - A.tone.light) * (e.running ? e.fuel : 0), now, 0.08);
    // The starter turns as fast as the model turns her.
    const st = this.voices.get('starter')!;
    st.gain.gain.setTargetAtTime(e.cranking ? A.volume * A.starter.gain : 0, now, e.cranking ? 0.015 : 0.04);
    st.src.playbackRate.setTargetAtTime(clamp(rpm / A.starter.rpm, A.starter.minRate, A.starter.maxRate), now, 0.05);
    if (this.wasCranking && !e.cranking) this.shot('starterOff', A.starter.gain * 0.7);
    this.wasCranking = e.cranking;
  }

  /** The gear lever going home: one of a few recorded clunks. */
  gear(mag: number): void {
    const n = (1 + Math.floor(Math.random() * 4)) as 1 | 2 | 3 | 4;
    this.shot(`gear${n}`, CONFIG.audio.engine.gearClunk * mag, 0.9 + Math.random() * 0.2);
  }

  private shot(name: ShotName, gain: number, rate = 1): void {
    const src = this.ctx.createBufferSource();
    src.buffer = this.shots.get(name)!;
    src.playbackRate.value = rate;
    const g = this.ctx.createGain();
    g.gain.value = gain;
    src.connect(g).connect(this.out);
    src.start();
  }
}

/**
 * How loud each loop is at `rpm`: the two recorded either side of it, crossfaded at equal
 * power on a scale of ratios (so the fade is centred where both are stretched equally).
 * Below the first loop's speed only it is heard; above the last, only that.
 */
export function loopWeights(rpm: number, loops: readonly { rpm: number }[]): number[] {
  const w = loops.map(() => 0);
  if (rpm <= loops[0].rpm) w[0] = 1;
  else if (rpm >= loops[loops.length - 1].rpm) w[loops.length - 1] = 1;
  else {
    let i = 0;
    while (rpm > loops[i + 1].rpm) i++;
    const u = Math.log(rpm / loops[i].rpm) / Math.log(loops[i + 1].rpm / loops[i].rpm);
    w[i] = Math.cos((u * Math.PI) / 2);
    w[i + 1] = Math.sin((u * Math.PI) / 2);
  }
  return w;
}

function clamp(v: number, lo: number, hi: number): number {
  return Math.min(hi, Math.max(lo, v));
}
