import { brakeSqueal } from './brakeSqueal';
import { SPECS, specOf } from '../sim/specs';
import { boostOf } from '../sim/turbo';
import { hornShare } from '../sim/systems';
import { faultIn, partIn } from '../sim/catalogue';
import * as THREE from 'three';
import { CONFIG } from '../config';
import { loadToolSets, playPiece } from './toolSamples';
import type { TruckState, WorldEvent } from '../sim/world';
import { DIESEL_WORKLET } from './dieselWorklet';
import PIPES_SOURCE from './pipesProcessor.js?raw';
import { EngineBeat } from './engineBeat';
import { EngineVoice } from './engineVoice';
import { ChassisSound } from './chassisSound';
import type { AudioWorld } from './spatial';

/**
 * The truck's sounds, every one driven by the model's state each frame:
 *   the engine     audio/pipesProcessor.js: her firing computed cylinder by cylinder through
 *                  her exhaust pipes (the beat, the bark under load), over
 *                  audio/engineVoice.ts: recordings of real diesels, their speed, mix and
 *                  tone set by the engine's revs, fuel (load), firing and cranking (her whine
 *                  and breath under the pipes, and the starter). If the
 *                  recordings can't be loaded (or CONFIG.audio.engine.synth), the computed
 *                  engine of audio/dieselWorklet.ts stands in;
 *   the winch      a geared whine whose pitch follows the engine (it is engine-driven) and
 *                  the cable's pull;
 *   mud and tyres  a wet hiss, louder with wheelspin on soft ground;
 *   clunks         gear and lever events, the hook going on.
 * The winch and the mud are still computed; step 4 adds the layers (gear whine, rattles,
 * creaks).
 */
/** Which engine sound: the pipes over the recordings; the recordings and the computed beat (as before the pipes); the pipes alone; the old computed stand-in. */
export type EngineSound = 'blend' | 'loops' | 'pipes' | 'synth';

/** The pipes' processor, given to each sound context once. */
const pipesReady = new WeakMap<BaseAudioContext, Promise<void>>();

/** Which recorded set plays each hand tool's event (change set 301). */
const TOOL_SET: Partial<Record<string, string>> = { clink: 'clink', ratchet: 'ratchet', squeal: 'squeal', tink: 'drop', pump: 'pump' };

export class TruckAudio {
  /** The computed pipes (null until made, or in the other modes). */
  private pipes: AudioWorkletNode | null = null;
  private readonly pipesGain: GainNode;
  private readonly mode: EngineSound;

  private readonly panner: PannerNode;
  /** The recorded engine (null until loaded, or if it couldn't be). */
  private voice: EngineVoice | null = null;
  /** Each cylinder's firing, computed, over the recordings (null with the computed engine, which has its own). */
  private beat: EngineBeat | null = null;
  /** The computed engine: the stand-in. */
  private engine: AudioWorkletNode | null = null;
  private readonly engineGain: GainNode;
  private readonly winchGain: GainNode;
  private readonly hornOsc: OscillatorNode;
  private readonly hornGain: GainNode;
  private readonly winchOsc: OscillatorNode;

