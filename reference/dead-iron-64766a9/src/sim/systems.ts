import { airLimit, boostOf } from './turbo';
import { specOf, type VehicleSpec } from './specs';
import { clamp } from '../core/math';
import { CONFIG } from '../config';
import { faultIn, ownWear, partIn, setFault } from './catalogue';
import { boltsOut } from './parts';
import { isPetrol, tooRich } from './ignition';
import type { Condition, SystemsState, TruckState } from './world';

/**
 * What the engine needs to run: the batteries, the fuel on its way to the injection pump,
 * the stop lever, oil and cooling. The engine (sim/engine.ts) asks this file whether the
 * starter has power and whether fuel is arriving, and tells it how hard she is working.
 *
 * A fault is only a starting state (`newSystems`). Nothing here knows which fault was set:
 * the click, the groan, the dead crank with no smoke, the hunting and the overheating are
 * all just what these few quantities do.
 */

export function newSystems(T: VehicleSpec, condition: Condition): SystemsState {
  const { electrics: EL, fuelSystem: F, cooling: K, oil: O } = T;
  void EL, void F, void K, void O;
  const s: SystemsState = {
    charge: 1,
    health: 1,
    boost: false,
    volts: EL.restVolts[1],
    tank: F.start,
    primed: 1,
    fuelSender: null,
    bleedOpen: false,
    bleedStrokes: 0,
    bleedFlow: 0,
    stopLever: 0,
    stopSeized: false,
    stopOiled: false,
    stopFree: 0,
    oilLevel: 0.9,
    oilPressure: 0,
    coolant: 1,
    temp: K.ambient,
  };
  if (condition === 'healthy') return s;
  // The recovery jobs' trucks were working until they got where they are: in good order, cold,
  // stopped by the knob. One that went over on her side has let air into her fuel line (the
  // spanner and the primer, from the backpack) and lost some oil out of her breather.
  // (Their faults, the rolled one's air in her line among them, are sim/faults.ts's.)
  if (condition === 'stuck' || condition === 'rolled') {
    s.stopLever = 1;
    if (condition === 'rolled') s.oilLevel = 0.7;
    s.oilAge = s.filterAge = CONFIG.oilChange.age.start[condition];
    return s;
  }
  // She has stood for years: low on coolant and oil, and stopped the way a diesel is, by
  // pulling the stop (so the lever on the pump is over at stop).
  s.coolant = K.start;
  s.oilLevel = O.start;
  s.oilAge = s.filterAge = CONFIG.oilChange.age.start.other;
  s.stopLever = 1;
  s.fuelSender = F.stuckSender;
  // (The faults themselves, flat batteries, a dry tank, air in the line, a seized stop lever
  // and the rest, are dealt by sim/faults.ts after this. Here only what the bodges and the
  // situations leave besides.)
  // Jump-started and left running on batteries that are still dead.
  if (condition === 'jumped') {
    s.health = EL.flat.health;
    s.charge = EL.flat.health * 0.5;
  }
  // Abandoned out on the hill (the second truck, to be found): her faults are a seized stop
  // lever (the oil can) and her fuel line drained back full of air (the spanner on the bleed
  // screw, and the primer), both mendable from your backpack. Besides: diesel in the tank, and
  // her batteries, left disconnected, have kept their charge.
  if (condition === 'abandoned') {
    s.tank = F.abandonedTank;
    s.charge = 0.8;
  }
  if (condition === 'rushed') s.primed = 0.74;
  if (condition === 'jumped') s.stopLever = 0;
  s.volts = restVolts(T, s);
  return s;
}

// ---- electrical ---------------------------------------------------------------------------

/** The charge the starter sees: the batteries', or a full one's with a booster pack across them. */
const supply = (s: SystemsState): number => (s.boost ? 1 : clamp(s.charge, 0.01, 1));

/**
 * THE HORN (owner, 22 Nov 2026): an old electric horn, a vibrating diaphragm on the battery
 * through the master switch. How strongly it sounds, 0..1, from the volts at her terminals as a
 * share of a full battery's: nothing with the master off or the push let go, a weak bleat on
 * flat batteries (the horn's buzz also drops in pitch as the volts fall: audio/truckAudio.ts).
 * `CONFIG.horn.dead`: the share of full volts below which it will not sound at all.
 */
