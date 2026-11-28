/**
 * HOW LONG THE GRAPHICS CHIP TOOK FOR A FRAME (the judder when turning, owner, 27 Nov 2026).
 * The readout's frame rate says a frame was late, not why: the processor (the game's own work and
 * sending the picture) or the graphics chip (drawing it). The processor's part is timed in
 * `App.safeFrame`; this times the chip's, by WebGL's timer queries (`EXT_disjoint_timer_query_webgl2`)
 * round everything drawn in a frame. A query's answer comes back a frame or more later, so a few
 * are kept going round. Where the browser does not offer the queries, `ms` stays null and the
 * readout says so. The queries cost nothing worth counting; three.js uses none of its own.
 */
export class GpuTimer {
  /** The chip's time for a frame, smoothed (ms); null until the first answer, or if it can't be measured. */
  ms: number | null = null;
  /** The longest of the last second's answers (ms). */
  slowest = 0;
  private readonly gl: WebGL2RenderingContext | null;
  private readonly ext: { TIME_ELAPSED_EXT: number; GPU_DISJOINT_EXT: number } | null;
  private readonly free: WebGLQuery[] = [];
  private readonly waiting: WebGLQuery[] = [];
  private open: WebGLQuery | null = null;
  private recent: number[] = [];
  private recentAt = 0;

  constructor(gl: WebGLRenderingContext | WebGL2RenderingContext) {
    const two = typeof WebGL2RenderingContext !== 'undefined' && gl instanceof WebGL2RenderingContext;
    this.gl = two ? (gl as WebGL2RenderingContext) : null;
    this.ext = this.gl ? (this.gl.getExtension('EXT_disjoint_timer_query_webgl2') as { TIME_ELAPSED_EXT: number; GPU_DISJOINT_EXT: number } | null) : null;
  }

  get available(): boolean {
    return !!this.ext;
  }

  /** At the start of a frame's drawing. */
  begin(): void {
    const gl = this.gl;
    if (!gl || !this.ext || this.open) return;
    this.collect();
    const q = this.free.pop() ?? gl.createQuery();
    if (!q) return;
    gl.beginQuery(this.ext.TIME_ELAPSED_EXT, q);
    this.open = q;
  }

  /** At the end of a frame's drawing. */
  end(now: number): void {
    const gl = this.gl;
    if (!gl || !this.ext || !this.open) return;
    gl.endQuery(this.ext.TIME_ELAPSED_EXT);
    this.waiting.push(this.open);
    this.open = null;
    if (now - this.recentAt > 1) {
      this.slowest = this.recent.length ? Math.max(...this.recent) : this.slowest;
      this.recent.length = 0;
      this.recentAt = now;
    }
  }

  /** The answers that have come back. */
  private collect(): void {
    const gl = this.gl!;
    const disjoint = gl.getParameter(this.ext!.GPU_DISJOINT_EXT) as boolean;
    while (this.waiting.length) {
      const q = this.waiting[0];
      if (!gl.getQueryParameter(q, gl.QUERY_RESULT_AVAILABLE)) break;
      this.waiting.shift();
      const ns = gl.getQueryParameter(q, gl.QUERY_RESULT) as number;
      this.free.push(q);
      if (disjoint) continue;
      const ms = ns / 1e6;
      this.ms = this.ms === null ? ms : this.ms + (ms - this.ms) * 0.05;
      this.recent.push(ms);
    }
    // (Answers that never come, a lost context: start again rather than pile them up.)
    if (this.waiting.length > 8) this.waiting.length = 0;
  }
}
