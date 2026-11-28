/**
 * AudioWorklet that synthesises the truck's diesel sample by sample, driven directly by the
 * engine model (never a recording, never a canned sequence): whatever the engine's state
 * does, this follows. (After the tractor's voice in Big Timber, re-pitched for a big slow six.)
 *
 * A six-cylinder four-stroke fires three times a revolution: firing frequency = rpm / 20 Hz
 * (28 Hz at a 560 idle, 135 Hz flat out). At each firing:
 *   - the exhaust bark: a pressure pulse, stronger with `load` (the governor's fuel), that
 *     rings two resonators: the tall exhaust stack (about 85 Hz) and the silencer (about
 *     230 Hz). That is the "chug", well above what small speakers drop;
 *   - the diesel knock: a click of noise, loudest at idle and under load;
 *   - the cylinders are a little unequal and each firing a little different, so it lopes.
 * Just after she catches (firing, but still well under idle speed) cylinders miss at random,
 * fewer as the revs come up: the stumble of a first start.
 * Cranking (crank = 1): the starter's whir, its pitch following the cranking speed (a slow
 * groan when it struggles), and soft compression puffs at the firing rate.
 */
export const DIESEL_WORKLET = `
class Resonator {
  constructor(freq, q) { this.y1 = 0; this.y2 = 0; this.set(freq, q); }
  set(freq, q) {
    const w = 2 * Math.PI * freq / sampleRate;
    const r = Math.exp(-w / (2 * q));
    this.a1 = 2 * r * Math.cos(w);
    this.a2 = -r * r;
    this.g = (1 - r * r) * 0.5;
  }
  step(x) { const y = this.g * x + this.a1 * this.y1 + this.a2 * this.y2; this.y2 = this.y1; this.y1 = y; return y; }
}
class TruckDiesel extends AudioWorkletProcessor {
  static get parameterDescriptors() {
    return [
      { name: 'rpm', defaultValue: 0, minValue: 0, maxValue: 4000, automationRate: 'k-rate' },
      { name: 'load', defaultValue: 0, minValue: 0, maxValue: 1, automationRate: 'k-rate' },
      { name: 'firing', defaultValue: 0, minValue: 0, maxValue: 1, automationRate: 'k-rate' },
      { name: 'crank', defaultValue: 0, minValue: 0, maxValue: 1, automationRate: 'k-rate' },
    ];
  }
  constructor() {
    super();
    this.phase = 0;
    this.cyl = 0;
    this.strength = [1.0, 0.84, 0.95, 0.88, 1.02, 0.8];
    this.pulse = 0;
    this.knock = 0;
    this.seed = 4242;
    this.stack = new Resonator(85, 6);
    this.box = new Resonator(230, 4);
    this.hpX = 0; this.hpY = 0;
    this.kX = 0;
    this.starter = 0;
  }
  rnd() { this.seed = (this.seed * 16807) % 2147483647; return this.seed / 2147483647; }
  process(inputs, outputs, p) {
    const out = outputs[0][0];
    const rpm = p.rpm[0];
    const load = p.load[0];
    const firing = p.firing[0] > 0.5;
    const crank = p.crank[0] > 0.5;
    const frac = Math.min(1, rpm / 2700);
    // The stack's note rises a little with the revs (hotter, faster gas).
    this.stack.set(78 + 34 * frac, 6);
    const step = rpm / 20 / sampleRate;
    const pulseDecay = Math.exp(-1 / ((0.0045 - 0.002 * frac) * sampleRate));
    const knockDecay = Math.exp(-1 / (0.001 * sampleRate));
    const hp = Math.exp(-2 * Math.PI * 40 / sampleRate);
    // Catching: below about 450 rpm some cylinders miss.
    const catching = Math.max(0, Math.min(1, (rpm - 120) / 330));
    // The starter motor's whir follows how fast it is turning her.
    const whir = (60 + rpm * 0.85) / sampleRate;
    for (let i = 0; i < out.length; i++) {
      this.phase += step;
      if (this.phase >= 1) {
        this.phase -= 1;
        this.cyl = (this.cyl + 1) % 6;
        const s = this.strength[this.cyl] * (0.86 + 0.28 * this.rnd());
        if (firing && this.rnd() < 0.35 + 0.65 * catching) {
          this.pulse += s * (0.5 + 0.7 * load);
          this.knock += s * (0.45 + 0.55 * load) * (1 - 0.5 * frac);
        } else {
          // A compression stroke with no fire: a soft puff.
          this.pulse += s * 0.16;
        }
      }
      const n = this.rnd() * 2 - 1;
      const kn = (n - this.kX) * this.knock;
      this.kX = n;
      const x = this.pulse * (0.9 + 0.1 * n);
      let y = this.stack.step(x) * 2.4 + this.box.step(x) * 1.3 + x * 0.22 + kn * 0.32;
      if (crank) {
        this.starter += whir;
        if (this.starter >= 1) this.starter -= 1;
        y += (this.starter * 2 - 1) * 0.4 + n * 0.1;
      }
      this.pulse *= pulseDecay;
      this.knock *= knockDecay;
      const o = hp * (this.hpY + y - this.hpX);
      this.hpX = y;
      this.hpY = o;
      out[i] = o * 0.15;
    }
    return true;
  }
}
registerProcessor('truck-diesel', TruckDiesel);
`;
