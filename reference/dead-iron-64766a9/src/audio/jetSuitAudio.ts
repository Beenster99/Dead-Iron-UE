import * as THREE from 'three';
import { CONFIG } from '../config';
import SOURCE from './jetSuitProcessor.js?raw';
import type { AudioWorld } from './spatial';

/**
 * The jet suits' turbines heard (change set 292; audio/jetSuitProcessor.js computes them): one
 * voice for each suit whose turbines turn, yours and everyone else's, from where the suit is (a
 * panner there), driven each frame by its three spools. Made when a suit first turns, kept while
 * it is worn, let go when it is not. Not listened to by its author: measured
 * (tests/jetSuitSound.test.ts).
 */
export interface JetVoice {
  id: string;
  pos: THREE.Vector3;
  /** [left arm, right arm, back], 0..1 of full speed. */
  spool: readonly number[];
  lit: boolean;
}

const ready = new WeakMap<BaseAudioContext, Promise<void>>();

interface Voice {
  node: AudioWorkletNode | null;
  panner: PannerNode;
  last: string;
  seen: boolean;
}

export class JetSuitAudio {
  private readonly voices = new Map<string, Voice>();
  private loaded = false;
  private failed = false;

  constructor(private readonly audio: AudioWorld) {
    const ctx = audio.ctx;
    let r = ready.get(ctx);
    if (!r) {
      r = ctx.audioWorklet.addModule(URL.createObjectURL(new Blob([SOURCE], { type: 'application/javascript' })));
      ready.set(ctx, r);
    }
    r.then(() => (this.loaded = true)).catch((err) => {
      this.failed = true;
      console.warn("The jet suit's sound did not load; it flies in silence.", err);
    });
  }

  /** Each frame: the suits worn now, with their turbines' spools. */
  update(list: readonly JetVoice[]): void {
    if (!this.loaded || this.failed) return;
    const S = CONFIG.jetSuit.sound;
    for (const v of this.voices.values()) v.seen = false;
    for (const j of list) {
      let v = this.voices.get(j.id);
      if (!v) {
        // (Not made until its turbines first turn.)
        if (!j.lit && j.spool[0] + j.spool[1] + j.spool[2] <= 0) continue;
        const panner = this.audio.panner(j.pos, 'effects', S.ref);
        const node = new AudioWorkletNode(this.audio.ctx, 'jet-suit-sound', {
          numberOfInputs: 0,
          numberOfOutputs: 1,
          outputChannelCount: [1],
          processorOptions: { seed: (Math.random() * 4294967295) >>> 0, gain: S.gain, full: S.full, idle: CONFIG.jetSuit.idle, blades: S.blades, top: S.top, roarHz: S.roarHz, lightOff: S.lightOff, detune: S.detune, knee: S.knee, ratio: S.ratio },
        });
        node.connect(panner);
        v = { node, panner, last: '', seen: true };
        this.voices.set(j.id, v);
      }
      v.seen = true;
      this.audio.place(v.panner, j.pos);
      // (Sent only when it changes, to the nearest thousandth.)
      const sign = `${j.spool[0].toFixed(3)},${j.spool[1].toFixed(3)},${j.spool[2].toFixed(3)},${j.lit ? 1 : 0}`;
      if (sign !== v.last) v.node?.port.postMessage({ spool: [j.spool[0], j.spool[1], j.spool[2]], lit: j.lit ? 1 : 0 });
      v.last = sign;
    }
    // A suit taken off (or its wearer gone): its voice let go.
    for (const [id, v] of this.voices)
      if (!v.seen) {
        v.node?.disconnect();
        v.panner.disconnect();
        this.voices.delete(id);
      }
  }
}