  constructor(
    private readonly audio: AudioWorld,
    /** Which engine sound (the address's ?sound=; null: by CONFIG.audio.engine). */
    mode: EngineSound | null = null,
    /** How many cylinders her engine has (her beat fires that many in two turns). */
    cylinders = 6,
    /** Her kind (for the size of her engine's voice) and her engine's top speed. */
    kind = 'ranger',
    maxRpm = 2700,
  ) {
    const K = CONFIG.audio.engine.pipes;
    this.mode = mode ?? (CONFIG.audio.engine.synth ? 'synth' : K.on ? 'blend' : 'loops');
    const synth = this.mode === 'synth';
    const piped = this.mode === 'blend' || this.mode === 'pipes';
    const ctx = audio.ctx;
    // (The hand tools' recordings: the spanner, ratchet and bolts are heard through each truck.)
    loadToolSets(ctx);
    this.panner = audio.panner([0, 0, 0], 'engine', 5, CONFIG.audio.range);
    this.engineGain = ctx.createGain();
    this.engineGain.gain.value = 0;
    const body = ctx.createBiquadFilter();
    body.type = 'lowshelf';
    body.frequency.value = 180;
    body.gain.value = 5;
    const top = ctx.createBiquadFilter();
    top.type = 'lowpass';
    top.frequency.value = 4500;
    this.engineGain.connect(body).connect(top).connect(this.panner);
    const synthEngine = () => {
      const url = URL.createObjectURL(new Blob([DIESEL_WORKLET], { type: 'application/javascript' }));
      ctx.audioWorklet
        .addModule(url)
        .then(() => {
          this.engine = new AudioWorkletNode(ctx, 'truck-diesel', { numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [1] });
          this.engine.connect(this.engineGain);
        })
        .catch(() => {});
    };
    // The pipes: one computed voice a truck, straight to her place in the world.
    this.pipesGain = ctx.createGain();
    this.pipesGain.gain.value = K.gain;
    this.pipesGain.connect(this.panner);
    if (piped) {
      let ready = pipesReady.get(ctx);
      if (!ready) {
        ready = ctx.audioWorklet.addModule(URL.createObjectURL(new Blob([PIPES_SOURCE], { type: 'application/javascript' })));
        pipesReady.set(ctx, ready);
      }
      ready
        .then(() => {
          this.pipes = new AudioWorkletNode(ctx, 'truck-pipes', {
            numberOfInputs: 0,
            numberOfOutputs: 1,
            outputChannelCount: [1],
            processorOptions: { cylinders, maxRpm, size: K.size[kind] ?? 1, ...exhaustVoice(kind) },
          });
          this.pipes.connect(this.pipesGain);
        })
        .catch((err) => console.warn('The engine pipes did not load; the recordings carry her alone.', err));
    }
    if (synth) synthEngine();
    else
      EngineVoice.load(ctx, this.panner)
        .then((v) => {
          this.voice = v;
          // (The computed beat is the recordings' own; the pipes fire their own cylinders, and two beats not in step would blur.)
          if (piped) return;
          return EngineBeat.load(ctx, this.panner, cylinders).then((b) => (this.beat = b), () => {});
        })
        .catch((err) => {
          console.warn('Engine recordings not loaded; using the computed engine.', err);
          synthEngine();
        });

    this.winchOsc = ctx.createOscillator();
    this.winchOsc.type = 'sawtooth';
    this.winchOsc.frequency.value = 120;
    const lp = ctx.createBiquadFilter();
    lp.type = 'lowpass';
    lp.frequency.value = 800;
    this.winchGain = ctx.createGain();
    this.winchGain.gain.value = 0;
    this.winchOsc.connect(lp).connect(this.winchGain).connect(this.panner);
    this.winchOsc.start();

    // The horn (CONFIG.horn): an electric horn's buzz, a square wave at the diaphragm's rate,
    // through the trumpet's ring (a band) and a little of its own body (a low shelf of the same
    // buzz), so it is the harsh nasal blare of an old truck's horn, not a pure tone.
    {
      const H = CONFIG.horn;
      this.hornOsc = ctx.createOscillator();
      this.hornOsc.type = 'square';
      this.hornOsc.frequency.value = H.hz;
      const ring = ctx.createBiquadFilter();
      ring.type = 'bandpass';
      ring.frequency.value = H.ring;
      ring.Q.value = 1.6;
      const body = ctx.createBiquadFilter();
      body.type = 'lowpass';
      body.frequency.value = H.hz * 3;
      const bodyGain = ctx.createGain();
      bodyGain.gain.value = 0.5;
      this.hornGain = ctx.createGain();
      this.hornGain.gain.value = 0;
      this.hornOsc.connect(ring).connect(this.hornGain);
      this.hornOsc.connect(body).connect(bodyGain).connect(this.hornGain);
      this.hornGain.connect(this.panner);
      this.hornOsc.start();
    }

    // (Until change set 263 the mud was looped white noise through a band, up to half volume with wheelspin: the owner
    // heard it as over the top. The mud is now audio/groundProcessor.js's: the tread's suck and the slurry it throws.)
    // The noise the smaller noises below are made from.
    const buf = ctx.createBuffer(1, ctx.sampleRate * 2, ctx.sampleRate);
    const d = buf.getChannelData(0);
    for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1;
    const mudOut = audio.panner([0, 0, 0], 'effects', 4, CONFIG.audio.range);
    this.mudPanner = mudOut;
    // What reaches you through the AIR from outside her (tyres, mud, water) goes through her cab's walls when you sit in
    // her with the doors shut: quieter and dull (CONFIG.audio.chassis.cab; set each frame from `inside`).
    mudOut.disconnect();
    this.cabGain = ctx.createGain();
    for (let i = 0; i < 2; i++) {
      const f = ctx.createBiquadFilter();
      f.type = 'lowpass';
      f.frequency.value = 20000;
      f.Q.value = 0.6;
      this.cabWalls.push(f);
    }
    mudOut.connect(this.cabWalls[0]).connect(this.cabWalls[1]).connect(this.cabGain).connect(audio.bus('effects'));
    // The rest of her: the springs' blows, the ground under her tyres, the rattles, the wind (audio/chassisSound.ts).
    // (A heavier truck's notes are lower: by the cube root of her mass against the Ranger's.)
    const heft = (SPECS[kind]?.mass ?? CONFIG.truck.mass) / CONFIG.truck.mass;
    const size = Math.min(1.9, Math.max(0.75, Math.cbrt(heft)));
    this.chassis = new ChassisSound(audio, this.panner, mudOut, size, heft);

    // ---- the smaller noises of a truck, each one answering to the model (computed) ----
    const loop = (): AudioBufferSourceNode => {
      const n = ctx.createBufferSource();
      n.buffer = buf;
      n.loop = true;
      n.loopStart = Math.random();
      n.start(0, Math.random() * 1.5);
      return n;
    };
    const band = (type: BiquadFilterType, hz: number, q: number): BiquadFilterNode => {
      const f = ctx.createBiquadFilter();
      f.type = type;
      f.frequency.value = hz;
      f.Q.value = q;
      return f;
    };
    const gain = (): GainNode => {
      const g = ctx.createGain();
      g.gain.value = 0;
      return g;
    };
    const L0 = CONFIG.audio.layers;
    // Gear whine: the axles and transfer box sing with road speed, louder with the torque through them.
    this.whine = ctx.createOscillator();
    this.whine.type = 'triangle';
    this.whineGain = gain();
    this.whine.connect(band('lowpass', 1400, 0.7)).connect(this.whineGain).connect(this.panner);
    this.whine.start();
    // The fan: a roar that rises with the revs and comes in as she gets hot.
    this.fanFilter = band('bandpass', 400, 0.8);
    this.fanGain = gain();
    loop().connect(this.fanFilter).connect(this.fanGain).connect(this.panner);
    // Cab rattle at a lumpy idle: tin and glass buzzing with each firing stroke.
    this.rattleGain = gain();
    loop().connect(band('highpass', 2600, 0.7)).connect(this.rattleGain).connect(this.panner);
    // Suspension creak: the leaf springs working.
    this.creakGain = gain();
    loop().connect(band('bandpass', 520, 9)).connect(this.creakGain).connect(mudOut);
    // Brake squeal: two notes a little apart (they beat, as two shoes do), through a narrow band.
    this.squealGain = gain();
    const squealBand = band('bandpass', L0.squeal.pitch * 1.5, 2.5);
    for (let i = 0; i < 2; i++) {
      const o = ctx.createOscillator();
      o.type = 'sawtooth';
      o.frequency.value = L0.squeal.pitch;
      o.connect(squealBand);
      o.start();
      this.squeal.push(o);
    }
    squealBand.connect(this.squealGain).connect(this.panner);
    // Water: the wash round her wheels going through a burn, a broad hiss and slosh.
    this.waterFilter = band('bandpass', 900, 0.6);
    this.waterGain = gain();
    loop().connect(this.waterFilter).connect(this.waterGain).connect(mudOut);
    // A dry hinge's squeal: two notes rubbing, through a narrow band; it sticks and slips (sim/hinges.ts).
    this.hingeGain = gain();
    this.hingeBand = band('bandpass', L0.hinge.pitch * 1.4, 4);
    for (let i = 0; i < 2; i++) {
      const o = ctx.createOscillator();
      o.type = 'sawtooth';
      o.frequency.value = L0.hinge.pitch;
      o.connect(this.hingeBand);
      o.start();
      this.hingeNotes.push(o);
    }
    this.hingeBand.connect(this.hingeGain).connect(this.panner);
    // Pouring: a can glugging into a filler.
    this.pourGain = gain();
    loop().connect(band('lowpass', 700, 1.2)).connect(this.pourGain).connect(this.panner);
    // The glass bowl draining from its open tap onto the ground: a thin, bright trickle (change set 232).
    this.trickleGain = gain();
    loop().connect(band('bandpass', 2300, 2.5)).connect(this.trickleGain).connect(this.panner);
    // Cracked injector nuts as she turns: fuel and water blown out of each in spurts, a wet hiss beating with the cylinders.
    this.spurtGain = gain();
    loop().connect(band('bandpass', 1500, 1.4)).connect(this.spurtGain).connect(this.panner);
    // Her old oil running out of the sump (the oil change): a thick, low pour, gurgling.
    this.oilRunGain = gain();
    loop().connect(band('bandpass', 620, 1.6)).connect(this.oilRunGain).connect(this.panner);
  }
  private readonly oilRunGain: GainNode;
  private readonly trickleGain: GainNode;
  private readonly spurtGain: GainNode;
  private readonly hingeNotes: OscillatorNode[] = [];
  private readonly hingeGain: GainNode;
  private readonly hingeBand: BiquadFilterNode;
  private readonly waterFilter: BiquadFilterNode;
  private readonly waterGain: GainNode;
  private readonly squeal: OscillatorNode[] = [];
  private readonly squealGain: GainNode;
  private squealTurn = 0;
  private readonly whine: OscillatorNode;
  private readonly whineGain: GainNode;
  private readonly fanFilter: BiquadFilterNode;
  private readonly fanGain: GainNode;
  private readonly rattleGain: GainNode;
  private readonly creakGain: GainNode;
  private readonly pourGain: GainNode;
  private lastLengths: number[] = [];
  private creak = 0;
  private tick = 0;
  /** A can is being poured (the toolkit says so). */
  pouring = false;
  private readonly mudPanner: PannerNode;
  /** The springs' blows, the tyres' noise and the rest of the truck (audio/chassisSound.ts). */
  readonly chassis: ChassisSound;
  private readonly cabWalls: BiquadFilterNode[] = [];
  private readonly cabGain: GainNode;
  /** How far you hear her from INSIDE her cab (the app says so each frame): 0 outside .. 1 in the seat, looking out of your own eyes. */
  inside = 0;

