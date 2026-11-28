import { specOf, type VehicleSpec } from './specs';
import { faultIn, setFault } from './catalogue';
import { chokeWanted, cylinderSparks, isPetrol, sparkShare, tooRich } from './ignition';
import { clamp } from '../core/math';
import { airInLine, fuelArrives, heatDerate, starterOf, starterOn, stepSystems, waterInFuel } from './systems';
import { airLimit, boostOf, stepTurbo } from './turbo';
import type { EngineState, TruckState } from './world';

/**
 * The engine: a diesel with a mechanical governor and a flywheel, each kind her own
 * (CONFIG.truck.engine and CONFIG.vehicles: her torque curve, her friction, a turbocharger
 * or none: sim/turbo.ts). It is a small simulation, not a script: what it does comes from
 * its state and from what it is given to run on (sim/systems.ts: the batteries behind the
 * starter, the fuel reaching the injection pump, the stop lever, cooling).
 *
 * Each step this file works out the torques on the crank; the driveline solver
 * (sim/driveline.ts) then moves the crank and the wheels together.
 */
const RPM = 30 / Math.PI;

/** A stopped engine. `warm`: 1 for one that is run in, 0 for one starting from cold. */
export function newEngine(warm = 1): EngineState {
  return { rpm: 0, running: false, cranking: false, catching: 0, fuel: 0, clutch: 1, locked: true, torque: 0, injecting: false, warm, phase: 0, firing: 0, hit: true, rough: 0, seized: false, solenoidWait: 0, turbo: 0 };
}

/** A repeatable "random" number 0..1 for the nth of something (the state stays plain numbers). */
function chance(n: number): number {
  const x = Math.sin(n * 12.9898 + 78.233) * 43758.5453;
  return x - Math.floor(x);
}

/** A slowly wandering 0..1, changing over about `span` counts of n. */
function wander(n: number, span: number): number {
  const i = Math.floor(n / span);
  const f = n / span - i;
  const u = f * f * (3 - 2 * f);
  return chance(i + 1000) * (1 - u) + chance(i + 1001) * u;
}

/** Full-fuel torque at the flywheel at these revs (N m), from the curve (for a turbocharged engine: once it has caught up). */
export function fullTorque(T: VehicleSpec, rpm: number): number {
  const E = T.engine;
  const c = E.torqueCurve;
  if (rpm <= c[0][0]) return c[0][1];
  for (let i = 1; i < c.length; i++) {
    if (rpm <= c[i][0]) {
      const t = (rpm - c[i - 1][0]) / (c[i][0] - c[i - 1][0]);
      return c[i - 1][1] + (c[i][1] - c[i - 1][1]) * t;
    }
  }
  // Past the end of the curve it falls away quickly (the injection pump runs out).
  const last = c[c.length - 1];
  return Math.max(0, last[1] * (1 - (rpm - last[0]) / 400));
}

/** The revs the governor is asked to hold: the accelerator or the hand throttle, whichever is further on. */
export function governedRpm(t: TruckState): number {
  const E = specOf(t).engine;
  const throttle = Math.max(t.throttle, t.handThrottle);
  return E.idleRpm + (E.maxRpm - E.idleRpm) * clamp(throttle, 0, 1);
}

export interface EngineTorques {
  /** Steady torque on the crank this step: combustion and the starter (N m). */
  drive: number;
  /** What it takes to turn her: friction, and compression when she isn't firing (N m). */
  drag: number;
}

/**
 * One step of the engine's own doings: the starter, catching, misfires, the governor,
 * stalling, overheating. `extraDrag`: torque taken off the crank by something else (the
 * winch), N m.
 */
