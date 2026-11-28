// THE GROUND UNDER HER AND THE REST OF THE TRUCK, computed sample by sample from what physically makes each noise.
// (Change set 246, the gravel and the mud again in change set 263. The first attempt, change set 245, was noise through filters and pure tones: the owner, 24 Nov
// 2026: "too synthetic", "the gravel was too much of a white noise sound". Nothing here is a hiss with a filter on it.)
//
// Runs in the audio thread; chassisSound.ts loads it as raw text, so it must stay self-contained: no imports.
// tests/ground.test.ts runs this same file under Node and measures what comes out.
//
// What is modelled, and why it sounds as it does:
//   stones    a tyre on gravel is thousands of small collisions, not a hiss. DRY stone does not ring: a stone on stone
//             is a click with no pitch (noise under an envelope a fraction of a millisecond long, brighter or duller
//             by chance). And the clicks do not come evenly (evenly spread little clicks or plinks are rain, or fat in
//             a pan: the change set 246 gravel, which the owner heard as WET): as a tread block rolls onto the bed it
//             crushes a patch, and the stones in it give way one after another, fast at first and slowing: a CRUNCH,
//             a burst of a few to thirty clicks over a few hundredths of a second. The crunches come at random, so
//             many a second for the speed, as big as chance makes them (most small, a few big). Under them, the
//             bigger stones knock: dull, short, no ring. Earth crunches duller and with fewer clicks; grass is faint
//             fine clicks of blades.
//   tread     her tyres' lugs meet the road one after another: so many a second for the speed (speed / the lugs'
//             spacing), each a tap on the tyre's carcass, which booms at its own low notes. On a hard road this is the
//             hum that rises with speed; front and rear are not quite in step, so it beats.
//   rumble    the road's roughness shaking her axles: low, random, quicker with speed. It comes up through her frame.
//   slide     tyres letting go. On gravel: far more stones, bigger, and some thrown up into her arches (steel ticks).
//             On a hard road: rubber gripping and slipping, a hoarse howl that wanders in pitch (a narrow band of
//             noise, never a pure note). On earth and grass: the ground torn, low and coarse.
//   squelch   soft ground lets go of the tread with a suck: a dull, short rush of low noise whose top falls as the lug
//             pulls out (no pitch to it, and no bubbles: a bubble's rising note is a cartoon's, the owner's "kids'
//             game"), and the lug going back in with a soft smack. Spinning in it throws clods at her arches.
//   blows     a blow on her is a push with a contact time, into the things that ring: her body and frame (low notes
//             that die in a third of a second), her springs and axles (steel: higher, shorter), her panels (tin).
//             A blow on rubber is slow and reaches only the low notes; a stone's knock is quick and rings the steel.
//             No two are alike: each note takes a different share of each blow. Hard ones are followed by what was
//             thrown about settling: a few small knocks.
//   creak     a leaf spring's leaves rub: they stick, slip, stick, at an uneven rate, and each slip rings the spring.
//   creaks    (change sets 265 and 276; the first, slips at a jittered rate into a few fixed notes, the owner heard as
//             "too synthetic") her joints as FRICTION, worked out sample by sample. Each joint is the textbook
//             stick-slip system: a small mass on a spring (the part of the leaf, the bush, the mount's rubber that
//             winds up), pressed by a load against a face that is dragged past it at the joint's own sliding speed.
//             While it holds (static friction) the mass goes with the face and its spring winds up; when the spring's
//             force passes what static friction can hold, it lets go and springs back against the lower friction of
//             sliding (which falls as the slip quickens: Stribeck), overshoots, is caught again. Nothing is drawn
//             from chance in that: its rate, its pitch and its loudness come out of the equation, as they do on the
//             truck. So: moved slowly it gives separate cracks and groans; quicker, they run together into a note
//             that RISES with the speed; quicker still it slides without catching and goes quiet (only the rust's
//             hiss). More load on the spring means it holds longer and lets go harder: lower and louder, so a corner
//             creaks as it is pressed down and hardly at all as it is let hang. A joint that has stood still
//             holds harder the longer it stood (the first movement after a stop is a crack). Along its stroke the
//             faces are not alike (worn, polished and rusty patches), so it catches at the same places in the
//             stroke each time, as a real one does, and slides silently between them.
//             The joints are SMALL AND STIFF, as steel on steel is (the first try's were heavy and soft, ringing at a
//             few hundred Hz: the owner, "underwater", "not metallic and dry", "think of a creaky bed with metal
//             springs"): they ring around 1 kHz and let go after a tenth of a millimetre, so a little above a crawl
//             the friction locks onto the steel's own note: a squeak.
//             Six joints: at each end of her the LEAVES of the pack rubbing and the SHACKLE's dry bush (higher); and
//             from her frame's twist the BODY's mounts and the CAB's. The joints' size is hers: the
//             mass and the hold are bigger for a heavy truck, so hers are slow and deep, a small one's quick and
//             high. Wear takes the grease away: the hold of static friction over sliding grows (a greased joint
//             hardly catches at all), the rusty patches spread, and the slip is gritty.
//             THE VOICE IS RECORDED (change set 276: three computed voices, rung from the joints' force, the owner
//             heard as "too synthetic", "underwater"). The joints are the PLAYER: how often each lets go (a few
//             hundredths of a second's count, eased) says whether it is creaking now and how hard, and while it is a
//             piece of a real recording of squeaking metal (the leaves, the shackles) or groaning steel (the frame)
//             plays, chosen near that strength, never the one just played, slower and lower for a heavy truck. When
//             the joint stops letting go the piece fades out. The pieces come from the main thread once (a message
//             `samples`; tools/audio/make_creaks.py cut them): until they come, and for a set the owner chose none of,
//             the joints are silent.
//   hits      a blow up into a bump stop, or a landing, hard enough: the recorded metal BANG of the axle through the
//             rubber, then her RATTLE (doors, bonnet, wings) cut short by how hard it was, then her LOAD jumping if
//             she carries any; each by the blow's strength, over the computed thud of the stop.
//   rattle    loose things knocking as she shakes: small random knocks on steel and tin, more the rougher it is.
//   loose     (change set 296) a part on her that is not bolted down: short pieces of her recorded RATTLE as she goes,
//             the more the rougher and the faster and the more of her is loose; a hard hit slams it (a BANG piece).
//   scrape    her belly on the ground: stones on steel, and the steel singing.
//   wind      the air past her: low, soft, with the speed.
//
// Two outputs: [0] what goes through the AIR (heard from outside, muffled in a shut cab) and [1] what comes through
// her STRUCTURE (felt in the cab as much as heard: it is not shut out by the doors). chassisSound.ts mixes them by
// where you are.
//
// Everything is driven by numbers set each frame from the vehicle model (audio/chassisModel.ts) and by blows sent as
// messages: this has no model of the truck of its own.
// The recorded pieces (see `creaks` and `hits` above), by what each set is for: { data: Float32Array (the set's
// recording at this context's rate), at: Int32Array, n: Int32Array (each piece's first sample and length),
// e: Float32Array (each piece's strength in its set, 0..1) }. Sent once for the context (every truck's processor runs
// in the one scope, so all share them).
let SAMPLES = null;