  /** She has gone (sent away): nothing of her is heard again. */
  silence(): void {
    this.panner.disconnect();
    this.mudPanner.disconnect();
    this.cabGain.disconnect();
    this.pipes?.disconnect();
    this.pipes = null;
    this.chassis.stop();
  }

  /**
   * Each frame. `water`: how much she is going through water (the sum over her wheels of depth
   * x speed, m x m/s) and `plunge` (0..1, a wheel has just run into it fast), from App.markGround.
   */
  update(t: TruckState, pos: THREE.Vector3, water: { swash: number; plunge: number } = { swash: 0, plunge: 0 }, hinge: { level: number; pitch: number } = { level: 0, pitch: 1 }): void {
    const a = this.audio;
    const now = a.now;
    a.place(this.panner, pos);
    a.place(this.mudPanner, pos);
    const e = t.engine;
    const rpm = Math.abs(e.rpm);
    const T = specOf(t);
    // Her cab's walls, to you inside her: shut out less with a door open.
    const C = CONFIG.audio.chassis.cab;
    const shut = Math.min(1, Math.max(0, this.inside)) * (t.doors[0] || t.doors[1] ? 1 - C.door : 1);
    for (const f of this.cabWalls) f.frequency.setTargetAtTime(20000 * Math.pow(C.cut / 20000, shut), now, 0.08);
    this.cabGain.gain.setTargetAtTime(1 + (C.air - 1) * shut, now, 0.08);
    // The springs, tyres and body (a truck on a transporter is carried: nothing of hers rolls).
    if (!t.carried) this.chassis.update(t, shut);
    // With the pipes working, the recordings lie under them (none of them in ?sound=pipes, but the starter).
    const K = CONFIG.audio.engine.pipes;
    const under = this.pipes ? (this.mode === 'pipes' ? 0 : K.loops) : 1;
    this.voice?.update(e, !!this.beat, T.engine.idleRpm, under, this.pipes ? (this.mode === 'pipes' ? 0 : K.roar) : 1, !!this.pipes);
    this.beat?.update(e);
    if (this.pipes) {
      const P = this.pipes.parameters;
      P.get('rpm')?.setTargetAtTime(Number.isFinite(rpm) ? rpm : 0, now, 0.03);
      P.get('load')?.setTargetAtTime(e.running ? e.fuel : 0, now, 0.05);
      // Her turbocharger's whistle and rush, from the model's turbine (sim/turbo.ts): none for an engine without one.
      P.get('boost')?.setTargetAtTime(boostOf(e) * K.turbo, now, 0.05);
      // A cylinder that misses gives (nearly) no blow: the stumble and the hunting are heard.
      P.get('fire')?.setTargetAtTime(e.running ? (e.hit ? 1 : K.miss) : 0, now, 0.012);
    }
    if (this.engine) {
      const P = this.engine.parameters;
      P.get('rpm')?.setTargetAtTime(rpm, now, 0.03);
      P.get('load')?.setTargetAtTime(e.fuel, now, 0.06);
      P.get('firing')?.setValueAtTime(e.running ? 1 : 0, now);
      P.get('crank')?.setValueAtTime(e.cranking ? 1 : 0, now);
    }
    const turning = e.running || e.cranking || rpm > 40;
    this.engineGain.gain.setTargetAtTime(turning && this.engine ? 0.65 + 0.35 * e.fuel : 0, now, 0.05);
    // The winch works only with the engine; it strains (rises, roughens) with the pull.
    const working = e.running && t.winchLever !== 0 && t.winch.hook !== 'home';
    const strain = t.winch.tension / T.winch.pull;
    this.winchGain.gain.setTargetAtTime(working ? 0.05 + 0.06 * strain : 0, now, 0.08);
    this.winchOsc.frequency.setTargetAtTime(70 + rpm * 0.07 - 25 * strain, now, 0.1);
    // The horn: as loud as her batteries let it, its buzz flatter as their volts fall (sim/systems.ts hornShare).
    {
      const H = CONFIG.horn;
      const share = hornShare(T, t);
      this.hornGain.gain.setTargetAtTime(share > 0 ? H.level * (0.35 + 0.65 * share) : 0, now, share > 0 ? 0.012 : 0.03);
      if (share > 0) this.hornOsc.frequency.setTargetAtTime(H.flatHz + (H.hz - H.flatHz) * share, now, 0.02);
    }

    const L = CONFIG.audio.layers;
    const s = t.systems;
    // Gear whine: its pitch is the propeller shaft's speed (road speed through the axle's gears).
    const shaft = (Math.abs(t.speed) / T.wheel.radius / (2 * Math.PI)) * T.gearbox.axle;
    this.whine.frequency.setTargetAtTime(Math.max(30, shaft * L.whine.teeth), now, 0.05);
    this.whineGain.gain.setTargetAtTime(L.whine.gain * Math.min(1, Math.abs(t.speed) / 2) * (0.25 + 0.75 * Math.min(1, Math.abs(e.torque) / 400)), now, 0.1);
    // The fan roar, from `fan.from` deg C up.
    const hot = Math.min(1, Math.max(0, (s.temp - L.fan.from) / (L.fan.full - L.fan.from)));
    this.fanFilter.frequency.setTargetAtTime(250 + rpm * 0.35, now, 0.1);
    this.fanGain.gain.setTargetAtTime(e.running ? L.fan.gain * hot * Math.min(1, rpm / 1600 + 0.3) : 0, now, 0.2);
    // Rattle: only at a slow idle, in time with her firing, worse when she misses.
    const beat = Math.abs(Math.sin((e.firing + e.phase) * Math.PI));
    this.rattleGain.gain.setTargetAtTime(e.running && rpm < 900 ? L.rattle * (0.3 + 0.7 * e.rough + 0.4 * e.fuel) * beat * (1 - rpm / 900) : 0, now, 0.012);
    // Creak: how fast the springs are moving, in a short burst that dies away.
    let work = 0;
    t.wheels.forEach((w, i) => {
      work = Math.max(work, Math.abs(w.length - (this.lastLengths[i] ?? w.length)));
      this.lastLengths[i] = w.length;
    });
    this.creak = Math.max(this.creak * 0.9, Math.min(1, work * 60));
    this.creakGain.gain.setTargetAtTime(this.creak > 0.12 ? L.creak * this.creak : 0, now, 0.03);
    // Brake squeal (audio/brakeSqueal.ts): how loud from the brakes and the wheels; its note wavers once a turn of the wheel.
    const q = brakeSqueal(t);
    this.squealTurn += q.spin / 60;
    const note = L.squeal.pitch * (1 + L.squeal.sharpen * q.effort + L.squeal.waver * Math.sin(this.squealTurn));
    this.squeal[0].frequency.setTargetAtTime(note, now, 0.02);
    this.squeal[1].frequency.setTargetAtTime(note * 1.013, now, 0.02);
    this.squealGain.gain.setTargetAtTime(L.squeal.gain * q.level, now, 0.04);
    // A dry hinge swinging (App: how dry, how fast): its note sticks and slips, a little different each moment.
    const H = L.hinge;
    const slip = 1 + H.flutter * 0.3 * (Math.random() - 0.5);
    const hz = hinge.pitch * slip;
    this.hingeNotes[0].frequency.setTargetAtTime(hz, now, 0.008);
    this.hingeNotes[1].frequency.setTargetAtTime(hz * 1.5 * (1 + 0.02 * Math.random()), now, 0.008);
    this.hingeBand.frequency.setTargetAtTime(hz * 1.4, now, 0.02);
    this.hingeGain.gain.setTargetAtTime(hinge.level > 0.01 ? H.gain * hinge.level * (1 - H.flutter * Math.random()) : 0, now, 0.012);
    // Pouring glugs.
    // The fuel system, worked by hand (change set 232): from the model, so a joined player hears it too.
    {
      const FU = L.fuel;
      const sy = t.systems;
      const bowl = !!t.parts.drain && !!partIn(t, 'fuelFilter') && (faultIn(t, 'fuelFilter', 'water') > 0 || sy.tank > 0);
      this.trickleGain.gain.setTargetAtTime(bowl ? FU.trickle * (0.55 + 0.45 * Math.random()) : 0, now, 0.02);
      // (Each cylinder's spurt as it comes up on compression: rpm / 60 x cylinders / 2 a second.)
      const cracked = (sy.cracked || !!sy.crackedNuts) && rpm > 40 && !t.gone?.includes('engine');
      const beat = (rpm / 60) * (T.engine.cylinders / 2);
      // (The oil change: as loud as the stream is thick, gurgling as it goes.)
      const oilRun = (sy.sumpOpen || sy.filterOff) && sy.oilLevel > 0.005 && !t.gone?.includes('engine');
      this.oilRunGain.gain.setTargetAtTime(oilRun ? FU.oil * (0.4 + 0.6 * Math.min(1, sy.oilLevel)) * (0.6 + 0.4 * Math.sin(now * 11) * Math.sin(now * 4.7)) : 0, now, 0.03);
      this.spurtGain.gain.setTargetAtTime(cracked ? FU.spurt * Math.min(1, rpm / 200) * (0.5 + 0.5 * Math.max(0, Math.sin(now * Math.PI * 2 * beat))) : 0, now, 0.01);
    }
    this.pourGain.gain.setTargetAtTime(this.pouring ? L.pour * (0.6 + 0.4 * Math.sin(now * 19) * Math.sin(now * 7.3)) : 0, now, 0.03);
    // Stopped and hot, the iron ticks as it cools: the hotter, the faster.
    if (!e.running && s.temp > L.tick.from) {
      this.tick -= 1 / 60;
      if (this.tick <= 0) {
        this.tick = (0.25 + Math.random() * 1.2) / Math.min(3, (s.temp - L.tick.from) / 20 + 0.3);
        this.play({ seq: 0, kind: 'tick', mag: 1 });
      }
    }
    // Water round the wheels; the band rises (a brighter hiss) the harder she goes through it.
    const wash = Math.min(1, water.swash * 1.2);
    this.waterGain.gain.setTargetAtTime(L.water.gain * wash * (0.75 + 0.25 * Math.sin(now * 9.1) * Math.sin(now * 3.7)), now, 0.06);
    this.waterFilter.frequency.setTargetAtTime(600 + 900 * wash, now, 0.1);
    if (water.plunge > 0) this.plunge(water.plunge);
  }

