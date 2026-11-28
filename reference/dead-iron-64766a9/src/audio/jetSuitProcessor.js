// THE JET SUIT'S TURBINES (change set 292; owner, 28 Nov 2026: "computed sound for turbines is usually ok, bear in mind
// they are small RC airplane turbines"), computed sample by sample from what makes the noise.
//
// Runs in the audio thread; audio/jetSuitAudio.ts loads it as raw text, so it must stay self-contained: no imports.
// tests/jetSuitSound.test.ts runs this same file under Node and measures what comes out.
//
// The suit carries six small model-aircraft turbines in three pairs (each forearm, the back), each pair on its own
// throttle (its spool, 0..1 of full speed, from the flight model: src/jetsuit/flight.ts). One of these engines turns
// at about 112 000 rpm flat out (`full`, Hz of the shaft: 1 870) and 30-odd thousand at idle. What is modelled:
//   shaft     the rotor's own note at its turning speed and its second harmonic (the small unbalance every rotor has):
//             the turbines' familiar rising howl, from about 650 Hz at idle to near 1 900 at full. The two engines of
//             a pair never run at quite the same speed (`detune`), so a pair beats slowly, as real ones do.
//   blades    the compressor wheel's blades passing the diffuser vanes: a piercing whine at `blades` times the shaft
//             speed (about 4.5 kHz at idle, rising out of hearing at full: faded above `top`), with sidebands a shaft
//             speed either side (the unbalance modulating it).
//   roar      the exhaust jet mixing into still air: turbulent eddies shed from the nozzle's lip, each a brief burst
//             at its own pitch. Built as grains (as the spray can's jet in audio/toolProcessor.js, never a hiss through
//             a filter), their pitch about a Strouhal number of the jet's speed over the nozzle's width (`roarHz` at
//             full, falling with the spool) and their number and strength rising steeply with the jet's speed: at idle
//             the whine is most of the sound, flat out the roar.
//   rumble    the combustor's flame flickering: low, irregular puffs, more of them at low spool.
//   start     lighting up (the spool climbing from rest): the electric starter's whir on the shaft, then the kerosene
//             lighting off with a soft "whump" in each pair as its spool passes `lightOff` of idle.
//
// Set from the game each frame by a port message: { spool: [left, right, back] (0..1), lit: 0 or 1 }.
class JetSuitProcessor extends AudioWorkletProcessor {
  constructor(options) {
    super();
    const o = (options && options.processorOptions) || {};
    this.sr = sampleRate;
    this.seed = (o.seed >>> 0) || 0x2468ace;
    this.gain = o.gain ?? 0.5;
    this.full = o.full ?? 1870;
    this.idle = o.idle ?? 0.35;
    this.blades = o.blades ?? 7;
    this.top = o.top ?? 15000;
    this.roarHz = o.roarHz ?? 1400;
    this.lightOff = o.lightOff ?? 0.6;
    this.detune = o.detune ?? 0.006;
    // A compressor on the way out (owner, 28 Nov 2026: flat out it "overwhelms the Quest speakers"): above
    // `knee` (of full scale) the level rises only a `ratio`th as fast; its envelope follows in about 5 ms, lets go in 250.
    this.knee = o.knee ?? 0.15;
    this.ratio = o.ratio ?? 3;
    this.env = 0;
    // Each engine's partials, as multiples of its shaft speed (shaft, its second, blades and their sidebands), and their strengths.
    this.mul = [1, 2, this.blades, this.blades - 1, this.blades + 1];
    this.amps = [0.05, 0.025, 0.06, 0.018, 0.018];
    // Each pair: the spool asked for, its smoothed value, the last value (rising or not), whether it has lit, its
    // shafts' phases (two engines: shaft, second harmonic, blades, two sidebands each).
    this.pairs = [];
    for (let p = 0; p < 3; p++) this.pairs.push({ want: 0, s: 0, was: 0, lit: false, ph: new Float64Array(10), detune: 1 + this.detune * (p - 1) });
    this.lit = 0;
    // Grains: the roar's eddies, the rumble's puffs and the light-off's whump.
    this.grains = [];
    for (let i = 0; i < 64; i++) this.grains.push({ t: 0, len: 0, f: 0, ph: 0, amp: 0, decay: 1, env: 1 });
    // The light-off: a low push (a decaying sine) per pair.
    this.whump = 0;
    this.whumpPh = 0;
    this.port.onmessage = (e) => {
      const m = e.data || {};
      if (Array.isArray(m.spool)) for (let p = 0; p < 3; p++) this.pairs[p].want = Math.max(0, Math.min(1, +m.spool[p] || 0));
      if (typeof m.lit === 'number') this.lit = m.lit;
    };
  }

  rnd() {
    // (xorshift: the same sequence for a seed, so the tests are steady.)
    let x = this.seed;
    x ^= x << 13;
    x ^= x >>> 17;
    x ^= x << 5;
    this.seed = x >>> 0;
    return this.seed / 4294967296;
  }

