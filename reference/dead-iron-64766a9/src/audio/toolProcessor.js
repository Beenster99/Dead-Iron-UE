// THE RESTORATION TOOLS' SOUNDS (change set 271; owner, 27 Nov 2026: "all of these tools need better effects ... an audio
// effect, so you get feedback from what you're doing"), computed sample by sample from what makes each noise. Nothing here
// is a hiss through a filter (the owner's rule for the game's sounds, change sets 245 and 246).
//
// Runs in the audio thread; audio/toolAudio.ts loads it as raw text, so it must stay self-contained: no imports.
// tests/toolSound.test.ts runs this same file under Node and measures what comes out.
//
// What is modelled:
//   grinder   a universal motor at about 11 000 rpm: its note and the commutator's harmonics (the shaft's turning
//             and the brushes' buzz), slowing as the disc is pressed in and coasting down when let go. Where the disc
//             touches, the grit bites: thousands of tiny impacts a second, each ringing the panel's own few modes (a
//             thin sheet sings, a scaled one chatters: rust breaks the bite up unevenly).
//   brush     a hand wire brush pushed back and forth: each stroke drags hundreds of bristle tips over the surface,
//             each a dry click (no ring of its own); thin sheet rings faintly under them. On thick scale they skate:
//             fewer, duller clicks.
//   spray     an aerosol: the jet's turbulence is eddies shed at the nozzle, each a brief burst at its own pitch, high;
//             built here as thousands of short grains, so it has the jet's grain rather than a hiss's. A soft "pff" as
//             the valve opens.
//   welder    a MIG torch: in short-arc welding the wire dips into the pool and the short circuit bursts about a hundred
//             and fifty times a second, each a pop (the "frying bacon"); spatter adds sharper cracks; under it the
//             welding set's transformer hums at twice the mains (100 Hz) and the wire feed's motor whines.
//   hammer    each blow (a message) is a short push into the panel's modes and the dolly's: a heavy steel block's high,
//             long ring, the panel's lower notes, a dented panel duller and lower (its "oil-can" give), and the thud.
//   filler    the spreader's blade: stick and slip, a few dull ticks as it drags the paste.
//
// Set from the game each frame by port messages: { tool, on (0..1), load (0..1, how hard it bites), rough (0..1: thick
// rust), sheet (0..1: thin sheet rings) } and a blow: { strike: strength, dent: 0..1 }.
class ToolProcessor extends AudioWorkletProcessor {
  constructor(options) {
    super();
    const o = (options && options.processorOptions) || {};
    this.sr = sampleRate;
    this.seed = (o.seed >>> 0) || 0x1234567;
    this.tool = '';
    this.on = 0;
    this.load = 0;
    this.rough = 0;
    this.sheet = 1;
    // Smoothed versions (so nothing clicks on and off).
    this.onS = 0;
    this.loadS = 0;
    // The grinder's motor: its speed (a share of full), its partials' phases.
    this.motor = 0;
    this.phases = new Float64Array(12);
    // Resonators: the panel's few modes (two-pole), excited by impacts; the dolly's; the hammer's thud.
    this.modes = [];
    const mode = (f, decay, gain) => ({ f, decay, gain, y1: 0, y2: 0, a1: 0, a2: 0 });
    for (const [f, d, g] of [
      [620, 0.012, 1],
      [1180, 0.01, 0.8],
      [2310, 0.008, 0.6],
      [3720, 0.006, 0.45],
    ])
      this.modes.push(mode(f, d, g));
    this.tune(this.modes);
    this.strikeModes = [];
    this.thud = 0;
    this.thudLen = 0;
    this.thudGain = 0;
    // Grains (the spray's eddies, the welder's pops): a small pool.
    this.grains = [];
    for (let i = 0; i < 48; i++) this.grains.push({ t: 0, len: 0, f: 0, ph: 0, amp: 0, decay: 0 });
    this.stroke = 0; // the brush's stroke phase
    this.hum = 0;
    this.whine = 0;
    this.valve = 0; // the spray's opening
    this.lp = 0;
    this.out = 0;
    this.gain = o.gain ?? 0.35;
    this.port.onmessage = (e) => {
      const m = e.data || {};
      if (m.strike) this.blow(m.strike, m.dent || 0);
      if (typeof m.tool === 'string') {
        if (m.tool !== this.tool && m.tool === 'spray') this.valve = 1;
        this.tool = m.tool;
      }
      if (typeof m.on === 'number') {
        if (m.on > 0.5 && this.on < 0.5 && this.tool === 'spray') this.valve = 1;
        this.on = m.on;
      }
      if (typeof m.load === 'number') this.load = m.load;
      if (typeof m.rough === 'number') this.rough = m.rough;
      if (typeof m.sheet === 'number') this.sheet = m.sheet;
    };
  }

