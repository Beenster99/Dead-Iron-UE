// Records the Torridon Thane's driving traces from Dead Iron's own TypeScript sim (run 4's tracks,
// CONFIG.truck.track), for SimTest/Vehicle to replay against the C++ port's tracks (Truck.cpp).
// Run as record_traces.rec.ts is (Tools/vehicle_sim/README.md), naming this file to run it alone:
//   DEAD_IRON=/path/to/dead-iron DI_UE=/path/to/dead-iron-ue npx vitest run --config Tools/vehicle_sim/vitest.config.ts record_tracks
//
// The trace format is record_traces.rec.ts's, with three more things a tank needs:
//  - her steering is her two levers: a `steer` control moves them as Dead Iron's `steer` intent does
//    (the lever on the side to turn to pulled back by as much), and `leverL` / `leverR` controls are
//    the levers worked by hand (Dead Iron's intents of those names: steer is then right less left);
//  - `setup.slack`: her two track tensioners backed off (Dead Iron TruckState.slack);
//  - each sample's `sprockets` while a track is off her.
// Nothing here writes the tuning or the proving ground: record_traces.rec.ts does that.
import { test } from 'vitest';
import { mkdirSync, writeFileSync } from 'fs';

const DI = process.env.DEAD_IRON!;
const UE = process.env.DI_UE!;
const OUT_TRACES = `${UE}/SimTest/Vehicle/data/traces`;

const imp = (p: string) => import(/* @vite-ignore */ `${DI}/src/${p}`);