export function hornShare(T: VehicleSpec, t: { horn?: boolean; master: boolean; systems: SystemsState }): number {
  if (!t.horn || !t.master) return 0;
  const full = T.electrics.restVolts[1];
  const dead = CONFIG.horn.dead;
  return clamp((t.systems.volts / full - dead) / (1 - dead), 0, 1);
}

/** Volts at the terminals with nothing drawn. */
export function restVolts(T: VehicleSpec, s: SystemsState): number {
  const EL = T.electrics;
  return EL.restVolts[0] + (EL.restVolts[1] - EL.restVolts[0]) * supply(s);
}

/** The batteries' internal resistance, as a fraction of the starter motor's own. */
const internal = (T: VehicleSpec, s: SystemsState): number => T.electrics.internal / Math.pow(supply(s), T.electrics.internalPower);

/**
 * The starter motor as the model sees it: the part in her `starter` slot (sim/catalogue.ts).
 * `weak`: its brushes' wear (0..1); `seized`: its armature will not turn; `loose`: put on
 * with its bolts not yet in (sim/parts.ts), so not held to the flywheel's housing: it spins
 * free and its pinion turns nothing.
 */
export interface StarterPart {
  weak: number;
  seized: boolean;
  loose: boolean;
}
export const SOUND_STARTER: StarterPart = { weak: 0, seized: false, loose: false };

/** Her starter motor, or null if there is none in its slot. */
export function starterOf(t: TruckState): StarterPart | null {
  const p = partIn(t, 'starter');
  return p ? { weak: clamp(p.faults.weak ?? 0, 0, 1), seized: (p.faults.seized ?? 0) > 0.5, loose: boltsOut(t, 'starter') !== 0 } : null;
}

/**
 * The starter motor `st` on these batteries, turning at `rpm` (a series motor on a real supply):
 *   torque   at the crank (N m). At a standstill it is the motor's stall torque, cut down by
 *            the volts the batteries can hold up; it falls to nothing at the free speed,
 *            where the motor's own back-voltage equals the supply;
 *   volts    at the terminals while it draws: what is left after the batteries' own
 *            resistance has taken its share. Flat batteries sag far below their rest volts;
 *   current  as a fraction of a healthy stall current (for the drain).
 * Its faults: worn brushes (`weak`) are resistance in its circuit, as much as `worn` times the
 * motor's own: it draws less, so the volts hardly dip and it pulls weakly. A seized armature
 * does not turn whatever turns the crank: it draws its stall current (the volts sag and hold,
 * as they do for a moment at every start) and gives the crank nothing.
 * (Through her own ring gear: the torque and free speed are her kind's, `engine.starter`.)
 */
export function starterOn(T: VehicleSpec, s: SystemsState, rpm: number, st: StarterPart = SOUND_STARTER): { torque: number; volts: number; current: number } {
  const EL = T.electrics;
  const v0 = restVolts(T, s);
  const full = EL.restVolts[1];
  const rb = internal(T, s);
  const rw = CONFIG.catalogue.starter.worn * st.weak;
  const free = T.engine.starter.freeRpm * (v0 / full);
  const slip = st.seized ? 1 : st.loose ? 0.05 : clamp(1 - Math.max(0, rpm) / free, 0, 1);
  const current = ((v0 / full) * slip * (1 + EL.internal)) / (1 + rb + rw);
  return { torque: st.seized || st.loose ? 0 : T.engine.starter.torque * current, volts: v0 * (1 - (rb / (1 + rb + rw)) * slip), current };
}

// ---- fuel -----------------------------------------------------------------------------------

/** Fuel is reaching the injectors: the stop lever is at run and the line isn't mostly air. (A petrol engine has no stop lever: fuel in her carburettor's bowl.) */
export function fuelArrives(T: VehicleSpec, s: SystemsState): boolean {
  const F = T.fuelSystem;
  return (isPetrol(T) || s.stopLever < 0.5) && s.primed >= F.fireAt;
}

/**
 * How much water is reaching the pump from the filter's bowl (its fault `water`): 0 while it lies
 * below the outlet (`fuelSystem.water.reach`), rising to 1 at `drowned`, where it is all she gets.
 */
