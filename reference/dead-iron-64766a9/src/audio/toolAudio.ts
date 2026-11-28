import * as THREE from 'three';
import { CONFIG } from '../config';
import TOOL_SOURCE from './toolProcessor.js?raw';
import type { AudioWorld } from './spatial';
import { loadToolSets, playPiece, ToolLoop } from './toolSamples';

/**
 * The restoration tools' sounds (change set 271; audio/toolProcessor.js computes them): the
 * grinder's motor and bite, the wire brush's strokes, the spray, the welder's arc, the hammer's
 * blows on the panel and dolly, the filler's spreader. Heard from where the tool meets the work
 * (a panner there), driven each frame by what the toolkit says is being done (app/toolkit.ts
 * `working`). Not listened to by its author: measured (tests/toolSound.test.ts).
 *
 * Since change set 301 (the owner: the computed grinder "hollow", the welder "bubbles", the hammer "a
 * xylophone") a tool with a recording chosen (CONFIG.audio.layers.tools.samples; audio/toolSamples.ts) plays
 * that instead: loops for the grinder's disc running and biting, the arc, the brush and the spray; a blow for
 * the hammer, one sound on a dent and another on a straight panel. The computed voice stays for the rest (the
 * filler's spreader) and while the recordings load.
 */

/** What is being worked this frame, as the toolkit reports it. */
export interface Working {
  kind: string;
  /** Where the tool meets the work (world), and where it is held from (its working end). */
  at: THREE.Vector3;
  from: THREE.Vector3;
  /** The way the tool points into the work (unit). */
  dir: THREE.Vector3;
  /** What it is on: as found (rusty), thick scale, bare metal, primer or paint, a patch, a hole. */
  surface: 'rust' | 'thick' | 'bare' | 'coat' | 'patch' | 'hole';
  /** Whether it is doing anything there (false: refused, or nothing left to do). */
  biting: boolean;
  /** A hammer blow this frame (its strength 0..1), and how bent the panel is there (0..1). */
  strike?: number;
  dent?: number;
  /** A can's colour (paint): the spray's. */
  colour?: THREE.Color;
}

const ready = new WeakMap<BaseAudioContext, Promise<void>>();

/** Which of the processor's voices each tool is. */
const VOICE: Record<string, string> = { grinder: 'grinder', brush: 'brush', primer: 'spray', paint: 'spray', welder: 'welder', hammer: 'hammer', patchKit: 'filler' };

export class ToolAudio {
  private node: AudioWorkletNode | null = null;
  private readonly panner: PannerNode;
  private last = '';
  private idle = 0;
  /** The recorded loops (by what each is for), and the grinder's motor speed (a share of full). */
  private readonly loops: Record<string, ToolLoop> = {};
  private motor = 0;

  constructor(private readonly audio: AudioWorld) {
    const ctx = audio.ctx;
    this.panner = audio.panner([0, -1000, 0], 'effects', CONFIG.audio.layers.tools.ref);
    loadToolSets(ctx);
    for (const use of ['grinder', 'spin', 'welder', 'brush', 'spray']) this.loops[use] = new ToolLoop(ctx, use, this.panner);
    let r = ready.get(ctx);
    if (!r) {
      r = ctx.audioWorklet.addModule(URL.createObjectURL(new Blob([TOOL_SOURCE], { type: 'application/javascript' })));
      ready.set(ctx, r);
    }
    r.then(() => {
      this.node = new AudioWorkletNode(ctx, 'tool-sound', { numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [1], processorOptions: { seed: (Math.random() * 4294967295) >>> 0, gain: CONFIG.audio.layers.tools.work } });
      this.node.connect(this.panner);
    }).catch((err) => console.warn("The tools' sounds did not load; they work in silence.", err));
  }

  /** Each frame: what is being worked (null: nothing). */
  update(dt: number, w: Working | null): void {
    const recorded = this.recorded(dt, w);
    if (!this.node) return;
    if (!w) {
      // (Let go: the voice fades; the grinder coasts down where it was.)
      this.idle += dt;
      if (this.last !== 'off') this.node.port.postMessage({ on: 0, load: 0 });
      this.last = 'off';
      return;
    }
    this.idle = 0;
    this.audio.place(this.panner, w.at);
    // (A tool whose recording plays is silent here.)
    const voice = recorded ? '' : (VOICE[w.kind] ?? '');
    const rough = w.surface === 'thick' ? 1 : w.surface === 'rust' ? 0.4 : 0;
    const load = w.biting ? (w.surface === 'hole' ? 0.2 : 1) : 0.25;
    const msg = { tool: voice, on: voice === 'hammer' || !voice ? 0 : 1, load, rough, sheet: w.surface === 'patch' ? 0.6 : 1 };
    const sign = JSON.stringify(msg);
    if (sign !== this.last) this.node.port.postMessage(msg);
    this.last = sign;
    if (w.strike && !recorded) this.node.port.postMessage({ strike: w.strike, dent: w.dent ?? 0 });
  }

  /**
   * The recorded voices, each frame. Returns whether the tool in use is played from a recording (so the
   * computed voice keeps quiet). The grinder's disc runs up and coasts down with its motor whatever is done,
   * as the computed one did; the rest play while their tool works.
   */
  private recorded(dt: number, w: Working | null): boolean {
    const S = CONFIG.audio.layers.tools.samples;
    const L = this.loops;
    const kind = w ? VOICE[w.kind] ?? '' : '';
    if (w) this.audio.place(this.panner, w.at);
    const bite = w ? (w.biting ? (w.surface === 'hole' ? 0.2 : 1) : 0) : 0;
    // The grinder's motor: up in about `spinUp` s, down in `coast` s; pressed in, it drags.
    const want = kind === 'grinder' ? 1 - S.drag * bite : 0;
    const k = want > this.motor ? 2.5 / S.spinUp : 2.5 / S.coast;
    this.motor += (want - this.motor) * Math.min(1, k * dt);
    if (this.motor < 0.003) this.motor = 0;
    const m = this.motor;
    L.spin.set(m > 0 ? Math.min(1, m * 2) * (bite > 0 ? S.idle : 1) : 0, 0.15 + 0.85 * m, 0.08);
    L.grinder.set(kind === 'grinder' ? bite * Math.min(1, m * 1.5) : 0, 0.9 + 0.1 * m, 0.1);
    L.welder.set(kind === 'welder' ? (w?.biting ? 1 : 0.6) : 0, 1, S.fade);
    L.brush.set(kind === 'brush' ? (w?.biting ? 1 : S.idle) : 0, 1, S.fade);
    L.spray.set(kind === 'spray' ? (w?.biting ? 1 : 0.8) : 0, 1, S.fade);
    // A hammer blow: its dent sound where the panel is bent, its straight one where it is not.
    let hammer = false;
    if (kind === 'hammer') {
      const use = (w?.dent ?? 0) > 0.35 ? 'dent' : 'straight';
      hammer = !w?.strike || playPiece(this.audio.ctx, use, this.panner, 0.5 + 0.5 * w.strike, w.strike);
    }
    if (kind === 'grinder') return L.grinder.ready || L.spin.ready;
    if (kind === 'hammer') return hammer;
    return kind !== '' && L[kind]?.ready === true;
  }
}