class GroundProcessor extends AudioWorkletProcessor {
  static get parameterDescriptors() {
    const k = (name, defaultValue, minValue, maxValue) => ({ name, defaultValue, minValue, maxValue, automationRate: 'k-rate' });
    return [
      k('speed', 0, 0, 60), // m/s over the ground
      k('gravel', 0, 0, 1), k('grass', 0, 0, 1), k('earth', 0, 0, 1), k('tarmac', 0, 0, 1), // what she is on (shares, times how many wheels are down)
      k('slide', 0, 0, 1), k('squelch', 0, 0, 1), k('rough', 0, 0, 1), k('scrape', 0, 0, 1), k('wind', 0, 0, 1),
      k('leafF', 0, -3, 3), k('leafR', 0, -3, 3), k('twist', 0, -3, 3), k('wear', 0.5, 0, 1), // the joints working (m/s), how worn
      k('loadF', 1, 0, 3), k('loadR', 1, 0, 3), // the load on each end's springs against her standing weight there
      k('cargo', 0, 0, 1), // 1: she carries parts or kit that can jump about
      k('loose', 0, 0, 1), // how much of her is on but not bolted down
    ];
  }

  constructor(options) {
    super();
    const o = (options && options.processorOptions) || {};
    const sr = this.sr = sampleRate;
    this.seed = (o.seed || 22222) >>> 0 || 1;
    // How loud each thing is (CONFIG.audio.chassis.levels), her tread's lug spacing (m), and her size (a heavier truck's notes are lower).
    const g = o.levels || {};
    const lv = (name, d) => (g[name] === undefined ? d : g[name]);
    this.g = { stones: lv('stones', 1), tread: lv('tread', 1), rumble: lv('rumble', 1), slide: lv('slide', 1), squelch: lv('squelch', 1), blows: lv('blows', 1), creak: lv('creak', 1), frame: lv('frame', 1), rattle: lv('rattle', 1), scrape: lv('scrape', 1), wind: lv('wind', 1) };
    this.lug = o.lug || 0.09;
    const size = this.size = o.size || 1;
    // The grains: [lowest Hz, highest Hz, how long one rings (s)].
    const grain = (lo, hi, ring) => ({ lo, ratio: hi / lo, d: Math.exp(-1 / (ring * sr)), e: 0, y1: 0, y2: 0, c: 0, r2: 0, b: 0 });
    this.ping = grain(1500, 4200, 0.02);    // stones thrown up onto the steel of her arches: steel DOES ring
    this.tune(this.ping);
    // Dry clicks: noise under a sharp envelope, through a gentle lowpass (how bright this one is) and a gentle highpass.
    // Nothing in them rings at a pitch. [highpass Hz]
    const dry = (hp) => ({ e: 0, d: 0, lp: 0, lk: 0.5, hs: 0, hk: 1 - Math.exp(-2 * Math.PI * hp / sr) });
    this.gravelV = dry(320);   // stone on stone
    this.gritV = dry(1400);    // the fine stuff between
    this.knockV = dry(90);     // the bigger stones knocking
    this.earthV = dry(110);    // clods and crumbs
    this.grassV = dry(1200);   // blades
    this.raspV = dry(400);     // stones on her belly
    this.bursts = [];          // crunches under way: { v, n, next, gap, grow, amp, fall, tau: [lo, hi], bright: [lo, hi] }
    // The mud's suck: low noise through a lowpass with no peak whose corner falls over the suck; and its envelope.
    this.suck = { e: 0, a: 0, rise: 0, d: 1, fc: 0, fd: 1, lo: 0, b: 0 };
    this.churn = 0;
    // The tyre's carcass (what a lug's tap rings): two low notes, heavily damped.
    this.carcass = [this.mode(92 / size, 0.05, 1), this.mode(205 / size, 0.035, 0.6)];
    this.lugA = 0; this.lugB = 0.37;
    this.sizzle = { y1: 0, y2: 0, c: 0, r2: 0, b: 0 };
    this.band(this.sizzle, 1150, 900);
    // The howl of sliding rubber: a narrow band whose pitch wanders.
    this.howl = { y1: 0, y2: 0, c: 0, r2: 0, b: 0 }; this.howlHz = 820; this.howlTo = 820; this.howlN = 0;
    this.scrub = { y1: 0, y2: 0, c: 0, r2: 0, b: 0 };
    this.band(this.scrub, 1700, 1500);
    // Rumble: noise through two slow smoothings (its corner rises with speed).
    this.r1 = 0; this.r2 = 0; this.w1 = 0; this.w2 = 0;
    // What rings when she is struck: [Hz, seconds to die away, share].
    this.body = [[31, 0.34, 1], [47, 0.3, 0.9], [71, 0.27, 0.75], [104, 0.22, 0.6], [152, 0.17, 0.45], [228, 0.13, 0.32], [352, 0.1, 0.2], [540, 0.07, 0.12]].map(([f, t, a]) => this.mode(f / size, t, a));
    this.steel = [[430, 0.13, 1], [690, 0.11, 0.9], [1090, 0.09, 0.8], [1620, 0.075, 0.6], [2380, 0.055, 0.45], [3450, 0.04, 0.3]].map(([f, t, a]) => this.mode(f / Math.sqrt(size), t, a));
    this.tin = [[190, 0.14, 1], [305, 0.12, 0.8], [470, 0.09, 0.7], [820, 0.07, 0.5], [1310, 0.05, 0.35]].map(([f, t, a]) => this.mode(f, t, a));
    this.pulses = [];   // the blows in hand: { n, N, amp, body, steel, tin }
    this.later = [];    // what settles after a hard one: { at (samples from now), mag }
    this.live = 0;      // samples for which something struck is still ringing
    this.creaks = [];   // { left, gap, next, amp, to: [mode, mode] }
    this.spring = [this.mode(410, 0.03, 1), this.mode(930, 0.022, 0.7), this.mode(1480, 0.018, 0.5)];
    // The rubbing joints (CONFIG.audio.chassis.creak): at each end her leaves and her shackles, and her body's and cab's mounts.
    const C = o.creak || {
      leaf: { hz: 850, slip: 0.15, play: 10, damp: 0.03, stribeck: 0.05, gain: 1 }, shackle: { hz: 1300, slip: 0.07, play: 6, damp: 0.02, stribeck: 0.03, gain: 0.6 },
      mount: { hz: 650, slip: 0.25, play: 12, damp: 0.04, stribeck: 0.06, gain: 1 }, cab: { hz: 1200, slip: 0.1, play: 8, damp: 0.03, stribeck: 0.04, gain: 0.7 },
      grip: [0.93, 0.5], heal: [0.15, 0.7], rough: 0.008, fresh: { least: 0.06, full: 0.6 },
    };
    this.C = C;
    const cs = this.creakSize = o.creakSize || 1;
    // (Their makings are dealt from a stream of their own, so the rest of her sounds as it did before they came.)
    const kept = this.seed;
    this.seed = (kept ^ 0x9e3779b9) >>> 0 || 1;
    this.joints = [
      this.joint(C.leaf, cs, 'leafF', 'loadF', false), this.joint(C.shackle, cs, 'leafF', 'loadF', false),
      this.joint(C.leaf, cs, 'leafR', 'loadR', false), this.joint(C.shackle, cs, 'leafR', 'loadR', false),
      this.joint(C.mount, cs, 'twist', '', true), this.joint(C.cab, cs, 'twist', '', true),
    ];
    this.seed = kept;
    // How the recorded pieces are played (CONFIG.audio.chassis.samples), and what plays them: each joint's set, and a
    // few voices (each a piece under way), made once.
    this.P = o.samples || { on: 12, full: 140, release: 0.08, spread: 0.04, gain: { leaf: 0.25, shackle: 0.15, frame: 0.22, bang: 0.7, rattle: 0.45, load: 0.4 }, hit: { bang: 0.3, rattle: 0.5, load: 0.7, full: 1.3, ring: [0.25, 0.6] }, rest: [0.06, 0.45] };
    this.L = this.P.loose || { kg: 15, rough: 16, speed: 2.5, gap: 0.05, len: [0.06, 0.2], gain: 0.4, bang: 0.45 };
    this.looseWait = 0;
    const sets = ['leaf', 'shackle', 'leaf', 'shackle', 'frame', 'frame'];
    this.joints.forEach((j, i) => { j.set = sets[i]; j.count = 0; j.rate = 0; j.level = 0; j.rest = 0; j.voice = null; });
    this.relK = 1 - Math.exp(-1 / (this.P.release * sr));
    this.voices = [];
    for (let i = 0; i < 12; i++) this.voices.push({ on: false, d: null, pos: 0, end: 0, step: 1, gain: 0, g: 0, wait: 0, fade: 0, fadeK: 0, air: 1, str: 0.5, joint: null });
    this.lastPiece = {};
    this.cLive = 0;
    this.vAir = 0; this.vStr = 0;
    this.s = { speed: 0, gravel: 0, grass: 0, earth: 0, tarmac: 0, slide: 0, squelch: 0, rough: 0, scrape: 0, wind: 0, leafF: 0, leafR: 0, twist: 0, wear: 0.5, loadF: 1, loadR: 1 };
    this.s.cargo = 0;
    this.s.loose = 0;
    this.port.onmessage = (ev) => {
      const m = ev.data;
      if (m && m.samples) SAMPLES = m.samples;
      if (m && m.blow) this.blow(m.blow, m.mag || 0.5);
    };
  }