  /** A wheel running into water fast: a deep thump and the crash of the spray. */
  private plunge(mag: number): void {
    const ctx = this.audio.ctx;
    const burst = (type: BiquadFilterType, hz: number, level: number, dur: number): void => {
      const src = this.audio.noiseSource(dur);
      const f = ctx.createBiquadFilter();
      f.type = type;
      f.frequency.value = hz;
      const g = ctx.createGain();
      g.gain.setValueAtTime(level, ctx.currentTime);
      g.gain.exponentialRampToValueAtTime(0.001, ctx.currentTime + dur);
      src.connect(f).connect(g).connect(this.mudPanner);
    };
    const P = CONFIG.audio.layers.water.plunge;
    burst('lowpass', 240, P * mag, 0.3);
    burst('bandpass', 1500, P * 0.7 * mag, 0.55);
  }

  /** Which engine sound is playing (for the readout and the tests in the browser). */
  get engineSound(): 'pipes' | 'recorded' | 'computed' | 'none' {
    return this.pipes ? 'pipes' : this.voice ? 'recorded' : this.engine ? 'computed' : 'none';
  }

  /** A one-off sound for something that happened. */
  play(ev: WorldEvent): void {
    const a = this.audio;
    const ctx = a.ctx;
    const thump = (freq: number, gain: number, dur: number) => {
      const src = a.noiseSource(dur);
      const f = ctx.createBiquadFilter();
      f.type = 'lowpass';
      f.frequency.value = freq;
      const g = ctx.createGain();
      g.gain.setValueAtTime(gain, ctx.currentTime);
      g.gain.exponentialRampToValueAtTime(0.001, ctx.currentTime + dur);
      src.connect(f).connect(g).connect(this.panner);
    };
    if (ev.kind === 'gear') {
      if (this.voice) this.voice.gear(ev.mag);
      else thump(900, 0.5 * ev.mag, 0.09);
    }
    else if (ev.kind === 'lever') thump(1400, 0.35, 0.06);
    // A plank breaking: a sharp crack and the thud after it. A shovel's stroke: a dull chop.
    else if (ev.kind === 'crack') {
      thump(2400, 0.9, 0.05);
      thump(260, 0.6, 0.22);
    } else if (ev.kind === 'dig') thump(520, 0.3, 0.14);
    // A knock on her body (sim/damage.ts): sheet steel folding, a deep crump and the tearing
    // rattle over it, as loud and long as she was hit hard.
    else if (ev.kind === 'crunch') {
      const m = Math.min(3, ev.mag);
      thump(170, Math.min(1.2, 0.5 + 0.25 * m), 0.25 + 0.1 * m);
      thump(1400, 0.25 + 0.12 * m, 0.1 + 0.05 * m);
      thump(3200, 0.12 * m, 0.06);
    }
    else if (ev.kind === 'hookOn' || ev.kind === 'hookOff') thump(2600, 0.45 * ev.mag, 0.07);
    else if (ev.kind === 'stall' || ev.kind === 'overheat') thump(220, 0.9, 0.3);
    // The starter's solenoid pulling in and dropping out on flat batteries: a sharp click.
    else if (ev.kind === 'click') {
      thump(3800, CONFIG.audio.engine.click, 0.035);
      thump(700, CONFIG.audio.engine.click * 0.7, 0.05);
    }
    // The solenoid pulling the starter's pinion in: a dull, heavy clunk (all you hear of a starter that will not turn).
    else if (ev.kind === 'clunk') {
      thump(420, CONFIG.audio.engine.click * 1.1, 0.07);
      thump(1500, CONFIG.audio.engine.click * 0.4, 0.03);
    }
    else if (ev.kind === 'winchSlip') thump(1800, 0.4, 0.12);
    // A ratchet's click as a bolt is turned (app/bolting.ts: made here, not by the model): a bright tick and a little body.
    else if (ev.kind === 'ratchet' && this.recordedTool(ev)) return;
    else if (ev.kind === 'ratchet') {
      thump(4600, 0.32 * ev.mag, 0.016);
      thump(1600, 0.16 * ev.mag, 0.03);
    } else if (ev.kind === 'tick') thump(5200, CONFIG.audio.layers.tick.gain * (0.5 + Math.random() * 0.5), 0.012);
    else this.toolSound(ev, thump);
  }

