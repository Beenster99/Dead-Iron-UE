// Records driving traces from Dead Iron's own TypeScript truck sim, for SimTest/Vehicle to replay
// against the C++ port (Source/DeadIron/Sim/Vehicle). Also writes the sim's tuning as JSON
// (Data/Sim/Vehicles/) and the proving ground the traces were driven on (SimTest/Vehicle/data/).
//
// Run from a checkout of Dead Iron at the pinned commit (see Tools/vehicle_sim/README.md):
//   DEAD_IRON=/path/to/dead-iron DI_UE=/path/to/dead-iron-ue npx vitest run --config Tools/vehicle_sim/vitest.config.ts
//
// What a trace holds: the truck as she was made, then every control change at the tick it was
// made, and her state every `every` ticks. The driving is done here, by small scripted drivers
// that read her state; the C++ test only replays the recorded controls (open loop).
import { test } from 'vitest';
import { mkdirSync, writeFileSync } from 'fs';

const DI = process.env.DEAD_IRON!;
const UE = process.env.DI_UE!;
const OUT_TRACES = `${UE}/SimTest/Vehicle/data/traces`;
const OUT_GROUND = `${UE}/SimTest/Vehicle/data`;
const OUT_SPECS = `${UE}/Data/Sim/Vehicles`;

const imp = (p: string) => import(/* @vite-ignore */ `${DI}/src/${p}`);

/** The sim's own numbers, kept to those the ported model reads (the drawing's are left out). */
const SPEC_KEYS = ['id', 'name', 'mass', 'com', 'inertia', 'axles', 'track', 'trailer', 'wheel', 'suspension', 'steering', 'engine', 'electrics', 'fuelSystem', 'cooling', 'oil', 'clutch', 'gearbox', 'diffLock', 'brakes', 'tyre', 'running', 'body', 'water', 'drag', 'slots', 'ctis', 'deckGrip', 'winch', 'towPoints'];