export function waterInFuel(t: TruckState): number {
  const W = specOf(t).fuelSystem.water;
  return clamp((faultIn(t, 'fuelFilter', 'water') - W.reach) / (W.drowned - W.reach), 0, 1);
}

/** How much of the line is air that matters: 0 once it is as good as bled. */
export function airInLine(T: VehicleSpec, s: SystemsState): number {
  const F = T.fuelSystem;
  // (A petrol engine's carburettor bowl, part full, is just a bowl part full: no air reaches her jets.)
  if (isPetrol(T)) return 0;
  return s.primed >= F.solidAt ? 0 : 1 - s.primed;
}

/**
 * One stroke of the hand primer on the lift pump (`amount`: how much of a full stroke).
 * Bleed screw open: fuel from the tank pushes the air out at the screw, and what comes out
 * there (`bleedFlow`) goes from air, through spitting froth, to solid fuel. Screw shut: the
 * air has nowhere to go and the primer goes hard after a few strokes. Tank empty: nothing.
 */
export function primerStroke(T: VehicleSpec, s: SystemsState, amount: number): void {
  const { electrics: EL, fuelSystem: F, cooling: K, oil: O } = T;
  void EL, void F, void K, void O;
  const moved = Math.min(s.tank, F.stroke * clamp(amount, 0, 1));
  if (s.bleedOpen) s.bleedStrokes++;
  if (moved <= 0) {
    if (s.bleedOpen) s.bleedFlow = 0;
    return;
  }
  if (s.bleedOpen) {
    s.primed = Math.min(1, s.primed + moved / F.line);
    s.tank -= moved;
    s.bleedFlow = s.primed;
  } else if (s.primed < F.shutLimit) {
    const gain = Math.min(F.shutLimit - s.primed, (moved / F.line) * 0.3);
    s.primed += gain;
    s.tank -= gain * F.line;
  }
}

/** Working the seized stop lever by hand (`amount`: of a full push or pull). It only gives with penetrating oil on it. */
export function workStopLever(T: VehicleSpec, s: SystemsState, amount: number): void {
  const { electrics: EL, fuelSystem: F, cooling: K, oil: O } = T;
  void EL, void F, void K, void O;
  if (!s.stopSeized) return;
  s.stopFree = Math.min(1, s.stopFree + Math.abs(amount) * (s.stopOiled ? F.stopWork.oiled : F.stopWork.dry));
  if (s.stopFree >= 1) s.stopSeized = false;
}

// ---- each step ------------------------------------------------------------------------------

/**
 * One step of everything but the crank. `shaftPower`: what the engine is putting out at the
 * flywheel now (W). `starterCurrent`: the starter's draw (fraction of stall), 0 when it is out.
 */