export function stepEngine(t: TruckState, dt: number, extraDrag: number, emit: (kind: 'start' | 'stall' | 'stop' | 'click' | 'clunk' | 'knock' | 'overheat') => void): EngineTorques {
  const T = specOf(t);
  const E = T.engine;
  const e = t.engine;
  const s = t.systems;
  const rpm = e.rpm;
  let drive = 0;

  // A trailer (run 4, H3) has no engine: her winch's drive is the towing truck's, whose running
  // and revs the simulation copies here each tick (sim/simulation.ts).
  if (T.trailer) return { drive: 0, drag: 0 };
  // No engine in her (run 2, P7: lifted out by crane): nothing turns, nothing fires. What she
  // runs on goes on as standing (her batteries, her water).
  if (t.gone?.includes('engine')) {
    Object.assign(e, { rpm: 0, running: false, cranking: false, engaged: false, catching: 0, fuel: 0, torque: 0, injecting: false, firing: 0, turbo: 0 });
    stepSystems(t, dt, 0, 0, null);
    return { drive: 0, drag: 0 };
  }

  // The starter: needs the master switch, and batteries that can hold their volts up under
  // its load. If they can't, the solenoid pulls in, the volts collapse, it drops out again:
  // a click, and another each time it tries. With enough left to hold in but not much more,
  // it groans her round too slowly to fire. The starter motor is the part in her `starter`
  // slot (sim/catalogue.ts): with none there, the button does nothing at all; a worn one
  // turns her slowly on good batteries; a seized one clunks in, takes the current, and turns
  // nothing.
  let starterCurrent = 0;
  let starterVolts: number | null = null;
  const motor = starterOf(t);
  const was = !!e.engaged;
  e.cranking = false;
  e.engaged = false;
  e.solenoidWait = Math.max(0, e.solenoidWait - dt);
  if (motor && t.master && t.starter && !e.running && rpm < E.starter.freeRpm * 1.5 && e.solenoidWait <= 0) {
    const st = starterOn(T, s, rpm, motor);
    if (st.volts < T.electrics.dropOutVolts) {
      e.solenoidWait = T.electrics.clickPeriod;
      starterVolts = st.volts;
      emit('click');
    } else {
      e.engaged = true;
      if (!was) emit('clunk');
      e.cranking = !motor.seized;
      drive += st.torque;
      starterCurrent = st.current;
      starterVolts = st.volts;
    }
  } else if (motor && e.solenoidWait > 0 && t.master && t.starter) starterVolts = starterOn(T, s, 0, motor).volts;

  // A PETROL engine's spark (sim/ignition.ts): what reaches her plugs at the volts the batteries
  // hold now (the starter drags them down while it cranks). 1 for a diesel: she needs none.
  const petrol = isPetrol(T);
  const volts = starterVolts ?? s.volts;
  const spark = petrol ? sparkShare(t, volts) : 1;
  const IG = E.ignition;

  // Fuel reaches the cylinders only with the pump's stop lever at run and fuel, not air, in
  // the line (a petrol engine: fuel in her carburettor's bowl). (A seized-up hot engine gets none: see below.)
  const fuelOn = fuelArrives(T, s) && !e.seized;
  e.injecting = fuelOn && rpm > 40;

  // Catching: turned fast enough for long enough, with fuel, she fires. It doesn't matter
  // what turns her: the starter, or the wheels with her left in gear (a bump start). A
  // diesel needs no electrics to run.
  // (With the filter's bowl so full of water that the pump gets nothing else, she cannot catch:
  // she cranks, the water goes through as white mist, and she never fires.)
  const water = waterInFuel(t);
  // Her engine as a part (sim/catalogue.ts): its compression, and whether it has seized.
  const W = E.worn;
  const comp = faultIn(t, 'engine', 'compression');
  const gummed = petrol ? faultIn(t, 'carburettor', 'gummed') : 0;
  // Starting spray in her intake (CONFIG engine.ether): while there is some, a cylinder fires on
  // it alone once she turns at all briskly, diesel or none, and she catches lower.
  const ET = E.ether;
  const ether = s.ether ?? 0;
  const etherFires = ether > 0.02 && rpm > ET.fireRpm;
  // WATER IN HER CYLINDERS (W2; CONFIG engine.drown). Drawn in through the intake while she
  // turns with it under water; locked solid past `lockAt`, a rod bent if she was going fast.
  // Opened up (injectors cracked, or a petrol engine's plugs out), each turn blows it out.
  const DR = E.drown;
  const open = drownOpen(t);
  let drowned = faultIn(t, 'engine', 'water');
  if ((t.wading ?? 0) > 0 && Math.abs(rpm) > 20) {
    const was = drowned;
    drowned = Math.min(1, drowned + DR.ingest * (Math.abs(rpm) / 1000) * (0.4 + 8 * (t.wading ?? 0)) * dt);
    if (was < DR.lockAt && drowned >= DR.lockAt && !open) {
      emit('knock');
      if (Math.abs(rpm) > DR.bendRpm) setFault(t, 'engine', 'compression', Math.min(1, faultIn(t, 'engine', 'compression') + DR.bend * Math.min(2, Math.abs(rpm) / DR.bendRpm)));
      if (e.running) {
        e.running = false;
        e.catching = 0;
      }
    }
    setFault(t, 'engine', 'water', drowned);
  }
  if (drowned > 0 && open && Math.abs(rpm) > 5) {
    drowned = Math.max(0, drowned - DR.expel * (Math.abs(rpm) / 60) * dt);
    setFault(t, 'engine', 'water', drowned);
  }
  const locked = drowned >= DR.lockAt && !open;
  // How fast she must turn to fire: worn, faster (less so warm); with the spray, slower.
  // (A petrol engine cold, choke in: her mixture too thin to catch unless she turns far faster.)
  const fireRpm = E.starter.fireRpm * (1 + W.fireRise * comp * (1 - 0.6 * e.warm)) * (etherFires ? 1 - ET.fireLess : 1) * (chokeWanted(t) && !etherFires ? IG.choke.coldFire : 1);
  if (!e.running) {
    // (Nothing catches a petrol engine with no spark: not her fuel, not the spray.)
    // (Opened up or locked with water, nothing is squeezed and nothing fires: W2.)
    if (rpm > fireRpm && spark > 0 && !open && !locked && ((fuelOn && water < 1) || etherFires)) e.catching += dt;
    else e.catching = Math.max(0, e.catching - dt * 2);
    if (e.catching >= E.starter.fireTime) {
      e.running = true;
      e.catching = 0;
      emit('start');
    }
  } else if (rpm < E.stallRpm) {
    // Too slow to keep firing: she dies. Stopped on purpose (the knob; a petrol engine, her
    // ignition) or stalled by the load.
    e.running = false;
    e.catching = 0;
    emit((petrol ? !t.master : t.stop) ? 'stop' : 'stall');
  } else if (faultIn(t, 'engine', 'scuff') >= 1) {
    // Her bearings gone from running without oil: she locks solid, for good (an engine seized this way is a job for the crane).
    e.running = false;
    e.catching = 0;
    setFault(t, 'engine', 'seized', 1);
    emit('knock');
  } else if (s.temp >= T.cooling.seizeAt) {
    // Boiled dry and far too hot: the pistons nip up and she stops.
    e.running = false;
    e.seized = true;
    e.catching = 0;
    emit('overheat');
  }
  if (e.seized && s.temp < T.cooling.restartBelow) e.seized = false;

  // From cold her firing is uneven until she has run a few seconds; stopped, she forgets it slowly.
  const FS = E.firstStart;
  e.warm = clamp(e.warm + (e.running ? dt / FS.warmTime : -dt / FS.coolTime), 0, 1);

  // Each cylinder as it comes round either fires or misses. Cold, some miss. With air left in
  // the fuel line, slugs of it come through in spells and the cylinders they reach miss, more
  // of them the more fuel she is being asked to burn: at idle she hunts, under load she dies.
  e.phase += (Math.max(0, rpm) / 60) * (E.cylinders / 2) * dt;
  while (e.phase >= 1) {
    e.phase -= 1;
    e.firing++;
    const A = T.fuelSystem.air;
    const air = airInLine(T, s);
    const spell = wander(e.firing, A.spell);
    const flow = (e.fuel * Math.max(0, rpm)) / 1000; // how fast fuel (and the air in it) is being drawn through
    // Water from the filter's bowl comes through in slugs the same way, and worse (`fuelSystem.water`).
    const WA = T.fuelSystem.water;
    const wet = water >= 1 ? 1 : clamp(water * (WA.missBase + WA.missLoad * flow) * spell * 2, 0, 0.97);
    // (A petrol engine cold fires evenly on her choke's rich mixture, and misses on a thin one if it goes in too soon.)
    const coldMiss = petrol ? FS.missCold * (t.stop ? IG.choke.coldEven : IG.choke.coldThin) : FS.missCold;
    // (A gummed carburettor starves her at tick-over, less as she is opened up: run 3, S3.)
    const starved = gummed * IG.carb.gumMiss * clamp(1 - Math.max(0, rpm) / IG.carb.gumClears, 0, 1);
    const miss = Math.max((1 - e.warm) * (coldMiss + W.missCold * comp) + clamp(air * (A.missBase + A.missLoad * flow) * spell * 2, 0, 0.97) + (tooRich(t) ? IG.choke.richMiss : 0) + starved, wet);
    // A petrol engine: this cylinder fires only if its spark gets there and its plug sparks.
    const lit = !petrol || cylinderSparks(t, e.firing % E.cylinders, e.firing, volts);
    // (Ether fires a cylinder whatever the fuel is doing; but a petrol engine's only with a spark.)
    e.hit = lit && (chance(e.firing) >= miss || etherFires) && !open && !locked;
    // Each intake stroke draws some of the spray in. Too much in her and it goes off all at once:
    // a hard knock, and it hammers her pistons and rings.
    if (etherFires) {
      if ((s.ether ?? 0) > ET.knockAbove) {
        emit('knock');
        setFault(t, 'engine', 'compression', Math.min(1, faultIn(t, 'engine', 'compression') + ET.wear));
      }
      s.ether = Math.max(0, (s.ether ?? 0) - ET.use);
    }
  }
  e.rough += ((e.running && !e.hit ? 1 : 0) - e.rough) * Math.min(1, dt / 0.35);

  // The governor: full fuel `droopRpm` below the revs asked for, none at or above them. The
  // rack follows with a short lag (it is a mechanism, and this keeps it from chattering).
  let want = 0;
  if (e.running && fuelOn) want = clamp((governedRpm(t) - rpm) / E.droopRpm, 0, 1);
  e.fuel += (want - e.fuel) * Math.min(1, dt / 0.06);
  if (!e.running) e.fuel = 0;
  // What her burning has caught up with: it follows the rack more slowly (`oldSmoke.lag`). The
  // charge beyond it, just after the rack opens, is what a worn engine burns badly (the puff).
  e.settled = e.running ? (e.settled ?? e.fuel) + (e.fuel - (e.settled ?? e.fuel)) * Math.min(1, dt / E.oldSmoke.lag) : 0;
  // What burns: the governor's fuel, as far as the air in her cylinders will burn it (all of it,
  // without a turbocharger or with one that has caught up; less while it lags: sim/turbo.ts).
  // The fuel first makes up her own friction, so at full fuel what is left at the flywheel is
  // her curve: the combustion's torque is the curve plus the friction, times the share burnt.
  const burnt = Math.min(e.fuel, airLimit(T, rpm, boostOf(e)));
  // (Her bearings scuffed by running short of oil: she drags more, T.oil.scuffFriction at full scuff.)
  const friction = (E.friction + E.frictionPerRpm * Math.abs(rpm)) * (1 + T.oil.scuffFriction * faultIn(t, 'engine', 'scuff'));
  const derate = heatDerate(T, s);
  // (A worn engine makes less of what she burns; the spray adds a bang of its own.)
  const combustion = e.hit ? (burnt * (1 - W.power * comp) + (etherFires ? ET.torque : 0)) * (fullTorque(T, rpm) + friction) * derate : 0;
  drive += combustion;
  stepTurbo(T, e, rpm, e.running ? burnt : 0, dt);

  // (The cooling is handed the work at the flywheel: what the fuel gives less what her own
  // friction takes. It counts the friction's heat itself.)
  const atFlywheel = Math.max(0, combustion - friction);
  stepSystems(t, dt, atFlywheel * radPerSec(Math.max(0, rpm)), starterCurrent, starterVolts);

  // Stopped, she is harder to turn (compression with nothing firing; less of it, worn); nipped up
  // hot, much harder; seized solid, she does not turn at all.
  // (Water does not squeeze: hydraulically locked, she is as solid as seized. Opened up, nothing is squeezed at all.)
  const seizedSolid = faultIn(t, 'engine', 'seized') > 0.5 || locked;
  const drag = seizedSolid ? E.seizedDrag : friction + (e.running ? 0 : E.stoppedDrag * (open ? 0.2 : 1) * (1 - W.dragLess * comp) * (e.seized ? 4 : 1)) + extraDrag;
  return { drive, drag };
}