test('record tracks', async () => {
  const { CONFIG } = await imp('config');
  const { specOf } = await imp('sim/specs');
  const { surfaceAt } = await imp('sim/terrain');
  const { newTruck, stepTruck } = await imp('sim/vehicle');
  const { setSoftActive } = await imp('sim/softBody');
  const { goneMass } = await imp('sim/parts');
  const { ownWear, setFault, faultIn } = await imp('sim/catalogue');
  const { coolingOf } = await imp('sim/systems');
  const { DigMap } = await imp('sim/dig');

  mkdirSync(OUT_TRACES, { recursive: true });
  const SUB = CONFIG.tick.substeps;
  const DT = 1 / CONFIG.tick.rate;
  type T = ReturnType<typeof newTruck>;
  const heading = (t: T): number => {
    const [x, y, z, w] = t.quat;
    return Math.atan2(2 * (x * z + w * y), 1 - 2 * (x * x + y * y));
  };
  const snap = (t: T, tick: number) => ({
    tick,
    pos: t.pos, quat: t.quat, vel: t.vel, angVel: t.angVel, speed: t.speed, steerActual: t.steerActual, levers: t.levers ?? [0, 0], sprockets: t.sprockets ?? null,
    engine: { rpm: t.engine.rpm, running: t.engine.running, clutch: t.engine.clutch, fuel: t.engine.fuel, torque: t.engine.torque, catching: t.engine.catching },
    systems: { volts: t.systems.volts, charge: t.systems.charge, temp: t.systems.temp, tank: t.systems.tank, oilPressure: t.systems.oilPressure, stopLever: t.systems.stopLever },
    faults: Object.fromEntries(['trackL', 'trackR'].flatMap((s) => ['thrown', 'broken', 'seized'].map((f) => [`${s}.${f}`, faultIn(t, s, f)]))),
    wheels: t.wheels.map((w: T['wheels'][number]) => ({ omega: w.omega, length: w.length, load: w.load, contact: w.contact, slip: w.slip, sink: w.sink, soft: w.soft, steer: w.steer, bx: w.bx, by: w.by })),
  });

  type Control = 'steer' | 'leverL' | 'leverR' | 'throttle' | 'brake' | 'handThrottle' | 'handbrake' | 'gear' | 'range' | 'master' | 'starter' | 'stop';
  type Set = (c: Control, v: number | boolean) => void;
  interface Driver { (t: T, time: number, set: Set): boolean }
  interface Setup { faults?: [string, string, number][]; slack?: [boolean, boolean] }
  const clamp = (v: number, a: number, b: number) => Math.max(a, Math.min(b, v));

  function record(name: string, x: number, z: number, yaw: number, seconds: number, drive: Driver, note: string, setup: Setup = {}, dig = false, every = 6): void {
    const t = newTruck('truck-1', x, z, yaw, 'healthy', 0, undefined, 'thane');
    for (const [slot, fault, amount] of setup.faults ?? []) setFault(t, slot, fault, amount);
    if (setup.slack) t.slack = { on: [...setup.slack], scrub: [0, 0] };
    const map = dig ? new DigMap() : null;
    setSoftActive(t, false);
    const initial = JSON.parse(JSON.stringify(t));
    const controls: unknown[] = [];
    const samples: unknown[] = [snap(t, 0)];
    const events: unknown[] = [];
    const ticks = Math.round(seconds / DT);
    for (let tick = 0; tick < ticks; tick++) {
      const set: Set = (c, v) => {
        const r = t as unknown as Record<string, unknown>;
        if (c === 'steer') {
          // (Dead Iron's `steer` intent on a tracked vehicle: simulation.ts.)
          const s = clamp(v as number, -1, 1);
          if (t.steer === s && t.levers) return;
          t.steer = s;
          t.levers = [Math.max(0, -s), Math.max(0, s)];
        } else if (c === 'leverL' || c === 'leverR') {
          // (Her levers worked by hand: Dead Iron's `leverL` / `leverR` intents.)
          const l: [number, number] = t.levers ? [...t.levers] : [0, 0];
          const k = c === 'leverL' ? 0 : 1;
          const p = clamp(v as number, 0, 1);
          if (l[k] === p && t.levers) return;
          l[k] = p;
          t.levers = l;
          t.steer = l[1] - l[0];
        } else {
          if (r[c] === v) return;
          r[c] = v;
        }
        controls.push({ tick, control: c, value: v });
      };
      if (drive(t, tick * DT, set) === false) break;
      for (let k = 0; k < SUB; k++) stepTruck(t, DT / SUB, (kind: string) => events.push({ tick, kind }), undefined, map);
      if ((tick + 1) % every === 0) samples.push(snap(t, tick + 1));
    }
    const trace = { name, note, kind: 'thane', start: { x, z, yaw }, setup, dig, dt: DT, substeps: SUB, every, massOff: goneMass(t), ownWear: ownWear(t), cooling: coolingOf(specOf(t)), initial, controls, events, samples };
    writeFileSync(`${OUT_TRACES}/${name}.json`, JSON.stringify(trace) + '\n');
    console.log(`${name}: ${events.length} events (${[...new Set(events.map((e) => (e as { kind: string }).kind))].join(', ')}), at ${t.pos.map((v: number) => v.toFixed(1)).join(', ')}, ${(t.speed * 3.6).toFixed(1)} km/h, heading ${heading(t).toFixed(2)}`);
  }

  const starting = (t: T, time: number, set: Set): boolean => {
    if (time < 0.1) return true;
    set('master', true);
    if (!t.engine.running && time < 4) {
      set('starter', true);
      return true;
    }
    set('starter', false);
    return time < 2.5;
  };
  const shifting = (t: T, set: Set, up: number, top: number) => {
    if (t.engine.rpm > up && t.gear > 0 && t.gear < top && t.engine.locked) set('gear', t.gear + 1);
  };
  const keepLine = (t: T, set: Set, line: number) => set('steer', clamp((line - t.pos[0]) * 0.6 + heading(t) * 2.5, -1, 1));

  record('thane_settle', 90, 160, 0, 4, () => true, 'The Thane standing on lane D, engine off, handbrake on: she settles on her twelve road wheels.', {}, false, 2);
  record('thane_straight', 90, 140, 0, 45, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    if (time < 36) {
      if (t.gear === 0) set('gear', 1);
      set('throttle', 1);
      shifting(t, set, 1950, 6);
    } else {
      set('throttle', 0);
      set('brake', 1);
    }
    keepLine(t, set, 90);
    return true;
  }, 'Lane D: full throttle up her six gears, steered by her levers to hold the line, then the brakes on her tracks.');
  record('thane_pivot', 90, 160, 0, 16, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    set('throttle', time < 12 ? 0.8 : 0.2);
    set('steer', time < 9 ? 1 : -0.5);
    return true;
  }, 'Lane D in neutral: turned on the spot about her middle, one track forward and one back, then the other way.');
  record('thane_levers', 90, 120, 0, 30, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    if (t.gear === 0) set('gear', 2);
    set('throttle', time < 24 ? 0.9 : 0);
    if (time < 8) return true;
    if (time < 12) set('leverL', 0.5);
    else if (time < 15) set('leverL', 1);
    else if (time < 17) set('leverL', 0);
    else if (time < 21) set('leverR', 0.7);
    else if (time < 24) set('leverR', 0);
    else {
      set('leverL', 1);
      set('leverR', 1);
    }
    return true;
  }, 'Second gear, her steering levers by hand: the left half back, right back (she pivots on her left track), the right part back, then both back to brake her.');
  record('thane_reverse', 90, 150, 0, 14, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    if (t.gear === 0) set('gear', -1);
    set('throttle', time < 11 ? 0.6 : 0);
    set('steer', 0.4);
    if (time >= 11) set('brake', 1);
    return true;
  }, 'Backing with her right lever part back (her tail swings as a car\'s does), then the brakes.');
  record('thane_soft', 0, 45, 0, 40, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    if (t.gear === 0) set('gear', 2);
    set('throttle', 0.9);
    shifting(t, set, 1900, 3);
    keepLine(t, set, 0.4);
    return true;
  }, 'Lane A\'s soft section with the dig map on: her wide tracks press broad marks and hardly sink.', {}, true);
  const gx = 65, gz = 120;
  if (surfaceAt(gx, gz) !== 0) throw new Error(`expected grass at ${gx}, ${gz}`);
  record('thane_grass_pivot', gx, gz, 0, 14, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    set('throttle', 1);
    set('steer', -1);
    return true;
  }, 'On the grass between the lanes, the dig map on: turned hard on the spot, her tracks scrub and tear the turf.', {}, true);
  record('thane_thrown', 90, 150, 0, 30, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    if (t.gear === 0) set('gear', 1);
    set('throttle', time < 20 ? 0.15 : 0);
    if (time >= 20) set('brake', 1);
    return true;
  }, 'Her left track thrown, its tensioner backed off: in first at a crawl her sprocket walks it back on (a clunk); her bare road wheels roll hard till then.', { faults: [['trackL', 'thrown', 1]], slack: [true, false] });
  record('thane_slack_throw', 90, 160, 0, 12, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    set('throttle', 1);
    set('steer', 1);
    return true;
  }, 'Her right track slack and turned hard on the spot: it is thrown (a clunk), and that side drives nothing after.', { slack: [false, true] });
  record('thane_seized', 90, 140, 0, 20, (t, time, set) => {
    if (starting(t, time, set)) return true;
    set('handbrake', false);
    if (t.gear === 0) set('gear', 1);
    set('throttle', 0.8);
    shifting(t, set, 1900, 3);
    return true;
  }, 'A seized road wheel on her right: the track is dragged over it, and her steering gear holds her straight against it.', { faults: [['trackR', 'seized', 1]] });
}, 600000);