  rnd() {
    // xorshift32, 0..1
    let x = this.seed;
    x ^= x << 13;
    x ^= x >>> 17;
    x ^= x << 5;
    this.seed = x >>> 0;
    return this.seed / 4294967296;
  }

  /** Sets each resonator's coefficients from its note and decay (s to fall to 1/e). */
  tune(list) {
    for (const m of list) {
      const r = Math.exp(-1 / (m.decay * this.sr));
      m.a1 = 2 * r * Math.cos((2 * Math.PI * m.f) / this.sr);
      m.a2 = -r * r;
    }
  }

  ring(list, x) {
    let s = 0;
    for (const m of list) {
      const y = x * m.gain + m.a1 * m.y1 + m.a2 * m.y2;
      m.y2 = m.y1;
      m.y1 = y;
      s += y;
    }
    return s;
  }

  /** A hammer blow: the dolly's long ring, the panel's notes (lower and duller where dented), the thud. */
  blow(strength, dent) {
    const k = 0.85 + 0.3 * this.rnd();
    const panel = (1 - 0.35 * dent) * k;
    const list = [
      // The dolly: a steel block, high notes that hang on.
      { f: 3150 * k, decay: 0.35, gain: 0.5 },
      { f: 5230 * k, decay: 0.25, gain: 0.35 },
      { f: 7810 * k, decay: 0.16, gain: 0.25 },
      // The panel: lower notes that die quickly, and quicker still when it is bent.
      { f: 410 * panel, decay: 0.09 * (1 - 0.5 * dent), gain: 0.9 },
      { f: 780 * panel, decay: 0.07 * (1 - 0.5 * dent), gain: 0.7 },
      { f: 1390 * panel, decay: 0.05 * (1 - 0.4 * dent), gain: 0.5 },
      { f: 2240 * panel, decay: 0.035, gain: 0.35 },
    ];
    for (const m of list) Object.assign(m, { y1: 0, y2: 0 });
    this.tune(list);
    // (The panel's notes kicked by the push; the dolly's.)
    for (const m of list) m.y1 = m.gain * strength * (0.6 + 0.4 * this.rnd()) * 0.25;
    this.strikeModes = list;
    this.thud = 0;
    this.thudLen = Math.round(0.0016 * this.sr);
    this.thudGain = strength * (0.7 + 0.6 * dent);
  }

  /** Starts a grain: `len` s long at `f` Hz, `amp`, dying at `decay` (s) or shaped as a window when 0. */
  grain(len, f, amp, decay) {
    for (const g of this.grains)
      if (g.t >= g.len) {
        g.t = 0;
        g.len = Math.max(2, Math.round(len * this.sr));
        g.f = (2 * Math.PI * f) / this.sr;
        g.ph = this.rnd() * 6.283;
        g.amp = amp;
        g.decay = decay > 0 ? Math.exp(-1 / (decay * this.sr)) : 0;
        return;
      }
  }

  grainSample() {
    let s = 0;
    for (const g of this.grains) {
      if (g.t >= g.len) continue;
      const w = g.decay ? Math.pow(g.decay, g.t) : 0.5 - 0.5 * Math.cos((6.283 * g.t) / g.len);
      s += Math.sin(g.ph + g.f * g.t) * g.amp * w;
      g.t++;
    }
    return s;
  }