export function stepSystems(t: TruckState, dt: number, shaftPower: number, starterCurrent: number, starterVolts: number | null): void {
  const T = specOf(t);
  const { electrics: EL, fuelSystem: F, cooling: K, oil: O } = T;
  void EL, void F, void K, void O;
  const s = t.systems;
  const e = t.engine;
  const rpm = Math.abs(e.rpm);
  // CENTRAL TYRE INFLATION (a big truck's: T.ctis), as the AIR lever is set. Air out through
  // the wheels' valves, whether she runs or not, down to the system's floor; air in from the
  // engine's compressor, as fast as the revs drive it, up to road pressure.
  const C = T.ctis;
  if (C && t.ctis) {
    for (const w of t.wheels) {
      if (t.ctis < 0 && w.pressure > C.floor) w.pressure = Math.max(C.floor, w.pressure - C.deflate * dt);
      else if (t.ctis > 0 && e.running) w.pressure = Math.min(1, w.pressure + C.inflate * clamp(rpm / C.ratedRpm, 0, 1) * dt);
    }
  }

  // The stop lever follows the cab's knob through its cable, unless it is seized.
  if (!s.stopSeized) s.stopLever += clamp((t.stop ? 1 : 0) - s.stopLever, -dt * 6, dt * 6);

  // Batteries: the starter drains them; the dynamo charges them once she is running fast
  // enough, but only up to what a worn pair can still hold.
  s.charge = Math.max(0, s.charge - starterCurrent * EL.crankDrain * dt);
  const charging = e.running && rpm > EL.chargeRpm;
  if (charging) s.charge = Math.min(s.health, s.charge + EL.chargeRate * dt);
  s.volts = charging ? EL.chargeVolts : (starterVolts ?? restVolts(T, s));

  // Fuel burnt: by the work done, plus a little just to turn over. From the tank; with the
  // tank dry, from the line, which then fills with air and she dies.
  if (e.running) {
    const burn = (((shaftPower / 1000) * F.bsfc) / 0.84 / 3600 + ((F.idleBurn / 3600) * rpm) / T.engine.idleRpm) * dt;
    if (s.tank > 0) s.tank = Math.max(0, s.tank - burn);
    else s.primed = Math.max(0, s.primed - burn / F.line);
  }
  // Tank dry and the engine turning: the lift pump is pumping air into the line.
  if (s.tank <= 0 && rpm > 40) s.primed = Math.max(0, s.primed - F.dryDraw * dt);
  // A petrol engine's mechanical pump fills her carburettor's bowl as she turns (no bleeding a
  // petrol engine: crank, or work the pump's hand primer).
  else if (isPetrol(T) && s.tank > 0 && rpm > 40 && s.primed < 1) {
    // (A gummed carburettor's jets let it fill only slowly: run 3, S3.)
    const gum = faultIn(t, 'carburettor', 'gummed');
    const fill = Math.min(1 - s.primed, T.engine.ignition.carb.refill * (1 - gum * (1 - T.engine.ignition.carb.gumFill)) * (rpm / 150) * dt);
    s.primed += fill;
    s.tank = Math.max(0, s.tank - fill * F.line);
  }
  if (e.running) {
    if (s.bleedOpen) s.primed = Math.max(0, s.primed - dt * 0.15); // drawing air in at the open screw
    else if (s.primed >= F.solidAt && s.tank > 0) s.primed = Math.min(1, s.primed + F.selfPurge * dt);
  }
  // The DRAIN TAP under the filter's glass bowl, open: what is in the bowl runs out, the water
  // (it lies at the bottom) first, then fuel from the tank; and air comes into the line at the
  // filter all the while (CONFIG fuelSystem.water). With no filter on her there is no bowl.
  if (t.parts.drain && partIn(t, 'fuelFilter')) {
    const W = F.water;
    const water = faultIn(t, 'fuelFilter', 'water');
    if (water > 0) setFault(t, 'fuelFilter', 'water', Math.max(0, water - W.drain * dt));
    else s.tank = Math.max(0, s.tank - W.drainFuel * dt);
    s.primed = Math.max(0, s.primed - W.drainAir * dt);
  }

  // Starting spray in the intake blows away on its own (what she draws in is the engine's: sim/engine.ts).
  if (s.ether) s.ether = Math.max(0, s.ether - T.engine.ether.evaporate * dt);
  // A worn engine burns oil that gets past her rings, more the faster she turns.
  const worn = faultIn(t, 'engine', 'compression');
  if (worn > 0 && e.running) s.oilLevel = Math.max(0, s.oilLevel - worn * T.engine.worn.oilUse * (rpm / T.engine.idleRpm) * dt);

  // Oil pressure: the pump is driven by the engine.
  let bar = Math.min(O.reliefBar, (rpm / T.engine.idleRpm) * O.barAtIdle);
  bar *= clamp(s.oilLevel / O.lowLevel, 0, 1);
  bar *= 1 - O.hotThin * clamp((s.temp - 90) / 30, 0, 1);
  // Worn oil and a clogged filter thin it; with the filter off the pump pushes it out there (sim/oilChange.ts).
  const OC = CONFIG.oilChange.age;
  bar *= clamp(1 - OC.sludge * (s.oilAge ?? 0) ** 2 - OC.clog * (s.filterAge ?? 0) ** 2, 0, 1);
  if (s.filterOff) bar *= 0.1;
  s.oilPressure += (bar - s.oilPressure) * Math.min(1, dt / O.buildTime);
  // AN OIL LEAK (the engine's fault `leak`, a failed sump plug washer): the level falls, faster running.
  const oilLeak = t.gone?.includes('engine') ? 0 : faultIn(t, 'engine', 'leak');
  if (oilLeak > 0 && s.oilLevel > 0) s.oilLevel = Math.max(0, s.oilLevel - oilLeak * (O.leak.standing + (e.running ? (O.leak.running - O.leak.standing) * clamp(rpm / T.engine.idleRpm, 0.5, 2) : 0)) * dt);
  // OIL STARVATION: running with her oil pressure far down, metal on metal: she heats, her bearings
  // scuff, and scuffed through she seizes (sim/engine.ts). How starved: how far under the line.
  const starved = e.running ? clamp(1 - s.oilPressure / (O.barAtIdle * O.starveBelow), 0, 1) : 0;
  if (starved > 0 && !t.gone?.includes('engine')) setFault(t, 'engine', 'scuff', Math.min(1, faultIn(t, 'engine', 'scuff') + starved * O.scuffRate * clamp(rpm / T.engine.idleRpm, 0.3, 3) * dt));

  // COOLING (change set 260): heat into her water from the work, out through her radiator once
  // the thermostat opens. Her radiator is sized for HER engine (`coolingOf`): sound, it carries
  // her full power all day at the revs she was built to work at. What makes her run hot is what
  // makes a real engine run hot: too little water, a clogged core, a worn or dry engine, oil
  // that is low or old, and labouring (full throttle at low revs: more of the fire's heat into
  // the walls, the fan and the pump turning slowly). Nothing here is a rule about hills.
  const KC = coolingOf(T);
  const ra = clamp(rpm / KC.ratedRpm, 0, 1.3);
  // Her own friction (with scuffed bearings' too), and the oil's age thickening it: all heat.
  const sludge = 1 + K.oldOilFriction * Math.max(s.oilAge ?? 0, s.filterAge ?? 0);
  const frictionPower = (T.engine.friction + T.engine.frictionPerRpm * rpm) * (1 + O.scuffFriction * faultIn(t, 'engine', 'scuff')) * sludge * (rpm * Math.PI / 30);
  // Labouring: the slower she turns under fuel, the longer each fire sits against the walls.
  const labour = Math.min(K.labour.most, Math.pow(1 / Math.max(ra, 0.2), K.labour.power));
  // A worn engine (its compression gone: gas blown past her rings) and a worn one generally put more into her water.
  const wearHeat = Math.max(worn, (t.fit?.engine?.wear ?? ownWear(t)) * K.wornShare);
  // Her oil carries part of the heat to her sump; with less of it, more goes into the water.
  const oilShort = K.oilShare * clamp(1 - s.oilLevel, 0, 1);
  const heatIn = e.running
    ? (K.shaftToCoolant * Math.max(0, shaftPower) * labour + K.frictionToCoolant * frictionPower) * (1 + K.worn * wearHeat + oilShort) + (KC.idleHeat * rpm) / T.engine.idleRpm + (O.starveHeat * KC.scale * starved * rpm) / T.engine.idleRpm
    : 0;
  const open = clamp((s.temp - K.thermostat[0]) / (K.thermostat[1] - K.thermostat[0]), 0, 1);
  // Air through her core: the engine's fan (with her revs) and the road's (with her speed), together.
  const ram = Math.abs(t.speed) / K.air.ramFull;
  const air = Math.pow(Math.sqrt(ra * ra + ram * ram), K.air.power);
  // A radiator as old as she is has scale in its tubes and muck in its fins (its wear).
  const core = 1 - K.clogged * (t.fit?.radiator?.wear ?? ownWear(t));
  const ua = e.running ? KC.ua * air * core * open * Math.pow(clamp(s.coolant, 0, 1), K.levelPower) + KC.stoppedUa * 0.5 : KC.stoppedUa;
  s.temp += ((heatIn - ua * (s.temp - K.ambient)) / KC.capacity) * K.speedUp * dt;
  if (s.temp > K.boilAt) s.coolant = Math.max(0, s.coolant - ((K.boilOff * (s.temp - K.boilAt)) / 10) * dt);
  // A LEAKING RADIATOR (its fault `leak`): it weeps standing cold, and runs once the water is
  // hot and under pressure, from the thermostat opening to the boil.
  const leak = faultIn(t, 'radiator', 'leak');
  if (leak > 0 && s.coolant > 0) {
    const hot = e.running ? clamp((s.temp - K.thermostat[0]) / (K.boilAt - K.thermostat[0]), 0, 1) : 0;
    s.coolant = Math.max(0, s.coolant - leak * (K.leak.cold + (K.leak.hot - K.leak.cold) * hot) * dt);
  }
}