  // One rubbing joint (see `creaks` above): the mass on its spring rings at `hz` (for a Ranger: lower for a heavier
  // truck), `damp` of critical; static friction holds it until its spring is wound `slip` mm of the joint's travel
  // (at her standing load; more for a heavier truck); sliding friction falls toward its least over `stribeck` m/s.
  // `param`: the speed it is dragged at; `load`: the load that presses it (none: her standing weight).
  joint(c, cs, param, load, frame) {
    const w0 = (2 * Math.PI * (c.hz / Math.pow(cs, 0.75)) * (0.85 + 0.3 * this.rnd())) / this.sr; // radians a SAMPLE
    return {
      param, load, frame, gain: c.gain, w0, w2: w0 * w0, damp: 2 * c.damp * w0, zeta2: 2 * c.damp,
      xs: c.slip * 0.001 * cs * (0.8 + 0.4 * this.rnd()), vs: c.stribeck / this.sr, play: c.play * 0.001 * cs * (0.7 + 0.6 * this.rnd()), z: 0,
      // (How its faces differ along the stroke: two slow waves of its own.)
      k1: 35 + 50 * this.rnd(), k2: 90 + 80 * this.rnd(), p1: 6.28 * this.rnd(), p2: 6.28 * this.rnd(),
      x: 0, y: 0, stuck: true, heal: 1, healTo: 1, pos: 0, v: 0, vT: 0, r: 0.9, rT: 0.9, hold: 0, holdT: 0, w2T: w0 * w0, rough: 0, f1: 0, hp: 0, live: 0, amp: 0, slips: 0, // (`slips`: how many times it has let go, for the tests)
    };
  }
  // A random number 0..1 (xorshift: the audio thread's own, so two trucks do not crunch in step).
  rnd() { let x = this.seed; x ^= x << 13; x >>>= 0; x ^= x >>> 17; x ^= x << 5; x >>>= 0; this.seed = x; return x / 4294967296; }

  // A note that rings when struck: `hz`, dying away in `t60` s, `share` of a blow.
  mode(hz, t60, share) {
    const w = 2 * Math.PI * Math.min(hz, this.sr * 0.45) / this.sr, r = Math.exp(-6.91 / (t60 * this.sr));
    return { c: 2 * r * Math.cos(w), r2: r * r, k: Math.sin(w) * share, y1: 0, y2: 0, take: 1 };
  }
  // A band for noise to go through: centre `hz`, `wide` Hz across.
  band(f, hz, wide) { const r = Math.exp(-Math.PI * wide / this.sr); f.c = 2 * r * Math.cos(2 * Math.PI * hz / this.sr); f.r2 = r * r; f.b = (1 - r) * 1.5; }
  // A grain's next pitch: somewhere in its range (evenly by octave).
  tune(v) { const hz = v.lo * Math.pow(v.ratio, this.rnd()); this.band(v, hz, hz * 0.3); v.b = 1 - Math.sqrt(v.r2); }