test('record', async () => {
  const { CONFIG } = await imp('config');
  const { POWERED, specOf } = await imp('sim/specs');
  const { REGION } = await imp('world/region');
  const { OBSTACLES, groundHeight, surveyHeight, softnessAt, surfaceAt } = await imp('sim/terrain');
  const { groundSoftness } = await imp('sim/weather');
  const { newTruck, stepTruck } = await imp('sim/vehicle');
  const { setSoftActive } = await imp('sim/softBody');
  const { goneMass } = await imp('sim/parts');
  const { ownWear } = await imp('sim/catalogue');
  const { coolingOf } = await imp('sim/systems');
  const { setFault } = await imp('sim/catalogue');
  const { DigMap } = await imp('sim/dig');
  const { worksOf } = await imp('view/truck/works');

  // ---- tuning ----
  mkdirSync(OUT_SPECS, { recursive: true });
  for (const kind of POWERED) {
    const T = specOf({ spec: kind });
    const o: Record<string, unknown> = {};
    for (const k of SPEC_KEYS) o[k] = T[k] ?? null;
    // (W2) Where her engine takes its air (view/truck/works.ts `engine.intake`), and her snorkel's head where one is made for her.
    o.intake = worksOf(kind).engine.intake;
    o.snorkel = T.snorkel ? { head: T.snorkel.head, mass: T.snorkel.mass } : null;
    writeFileSync(`${OUT_SPECS}/${kind}.json`, JSON.stringify(o, null, 1) + '\n');
  }
  // What the ground and the world lend every kind (not any one vehicle's).
  const D = CONFIG.dig;
  const world = {
    _comment: 'Numbers the truck sim reads that are not any one vehicle\'s: the mud (Dead Iron CONFIG.truck.mud), what the dig map does to a wheel (CONFIG.dig), the bearing reference (the Ranger\'s weight and tyre), the worn starter (CONFIG.catalogue.starter.worn), the old oil (CONFIG.oilChange.age), the wear of a truck that is no wreck (CONFIG.decay.own), and the tick (CONFIG.tick).',
    mud: CONFIG.truck.mud,
    dig: { ahead: D.ahead, tread: D.tread, churnFrom: D.churnFrom, churnFull: D.churnFull, compact: D.compact, compactDepth: D.compactDepth, hold: D.hold, holdMax: D.holdMax, from: D.from, slump: D.slump },
    bearingRef: { mass: CONFIG.truck.mass, wheelWidth: CONFIG.truck.wheel.width, wheelRadius: CONFIG.truck.wheel.radius },
    starterWorn: CONFIG.catalogue.starter.worn,
    oilAge: { sludge: CONFIG.oilChange.age.sludge, clog: CONFIG.oilChange.age.clog },
    ownWear: CONFIG.decay.own,
    tick: CONFIG.tick,
  };
  writeFileSync(`${OUT_SPECS}/_world.json`, JSON.stringify(world, null, 1) + '\n');

  // ---- the proving ground (Dead Iron world/provingGround.ts), exactly as the sim reads it ----
  mkdirSync(OUT_TRACES, { recursive: true });
  const R = REGION;
  if (R.fine || R.barn) throw new Error('expected the proving ground (no fine tiles, no barn)');
  const meta = { sizeX: R.sizeX, sizeZ: R.sizeZ, cell: R.cell, nx: R.nx, nz: R.nz, softCell: R.softCell, softNx: R.softNx, softNz: R.softNz, obstacles: OBSTACLES.map((o: { x: number; z: number; r: number }) => [o.x, o.z, o.r]) };
  writeFileSync(`${OUT_GROUND}/proving.json`, JSON.stringify(meta) + '\n');
  const h = Buffer.from(new Float32Array(R.heights).buffer);
  writeFileSync(`${OUT_GROUND}/proving.bin`, Buffer.concat([h, Buffer.from(R.softness), Buffer.from(R.surface)]));
  // Spot checks of the ground the C++ grid must reproduce.
  const probes: number[][] = [];
  for (let i = 0; i < 400; i++) {
    const x = Math.sin(i * 1.7) * 150, z = Math.cos(i * 2.3) * 150;
    probes.push([x, z, groundHeight(x, z), surveyHeight(x, z), softnessAt(x, z), groundSoftness(x, z), surfaceAt(x, z)]);
  }
  writeFileSync(`${OUT_GROUND}/proving_probes.json`, JSON.stringify(probes) + '\n');

  // ---- traces ----
  const SUB = CONFIG.tick.substeps;
  const DT = 1 / CONFIG.tick.rate;
  const CONTROLS = ['steer', 'throttle', 'brake', 'handThrottle', 'handbrake', 'gear', 'range', 'fourWD', 'diffLock', 'master', 'starter', 'stop'] as const;
  type T = ReturnType<typeof newTruck>;
  const heading = (t: T): number => {
    const [x, y, z, w] = t.quat;
    return Math.atan2(2 * (x * z + w * y), 1 - 2 * (x * x + y * y));
  };
  const snap = (t: T, tick: number) => ({
    tick,
    pos: t.pos, quat: t.quat, vel: t.vel, angVel: t.angVel, speed: t.speed, steerActual: t.steerActual,
    engine: { rpm: t.engine.rpm, running: t.engine.running, clutch: t.engine.clutch, fuel: t.engine.fuel, torque: t.engine.torque, catching: t.engine.catching },
    systems: { volts: t.systems.volts, charge: t.systems.charge, temp: t.systems.temp, tank: t.systems.tank, oilPressure: t.systems.oilPressure, stopLever: t.systems.stopLever },
    wheels: t.wheels.map((w: T['wheels'][number]) => ({ omega: w.omega, length: w.length, load: w.load, contact: w.contact, slip: w.slip, sink: w.sink, soft: w.soft, steer: w.steer, bx: w.bx, by: w.by })),
  });

  interface Driver { (t: T, time: number, set: (c: (typeof CONTROLS)[number], v: number | boolean) => void): boolean }
  /** What a trace changes on the new truck before she is driven (the C++ test does the same): her systems, her engine, faults on her parts. */
  interface Setup { systems?: Record<string, number | boolean>; engine?: Record<string, number | boolean>; faults?: [string, string, number][] }
  function record(name: string, kind: string, x: number, z: number, yaw: number, seconds: number, drive: Driver, every = 6, note = '', setup: Setup = {}, dig = false): void {
    const t = newTruck('truck-1', x, z, yaw, 'healthy', 0, undefined, kind);
    Object.assign(t.systems, setup.systems ?? {});
    Object.assign(t.engine, setup.engine ?? {});
    for (const [slot, fault, amount] of setup.faults ?? []) setFault(t, slot, fault, amount);
    // (The dig map: what the ground remembers of the wheels. A trace driven with one needs the Ground thread's port to replay.)
    const map = dig ? new DigMap() : null;
    // The soft shell (sim/softBody.ts) is not ported yet: the trace is driven with it asleep, as a truck nobody is near.
    setSoftActive(t, false);
    const initial = JSON.parse(JSON.stringify(t));
    const controls: unknown[] = [];
    const samples: unknown[] = [snap(t, 0)];
    const events: unknown[] = [];
    const ticks = Math.round(seconds / DT);
    for (let tick = 0; tick < ticks; tick++) {
      const set = (c: (typeof CONTROLS)[number], v: number | boolean) => {
        const was = (t as unknown as Record<string, unknown>)[c];
        if (was === v) return;
        (t as unknown as Record<string, unknown>)[c] = v;
        controls.push({ tick, control: c, value: v });
      };
      if (drive(t, tick * DT, set) === false) break;
      for (let k = 0; k < SUB; k++) stepTruck(t, DT / SUB, (kind: string) => events.push({ tick, kind }), undefined, map);
      if ((tick + 1) % every === 0) samples.push(snap(t, tick + 1));
    }
    const trace = { name, note, kind, start: { x, z, yaw }, setup, dig, dt: DT, substeps: SUB, every, massOff: goneMass(t), ownWear: ownWear(t), cooling: coolingOf(specOf(t)), initial, controls, events, samples };
    writeFileSync(`${OUT_TRACES}/${name}.json`, JSON.stringify(trace) + '\n');
  }

  // Scripted drivers. Each starts her the way a player would: master on, starter held until she runs.
  const starting = (t: T, time: number, set: Parameters<Driver>[2]): boolean => {
    if (time < 0.1) return true;
    set('master', true);
    if (!t.engine.running && time < 4) {
      set('starter', true);
      return true;
    }
    set('starter', false);
    return time < 2.5;
  };
  /** Up the box at `up` rpm, to `top`. */
  const shifting = (t: T, set: Parameters<Driver>[2], up: number, top: number) => {
    if (t.engine.rpm > up && t.gear > 0 && t.gear < top && t.engine.locked) set('gear', t.gear + 1);
  };
  /** Steer to hold the line x = `line` going north. */
  const keepLine = (t: T, set: Parameters<Driver>[2], line: number) => set('steer', Math.max(-1, Math.min(1, (line - t.pos[0]) * 0.6 + heading(t) * 2.5)));

  record('settle', 'ranger', 0, 70, 0, 4, () => true, 2, 'Standing on the yard pad, engine off, handbrake on: she settles on her springs.');
  record('start_idle', 'ranger', 0, 70, 0, 8, (t, time, set) => (starting(t, time, set), true), 2, 'Master on, starter held until she fires, then idling.');
  record('straight', 'ranger', 90, 150, 0, 42, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    if (time < 30) {
      if (t.gear === 0) set('gear', 1);
      set('throttle', 1);
      shifting(t, set, 2450, 5);
    } else {
      set('throttle', 0);
      set('brake', 1);
    }
    keepLine(t, set, 90);
    return true;
  }, 6, 'Lane D, the hard straight: full throttle up through the gears to fifth, then the brakes hard.');
  record('circle', 'ranger', 0, 75, 0, 30, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    if (t.gear === 0) set('gear', 2);
    set('throttle', 0.6);
    set('steer', time < 18 ? 0.7 : -1);
    return true;
  }, 6, 'Off the yard pad onto the grass, second gear, part throttle, turning right then hard left.');
  record('hill_low', 'ranger', 40, 40, 0, 50, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    set('range', 0);
    set('fourWD', true);
    if (t.gear === 0) set('gear', 1);
    set('throttle', time < 40 ? 1 : 0);
    if (time >= 40) set('brake', 0.6);
    shifting(t, set, 2400, 2);
    keepLine(t, set, 40);
    return true;
  }, 6, 'Lane B, the hill: low range, four-wheel drive, up the 1 in 6 and the 1 in 3.5, then braking on the top.');
  record('soft', 'ranger', 0, 45, 0, 45, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    set('fourWD', true);
    if (t.gear === 0) set('gear', 2);
    set('throttle', 0.85);
    shifting(t, set, 2300, 3);
    keepLine(t, set, 0);
    return true;
  }, 6, 'Lane A: four-wheel drive in second and third through the long soft section (softness 0.6 to 0.7).');
  record('humps_split', 'ranger', -40, 42, 0, 45, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    set('range', 0);
    set('fourWD', true);
    set('diffLock', time > 20);
    if (t.gear === 0) set('gear', 2);
    set('throttle', 0.7);
    keepLine(t, set, -40);
    return true;
  }, 6, 'Lane C: low range over the alternate humps, then the split strip (mud under the right wheels) with the diff lock in.');
  record('bog', 'ranger', 0, -66, 0, 30, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    set('fourWD', true);
    if (t.gear === 0) set('gear', 2);
    set('throttle', 1);
    keepLine(t, set, 0);
    return true;
  }, 6, 'Lane A: into the bog in its hollow, second gear, four-wheel drive, flat out: she digs in.');
  record('reverse', 'ranger', 0, 60, 0, 14, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    if (t.gear === 0) set('gear', -1);
    set('throttle', time < 11 ? 0.5 : 0);
    set('steer', 0.4);
    if (time >= 11) set('brake', 1);
    return true;
  }, 6, 'Backing off the yard pad with some lock on, then the brakes.');
  // Other kinds: a short-wheelbase 4x4 whose diff lock is front and back, and a six-wheeled turbocharged lorry.
  record('scout_straight', 'scout', 90, 150, 0, 30, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    if (time < 24) {
      if (t.gear === 0) set('gear', 1);
      set('throttle', 1);
      shifting(t, set, 3600, 5);
    } else {
      set('throttle', 0);
      set('brake', 0.7);
    }
    keepLine(t, set, 90);
    return true;
  }, 6, 'The Scout on lane D: full throttle through her five gears, then braking.');
  record('scout_split', 'scout', -40, 42, 0, 40, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    set('range', 0);
    set('fourWD', true);
    set('diffLock', time > 15);
    if (t.gear === 0) set('gear', 2);
    set('throttle', 0.8);
    keepLine(t, set, -40);
    return true;
  }, 6, 'The Scout over lane C\'s humps and split mud, both her diff locks in after 15 s.');
  record('carrier_soft', 'carrier', 0, 45, 0, 40, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    set('fourWD', true);
    if (t.gear === 0) set('gear', 1);
    set('throttle', 1);
    shifting(t, set, 2000, 3);
    keepLine(t, set, 0);
    return true;
  }, 6, 'The Carrier, six wheels and a turbocharger, into lane A\'s soft section in all-wheel drive.');
  // A sick truck: cold, air in her fuel line (she hunts and misfires), worn starter brushes, a worn engine.
  record('faulty_start', 'ranger', 0, 70, 0, 20, (t, time, set) => {
    set('master', time > 0.1);
    set('starter', !t.engine.running && time > 0.1 && time < 12);
    if (t.engine.running && time > 14) set('throttle', 0.4);
    return true;
  }, 3, 'Cold, air in the line, a weak starter, a worn engine: she cranks slowly, catches late, hunts and misfires.', { systems: { primed: 0.7 }, engine: { warm: 0 }, faults: [['starter', 'weak', 0.15], ['engine', 'compression', 0.12]] });
  record('ruts', 'ranger', 0, 45, 0, 40, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    set('fourWD', true);
    if (t.gear === 0) set('gear', 2);
    set('throttle', 0.85);
    keepLine(t, set, 0.4);
    return true;
  }, 6, 'Lane A\'s soft section with the dig map on: she presses ruts and reads them ahead of her wheels.', {}, true);
}, 600000);