  /**
   * A hand tool's sound from its recording (change set 301; CONFIG.audio.layers.tools.samples, audio/toolSamples.ts):
   * the spanner on the nut, the ratchet's click, a rusty thread giving, a nut dropping free, a stroke of the foot pump.
   * False if it has none (or it has not loaded): the computed sound plays.
   */
  private recordedTool(ev: WorldEvent): boolean {
    const use = TOOL_SET[ev.kind];
    if (!use) return false;
    const S = CONFIG.audio.layers.tools.samples;
    return playPiece(this.audio.ctx, use, this.panner, CONFIG.audio.layers.tools.gain * 2 * Math.min(1.3, ev.mag), Math.min(1, ev.mag), S.most[use] ?? Infinity);
  }

  /**
   * The hand tools' sounds (app/toolkit.ts, app/bolting.ts: made by the hands, not the model),
   * each computed: filtered noise for the knocks and hisses, a decaying tone for the ring of
   * steel. `mag` scales each (a squeal's is how rusty the bolt is).
   */
  private toolSound(ev: WorldEvent, thump: (freq: number, gain: number, dur: number) => void): void {
    if (this.recordedTool(ev)) return;
    const a = this.audio;
    const ctx = a.ctx;
    const G = CONFIG.audio.layers.tools.gain * ev.mag;
    const now = ctx.currentTime;
    /** A tone that dies away: `freq` Hz (gliding to `to`), `gain`, over `dur` s. */
    const tone = (freq: number, gain: number, dur: number, type: OscillatorType = 'sine', to = freq): void => {
      const o = ctx.createOscillator();
      o.type = type;
      o.frequency.setValueAtTime(freq, now);
      if (to !== freq) o.frequency.exponentialRampToValueAtTime(to, now + dur);
      const g = ctx.createGain();
      g.gain.setValueAtTime(0.0001, now);
      g.gain.exponentialRampToValueAtTime(gain, now + 0.004);
      g.gain.exponentialRampToValueAtTime(0.0001, now + dur);
      o.connect(g).connect(this.panner);
      o.start(now);
      o.stop(now + dur + 0.02);
    };
    /** A hiss through a band: `from` Hz sweeping to `to`, rising and falling over `dur` s. */
    const hiss = (from: number, to: number, gain: number, dur: number, q = 2): void => {
      const src = a.noiseSource(dur);
      const f = ctx.createBiquadFilter();
      f.type = 'bandpass';
      f.Q.value = q;
      f.frequency.setValueAtTime(from, now);
      f.frequency.exponentialRampToValueAtTime(to, now + dur);
      const g = ctx.createGain();
      g.gain.setValueAtTime(0.0001, now);
      g.gain.exponentialRampToValueAtTime(gain, now + dur * 0.35);
      g.gain.exponentialRampToValueAtTime(0.0001, now + dur);
      src.connect(f).connect(g).connect(this.panner);
    };
    switch (ev.kind) {
      case 'clink': // the spanner's jaws seating on the flats: a knock and the ring of the steel
        thump(5200, 0.5 * G, 0.02);
        tone(2950, 0.12 * G, 0.12);
        tone(4400, 0.06 * G, 0.07);
        break;
      case 'squeal': // a rusted thread giving: a harsh wavering screech
        tone(1050 + Math.random() * 300, 0.07 * G, 0.32, 'sawtooth', 820 + Math.random() * 200);
        hiss(2600, 1800, 0.12 * G, 0.3, 6);
        break;
      case 'tink': // the bolt coming free and dropping: a light ring
        tone(3500, 0.14 * G, 0.18);
        tone(5200, 0.05 * G, 0.1);
        break;
      case 'squirt': // the oil can's pump: a short wet spit
        hiss(3200, 1900, 0.35 * G, 0.11, 1.5);
        thump(700, 0.15 * G, 0.04);
        break;
      case 'pump':
      case 'wheeze': // a stroke of the foot pump (or the jack's valve letting down): air pushed through the barrel and the valve
        hiss(700, 2100, 0.45 * G, 0.3, 1.2);
        thump(240, 0.25 * G, 0.08);
        break;
      case 'probe': // a probe's point on a terminal, or the chuck snapped on a valve
        thump(6200, 0.4 * G, 0.012);
        thump(1800, 0.2 * G, 0.03);
        break;
      case 'scrub': // a wire brush over rusty steel (run 3): a dry, gritty rasp, high and bright
        hiss(5200 + Math.random() * 1500, 3800, 0.22 * G, 0.16, 0.9);
        thump(1600, 0.06 * G, 0.02);
        break;
      case 'spray': // a spray can of primer or paint (run 3): a steady soft hiss
        hiss(4200, 3600, 0.18 * G, 0.22, 0.7);
        break;
      case 'prime': // a stroke of the priming lever: the diaphragm's dull thunk, and the pump drawing in
        thump(160, 0.5 * G, 0.07);
        thump(900, 0.12 * G, 0.03);
        hiss(500, 300, 0.08 * G, 0.18, 1.5);
        break;
      case 'spit': {
        // What comes out of the open bleed screw on that stroke (ev.mag: 0 air .. 1 solid fuel, the
        // model's): a dry puff of air; froth, a run of small wet pops; solid fuel, a steady wet squirt.
        const B = CONFIG.audio.layers.tools.gain;
        const flow = Math.min(1, ev.mag);
        if (flow < 0.05) hiss(1800, 900, 0.12 * B, 0.12, 1);
        else if (flow < 0.8) {
          for (let k = 0; k < 3 + Math.round(4 * flow); k++) {
            const at = now + k * (0.03 + Math.random() * 0.04);
            const src = a.noiseSource(at - now + 0.04);
            const f = ctx.createBiquadFilter();
            f.type = 'bandpass';
            f.Q.value = 6;
            f.frequency.value = 1400 + Math.random() * 1800;
            const g = ctx.createGain();
            g.gain.setValueAtTime(0.0001, now);
            g.gain.setValueAtTime(0.0001, at);
            g.gain.exponentialRampToValueAtTime(0.3 * B, at + 0.004);
            g.gain.exponentialRampToValueAtTime(0.0001, at + 0.035);
            src.connect(f).connect(g).connect(this.panner);
          }
        } else hiss(2600, 1700, 0.28 * B, 0.3, 1.2);
        break;
      }
      case 'take': // a tool taken out of the backpack or put away: a soft knock of steel in canvas
        thump(900, 0.3 * G, 0.07);
        tone(1900, 0.03 * G, 0.06);
        break;
    }
  }
}