  // A blow: a push of `mag` (0..1.5) lasting the contact time of what was struck, into what it rings.
  blow(kind, mag) {
    const sr = this.sr, G = this.g.blows;
    const push = (ms, amp, body, steel, tin) => {
      // (No two contacts last quite as long: where on the rubber or the steel it fell.)
      const N = Math.max(8, Math.round(ms * (0.7 + 0.7 * this.rnd()) * 0.001 * sr));
      if (this.pulses.length < 8) this.pulses.push({ n: 0, N, amp: (amp * G * 0.013) / N, body, steel, tin });
      // (Each note takes its own share of this blow, so no two blows are alike.)
      // (Its share and its sense by where she was struck: a blow at one corner moves a note one way, at another the other.)
      for (let j = 0; j < this.body.length; j++) this.body[j].take = (0.35 + 1.1 * this.rnd()) * (j > 0 && this.rnd() < 0.4 ? -1 : 1);
      for (const m of this.steel) m.take = 0.3 + 1.4 * this.rnd();
      for (const m of this.tin) m.take = 0.3 + 1.4 * this.rnd();
      this.live = sr * 1.2;
    };
    const settle = (count, mag2) => { for (let i = 0; i < count && this.later.length < 12; i++) this.later.push({ at: Math.round((0.03 + 0.2 * this.rnd() * this.rnd()) * sr), mag: mag2 * (0.3 + 0.7 * this.rnd()) }); };
    if (kind === 'bump') { push(14, 60 * mag, 1, 0.05, 0.25); push(3, 9 * mag, 0.2, 0.5, 0.3); settle(Math.round(2 * mag), 0.25 * mag); this.hit(mag); }
    else if (kind === 'landing') { push(22, 75 * mag, 1, 0.04, 0.3); push(4, 12 * mag, 0.2, 0.7, 0.5); settle(1 + Math.round(3 * mag), 0.4 * mag); this.hit(mag); }
    else if (kind === 'knock') { push(5, 13 * mag, 0.6, 0.35, 0.2); push(1.2, 9 * mag, 0, 0.6, 0.15); }
    else if (kind === 'topout') { push(1.5, 12 * mag, 0.1, 1, 0.2); push(8, 9 * mag, 0.5, 0, 0.1); }
    else if (kind === 'lash') { push(6, 12 * mag, 0.7, 0.25, 0.05); push(1, 5 * mag, 0, 0.8, 0); }
    else if (kind === 'settle') push(1.5 + 2 * this.rnd(), 6 * mag, 0.05, this.rnd(), this.rnd());
    else if (kind === 'groan' && this.creaks.length < 2) {
      // Leaves rubbing for a quarter of a second or so: slips at an uneven rate that drifts, each ringing the spring.
      const rate = 55 + 90 * this.rnd();
      this.creaks.push({ left: Math.round((0.16 + 0.3 * mag) * sr), gap: sr / rate, drift: 1 + (this.rnd() - 0.5) * 0.00006, next: 0, amp: 0.035 * (0.4 + mag) * this.g.creak });
      for (const m of this.spring) { const hz = (300 + 1300 * this.rnd()); const w = 2 * Math.PI * hz / sr, r = Math.exp(-6.91 / ((0.012 + 0.03 * this.rnd()) * sr)); m.c = 2 * r * Math.cos(w); m.r2 = r * r; m.k = Math.sin(w); }
      this.live = Math.max(this.live, sr * 0.8);
    }
  }

  // A hard blow's recorded layers (see `hits` above): `mag` the blow's (1 a hard one). Over the computed thud.
  hit(mag) {
    const H = this.P.hit, G = this.P.gain, sr = this.sr;
    const k = (from) => Math.min(1, Math.max(0, (mag - from) / (H.full - from)));
    if (mag >= H.bang) { const u = k(H.bang); this.sound('bang', u, G.bang * this.g.blows * (0.25 + 0.75 * Math.pow(u, 0.7)), 0.006 * sr, 0, 1, 0.6, null); }
    if (mag >= H.rattle) { const u = k(H.rattle); this.sound('rattle', u, G.rattle * this.g.blows * (0.3 + 0.7 * u) * (0.5 + 0.5 * this.s.wear), 0.035 * sr, (H.ring[0] + (H.ring[1] - H.ring[0]) * u) * sr, 1, 0.5, null); }
    // (A part on her not bolted down slams on its studs.)
    if (mag >= H.bang && this.s.loose > 0.01) { const u = k(H.bang); this.sound('bang', u, this.L.bang * this.g.blows * Math.sqrt(this.s.loose) * (0.3 + 0.7 * u), (0.01 + 0.03 * this.rnd()) * sr, 0, 1, 0.5, null); }
    if (mag >= H.load && this.s.cargo > 0.5) { const u = k(H.load); this.sound('load', u, G.load * this.g.blows * (0.3 + 0.7 * u), 0.05 * sr, (0.3 + 0.3 * u) * sr, 1, 0.4, null); }
  }

  // Starts a piece of set `set` near strength `e`, at `gain`, after `wait` samples, cut after `len` samples (0: whole),
  // `air` and `str` its shares through the air and her structure; `joint`: the joint playing it (it follows that
  // joint's slips), or null. False if the set is not here (not loaded, or none chosen) or every voice is busy.
  sound(set, e, gain, wait, len, air, str, joint) {
    const S = SAMPLES && SAMPLES[set];
    if (!S || !S.n.length) return null;
    let v = null;
    for (const x of this.voices) if (!x.on) { v = x; break; }
    if (!v) return null;
    // The piece nearest `e` but for the one just played (with a little chance, so a run of like slips is not one piece).
    const n = S.n.length, last = this.lastPiece[set];
    let best = 0, score = 9;
    for (let i = 0; i < n; i++) {
      if (i === last && n > 1) continue;
      const sc = Math.abs(S.e[i] - e) + 0.3 * this.rnd();
      if (sc < score) { score = sc; best = i; }
    }
    this.lastPiece[set] = best;
    v.on = true; v.d = S.data; v.pos = S.at[best]; v.end = S.at[best] + S.n[best];
    v.step = (1 / this.creakSize) * (1 + this.P.spread * (this.rnd() * 2 - 1));
    v.gain = gain; v.g = joint ? 0 : gain; v.wait = wait | 0; v.air = air; v.str = str; v.joint = joint;
    v.fade = len > 0 ? len : 0; v.fadeK = 1;
    return v;
  }

  // A part on her not bolted down (see `loose` above): pieces of her rattle's recording, short, at a rate by how rough
  // it is and how fast she goes, times how much of her is loose; each a few hundredths at least after the last.
  looseBlock(N) {
    const s = this.s, L = this.L, sr = this.sr;
    if (this.looseWait > 0) this.looseWait -= N;
    if (s.loose < 0.01 || this.looseWait > 0) return;
    const v = s.speed, shake = Math.min(1, s.rough * 3);
    const rate = s.loose * (L.rough * s.rough + L.speed * Math.min(1, v / 10)) * (v > 0.3 || s.rough > 0.02 ? 1 : 0);
    if (rate <= 0 || this.rnd() >= (rate * N) / sr) return;
    const u = Math.min(1, 0.25 + 0.75 * shake) * (0.5 + 0.5 * this.rnd());
    const len = (L.len[0] + (L.len[1] - L.len[0]) * this.rnd() * shake) * sr;
    if (this.sound('rattle', u, L.gain * this.g.rattle * (0.35 + 0.65 * u) * (0.5 + 0.5 * Math.sqrt(s.loose)), this.rnd() * N, len, 1, 0.6, null)) this.looseWait = L.gap * sr * (0.6 + 0.8 * this.rnd());
  }

