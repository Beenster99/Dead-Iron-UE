// Records WADING traces from Dead Iron's own TypeScript truck sim (W2: sim/vehicle.ts "IN WATER",
// sim/water.ts, engine.ts's drowned engine), for SimTest/Vehicle to replay against the C++ port in
// Dead Iron mode (Docs/VehicleSim.md, "Water"). Dead Iron's proving ground has no water, so this
// file lays a ford across lane D and a pond on lane A before anything asks where the water is
// (sim/water.ts builds its buckets once, on the first question; vitest runs each .rec.ts file in a
// fresh module graph, so record_traces.rec.ts's dry proving ground is untouched).
//
// Run with record_traces.rec.ts (same command, Tools/vehicle_sim/README.md). Writes:
//   SimTest/Vehicle/data/wading_water.json  the ford and the pond exactly as sim/water.ts holds
//                                           them, and probes of waterAt the C++ test water must match;
//   SimTest/Vehicle/data/traces/wade_*.json the traces (same format as the others, plus `wading`).
import { test } from 'vitest';
import { mkdirSync, writeFileSync } from 'fs';

const DI = process.env.DEAD_IRON!;
const UE = process.env.DI_UE!;
const OUT_TRACES = `${UE}/SimTest/Vehicle/data/traces`;
const OUT_DATA = `${UE}/SimTest/Vehicle/data`;

const imp = (p: string) => import(/* @vite-ignore */ `${DI}/src/${p}`);