/** A kind's cooling, worked out from her own engine (change set 260): see `CONFIG.truck.cooling.design`. */
export interface Cooling {
  /** Her rated revs (where she makes her most power at full fuel) and that power (W). */
  ratedRpm: number;
  ratedPower: number;
  /** Her power over the Ranger's (`design.refKw`): what scales her water, her idle heat, her starving. */
  scale: number;
  /** What her radiator sheds per degree over the air (W/K) with her fan at her rated revs, standing, the thermostat wide. */
  ua: number;
  /** Shed per degree standing stopped (W/K); heat to warm her one degree (J/K); heat at tick-over, rising with the revs (W). */
  stoppedUa: number;
  capacity: number;
  idleHeat: number;
}
const COOLING = new WeakMap<VehicleSpec, Cooling>();

/**
 * HER RADIATOR SIZED FOR HER ENGINE (change set 260; owner, 25 Nov 2026: a new Drover boiled
 * climbing a long hill fast and unladen). Until then every kind but the tank had the Ranger's
 * old radiator, good for some 90 kW: the Drover makes 215. A maker sizes a truck's cooling for
 * her own engine, so it carries her full power in high summer (`design.ambient`) at her rated
 * revs standing still with the coolant at `design.temp`. On a Scottish day that leaves her a
 * margin: worked flat out at her rated revs she holds her thermostat. What eats the margin is
 * all real: low water, a clogged core, wear, oil, and labouring at low revs.
 */