  process(_inputs, outputs) {
    const out = outputs[0][0];
    if (!out) return true;
    const sr = this.sr;
    const dt = 1 / sr;
    for (let i = 0; i < out.length; i++) {
      this.onS += (this.on - this.onS) * 0.0015;
      this.loadS += (this.load - this.loadS) * 0.0008;
      const on = this.onS;
      const load = this.loadS * on;
      let s = 0;
      const tool = this.tool;
      // The grinder's motor runs up and coasts down whatever is being done (so let go, it winds down as a real one does).
      const want = tool === 'grinder' && this.on > 0.5 ? 1 - 0.12 * this.loadS : 0;
      this.motor += (want - this.motor) * (want > this.motor ? 2.5 : 0.6) * dt;
      if (this.motor > 0.002) {
        const f0 = (11000 / 60) * this.motor;
        let m = 0;
        for (let k = 0; k < 12; k++) {
          this.phases[k] += (2 * Math.PI * f0 * (k + 1) * (1 + 0.0007 * k * k)) / sr;
          if (this.phases[k] > 6.283) this.phases[k] -= 6.283;
          m += Math.sin(this.phases[k]) / Math.pow(k + 1, 0.9);
        }
        // (The brushes on the commutator: a buzz at the bars' rate, rough.)
        const bars = Math.sin(this.phases[0] * 24) * (0.5 + 0.5 * this.rnd());
        s += (m * 0.05 + bars * 0.012) * this.motor * this.motor;
      }
      if (tool === 'grinder' && load > 0.01) {
        // The grit's bite: impacts at random, rougher (bunched, uneven) on scale.
        const rate = 4500 * load * (1 - 0.4 * this.rough * (0.5 + 0.5 * Math.sin(this.stroke * 37)));
        this.stroke += dt;
        let x = 0;
        if (this.rnd() < rate * dt) x = (this.rnd() - 0.5) * (0.6 + 1.4 * this.rnd() * this.rnd());
        s += this.ring(this.modes, x * (0.4 + 0.6 * this.sheet)) * 0.5 + x * 0.25;
      } else if (tool === 'brush' && on > 0.01) {
        // Back and forth about three strokes a second; the bristles' clicks as fast as the brush moves.
        this.stroke += dt * 2.9 * 6.283;
        const speed = Math.abs(Math.sin(this.stroke)) * on;
        const rate = 2600 * speed * (1 - 0.55 * this.rough);
        let x = 0;
        if (this.rnd() < rate * dt) x = (this.rnd() < 0.5 ? -1 : 1) * this.rnd() * 0.55;
        // (Dull on scale: the clicks lose their top.)
        this.lp += (x - this.lp) * (1 - 0.7 * this.rough);
        s += this.lp * 0.9 + this.ring(this.modes, x * 0.25 * this.sheet) * 0.2;
      } else if (tool === 'spray' && on > 0.01) {
        // The jet: eddies at the nozzle, short grains high up; the valve's "pff" as it opens (lower, louder, brief).
        if (this.rnd() < 3800 * on * dt) this.grain(0.002 + 0.003 * this.rnd(), 3800 + 5200 * this.rnd(), 0.03 * on, 0);
        if (this.valve > 0.01) {
          if (this.rnd() < 1500 * this.valve * dt) this.grain(0.004, 900 + 1800 * this.rnd(), 0.07 * this.valve, 0);
          this.valve *= 1 - 6 * dt;
        }
      } else if (tool === 'welder' && on > 0.01) {
        // Short circuits bursting: pops a hundred and fifty times a second, as uneven as the pool; spatter's sharper cracks.
        if (this.rnd() < 150 * on * dt) this.grain(0.006, 1500 + 3500 * this.rnd(), (0.08 + 0.25 * this.rnd() * this.rnd()) * on, 0.0012);
        if (this.rnd() < 2200 * on * dt) this.grain(0.0015, 2500 + 5000 * this.rnd(), 0.025 * this.rnd() * on, 0.0004);
        if (this.rnd() < 12 * on * dt) this.grain(0.004, 6000 + 3000 * this.rnd(), 0.3 * on, 0.0006);
        this.hum += (2 * Math.PI * 100) / sr;
        this.whine += (2 * Math.PI * 1130) / sr;
        s += (Math.sin(this.hum) * 0.02 + Math.sin(this.hum * 2) * 0.012 + Math.sin(this.hum * 3) * 0.006 + Math.sin(this.whine) * 0.004) * on;
      } else if (tool === 'filler' && on > 0.01) {
        // The spreader sticking and slipping.
        if (this.rnd() < 70 * on * dt) this.grain(0.012, 260 + 400 * this.rnd(), 0.12 * on, 0.004);
      }
      s += this.grainSample();
      // A hammer blow's ringing, and its thud (a half-cosine push).
      if (this.strikeModes.length) s += this.ring(this.strikeModes, 0) * 0.5;
      if (this.thud < this.thudLen) {
        s += Math.sin((Math.PI * this.thud) / this.thudLen) * this.thudGain * 0.4;
        this.thud++;
      }
      // (A gentle limit: nothing it makes should clip.)
      const v = s * this.gain;
      out[i] = v / (1 + Math.abs(v));
    }
    for (let c = 1; c < outputs[0].length; c++) outputs[0][c].set(out);
    return true;
  }
}

registerProcessor('tool-sound', ToolProcessor);
