// THE WORLD'S OWN SOUND: wind, the trees in it, running water and the shore, computed sample by sample.
// (Change set 246. The first attempt, change set 245, was steady noise through filters, swelled by a slow wave: the
// owner, 24 Nov 2026: "too synthetic". Here each is made the way the thing itself makes it.)
//
// Runs in the audio thread; ambience.ts loads it as raw text, so it must stay self-contained: no imports.
// tests/nature.test.ts runs this same file under Node and measures what comes out.
//
// What is modelled, and why it sounds as it does:
//   wind     moving air is turbulent: it has no steady level. Its strength here is three random drifts laid on each
//            other (the long swell of a gust over several seconds, the buffets within it, the flutter within those);
//            the stronger the moment, the louder AND the brighter (more of the rush is heard high). The two ears get
//            the same long gusts but their own buffets, so it is round you and not in the middle of your head. A gale
//            finds something to blow across: a narrow, wandering note, faint.
//   trees    leaves are thousands of small touches: grains, each a tick of its own pitch, more of them the harder it
//            blows at that moment. Needles do not tick; they sigh: a soft band that rises with each gust.
//   burn     running water's voice is BUBBLES. Each bubble of air trapped by the water rings at a note set by its
//            size (a small one high, a big one low) and dies in a few hundredths of a second; many rise in pitch as
//            they come to the surface. A burn is dozens a second, of all sizes. Faster water: more of them. In spate:
//            bigger ones, and the low roar of the whole bed under them. From far off the single bubbles are lost and
//            only the wash of them all is left.
//   shore    the sea: each wave gathers (a low swell rising), breaks (bright, sudden), and runs up and back in a long
//            hiss that darkens as it dies, with its foam's small bubbles; no two the same length. A tarn only laps:
//            a small slap and a few low bubbles, now and then.
//
// Outputs: [0] the wind and the trees (two channels: left, right); [1] the burn; [2] the shore (one channel each:
// ambience.ts places them where the water is and sets how loud by how far).
class NatureProcessor extends AudioWorkletProcessor {
  static get parameterDescriptors() {
    const k = (name, defaultValue, minValue, maxValue) => ({ name, defaultValue, minValue, maxValue, automationRate: 'k-rate' });
    return [
      k('wind', 0.3, 0, 2),   // how hard it blows (0.3 a breeze, 1 strong, 1.5 a gale)
      k('cover', 0, 0, 1),    // how much of the ground round you is under trees
      k('needles', 0.5, 0, 1), // how much of those trees are conifers
      k('burn', 0, 0, 1),     // is there a burn to hear (0: none, saved work)
      k('swift', 0.5, 0, 1), k('spate', 0, 0, 1), k('far', 0, 0, 1),
      k('shore', 0, 0, 1),    // is there a shore to hear
      k('sea', 0, 0, 1),      // 1 the sea's waves, 0 a tarn's lapping
    ];
  }

  constructor(options) {
    super();
    const o = (options && options.processorOptions) || {};
    const sr = this.sr = sampleRate;
    this.seed = (o.seed || 987654321) >>> 0;
    this.swing = o.gust === undefined ? 0.5 : o.gust;
    // A sine, looked up (the bubbles are many).
    this.sin = new Float32Array(1025);
    for (let i = 0; i <= 1024; i++) this.sin[i] = Math.sin((2 * Math.PI * i) / 1024);
    // Turbulence: drifts [value, target, samples until a new target, mean seconds between].
    const drift = (mean) => ({ v: 0, to: 0, n: 0, mean });
    this.swell = drift(5.5);                       // shared by both ears
    this.buffet = [drift(1.3), drift(1.3)];        // each ear's own
    this.flutter = [drift(0.3), drift(0.3)];
    this.note = drift(2.2);                        // the gale's note wandering
    const chan = () => ({ p0: 0, p1: 0, p2: 0, l1: 0, l2: 0, bl: 0, bb: 0, hl: 0, hb: 0, sl: 0, sb: 0, leaf: { e: 0, y1: 0, y2: 0, c: 0, r2: 0, b: 0 } });
    this.ch = [chan(), chan()];
    for (const c of this.ch) this.tuneLeaf(c.leaf);
    // Bubbles: the burn's and the shore's.
    const pool = (n) => { const a = []; for (let i = 0; i < n; i++) a.push({ a: 0, ph: 0, w: 0, up: 1, d: 1 }); return a; };
    this.burnBubbles = pool(22);
    this.shoreBubbles = pool(10);
    this.bed = { p0: 0, p1: 0, p2: 0, l: 0, b: 0, roar: 0 };
    this.sh = { p0: 0, p1: 0, p2: 0, l: 0, b: 0, t: 0, len: 0, peak: 0, lap: 0, lapEnv: 0, fizz: 0 };
    this.s = { wind: 0.3, cover: 0, needles: 0.5, burn: 0, swift: 0.5, spate: 0, far: 0, shore: 0, sea: 0 };
  }

  rnd() { let x = this.seed; x ^= x << 13; x >>>= 0; x ^= x >>> 17; x ^= x << 5; x >>>= 0; this.seed = x; return x / 4294967296; }

