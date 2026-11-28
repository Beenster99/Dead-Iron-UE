import { CONFIG } from '../config';
import type { EngineState } from '../sim/world';

/**
 * The beat of the engine: each cylinder's firing heard as its own blow (owner: "I can't hear
 * the beat of the engine. I'd like to hear the detonations of the cylinders on these slow
 * revving engines").
 *
 * The recorded loops (engineVoice.ts) give her the right tone, but a loop is a steady stretch
 * of sound: its own beat is blurred by the recording and by the crossfade between two loops.
 * So the beat is computed and laid over them, sample by sample, from the engine model:
 *   - a four-stroke fires each cylinder once in two turns: a six three times a turn, rpm / 20 blows a second; a V8 four times, rpm / 15; a four twice, rpm / 30 (28 at a
 *     560 idle: slow enough to count; 70 at 1400, where they run together into a note);
 *   - each blow is the burning charge hitting the piston and the iron ringing after it. It is
 *     made of three parts, so that it is heard on any speaker: a THUMP (the block and the
 *     stack, about 90 Hz: felt on good speakers, lost on the headset's small ones), a BARK
 *     (the exhaust, about 270 Hz) and the diesel KNOCK (a click of noise about 1.8 kHz: the
 *     sharp rise of pressure when the fuel lights; this is what carries the beat on small
 *     speakers);
 *   - no two cylinders are quite alike (`uneven`), so the blows come in a pattern that repeats
 *     every two turns: the lope of a slow diesel;
 *   - harder with fuel (`light` with none, 1 at full): she knocks when she pulls;
 *   - a cylinder that misses (the model's `hit`: cold, or air in the fuel) gives no blow, only
 *     the soft puff of its compression: the gap is heard;
 *   - as the revs rise the blows crowd together and the recordings take over: the layer fades
 *     from `fadeFrom` rpm to a share `atSpeed` at `fadeTo`.
 * Nothing is a sequence: the worklet is told the revs, the fuel, whether she fires and whether
 * the cylinder now on its stroke lit, every frame.
 */
const BEAT_WORKLET = `
class Ring {
  constructor(freq, q) { this.y1 = 0; this.y2 = 0; this.set(freq, q); }
  set(freq, q) {
    const w = 2 * Math.PI * freq / sampleRate;
    const r = Math.exp(-w / (2 * q));
    this.a1 = 2 * r * Math.cos(w);
    this.a2 = -r * r;
    this.g = 1 - r;
  }
  step(x) { const y = this.g * x + this.a1 * this.y1 + this.a2 * this.y2; this.y2 = this.y1; this.y1 = y; return y; }
}
class EngineBeat extends AudioWorkletProcessor {
  static get parameterDescriptors() {
    return [
      { name: 'rpm', defaultValue: 0, minValue: 0, maxValue: 4000, automationRate: 'k-rate' },
      { name: 'load', defaultValue: 0, minValue: 0, maxValue: 1, automationRate: 'k-rate' },
      { name: 'firing', defaultValue: 0, minValue: 0, maxValue: 1, automationRate: 'k-rate' },
      { name: 'hit', defaultValue: 1, minValue: 0, maxValue: 1, automationRate: 'k-rate' },
    ];
  }
  constructor(options) {
    super();
    const o = options.processorOptions;
    this.o = o;
    this.phase = 0;
    this.cyl = 0;
    // Each cylinder's own strength, fixed for this engine (firing order's pattern): as many as she has.
    this.n = o.cylinders || 6;
    const pattern = [1, -0.9, 0.35, -0.5, 0.8, -1, 0.6, -0.3];
    this.strength = Array.from({ length: this.n }, (_, i) => 1 + o.uneven * pattern[i % pattern.length]);
    this.blow = 0;   // the pressure pulse that drives the thump and the bark
    this.click = 0;  // the knock's envelope
    this.seed = 9091;
    this.thump = new Ring(o.thumpHz, 2.2);
    this.bark = new Ring(o.barkHz, 2.6);
    this.knock = new Ring(o.knockHz, 1.6);
  }
  rnd() { this.seed = (this.seed * 16807) % 2147483647; return this.seed / 2147483647; }
  process(inputs, outputs, p) {
    const out = outputs[0][0];
    const o = this.o;
    const rpm = p.rpm[0];
    const load = p.load[0];
    const firing = p.firing[0] > 0.5;
    const lit = p.hit[0] > 0.5;
    // A four-stroke fires each cylinder once in two turns: cylinders / 2 blows a turn.
    const step = (rpm / 60) * (this.n / 2) / sampleRate;
    // The blow is short against the gap between blows at idle (36 ms), so each stands alone.
    const blowDecay = Math.exp(-1 / (0.0035 * sampleRate));
    const clickDecay = Math.exp(-1 / (0.0012 * sampleRate));
    const hard = o.light + (1 - o.light) * load;
    for (let i = 0; i < out.length; i++) {
      this.phase += step;
      if (this.phase >= 1) {
        this.phase -= 1;
        this.cyl = (this.cyl + 1) % this.n;
        // (And no two firings of one cylinder are quite alike either.)
        const s = this.strength[this.cyl] * (0.92 + 0.16 * this.rnd());
        if (firing && lit) { this.blow += s * hard; this.click += s * hard; }
        else if (rpm > 30) this.blow += 0.12 * s; // compression only: a puff
      }
      const n = this.rnd() * 2 - 1;
      const y = this.thump.step(this.blow) * o.thump + this.bark.step(this.blow) * o.bark + this.knock.step(n * this.click) * o.knock;
      this.blow *= blowDecay;
      this.click *= clickDecay;
      out[i] = y * 0.03; // (so that a gain of 1 is about as loud as the recordings at idle)
    }
    return true;
  }
}
registerProcessor('engine-beat', EngineBeat);
`;