  /** A grain: `len` s at `f` Hz, `amp`; `decay` s to die by (0: a smooth window). */
  grain(len, f, amp, decay) {
    for (const g of this.grains)
      if (g.t >= g.len) {
        g.t = 0;
        g.len = Math.max(2, Math.round(len * this.sr));
        g.f = (2 * Math.PI * f) / this.sr;
        // (A dying grain starts from nothing, so it pushes rather than clicks.)
        g.ph = decay > 0 ? 0 : this.rnd() * 6.283;
        g.amp = amp;
        g.decay = decay > 0 ? Math.exp(-1 / (decay * this.sr)) : 0;
        g.env = 1;
        return;
      }
  }

  process(_inputs, outputs) {
    const out = outputs[0][0];
    if (!out) return true;
    const sr = this.sr;
    const dt = 1 / sr;
    const nyq = Math.min(this.top, sr * 0.45);
    for (let i = 0; i < out.length; i++) {
      let s = 0;
      let roar = 0;
      let roarF = 0;
      let rumble = 0;
      for (let p = 0; p < 3; p++) {
        const q = this.pairs[p];
        // (The spool smoothed over about 30 ms: it arrives once a frame.)
        q.s += (q.want - q.s) * (dt / 0.03);
        const sp = q.s;
        // Lighting off: rising through `lightOff` of idle.
        const at = this.lightOff * this.idle;
        if (sp > at && q.was <= at && sp > q.was) this.whump = Math.min(1.5, this.whump + 0.55);
        q.was = sp;
        if (sp < 0.002) continue;
        // The starter's whir while it climbs from rest toward idle (the starter lets go there).
        const starting = sp < this.idle * 0.95 && q.want >= sp;
        for (let e = 0; e < 2; e++) {
          const f0 = this.full * sp * q.detune * (e ? 1 + this.detune * 0.7 : 1);
          const b = e * 5;
          for (let k = 0; k < 5; k++) {
            const f = this.mul[k] * f0;
            q.ph[b + k] += (2 * Math.PI * f) / sr;
            if (q.ph[b + k] > 6.283185) q.ph[b + k] -= 6.283185;
            // (Above `top` a partial fades out of hearing rather than folding back down.)
            const fade = f > nyq ? 0 : f > nyq * 0.75 ? (nyq - f) / (nyq * 0.25) : 1;
            if (fade > 0) s += Math.sin(q.ph[b + k]) * this.amps[k] * fade * Math.min(1, sp * 4) * (0.3 + 0.7 * sp);
          }
          // (The starter motor's brushes ripple the shaft's note: a soft buzz under it while it climbs.)
          if (starting) s += Math.sin(q.ph[b]) * Math.sin(q.ph[b] * 3) * 0.012;
        }
        // The jet's speed goes as the spool; the roar's strength as a high power of it (Lighthill's eighth power,
        // tamed for a game: the cube), its pitch with it.
        const jet = q.lit || sp > at ? sp : 0;
        if (sp > at) q.lit = true;
        if (sp < at * 0.5) q.lit = false;
        roar += jet * jet * jet;
        roarF += this.roarHz * jet * jet * jet * Math.max(0.3, jet);
        rumble += jet > 0 ? 1 - Math.min(1, sp) : 0;
      }
      // The roar's eddies (their pitch the strength-weighted mean of the pairs').
      if (roar > 0.0005) {
        const f = roarF / roar;
        const rate = 9000 * Math.min(1, roar / 1.2 + 0.08);
        if (this.rnd() < rate * dt) this.grain(0.0008 + 0.002 * this.rnd(), f * (0.35 + 1.6 * this.rnd() * this.rnd()), 0.12 * Math.sqrt(roar) * (0.4 + 0.6 * this.rnd()), 0);
      }
      // The flame's flicker: low puffs, a few dozen a second.
      if (rumble > 0.01 && this.rnd() < 35 * rumble * dt) this.grain(0.012 + 0.02 * this.rnd(), 70 + 120 * this.rnd(), 0.05 * rumble, 0.008);
      for (const g of this.grains) {
        if (g.t >= g.len) continue;
        let w;
        if (g.decay) {
          w = g.env;
          g.env *= g.decay;
        } else w = 0.5 - 0.5 * Math.cos((6.283185 * g.t) / g.len);
        s += Math.sin(g.ph + g.f * g.t) * g.amp * w;
        g.t++;
      }
      // The light-off's whump: a low push that dies in a quarter second.
      if (this.whump > 0.002) {
        this.whumpPh += (2 * Math.PI * (55 + 30 * this.whump)) / sr;
        s += Math.sin(this.whumpPh) * this.whump * 0.25;
        this.whump *= 1 - dt / 0.12;
      }
      // The compressor, then a gentle limit: nothing it makes should clip.
      let v = s * this.gain;
      const a = Math.abs(v);
      this.env += (a - this.env) * (a > this.env ? dt / 0.005 : dt / 0.25);
      if (this.env > this.knee) v *= Math.pow(this.knee / this.env, 1 - 1 / this.ratio);
      out[i] = v / (1 + Math.abs(v));
    }
    for (let c = 1; c < outputs[0].length; c++) outputs[0][c].set(out);
    return true;
  }
}

registerProcessor('jet-suit-sound', JetSuitProcessor);