  // One sample of every voice under way: [air, structure] into `this.vAir`, `this.vStr`. (No array made.)
  voiceSample() {
    let a = 0, b = 0;
    for (const v of this.voices) {
      if (!v.on) continue;
      if (v.wait > 0) { v.wait--; continue; }
      // A joint's piece follows the joint: as loud as it slips now, fading when it stops.
      if (v.joint) v.g += (v.gain * v.joint.level - v.g) * this.relK;
      // A cut piece (a rattle dying away): its last fifth fades.
      if (v.fade > 0) { v.fade--; if (v.fade < 0.2 * this.sr) v.fadeK *= 0.9995; }
      const i = v.pos | 0, f = v.pos - i, d = v.d;
      const x = (d[i] + (d[i + 1] - d[i]) * f) * v.g * v.fadeK;
      a += x * v.air; b += x * v.str;
      v.pos += v.step;
      if (v.pos >= v.end - 1 || (v.joint && v.g < 1e-4 && v.joint.level <= 0) || (v.fade === 0 && v.fadeK < 1)) { v.on = false; if (v.joint && v.joint.voice === v) v.joint.voice = null; v.joint = null; }
    }
    this.vAir = a; this.vStr = b;
  }

  process(inputs, outputs, params) {
    const air = outputs[0] && outputs[0][0];
    if (!air) return true;
    const str = (outputs[1] && outputs[1][0]) || null;
    const N = air.length, sr = this.sr, s = this.s, g = this.g;
    // The frame's numbers, eased (a frame is long beside a sample).
    for (const k in s) { const p = params[k]; if (p) s[k] += (p[0] - s[k]) * 0.25; }
    const v = s.speed;
    const onGround = s.gravel + s.grass + s.earth + s.tarmac;
    const quiet = v < 0.08 && s.slide < 0.01 && s.scrape < 0.005 && s.wind < 0.003;
    // ---- the joints: how much each creaks this block ----
    const creaking = this.creakBlock();
    this.looseBlock(N);
    let voicing = false;
    for (const x of this.voices) if (x.on) { voicing = true; break; }
    if (quiet && !creaking && !voicing && this.live <= 0 && this.later.length === 0 && this.creaks.length === 0) {
      air.fill(0); if (str) str.fill(0);
      return true;
    }
    // ---- this block's rates (events a sample) and sizes ----
    const sl = s.slide;
    const go = Math.max(v, sl * 6);                 // how fast the ground goes under the tread (a spinning wheel on the spot counts)
    const loud = Math.pow(Math.min(1, go / 12), 0.35); // faster: each stone hit harder (a little; the count does most)
    const perS = 1 / sr;
    const gv = s.gravel * g.stones, er = s.earth * g.stones, gs = s.grass * g.stones;
    // gravel: crunches (bursts of clicks), the fine grit between them, the bigger stones' knocks. Sliding: far more and bigger.
    const pCrunch = gv > 0.001 ? Math.min(240, 3 + 13 * go + 90 * sl) * perS : 0, aCrunch = 0.3 * gv * loud * (1 + 0.9 * sl * g.slide);
    const pGrit = gv > 0.001 ? Math.min(1400, 70 * go + 250 * sl) * perS : 0, aGrit = 0.05 * gv * loud;
    const pKnock = gv > 0.001 ? Math.min(40, 1 + 1.6 * go + 14 * sl) * perS : 0, aKnock = 0.08 * gv * loud * (1 + sl * g.slide);
    const pPing = gv * sl > 0.02 ? 26 * sl * perS : 0, aPing = 0.1 * gv * g.slide;
    // earth: dull crunches of clods, fewer clicks; torn when she slides. Grass: fine blades; torn turf is earth's crunch.
    const pClod = er > 0.001 || gs * sl > 0.01 ? Math.min(120, 1.5 + 6 * go * er + 50 * sl) * perS : 0, aClod = 0.2 * (er + gs * sl) * loud * (1 + sl * g.slide) * (1 - 0.8 * s.squelch); // (soft ground does not crunch: it gives)
    const pBlade = gs > 0.001 ? Math.min(1500, 140 * go) * perS : 0, aBlade = 0.03 * gs * loud;
    // her belly on the ground.
    const pRasp = s.scrape > 0.005 ? (40 + 400 * s.scrape) * perS : 0, aRasp = s.scrape * 0.05 * g.scrape;
    // soft ground: a suck as each tread block pulls out (two wheels' worth, not every lug), and clods thrown when spinning.
    const pSuck = s.squelch > 0.01 ? Math.min(9, 0.6 + 1.6 * go) * s.squelch * perS : 0, aSuck = 0.05 * s.squelch * g.squelch;
    const pSpat = s.squelch * sl > 0.01 ? 30 * s.squelch * sl * perS : 0;
    // A wheel spinning in it: each lug slapping into the slurry as it comes round (at the TREAD's speed), a rough low churn.
    const churnStep = s.squelch * sl > 0.01 ? (sl * 6) / this.lug / sr : 0, aChurn = 0.035 * s.squelch * sl * g.squelch;
    // tread: lugs a sample; how hard the ground is to a lug.
    const lugStep = v / this.lug / sr;
    const hard = (s.tarmac + 0.3 * s.gravel + 0.25 * s.earth + 0.1 * s.grass) * g.tread;
    const lugAmp = hard * Math.min(1, v / 9) * 0.03;
    const sizzle = s.tarmac * g.tread * Math.pow(Math.min(1, v / 18), 1.5) * 0.07;
    // rumble: how rough each ground is, and its corner.
    const rough = (s.gravel + 0.85 * s.earth + 0.55 * s.grass + 0.2 * s.tarmac) * g.rumble;
    const rumAmp = rough * Math.pow(Math.min(1.5, go / 9), 0.8) * 0.45 + s.scrape * g.scrape * 0.25;
    const rumK = 1 - Math.exp(-2 * Math.PI * (22 + 5 * go) / sr);
    // sliding rubber on a hard road.
    const howl = s.tarmac * sl * g.slide * 0.3;
    if (howl > 0.002) {
      if (--this.howlN <= 0) { this.howlN = 6 + (this.rnd() * 18 | 0); this.howlTo = 640 + 520 * this.rnd() + 260 * sl; }
      this.howlHz += (this.howlTo - this.howlHz) * 0.12;
      this.band(this.howl, this.howlHz, 55);
    }
    // loose things.
    const pRat = s.rough > 0.02 ? 46 * s.rough * perS : 0, aRat = 0.024 * (0.3 + s.rough) * g.rattle;
    const windAmp = s.wind * g.wind * 0.25;
    const wK = 1 - Math.exp(-2 * Math.PI * (260 + 700 * s.wind) / sr);
    const ringing = this.live > 0 || this.later.length > 0 || this.creaks.length > 0 || pRat > 0 || pPing > 0 || pRasp > 0 || pSpat > 0;
    if (ringing && (pRat > 0 || pPing > 0 || pRasp > 0 || pSpat > 0)) this.live = Math.max(this.live, sr * 0.3);
    const body = this.body, steel = this.steel, tin = this.tin, pulses = this.pulses;

    for (let i = 0; i < N; i++) {
      let a = 0, st = 0;
      const n0 = this.rnd() * 2 - 1;
      // ---- the ground's grains: crunches started at random, each a burst of dry clicks; single clicks between ----
      if (pCrunch > 0 && this.rnd() < pCrunch) this.crunch(this.gravelV, aCrunch, 3, 26, 0.004, 0.035, [0.12, 0.7], [2600, 11000]);
      if (pClod > 0 && this.rnd() < pClod) this.crunch(this.earthV, aClod, 1, 7, 0.006, 0.05, [0.5, 2.2], [700, 2600]);
      if (pGrit > 0 && this.rnd() < pGrit) this.click(this.gritV, aGrit * this.rnd(), 0.06 + 0.15 * this.rnd(), 5000 + 7000 * this.rnd());
      if (pKnock > 0 && this.rnd() < pKnock) { const u = this.rnd(); this.click(this.knockV, aKnock * (0.2 + u * u * 1.6), 1.2 + 2.5 * this.rnd(), 600 + 900 * this.rnd()); }
      if (pBlade > 0 && this.rnd() < pBlade) this.click(this.grassV, aBlade * this.rnd(), 0.1 + 0.3 * this.rnd(), 3500 + 5000 * this.rnd());
      if (pRasp > 0 && this.rnd() < pRasp) { this.click(this.raspV, aRasp * (0.3 + this.rnd()), 0.2 + 0.8 * this.rnd(), 1800 + 5000 * this.rnd()); if (this.rnd() < 0.06) this.kick(tin, 0.004 * s.scrape * g.scrape); }
      if (pSpat > 0 && this.rnd() < pSpat) { this.click(this.earthV, 0.05 * s.squelch * (0.3 + this.rnd()), 1 + 2 * this.rnd(), 500 + 900 * this.rnd()); if (this.rnd() < 0.2) this.kick(this.rnd() < 0.6 ? tin : steel, 0.004 * g.squelch); }
      if (churnStep > 0) { this.churn += churnStep; if (this.churn >= 1) { this.churn -= 1; if (this.rnd() < 0.7) this.click(this.earthV, aChurn * (0.3 + this.rnd()), 1.5 + 2 * this.rnd(), 300 + 600 * this.rnd()); } }
      if (this.bursts.length) this.runBursts();
      const dryA = this.dry(this.gravelV, n0) + this.dry(this.gritV, this.rnd() * 2 - 1) + this.dry(this.grassV, this.rnd() * 2 - 1) + this.dry(this.raspV, this.rnd() * 2 - 1);
      const lowA = this.dry(this.knockV, this.rnd() * 2 - 1) + this.dry(this.earthV, this.rnd() * 2 - 1);
      a += dryA + lowA; st += 0.5 * lowA; // (the clicks go through the air: through her frame only the stones' knocks)
      if (pPing > 0 || this.ping.e > 1e-5) { a += this.grain(this.ping, pPing, aPing); if (pPing > 0 && this.rnd() < pPing * 0.5) this.kick(this.rnd() < 0.5 ? tin : steel, 0.012 * g.slide); }
      // ---- the mud's suck: a new one now and then; low noise whose top falls as it goes ----
      if (pSuck > 0 && this.rnd() < pSuck) {
        const su = this.suck, dur = 0.06 + 0.1 * this.rnd();
        su.a = aSuck * (0.4 + 0.6 * this.rnd()); su.e = 0; su.rise = 1 / (0.012 * sr); su.d = Math.exp(-1 / (dur * 0.45 * sr));
        su.fc = 550 + 450 * this.rnd(); su.fd = Math.pow(190 / su.fc, 1 / (dur * sr));
        // (The lug going in first: a soft smack.)
        this.click(this.earthV, su.a * 0.5, 2 + 2 * this.rnd(), 450 + 300 * this.rnd());
      }
      if (this.suck.a > 1e-5) {
        const su = this.suck;
        if (su.rise > 0) { su.e += su.rise * su.a; if (su.e >= su.a) { su.e = su.a; su.rise = 0; } } else { su.e *= su.d; if (su.e < 1e-5) su.a = 0; }
        su.fc *= su.fd;
        // (A state-variable lowpass with heavy damping: it takes the top off and adds no note of its own.)
        const f = 2 * Math.sin(Math.PI * Math.max(60, su.fc) / sr);
        su.lo += f * su.b; su.b += f * ((this.rnd() * 2 - 1) * su.e - su.lo - 1.6 * su.b);
        a += su.lo * 1.4; st += su.lo * 0.6;
      }
      // ---- tread: each lug's tap on the carcass; the hiss of air squeezed out on a hard road, in time with the lugs ----
      let tap = 0;
      this.lugA += lugStep; this.lugB += lugStep * 1.017;
      if (this.lugA >= 1) { this.lugA -= 1; tap += lugAmp * (0.7 + 0.6 * this.rnd()); }
      if (this.lugB >= 1) { this.lugB -= 1; tap += lugAmp * (0.7 + 0.6 * this.rnd()); }
      if (lugAmp > 0 || this.carcass[0].y1 !== 0) {
        let t = 0;
        for (let j = 0; j < 2; j++) { const m = this.carcass[j]; const y = m.c * m.y1 - m.r2 * m.y2 + tap * m.k; m.y2 = m.y1; m.y1 = Math.abs(y) < 1e-9 ? 0 : y; t += y; }
        a += 0.5 * t; st += t;
      }
      if (sizzle > 0.0005) { const f = this.sizzle; const y = f.c * f.y1 - f.r2 * f.y2 + f.b * n0 * sizzle * (0.55 + 0.45 * Math.sin(2 * Math.PI * this.lugA)); f.y2 = f.y1; f.y1 = y; a += y; }
      // ---- rumble: up through her frame ----
      if (rumAmp > 0.0005 || Math.abs(this.r2) > 1e-6) {
        this.r1 += (n0 * rumAmp - this.r1) * rumK; this.r2 += (this.r1 - this.r2) * rumK;
        st += this.r2 * 2.4; a += this.r2 * 0.8;
      }
      // ---- rubber sliding on a hard road: the howl and the scrub under it ----
      if (howl > 0.002) {
        const x = (this.rnd() * 2 - 1) * howl;
        let f = this.howl; let y = f.c * f.y1 - f.r2 * f.y2 + f.b * x * 0.7; f.y2 = f.y1; f.y1 = y; a += y;
        f = this.scrub; y = f.c * f.y1 - f.r2 * f.y2 + f.b * x * 0.22; f.y2 = f.y1; f.y1 = y; a += y;
      }
      // ---- the air past her ----
      if (windAmp > 0.0005 || Math.abs(this.w2) > 1e-6) { this.w1 += (n0 * windAmp - this.w1) * wK; this.w2 += (this.w1 - this.w2) * wK; a += this.w2 * 1.6; }
      // ---- what rings when she is struck ----
      if (ringing) {
        if (pRat > 0 && this.rnd() < pRat) { const u = this.rnd(); this.kick(this.rnd() < 0.55 ? tin : steel, aRat * u * u * 3); }
        for (let j = this.later.length - 1; j >= 0; j--) if (--this.later[j].at <= 0) { const m = this.later[j].mag; this.later.splice(j, 1); this.blow('settle', m); }
        for (let j = this.creaks.length - 1; j >= 0; j--) {
          const c = this.creaks[j];
          if (--c.next <= 0) { c.next = c.gap * (0.6 + 0.8 * this.rnd()); const m = this.spring[(this.rnd() * 3) | 0]; m.y1 += c.amp * (0.3 + this.rnd()) * m.k; }
          c.gap *= c.drift;
          if (--c.left <= 0) this.creaks.splice(j, 1);
        }
        let xb = 0, xs = 0, xt = 0;
        for (let j = pulses.length - 1; j >= 0; j--) {
          const p = pulses[j];
          const x = p.amp * (0.5 - 0.5 * Math.cos(2 * Math.PI * p.n / p.N));
          xb += x * p.body; xs += x * p.steel; xt += x * p.tin;
          if (++p.n >= p.N) pulses.splice(j, 1);
        }
        let yb = 0, ys = 0, yt = 0, yc = 0;
        for (let j = 0; j < body.length; j++) { const m = body[j]; const y = m.c * m.y1 - m.r2 * m.y2 + xb * m.k * m.take; m.y2 = m.y1; m.y1 = y; yb += y; }
        for (let j = 0; j < steel.length; j++) { const m = steel[j]; const y = m.c * m.y1 - m.r2 * m.y2 + xs * m.k * m.take; m.y2 = m.y1; m.y1 = y; ys += y; }
        for (let j = 0; j < tin.length; j++) { const m = tin[j]; const y = m.c * m.y1 - m.r2 * m.y2 + xt * m.k * m.take; m.y2 = m.y1; m.y1 = y; yt += y; }
        for (let j = 0; j < 3; j++) { const m = this.spring[j]; const y = m.c * m.y1 - m.r2 * m.y2; m.y2 = m.y1; m.y1 = y; yc += y; }
        a += 0.4 * yb + 0.8 * ys + 0.6 * yt + yc;
        st += yb + 0.35 * ys + 0.5 * yt + 0.5 * yc;
        this.live--;
      }
      if (creaking) this.creakSample();
      if (voicing) { this.voiceSample(); a += this.vAir; st += this.vStr; }
      air[i] = a;
      if (str) str[i] = st;
    }
    if (this.live <= 0 && !ringing) this.live = 0;
    // (Notes left ringing below hearing are put out, so the next blow starts clean and nothing denormal lingers.)
    if (this.live <= 0) for (const set of [body, steel, tin, this.spring]) for (const m of set) if (Math.abs(m.y1) < 1e-7) m.y1 = m.y2 = 0;
    return true;
  }