/**
 * Her exhaust as the pipes' processor takes it (CONFIG.audio.engine.pipes.exhaust: her drawn
 * pipe). Lengths in step with the Ranger's (`ref`), whose voice is kept as it was: her stack
 * rings at `pipe` x her size, her manifold at 0.31 of that.
 */
export function exhaustVoice(kind: string): { pipe: number; manifold: number; reflect: number; damp: number; muffle: number; chuff: number; bankLag: number; clatter: number } {
  const K = CONFIG.audio.engine.pipes;
  const ref = K.exhaust[K.ref];
  const x = K.exhaust[kind] ?? ref;
  const stack = K.pipe * (K.size[K.ref] ?? 1);
  // A pipe's own length against the Ranger's: the stack by the whole run, the manifold by the run down to the silencer.
  const pipe = stack * (x.run / ref.run);
  const manifold = stack * 0.31 * (x.down / ref.down);
  // A narrower pipe loses more at its walls: its reflections weaker and duller.
  const narrow = x.bore / ref.bore;
  const reflect = 0.62 * Math.pow(narrow, 0.3);
  const damp = Math.min(0.75, 0.42 + 0.3 * (1 - narrow));
  // The silencer's cut-off against the Ranger's: a smaller box passes more; a tailpipe under her body passes less.
  const vol = (r: number, l: number): number => Math.PI * r * r * l;
  const tail = x.outlet === 'tail';
  const muffle = Math.pow(vol(ref.silencer[0], ref.silencer[1]) / vol(x.silencer[0], x.silencer[1]), 0.2) * (tail ? 0.8 : 1);
  return { pipe, manifold, reflect, damp, muffle, chuff: tail ? 0.6 : 1, bankLag: x.banks / 343, clatter: x.clatter };
}
