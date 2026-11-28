import type { AudioWorld } from './spatial';

/**
 * Rain's sound (run 3, W1): a hiss of noise, its loudness from how hard it is raining now
 * (sim/weather.ts), on the ambient bus. In a cab it is the drumming on the roof instead: lower
 * and duller. Computed: a loop of white noise through two filters, nothing recorded.
 * (Not listened to in a session: measured only. The levels are guesses for the owner to set.)
 */
export class RainSound {
  private readonly gain: GainNode;
  private readonly tone: BiquadFilterNode;
  private readonly ctx: AudioContext;

  constructor(audio: AudioWorld) {
    const ctx = (this.ctx = audio.ctx as AudioContext);
    const len = ctx.sampleRate * 2;
    const buf = ctx.createBuffer(1, len, ctx.sampleRate);
    const d = buf.getChannelData(0);
    // (Patter: noise whose loudness flickers, as drops land, rather than a smooth hiss.)
    let flick = 0;
    for (let i = 0; i < len; i++) {
      if (i % 64 === 0) flick = 0.55 + 0.45 * Math.random();
      d[i] = (Math.random() * 2 - 1) * flick;
    }
    const src = ctx.createBufferSource();
    src.buffer = buf;
    src.loop = true;
    const high = ctx.createBiquadFilter();
    high.type = 'highpass';
    high.frequency.value = 400;
    this.tone = ctx.createBiquadFilter();
    this.tone.type = 'lowpass';
    this.tone.frequency.value = 6000;
    this.gain = ctx.createGain();
    this.gain.gain.value = 0;
    src.connect(high).connect(this.tone).connect(this.gain).connect(audio.bus('ambient'));
    src.start();
  }

  /** `rain` 0..1 now; `inCab`: under a roof. */
  update(rain: number, inCab: boolean): void {
    const t = this.ctx.currentTime;
    this.gain.gain.setTargetAtTime(0.16 * Math.pow(Math.max(0, rain), 0.7) * (inCab ? 1.4 : 1), t, 0.4);
    this.tone.frequency.setTargetAtTime(inCab ? 1400 : 6000, t, 0.2);
  }
}