  // The joints' state for this block: how fast each is dragged, how hard it is pressed, what its faces are like where
  // it now is in its stroke. True if any of them is moving or still ringing.
  creakBlock() {
    const s = this.s, wear = s.wear, C = this.C, sr = this.sr;
    // (A new truck's joints are tight and greased: her creaks are `fresh.least` of a worn one's, all of them by `fresh.full`.)
    const F = C.fresh || { least: 0.06, full: 0.6 };
    const fresh = F.least + (1 - F.least) * Math.min(1, wear / F.full);
    const block = 128 / sr;
    const P = this.P, ease = 1 - Math.exp(-block / 0.04), on = P.on / this.creakSize, full = P.full / this.creakSize;
    for (const j of this.joints) {
      // How often it let go over the last block (weighted by how hard it is pressed), eased: whether it creaks, and how hard.
      j.rate += (j.count / block - j.rate) * ease;
      j.count = 0;
      j.level = j.rate < on ? 0 : Math.min(1, (j.rate - on) / (full - on)) * fresh;
      if (j.rest > 0) j.rest -= 128;
      if (j.level > 0 && j.rest <= 0 && (!j.voice || this.nearEnd(j.voice))) {
        const air = j.frame ? 0.4 : 1, str = j.frame ? 1.2 : 0.5;
        // (A spring pressed harder lets go harder: louder; one hanging, hardly at all.)
        const press = j.load ? Math.sqrt(Math.min(2, Math.max(0.05, s[j.load]))) : 1;
        const v = this.sound(j.set, j.level, P.gain[j.set] * j.amp * press, 0, 0, air, str, j);
        if (v) {
          j.voice = v;
          // (A real joint squeaks, then holds a moment before the next: a rest after the piece, longer for the frame's
          // groans and for a lightly working joint, so the creaks come as separate notes with quiet between.)
          const gap = (j.frame ? P.rest[1] : P.rest[0]) * (0.5 + this.rnd()) * (1.3 - 0.6 * j.level);
          j.rest = (v.end - v.pos) / v.step + gap * this.sr;
        }
      }
      const u = s[j.param];
      j.pos += u * block;
      // The joint's own give comes first (a bush winding up, the pack bending as one before its leaves slide): the faces
      // only slide once her movement has taken that up, `play` each way, and again after every turn-round. So small
      // quick movements make no creak at all, and each long one starts with a silence.
      let dz = 0;
      if (j.pos - j.z > j.play) { dz = j.pos - j.play - j.z; j.z += dz; } else if (j.z - j.pos > j.play) { dz = j.pos + j.play - j.z; j.z += dz; }
      j.vT = Math.abs(dz) < 0.004 * block ? 0 : dz / 128; // metres a SAMPLE
      // Its faces here: `a` 0..1 says how rusty this patch is (0 polished: it slides; 1: it bites).
      const a = 0.5 + 0.5 * Math.sin(j.z * j.k1 + j.p1) * Math.sin(j.z * j.k2 + j.p2);
      // Sliding friction as a share of static: near 1 greased or polished (no catching), low when dry and rusty.
      const dry = C.grip[0] + (C.grip[1] - C.grip[0]) * wear;
      const bite = Math.min(1, Math.max(0, (a - 0.82 + 0.25 * wear) / 0.12));
      j.rT = 1 - (1 - dry) * bite;
      const load = j.load ? Math.max(0.05, s[j.load]) : 1;
      j.holdT = j.xs * load * (0.75 + 0.5 * a);
      // (Pressed harder, the faces meet over more of themselves and the joint is stiffer: its note bends up with the load, and differs a little from patch to patch.)
      const stiff = (0.82 + 0.18 * Math.min(2, load)) * (0.94 + 0.12 * a), w = j.w0 * stiff;
      j.w2T = w * w;
      j.healTo = 1 + C.heal[0] + (C.heal[1] - C.heal[0]) * wear;
      j.rough = C.rough * wear * bite;
      j.amp = j.gain * (j.frame ? this.g.frame : this.g.creak);
      if (j.vT !== 0 || !j.stuck) { j.live = sr * 0.5; this.cLive = sr * 0.6; }
    }
    return this.cLive > 0;
  }
  // A joint's piece is over or nearly so (under 60 ms left): the next may start under its tail.
  nearEnd(v) { return !v.on || v.end - v.pos < 0.06 * this.sr * v.step; }
  // One sample of the joints' friction (each slip counted for the block's `rate`). (No array made: this runs every sample.)
  creakSample() {
    for (const j of this.joints) {
      if (j.live <= 0) continue;
      j.live--;
      // (The block's numbers are come to smoothly: a step in them every block would itself be a note, 375 a second.)
      const v = (j.v += (j.vT - j.v) * 0.01);
      j.hold += (j.holdT - j.hold) * 0.01; j.r += (j.rT - j.r) * 0.01; j.w2 += (j.w2T - j.w2) * 0.01; j.damp = j.zeta2 * Math.sqrt(j.w2);
      if (j.stuck) {
        // Held: it goes with the face, its spring winding up; held the harder the longer it has been held.
        j.y = v; j.x += v;
        j.heal += (j.healTo - j.heal) * 0.00002;
        const f = j.w2 * j.x + j.damp * v;
        if (f > j.w2 * j.hold * j.heal || -f > j.w2 * j.hold * j.heal) { j.stuck = false; j.count += j.heal * (j.load ? Math.min(2, Math.max(0.05, this.s[j.load])) : 1); j.heal = 1; j.slips++; }
      } else {
        // Sliding: friction toward the face's side, less the faster it slips (and uneven by the rust), against its spring.
        const rel = v - j.y, q = rel / j.vs;
        let mu = j.r + (1 - j.r) / (1 + q * q);
        if (j.rough > 0) mu *= 1 + j.rough * (this.rnd() * 2 - 1);
        const a = (rel > 0 ? mu : -mu) * j.w2 * j.hold - j.w2 * j.x - j.damp * j.y;
        j.y += a; j.x += j.y;
        // Caught up with the face: held again if static friction can hold what the spring now pulls.
        if ((v - j.y) * rel <= 0) {
          const f = j.w2 * j.x + j.damp * v;
          // (Only where the faces bite: a polished or greased patch slides on without catching.)
          if (j.r < 0.97 && f < 0.97 * j.w2 * j.hold && -f < 0.97 * j.w2 * j.hold) { j.stuck = true; j.y = v; }
        }
      }
    }
    this.cLive--;
  }