/**
 * HER ENGINE WHILE SHE IS STRAPPED ON A DECK (sim/deck.ts: `carried`; change set 252). A truck
 * strapped down on a transporter is not stepped as a vehicle (the lorry carries her), but her
 * engine goes on as it would with her clutch out: the stop knob, the master switch, the starter
 * and the throttle all work, the crank turning against its own friction and nothing else (her
 * tracks or wheels are held, so the gearbox has nothing to turn). Before this she stayed frozen
 * at the revs she was strapped at, and nothing the driver did could stop her.
 */
export function stepStrapped(t: TruckState, dt: number, emit: (kind: 'start' | 'stall' | 'stop' | 'click' | 'clunk' | 'knock' | 'overheat') => void, substeps = 4): void {
  const T = specOf(t);
  if (T.trailer) return;
  const e = t.engine;
  const h = dt / substeps;
  for (let k = 0; k < substeps; k++) {
    const torques = stepEngine(t, h, 0, emit);
    // (Her friction cannot turn her back: at a standstill, with less drive than drag, she stays still.)
    e.rpm = toRpm(Math.max(0, radPerSec(e.rpm) + ((torques.drive - torques.drag) * h) / T.engine.inertia));
  }
}

/**
 * The automatic clutch: how much torque it can carry this step (N m). See CONFIG.truck.clutch
 * for what it does and why. `slipRpm`: how fast it is slipping now (engine against gearbox).
 */