  // A drift's next value (called once a block): it eases to a target that is re-drawn at random times.
  drift(d, block) {
    d.n -= block;
    if (d.n <= 0) { d.n = d.mean * this.sr * (0.4 + 1.2 * this.rnd()); d.to = this.rnd() * 2 - 1; }
    d.v += (d.to - d.v) * Math.min(1, (block / this.sr) * (2.4 / d.mean));
    return d.v;
  }

  tuneLeaf(v) { const hz = 2400 * Math.pow(3, this.rnd()); const r = Math.exp(-Math.PI * hz * 0.35 / this.sr); v.c = 2 * r * Math.cos(2 * Math.PI * hz / this.sr); v.r2 = r * r; v.b = 1 - r; }

  // Pink noise (more low than high, as natural noise is): three smoothings of white, summed.
  pink(c) {
    const w = this.rnd() * 2 - 1;
    c.p0 = 0.99765 * c.p0 + w * 0.099046; c.p1 = 0.963 * c.p1 + w * 0.2965164; c.p2 = 0.57 * c.p2 + w * 1.0526913;
    return (c.p0 + c.p1 + c.p2 + w * 0.1848) * 0.22;
  }

  // A new bubble in a pool: its note between `lo` and `hi` Hz (most in the middle), `amp` loud.
  bubble(pool, lo, hi, amp) {
    for (const b of pool) if (b.a < 0.0015) {
      const hz = lo * Math.pow(hi / lo, (this.rnd() + this.rnd()) * 0.5);
      b.a = amp * (0.15 + 0.85 * Math.pow(this.rnd(), 3)) * Math.pow(600 / hz, 0.3);
      b.ph = 0; b.w = (hz * 1024) / this.sr;
      const tau = 0.005 + 6.5 / hz;
      // (A good third rise as they die, by a fifth to a whole octave over their life: the bubble coming up to the surface.)
      b.up = this.rnd() < 0.38 ? Math.pow(1.2 + 0.8 * this.rnd(), 1 / (4 * tau * this.sr)) : 1;
      b.d = Math.exp(-1 / (tau * this.sr));
      return;
    }
  }
  ring(pool) {
    let y = 0;
    for (let j = 0; j < pool.length; j++) {
      const b = pool[j];
      if (b.a < 0.0004) continue;
      y += b.a * this.sin[b.ph & 1023];
      b.ph += b.w; if (b.ph >= 1024) b.ph -= 1024;
      b.w *= b.up; b.a *= b.d;
    }
    return y;
  }

