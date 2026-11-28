import { CONFIG } from '../config';
import type { TruckState } from '../sim/world';
import { ChassisTracker, type Blow, type Feel } from './chassisModel';
import GROUND_SOURCE from './groundProcessor.js?raw';
import type { AudioWorld } from './spatial';

/**
 * The sounds of the rest of the truck: what audio/chassisModel.ts says happened (the springs'
 * blows, the ground under her tyres, sliding, loose things, her belly dragging, the air past
 * her), computed by audio/groundProcessor.js in the audio thread, and mixed here for where you
 * are. The processor gives two signals: what goes through the AIR and what comes through her
 * STRUCTURE. Outside you hear mostly the first; in her shut cab the air's part is shut out by
 * the caller's cab filter (TruckAudio) and the structure's part is what you sit on, so it is
 * louder there. Not listened to by its author.
 */

/** The processor, given to each sound context once. */
const groundReady = new WeakMap<BaseAudioContext, Promise<void>>();
let seeds = 1;

/** One set of recorded pieces, as the processor takes it (audio/groundProcessor.js `SAMPLES`). */
interface PieceSet {
  data: Float32Array;
  at: Int32Array;
  n: Int32Array;
  e: Float32Array;
}
/** The recorded creaks and hits (CONFIG.audio.chassis.samples), loaded once a context; null if they could not be. */
const recorded = new WeakMap<BaseAudioContext, Promise<Record<string, PieceSet> | null>>();
/** Contexts whose processors have been given them (every truck's processor shares one scope: once is enough). */
const handed = new WeakSet<BaseAudioContext>();

/** Fetches the chosen sets (their MP3s and the table of pieces) and decodes them at the context's rate. */
function loadPieces(ctx: BaseAudioContext): Promise<Record<string, PieceSet> | null> {
  let p = recorded.get(ctx);
  if (!p) {
    const S = CONFIG.audio.chassis.samples;
    const base = `${import.meta.env.BASE_URL}${S.base}`;
    p = (async () => {
      const table = (await (await fetch(`${base}creaks.json`)).json()) as Record<string, { pieces: { at: number; len: number; e: number }[] }>;
      const out: Record<string, PieceSet> = {};
      const sr = ctx.sampleRate;
      await Promise.all(
        Object.entries(S.sets).map(async ([use, id]) => {
          if (!id || !table[id]) return;
          const res = await fetch(`${base}${id}.mp3`);
          if (!res.ok) throw new Error(`${S.base}${id}.mp3: ${res.status}`);
          const buf = await ctx.decodeAudioData(await res.arrayBuffer());
          const ps = table[id].pieces;
          const data = new Float32Array(buf.length + 2);
          data.set(buf.getChannelData(0));
          const at = new Int32Array(ps.length);
          const n = new Int32Array(ps.length);
          const e = new Float32Array(ps.length);
          ps.forEach((q, i) => {
            at[i] = Math.max(0, Math.round(q.at * sr));
            n[i] = Math.min(buf.length - at[i], Math.round(q.len * sr));
            e[i] = q.e;
          });
          out[use] = { data, at, n, e };
        }),
      );
      return out;
    })().catch((err) => {
      console.warn("The creaks' and knocks' recordings did not load; her joints are silent.", err);
      return null;
    });
    recorded.set(ctx, p);
  }
  return p;
}

export class ChassisSound {
  private readonly tracker = new ChassisTracker();
  private node: AudioWorkletNode | null = null;
  private readonly structure: GainNode;
  private lastNow = 0;
  private stopped = false;
  /** The last frame's feel (for the tests and the readout). */
  feel: Feel | null = null;

  /**
   * `body`: where what comes through her structure goes (her place; not shut out by a cab).
   * `air`: where what goes through the air goes (the caller's, with its cab filter).
   * `size`: how big she is against the Ranger (a heavier truck's notes are lower).
   * `heft`: her mass against the Ranger's (her creaks' size is its cube root, within `creak.size`).
   */
  constructor(
    private readonly audio: AudioWorld,
    body: AudioNode,
    air: AudioNode,
    size = 1,
    heft = 1,
  ) {
    const ctx = audio.ctx;
    const K = CONFIG.audio.chassis;
    this.structure = ctx.createGain();
    this.structure.gain.value = K.cab.outside * K.gain;
    this.structure.connect(body);
    let ready = groundReady.get(ctx);
    if (!ready) {
      ready = ctx.audioWorklet.addModule(URL.createObjectURL(new Blob([GROUND_SOURCE], { type: 'application/javascript' })));
      groundReady.set(ctx, ready);
    }
    ready
      .then(() => {
        if (this.stopped) return;
        this.node = new AudioWorkletNode(ctx, 'truck-ground', {
          numberOfInputs: 0,
          numberOfOutputs: 2,
          outputChannelCount: [1, 1],
          processorOptions: {
            levels: K.levels,
            lug: K.lug,
            size,
            creak: K.creak,
            creakSize: Math.min(K.creak.size[1], Math.max(K.creak.size[0], Math.cbrt(heft))),
            samples: K.samples,
            seed: (seeds++ * 2654435761) >>> 0,
          },
        });
        // The recorded pieces: given to the first processor of this context (the rest share its scope).
        const node = this.node;
        void loadPieces(ctx).then((sets) => {
          if (!sets || handed.has(ctx) || this.stopped) return;
          handed.add(ctx);
          node.port.postMessage({ samples: sets });
        });
        const airGain = ctx.createGain();
        airGain.gain.value = K.gain;
        this.node.connect(airGain, 0).connect(air);
        this.node.connect(this.structure, 1);
      })
      .catch((err) => console.warn("The ground's sound did not load; she rolls in silence.", err));
  }

  /** Each frame: works out what happened to her, sends the blows and sets what goes on. `inside`: 0 heard from outside .. 1 from her shut cab. */
  update(t: TruckState, inside = 0, surface?: number): void {
    if (this.stopped) return;
    const now = this.audio.now;
    const dt = this.lastNow > 0 ? now - this.lastNow : 0;
    this.lastNow = now;
    const f = (this.feel = this.tracker.update(t, dt, surface));
    const K = CONFIG.audio.chassis;
    this.structure.gain.setTargetAtTime(K.gain * (K.cab.outside + (K.cab.structure - K.cab.outside) * inside), now, 0.1);
    const n = this.node;
    if (!n) return;
    const P = n.parameters;
    const set = (name: string, v: number): void => void P.get(name)?.setTargetAtTime(Number.isFinite(v) ? v : 0, now, 0.03);
    set('speed', f.speed);
    set('gravel', f.ground.gravel);
    set('grass', f.ground.grass);
    set('earth', f.ground.earth);
    set('tarmac', f.ground.tarmac);
    set('slide', f.slide);
    set('squelch', f.squelch);
    set('rough', f.rattle);
    set('scrape', f.scrape);
    set('wind', f.wind);
    set('leafF', f.leafF);
    set('leafR', f.leafR);
    set('loadF', f.loadF);
    set('loadR', f.loadR);
    set('twist', f.twist);
    set('wear', f.wear);
    set('cargo', f.cargo);
    set('loose', f.loose);
    for (const b of f.blows) this.blow(b);
  }

  /** One blow, sent to be sounded. */
  blow(b: Blow): void {
    this.node?.port.postMessage({ blow: b.kind, mag: Math.min(1.5, b.mag) });
  }

  /** She was moved (a teleport): the next frame says nothing of the last. */
  moved(): void {
    this.tracker.reset();
  }

  /** She has gone: nothing more of her. */
  stop(): void {
    this.stopped = true;
    this.node?.disconnect();
    this.node = null;
  }
}