export function stepClutch(t: TruckState, slipRpm: number, dt: number): number {
  const T = specOf(t);
  const E = T.engine;
  const C = T.clutch;
  void E;
  const e = t.engine;
  if (t.gear === 0) {
    // Neutral: nothing to carry; it sits ready, fully in.
    e.clutch = 1;
    e.locked = false;
    return 0;
  }
  if (!e.running) {
    // Engine stopped: in, so she's held in gear and can be bump-started.
    e.clutch = Math.min(1, e.clutch + dt / C.takeUpTime);
    e.locked = true;
    return e.clutch * C.capacity;
  }
  const throttle = Math.max(t.throttle, t.handThrottle);
  const idle = E.idleRpm;
  let target: number;
  if (throttle > C.throttleOn) {
    target = 1;
    // Still taking up the drive: ease off if the revs are being dragged down.
    if (!e.locked) target = clamp((e.rpm - C.biteRpm) / C.biteBand, 0, 1);
  } else {
    // Foot off: stay in for engine braking, let go as the revs come down to idle. A firm
    // foot on the brake lets it go at once, as a driver would: otherwise, in the low gears,
    // the brakes have the flywheel to stop as well (through the gearing it outweighs the truck).
    // (Judged by the faster of the engine and what the WHEELS are turning the gearbox at: once let
    // go the engine sits at idle, so by its own revs alone the clutch could never come back in, and
    // she would freewheel down a hill in neutral. Rolling down in a low gear, the wheels turn her
    // over and she holds the truck back. The wheels turning the wrong way never count.)
    const wheelRpm = e.rpm - slipRpm;
    target = Math.max(e.rpm, wheelRpm) > idle + C.releaseAboveIdle && t.brake < C.brakeOut ? 1 : 0;
    if (target === 0) e.locked = false;
  }
  const rate = dt / C.takeUpTime;
  e.clutch += clamp(target - e.clutch, -rate * 4, rate);
  // Locked up: fully in and no longer slipping.
  if (e.clutch > 0.98 && Math.abs(slipRpm) < 15) e.locked = true;
  if (e.clutch < 0.5) e.locked = false;
  return e.clutch * C.capacity;
}

/** Engine to wheel in this gear and range (signed: reverse negative; 0 in neutral). */
export function overallRatio(T: VehicleSpec, gear: number, range: number): number {
  const G = T.gearbox;
  const g = G.gears[gear + 1] ?? 0;
  return g * (range >= 1 ? 1 : G.lowRange) * G.axle;
}

/** A gear's road speed at the governor's top revs (m/s). */
export function gearTopSpeed(T: VehicleSpec, gear: number, range: number): number {
  const r = Math.abs(overallRatio(T, gear, range));
  return r ? (T.engine.maxRpm / RPM / r) * T.wheel.radius : 0;
}

export const radPerSec = (rpm: number): number => rpm / RPM;
export const toRpm = (omega: number): number => omega * RPM;

/** Is her engine opened up to blow water out (W2): a diesel's injectors cracked, a petrol engine's plugs (any) out? */
export function drownOpen(t: TruckState): boolean {
  return isPetrol(specOf(t)) ? (t.unbolted?.plugs ?? 0) !== 0 || !!t.gone?.includes('plugs') : !!t.systems.cracked;
}