const modules = new WeakMap<BaseAudioContext, Promise<void>>();

export class EngineBeat {
  private readonly gain: GainNode;
  private constructor(
    private readonly ctx: BaseAudioContext,
    private readonly node: AudioWorkletNode,
    out: AudioNode,
  ) {
    this.gain = ctx.createGain();
    this.gain.gain.value = 0;
    node.connect(this.gain).connect(out);
  }

  /** Rejects where worklets can't be had; the engine is then heard without this layer. */
  static async load(ctx: BaseAudioContext, out: AudioNode, cylinders = 6): Promise<EngineBeat> {
    let m = modules.get(ctx);
    if (!m) {
      const url = URL.createObjectURL(new Blob([BEAT_WORKLET], { type: 'application/javascript' }));
      m = ctx.audioWorklet.addModule(url);
      modules.set(ctx, m);
    }
    await m;
    const B = CONFIG.audio.engine.beat;
    const node = new AudioWorkletNode(ctx, 'engine-beat', {
      numberOfInputs: 0,
      numberOfOutputs: 1,
      outputChannelCount: [1],
      processorOptions: { ...B, cylinders },
    });
    return new EngineBeat(ctx, node, out);
  }

  /** Every frame, from the engine's state. */
  update(e: EngineState): void {
    const A = CONFIG.audio.engine;
    const now = this.ctx.currentTime;
    const rpm = Math.abs(e.rpm);
    const P = this.node.parameters;
    P.get('rpm')?.setTargetAtTime(rpm, now, 0.03);
    P.get('load')?.setTargetAtTime(e.fuel, now, 0.05);
    P.get('firing')?.setValueAtTime(e.running ? 1 : 0, now);
    P.get('hit')?.setValueAtTime(e.hit ? 1 : 0, now);
    this.gain.gain.setTargetAtTime(rpm > 30 ? A.volume * A.beat.gain * beatShare(rpm, A.beat) : 0, now, 0.05);
  }
}

/** How much of the beat layer is heard at `rpm`: all of it when slow, `atSpeed` of it when fast. */
export function beatShare(rpm: number, B: { fadeFrom: number; fadeTo: number; atSpeed: number }): number {
  const u = Math.min(1, Math.max(0, (rpm - B.fadeFrom) / (B.fadeTo - B.fadeFrom)));
  return 1 + (B.atSpeed - 1) * u;
}