  // A crunch: a patch of stones (or clods) giving way, `n0` to `n1` clicks (most few, a few many), fast at first and slowing,
  // starting `gap0`..`gap1` s apart for the whole burst's spread; each click `tau` ms long and as bright as `bright` Hz.
  crunch(v, amp, n0, n1, gap0, gap1, tau, bright) {
    if (this.bursts.length >= 40) return;
    const u = this.rnd();
    const n = Math.round(n0 + (n1 - n0) * u * u);
    const span = (gap0 + (gap1 - gap0) * this.rnd()) * this.sr;
    // (The gaps grow by `grow` a click, summing to about the span.)
    const grow = 1.12 + 0.12 * this.rnd();
    const first = n > 1 ? span * (grow - 1) / (Math.pow(grow, n - 1) - 1) : 0;
    const big = this.rnd();
    this.bursts.push({ v, n, next: 0, gap: Math.max(2, first), grow, amp: amp * (0.3 + 1.1 * big * big), fall: 0.82 + 0.12 * this.rnd(), tau, bright: [bright[0], bright[1] * (1 - 0.4 * big)] });
  }
  runBursts() {
    for (let j = this.bursts.length - 1; j >= 0; j--) {
      const b = this.bursts[j];
      if (--b.next > 0) continue;
      this.click(b.v, b.amp * (0.35 + 0.65 * this.rnd()), b.tau[0] + (b.tau[1] - b.tau[0]) * this.rnd(), b.bright[0] * Math.pow(b.bright[1] / b.bright[0], this.rnd()));
      b.amp *= b.fall; b.next = b.gap * (0.5 + this.rnd()); b.gap *= b.grow;
      if (--b.n <= 0) this.bursts.splice(j, 1);
    }
  }
  // One dry click on a voice: `amp`, lasting about `ms` milliseconds, its top at `hz`. (It adds to what is still sounding.)
  click(v, amp, ms, hz) {
    v.e += amp; v.d = Math.exp(-1 / (ms * 0.001 * this.sr));
    v.lk = 1 - Math.exp(-2 * Math.PI * Math.min(hz, this.sr * 0.45) / this.sr);
  }
  // A dry voice's next sample, from white noise `n`.
  dry(v, n) {
    if (v.e < 1e-6 && Math.abs(v.lp) < 1e-7) { v.e = 0; return 0; }
    v.lp += (n * v.e - v.lp) * v.lk; v.e *= v.d;
    v.hs += (v.lp - v.hs) * v.hk;
    return v.lp - v.hs;
  }

  // One sample of a kind of grain: perhaps a new one (chance `p`), as big as chance makes it (most small, a few big); what is ringing dies away.
  grain(v, p, amp) {
    if (p > 0 && this.rnd() < p) { this.tune(v); const u = this.rnd(); v.e += amp * u * u * u * 4; }
    const y = v.c * v.y1 - v.r2 * v.y2 + v.b * (this.rnd() * 2 - 1) * v.e;
    v.e *= v.d; v.y2 = v.y1; v.y1 = y;
    return y;
  }

  // A small knock on one of the notes of a set (a thing that rings), chosen by chance.
  kick(set, amp) { const m = set[(this.rnd() * set.length) | 0]; m.y1 += amp * m.k * (this.rnd() < 0.5 ? -1 : 1); }
}

registerProcessor('truck-ground', GroundProcessor);