test('record wading', async () => {
  const { CONFIG } = await imp('config');
  const { REGION } = await imp('world/region');
  const { newTruck, stepTruck } = await imp('sim/vehicle');
  const { setSoftActive } = await imp('sim/softBody');
  const { goneMass } = await imp('sim/parts');
  const { ownWear, setFault } = await imp('sim/catalogue');
  const { coolingOf } = await imp('sim/systems');
  const { specOf } = await imp('sim/specs');
  const { waterAt } = await imp('sim/water');

  // ---- the water: before anything asks ----
  // A ford across lane D (the hard straight, x = 90), running east at 1.5 m/s, about 0.6 m deep;
  // and a still pond 1.1 m above datum on lane A (x = 0) north of the yard.
  const ford = { pts: [[60, 110], [120, 110]] as [number, number][], width: 4, surface: [0.65, 0.6], current: 1.5 };
  const pond = { x: 0, z: 28, r: 10, y: 1.1 };
  REGION.streams.push(ford);
  REGION.tarns.push(pond);
  if (REGION.seaLevel !== null) throw new Error('expected no sea on the proving ground');
  const probes: number[][] = [];
  for (let i = 0; i < 600; i++) {
    const x = i < 300 ? 60 + (i % 30) * 2.1 - 2 : -14 + (i % 30) * 1;
    const z = i < 300 ? 104 + Math.floor(i / 30) * 1.3 : 14 + Math.floor((i - 300) / 30) * 1.5;
    const w = waterAt(x, z);
    probes.push(w ? [x, z, 1, w.surface, w.depth, w.current[0], w.current[1]] : [x, z, 0, 0, 0, 0, 0]);
  }
  mkdirSync(OUT_DATA, { recursive: true });
  writeFileSync(`${OUT_DATA}/wading_water.json`, JSON.stringify({ _comment: 'The proving ground\'s water for the wading traces (Tools/vehicle_sim/record_wading.rec.ts): Dead Iron REGION.streams/tarns entries, its BURN_SURFACE and flood numbers, and probes [x, z, wet, surface, depth, currentX, currentZ] of its waterAt.', bucket: 25, streams: [ford], tarns: [pond], flood: CONFIG.weather.flood, spate: CONFIG.made.water.spate, probes }) + '\n');

  // ---- traces (as record_traces.rec.ts) ----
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
    pos: t.pos, quat: t.quat, vel: t.vel, angVel: t.angVel, speed: t.speed, steerActual: t.steerActual, wading: t.wading ?? 0,
    engine: { rpm: t.engine.rpm, running: t.engine.running, clutch: t.engine.clutch, fuel: t.engine.fuel, torque: t.engine.torque, catching: t.engine.catching },
    systems: { volts: t.systems.volts, charge: t.systems.charge, temp: t.systems.temp, tank: t.systems.tank, oilPressure: t.systems.oilPressure, stopLever: t.systems.stopLever },
    drowned: t.fit?.engine?.faults?.water ?? 0,
    wheels: t.wheels.map((w: T['wheels'][number]) => ({ omega: w.omega, length: w.length, load: w.load, contact: w.contact, slip: w.slip, sink: w.sink, soft: w.soft, steer: w.steer, bx: w.bx, by: w.by })),
  });
  interface Driver { (t: T, time: number, set: (c: (typeof CONTROLS)[number], v: number | boolean) => void): boolean }
  interface Setup { systems?: Record<string, number | boolean>; engine?: Record<string, number | boolean>; faults?: [string, string, number][]; snorkel?: boolean }
  function record(name: string, kind: string, x: number, z: number, yaw: number, seconds: number, drive: Driver, note: string, setup: Setup = {}): void {
    const t = newTruck('truck-1', x, z, yaw, 'healthy', 0, undefined, kind);
    Object.assign(t.systems, setup.systems ?? {});
    Object.assign(t.engine, setup.engine ?? {});
    for (const [slot, fault, amount] of setup.faults ?? []) setFault(t, slot, fault, amount);
    // (Her snorkel is an add-on, gone as she comes: bolted on, her engine breathes at its head.)
    if (setup.snorkel) t.gone = (t.gone ?? []).filter((g: string) => g !== 'snorkel');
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
      for (let k = 0; k < SUB; k++) stepTruck(t, DT / SUB, (kind: string) => events.push({ tick, kind }), undefined, null);
      if ((tick + 1) % 6 === 0) samples.push(snap(t, tick + 1));
    }
    const trace = { name, note, kind, start: { x, z, yaw }, setup, dig: false, water: 'wading_water', dt: DT, substeps: SUB, every: 6, massOff: goneMass(t), ownWear: ownWear(t), cooling: coolingOf(specOf(t)), initial, controls, events, samples };
    writeFileSync(`${OUT_TRACES}/${name}.json`, JSON.stringify(trace) + '\n');
  }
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
  const keepLine = (t: T, set: Parameters<Driver>[2], line: number) => set('steer', Math.max(-1, Math.min(1, (line - t.pos[0]) * 0.6 + heading(t) * 2.5)));
  /** Hold about `v` m/s on the throttle. */
  const cruise = (t: T, set: Parameters<Driver>[2], v: number) => set('throttle', Math.max(0, Math.min(1, (v - t.speed) * 0.8 + 0.25)));

  record('wade_ranger', 'ranger', 90, 140, 0, 36, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    set('range', 0);
    set('fourWD', true);
    if (t.gear === 0) set('gear', 2);
    cruise(t, set, 1.8);
    keepLine(t, set, 90);
    return true;
  }, 'The Ranger through the lane D ford (0.6 m, running east at 1.5 m/s) at a walk in low second: the current sets her east, the water lifts her, her intake stays dry.');
  record('wade_scout_drown', 'scout', 90, 160, 0, 24, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    if (t.gear === 0) set('gear', 1);
    if (t.engine.rpm > 3400 && t.gear < 3 && t.engine.locked) set('gear', t.gear + 1);
    set('throttle', t.pos[2] > 100 ? 1 : 0);
    keepLine(t, set, 90);
    return true;
  }, 'The Scout into the same ford fast in third: her bow wave reaches her intake (1.06 m), she drinks water and locks solid (a knock), and stops in the burn.');
  record('wade_scout_snorkel', 'scout', 90, 160, 0, 24, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    if (t.gear === 0) set('gear', 1);
    if (t.engine.rpm > 3400 && t.gear < 3 && t.engine.locked) set('gear', t.gear + 1);
    set('throttle', t.pos[2] > 100 ? 1 : 0);
    keepLine(t, set, 90);
    return true;
  }, 'The same run with her snorkel bolted on: she breathes at its head (1.88 m) and comes through.', { snorkel: true });
  record('wade_pond', 'ranger', 0, 52, 0, 40, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    set('range', 0);
    set('fourWD', true);
    if (t.gear === 0) set('gear', 2);
    if (time < 32) cruise(t, set, 1.5);
    else set('throttle', 0);
    if (time >= 32) set('brake', 1);
    keepLine(t, set, 0);
    return true;
  }, 'The Ranger in low second at a walk into the still pond on lane A (about 1.1 m deep): her body is buoyed, her wheels go light.');
}, 600000);
