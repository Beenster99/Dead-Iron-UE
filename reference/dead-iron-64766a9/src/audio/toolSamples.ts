import { CONFIG } from '../config';

/**
 * The hand tools' recorded sounds (change set 301; CONFIG.audio.layers.tools.samples): real CC0 recordings
 * cut by tools/audio/make_tools.py, the owner's picks. Each set is one MP3 with its pieces at known places
 * (`tools.json`): a loop set has one piece, played looped between its ends (so the MP3 coder's padding never
 * comes into the loop); a set of blows or strokes has several, one played each time.
 *
 * Loaded once a context, the chosen sets only. Until they have loaded (or if they cannot be) `toolSet` gives
 * null and the computed sounds play as before.
 */

/** One set, decoded: its buffer, and each piece's start, length (s) and strength (0..1, before levelling). */
export interface ToolSet {
  buf: AudioBuffer;
  pieces: { at: number; len: number; e: number }[];
}

const loaded = new WeakMap<BaseAudioContext, Record<string, ToolSet>>();
const asked = new WeakSet<BaseAudioContext>();

/** Starts loading the chosen sets for a context (once). */
export function loadToolSets(ctx: BaseAudioContext): void {
  if (asked.has(ctx)) return;
  asked.add(ctx);
  const S = CONFIG.audio.layers.tools.samples;
  const base = `${import.meta.env.BASE_URL}${S.base}`;
  const out: Record<string, ToolSet> = {};
  loaded.set(ctx, out);
  void (async () => {
    const table = (await (await fetch(`${base}tools.json`)).json()) as Record<string, { pieces: [number, number, number][] }>;
    await Promise.all(
      Object.entries(S.sets).map(async ([use, id]) => {
        if (!id || !table[id]) return;
        const res = await fetch(`${base}${id}.mp3`);
        if (!res.ok) throw new Error(`${S.base}${id}.mp3: ${res.status}`);
        const buf = await ctx.decodeAudioData(await res.arrayBuffer());
        out[use] = { buf, pieces: table[id].pieces.map(([at, len, e]) => ({ at, len, e })) };
      }),
    );
  })().catch((err) => console.warn("The tools' recordings did not load; their computed sounds play instead.", err));
}

/** A chosen set by what it is for (`grinder`, `dent`, `ratchet`...), or null while it is not loaded or none is chosen. */
export function toolSet(ctx: BaseAudioContext, use: string): ToolSet | null {
  return loaded.get(ctx)?.[use] ?? null;
}

/**
 * Plays one piece of a set into `to`: one whose strength is near `strength` (0..1) where there is one, cut to
 * `most` s (faded at the end), at `gain`, a few hundredths off its own speed. Returns false if the set is not
 * loaded, so the caller plays its computed sound instead.
 */
export function playPiece(ctx: BaseAudioContext, use: string, to: AudioNode, gain: number, strength = 1, most = Infinity): boolean {
  const set = toolSet(ctx, use);
  if (!set || !set.pieces.length) return false;
  const S = CONFIG.audio.layers.tools.samples;
  const near = set.pieces.filter((p) => Math.abs(p.e - strength) < 0.35);
  const from = near.length ? near : set.pieces;
  const p = from[Math.floor(Math.random() * from.length)];
  const len = Math.min(p.len, most);
  const now = ctx.currentTime;
  const src = ctx.createBufferSource();
  src.buffer = set.buf;
  src.playbackRate.value = 1 + S.spread * (Math.random() * 2 - 1);
  const g = ctx.createGain();
  const level = gain * (S.gain[use] ?? 1);
  g.gain.setValueAtTime(level, now);
  const tail = Math.min(0.06, len / 3);
  g.gain.setValueAtTime(level, now + len - tail);
  g.gain.linearRampToValueAtTime(0, now + len);
  src.connect(g).connect(to);
  src.start(now, p.at, len);
  src.onended = () => g.disconnect();
  return true;
}

/** A loop set played round and round, its level and speed eased toward what is wanted. */
export class ToolLoop {
  private src: AudioBufferSourceNode | null = null;
  private readonly gain: GainNode;
  private level = 0;

  constructor(
    private readonly ctx: BaseAudioContext,
    readonly use: string,
    to: AudioNode,
  ) {
    this.gain = ctx.createGain();
    this.gain.gain.value = 0;
    this.gain.connect(to);
  }

  /** Whether its recording has loaded. */
  get ready(): boolean {
    return toolSet(this.ctx, this.use) !== null;
  }

  /**
   * Each frame: how loud (0..1 of its set's gain; 0 stops it once faded) and how fast (1 its own speed),
   * each eased over `tau` s.
   */
  set(level: number, rate = 1, tau = 0.04): void {
    const set = toolSet(this.ctx, this.use);
    if (!set) return;
    const now = this.ctx.currentTime;
    if (level > 0.001 && !this.src) {
      const p = set.pieces[0];
      const s = this.ctx.createBufferSource();
      s.buffer = set.buf;
      s.loop = true;
      s.loopStart = p.at;
      s.loopEnd = p.at + p.len;
      s.playbackRate.value = rate;
      s.connect(this.gain);
      // (Somewhere new in the loop each time, so it never starts the same.)
      s.start(now, p.at + Math.random() * p.len * 0.9);
      this.src = s;
    }
    if (!this.src) return;
    const want = level * (CONFIG.audio.layers.tools.samples.gain[this.use] ?? 1);
    if (Math.abs(want - this.level) > 0.002) this.gain.gain.setTargetAtTime(want, now, tau / 3);
    this.level = want;
    this.src.playbackRate.setTargetAtTime(Math.max(0.05, rate), now, tau / 3);
    if (level <= 0.001 && this.gain.gain.value < 0.002) {
      this.src.stop();
      this.src.disconnect();
      this.src = null;
    }
  }
}