  process(inputs, outputs, params) {
    const L = outputs[0] && outputs[0][0];
    if (!L) return true;
    const R = outputs[0][1] || null;
    const burnOut = outputs[1] && outputs[1][0], shoreOut = outputs[2] && outputs[2][0];
    const N = L.length, sr = this.sr, s = this.s;
    for (const k in s) s[k] += (params[k][0] - s[k]) * 0.2;

    // ---- the wind's strength at this moment, in each ear ----
    const swell = this.drift(this.swell, N), wander = this.drift(this.note, N);
    for (let c = 0; c < 2; c++) {
      const out = c === 0 ? L : R;
      const st = this.ch[c];
      const g = Math.max(0.08, 1 + this.swing * (0.55 * swell + 0.3 * this.drift(this.buffet[c], N) + 0.15 * this.drift(this.flutter[c], N)) * 1.6);
      if (!out) continue;
      const w = s.wind * g;                              // the wind in this ear now
      const amp = Math.pow(w, 1.4);
      const lowK = 1 - Math.exp(-2 * Math.PI * (110 + 190 * w) / sr);
      // The rush: a band that climbs as it blows harder (a state-variable filter: f = 2 sin(pi fc / sr)).
      const bf = 2 * Math.sin(Math.PI * Math.min(3000, 420 + 620 * w) / sr), bAmp = amp * w * 0.55;
      // The gale's note.
      const hAmp = Math.max(0, w - 0.85) * 0.5, hf = 2 * Math.sin(Math.PI * (430 + 190 * wander + 60 * g) / sr);
      // Needles' sigh, and the leaves.
      const trees = s.cover * Math.pow(Math.min(1.6, w), 1.6);
      const sAmp = trees * s.needles * 0.5, sf = 2 * Math.sin(Math.PI * (520 + 420 * w) / sr);
      const leafP = s.cover > 0.01 ? (s.cover * (1 - 0.6 * s.needles) * (120 + 2600 * Math.min(1.5, w) * w)) / sr : 0;
      const leafA = 0.5 * Math.pow(Math.min(1.5, w), 0.8);
      const leaf = st.leaf;
      for (let i = 0; i < N; i++) {
        const p = this.pink(st);
        // low: the body of it
        st.l1 += (p * amp - st.l1) * lowK; st.l2 += (st.l1 - st.l2) * lowK;
        let y = st.l2 * 2.6;
        // the rush
        st.bl += bf * st.bb; const hp = p * bAmp - st.bl - 1.3 * st.bb; st.bb += bf * hp; y += st.bb * 0.8;
        // the note of a gale (a narrow band: Q about 16)
        if (hAmp > 0.001 || Math.abs(st.hb) > 1e-6) { st.hl += hf * st.hb; const h2 = p * hAmp - st.hl - 0.06 * st.hb; st.hb += hf * h2; y += st.hb * 0.05; }
        // needles
        if (sAmp > 0.0005 || Math.abs(st.sb) > 1e-6) { st.sl += sf * st.sb; const h3 = p * sAmp - st.sl - 0.8 * st.sb; st.sb += sf * h3; y += st.sb * 0.6; }
        // leaves
        if (leafP > 0 || leaf.e > 1e-5) {
          if (leafP > 0 && this.rnd() < leafP) { this.tuneLeaf(leaf); const u = this.rnd(); leaf.e += leafA * u * u * 3; }
          const z = leaf.c * leaf.y1 - leaf.r2 * leaf.y2 + leaf.b * (this.rnd() * 2 - 1) * leaf.e;
          leaf.e *= 0.9925; leaf.y2 = leaf.y1; leaf.y1 = z; y += z * 0.35;
        }
        out[i] = y * 0.1;
      }
    }
    // (A little of each ear's wind in the other: quite separate lows are tiring in headphones.)
    if (R) for (let i = 0; i < N; i++) { const a = L[i], b = R[i]; L[i] = a + 0.35 * b; R[i] = b + 0.35 * a; }

    // ---- the burn ----
    if (burnOut) {
      if (s.burn < 0.01) burnOut.fill(0);
      else {
        const bed = this.bed;
        const near = 1 - 0.75 * s.far;
        const perS = (26 + 150 * s.swift + 110 * s.spate) / sr;
        const lo = 430 / (1 + 1.3 * s.spate), hi = 4300 / (1 + 0.7 * s.spate);
        const bAmp = 0.12 * near * (1 + 0.6 * s.spate);
        const wash = 0.05 + 0.1 * s.swift + 0.1 * s.far + 0.12 * s.spate;
        const wf = 2 * Math.sin(Math.PI * (1250 / (1 + 0.8 * s.spate) / (1 + 0.6 * s.far)) / sr);
        const roarK = 1 - Math.exp(-2 * Math.PI * 190 / sr);
        for (let i = 0; i < N; i++) {
          if (this.rnd() < perS) this.bubble(this.burnBubbles, lo, hi, bAmp);
          let y = this.ring(this.burnBubbles);
          const p = this.pink(bed);
          bed.l += wf * bed.b; const hp = p * wash - bed.l - 1.6 * bed.b; bed.b += wf * hp; y += bed.b;
          bed.roar += (p * s.spate * 0.3 - bed.roar) * roarK; y += bed.roar;
          burnOut[i] = y * 3;
        }
      }
    }

    // ---- the shore ----
    if (shoreOut) {
      if (s.shore < 0.01) shoreOut.fill(0);
      else {
        const sh = this.sh;
        const sea = s.sea > 0.5;
        for (let i = 0; i < N; i++) {
          let env = 0, bright = 0;
          if (sea) {
            // One wave: it gathers for the first 38% (rising as a square), breaks, and washes back over the rest.
            if (sh.t >= sh.len) { sh.t = 0; sh.len = (6 + 5.5 * this.rnd()) * sr; sh.peak = 0.55 + 0.45 * this.rnd(); sh.fizz = 0; }
            const u = sh.t / sh.len;
            if (u < 0.38) { const k = u / 0.38; env = 0.25 * k * k; bright = 0.12 * k; }
            else { const k = (u - 0.38) / 0.62; env = Math.exp(-3.4 * k) * (0.55 + 0.45 * Math.exp(-40 * k)); bright = Math.exp(-2.2 * k); if (k < 0.5 && this.rnd() < (60 * (1 - k * 2)) / sr) this.bubble(this.shoreBubbles, 900, 5200, 0.05 * sh.peak); }
            env *= sh.peak; sh.t++;
          } else {
            // A tarn: a lap now and then; each a small slap and a bubble or three.
            if (--sh.lap <= 0) { sh.lap = (0.5 + 1.6 * this.rnd()) * sr; sh.lapEnv = 0.25 + 0.5 * this.rnd(); const n = 1 + ((this.rnd() * 3) | 0); for (let j = 0; j < n; j++) this.bubble(this.shoreBubbles, 240, 900, 0.1); }
            sh.lapEnv *= 1 - 5.5 / sr; env = sh.lapEnv * 0.5; bright = 0.25;
          }
          const p = this.pink(sh);
          const f = 2 * Math.sin(Math.PI * (320 + 2600 * bright) / sr);
          sh.l += f * sh.b; const hp = p * env - sh.l - 1.5 * sh.b; sh.b += f * hp;
          shoreOut[i] = (sh.l * 1.4 + sh.b * (0.5 + bright)) * 0.9 + 1.5 * this.ring(this.shoreBubbles);
        }
      }
    }
    return true;
  }
}

registerProcessor('world-nature', NatureProcessor);