export function coolingOf(T: VehicleSpec): Cooling {
  let c = COOLING.get(T);
  if (c) return c;
  const K = T.cooling;
  const E = T.engine;
  const D = K.design;
  // Her rated point: the most power along her full-fuel curve, up to her governed revs.
  let ratedPower = 0;
  let ratedRpm = E.maxRpm;
  for (let rpm = E.idleRpm; rpm <= E.maxRpm; rpm += 10) {
    const p = curveAt(E.torqueCurve, rpm) * rpm * (Math.PI / 30);
    if (p > ratedPower) {
      ratedPower = p;
      ratedRpm = rpm;
    }
  }
  const scale = ratedPower / (D.refKw * 1000);
  const idleHeat = K.idleHeat * scale;
  // The heat she puts into her water there, flat out and sound (labouring 1, as the step works it).
  const friction = (E.friction + E.frictionPerRpm * ratedRpm) * ratedRpm * (Math.PI / 30);
  const heat = K.shaftToCoolant * ratedPower + K.frictionToCoolant * friction + (idleHeat * ratedRpm) / E.idleRpm;
  c = { ratedRpm, ratedPower, scale, ua: heat / (D.temp - D.ambient), stoppedUa: K.stoppedUa * scale, capacity: K.capacity * scale, idleHeat };
  COOLING.set(T, c);
  return c;
}

function curveAt(c: readonly (readonly number[])[], rpm: number): number {
  if (rpm <= c[0][0]) return c[0][1];
  for (let i = 1; i < c.length; i++) if (rpm <= c[i][0]) return c[i - 1][1] + ((c[i][1] - c[i - 1][1]) * (rpm - c[i - 1][0])) / (c[i][0] - c[i - 1][0]);
  return c[c.length - 1][1];
}

/** The share of her power she still has at this temperature (1 until she is far too hot). */
export function heatDerate(T: VehicleSpec, s: SystemsState): number {
  const { electrics: EL, fuelSystem: F, cooling: K, oil: O } = T;
  void EL, void F, void K, void O;
  return 1 - (1 - K.derateTo) * clamp((s.temp - K.derate[0]) / (K.derate[1] - K.derate[0]), 0, 1);
}

// ---- what shows -----------------------------------------------------------------------------

/**
 * Smoke at the stack, from what is going into the cylinders (the spec's rule: it follows
 * fuel delivery). Each 0..1.
 *   white  unburnt fuel as mist: cranking with fuel arriving but not yet firing; the cold
 *          cylinders that miss in the first seconds after she catches; air-slug misfires.
 *   black  more fuel than she has air to burn: the rack wide open and the revs pulled down.
 * No fuel injected (stop lever at stop, air in the line, tank dry): no smoke at all, however
 * well she cranks. That is how the two cranks-but-won't-fire faults look from the cab.
 */
export function exhaustSmoke(t: TruckState): { white: number; black: number } {
  const T = specOf(t);
  const { electrics: EL, fuelSystem: F, cooling: K, oil: O } = T;
  void EL, void F, void K, void O;
  const e = t.engine;
  const rpm = Math.abs(e.rpm);
  // (Cranking, a petrol engine's unlit mixture is a faint haze, not a diesel's white cloud.)
  if (!e.running) return { white: e.injecting ? clamp(rpm / 140, 0.25, 0.9) * (isPetrol(T) ? 0.2 : 1) : 0, black: 0 };
  // (A worn engine smokes grey, oil burnt past her rings: some of each.)
  const worn = faultIn(t, 'engine', 'compression') * T.engine.worn.smoke * (0.4 + e.fuel);
  // AN OLD ENGINE (`oldSmoke`), by how worn the engine in her now is (0 at `clean` or better .. 1
  // worn right out): a rebuilt one burns clean; these are old trucks, and most do not.
  const S = T.engine.oldSmoke;
  const old = clamp(((partIn(t, 'engine')?.wear ?? 0) - S.clean) / (1 - S.clean), 0, 1);
  // Oil past her rings and valve guides, and injectors that dribble: a steady grey-blue haze,
  // thickest idling and on the overrun (little fuel, the oil still coming), more with the revs.
  const haze = old * S.haze * (0.55 + 0.45 * (1 - e.fuel)) * (0.7 + 0.3 * clamp(rpm / T.engine.maxRpm, 0, 1));
  // The rack opened: for a moment more fuel than her worn injectors and tired pump can make burn.
  const puff = old * S.puff * (isPetrol(T) ? S.petrol : 1) * clamp((e.fuel - (e.settled ?? e.fuel)) / S.step, 0, 1);
  // How much of a diesel's fuel smoke she makes at all: a petrol engine's mixture is metered, so
  // cold, floored or opened up she shows only `petrol` of it (her oil haze is the same oil).
  const kind = isPetrol(T) ? S.petrol : 1;
  // Cold, in her first seconds: unburnt fuel as white mist. An engine in good order makes only
  // `coldSound` of an old one's (good compression and clean injectors light it sooner).
  const cold = (1 - e.warm) * 0.9 * (S.coldSound + (1 - S.coldSound) * old) * kind;
  const white = clamp(cold + e.rough * 0.6 + worn + haze, 0, 1);
  const lug = clamp(1.25 - rpm / 1400, 0.35, 1);
  // Fuel beyond what the air can burn (a turbocharger still catching up: sim/turbo.ts) goes out unburnt.
  const unburnt = Math.max(0, e.fuel - airLimit(T, rpm, boostOf(e)));
  // (Worn, she starts to smoke black at less than full fuel: `early` of the rack sooner at her worst;
  // an engine in good order makes only `sound` of the black at full fuel.)
  const from = 0.8 - S.early * old;
  // (A petrol engine with her choke left out when warm: too rich, black.)
  const black = Math.max(clamp((e.fuel - from) / 0.2, 0, 1) * lug * (S.sound + (1 - S.sound) * old) * kind, clamp(unburnt / 0.3, 0, 1), worn * 0.6, haze * 0.15, puff, tooRich(t) ? T.engine.ignition.choke.richSmoke : 0);
  return { white, black };
}

/**
 * How big her exhaust is beside the Ranger's (the drawing's puffs are this much wider): the gas
 * she pumps goes with her engine's size, taken here from her best torque. A Scout's little four
 * makes a thin trail; the tank's eighteen litres a column.
 */
export function exhaustSize(T: VehicleSpec): number {
  const best = (c: readonly (readonly number[])[]) => Math.max(...c.map((p) => p[1]));
  const [least, most] = T.engine.oldSmoke.size;
  return clamp(Math.sqrt(best(T.engine.torqueCurve) / best(CONFIG.truck.engine.torqueCurve)), least, most);
}
