import { describe, expect, it } from 'vitest';
import { faultIn, ownPart, slotOf } from '../src/sim/catalogue';
import { SPECS, specOf } from '../src/sim/specs';
import { FAULTS, faultApplies, faultDef, faultsOf } from '../src/sim/faults';
import { isPetrol, sparkAtLead } from '../src/sim/ignition';
import { newTruck } from '../src/sim/vehicle';
import { gaugeReadings } from '../src/sim/gauges';
import { mechanicHint } from '../src/sim/hints';
import { allOut, placeOf } from '../src/sim/parts';
import { orderPart } from '../src/sim/shop';
import { exhaustSmoke } from '../src/sim/systems';
import type { TruckState } from '../src/sim/world';
import { allInStock, fitPetrolFour, PETROL_FOUR, worldAt } from './helpers';

/**
 * THE FAULT MODEL (run 2, P2; sim/faults.ts): EVERY fault on the list, dealt onto a truck that
 * has stood (`neglected`), shows its symptoms through the model; its fix, done with the same
 * intents the hands send, clears it and she runs. A fault added to the list without a case
 * here fails the first test.
 */
type World = ReturnType<typeof worldAt>;

/**
 * The first kind a fault can be had on (the diesel faults on the Ranger); a petrol engine's on a
 * Scout with the petrol four in her (`PETROL`: no kind is petrol since change set 188).
 */
const PETROL = 'scout+petrolFour';
const kindFor = (id: string): string => Object.keys(SPECS).find((k) => faultApplies(faultDef(id)!, k)) ?? (faultApplies(faultDef(id)!, { spec: 'scout', fit: { engine: PETROL_FOUR } }) ? PETROL : undefined)!;

/** A truck that has stood, of the first kind that can have the fault, with it dealt at its worst (`random` 1). */
function withFault(id: string): World {
  const w = worldAt(90, 100, 0, 'neglected');
  const kind = kindFor(id);
  if (kind === PETROL) w.sim.state.trucks[w.truck().id] = fitPetrolFour(newTruck(w.truck().id, 90, 100, 0, 'neglected', 0, undefined, 'scout'));
  else if (kind !== w.truck().spec) w.sim.state.trucks[w.truck().id] = newTruck(w.truck().id, 90, 100, 0, 'neglected', 0, undefined, kind);
  const t = w.truck();
  faultDef(id)!.deal(t, () => 1);
  // (The player holds the spanner: for bolts and the bleed screw.)
  Object.assign(w.sim.state.items.spanner, { place: 'held', holder: 'p1', hand: 1 });
  return w;
}

/** Master on, stop in (a petrol engine: choke out), hold the starter: what happened. */
function crank(w: World, seconds = 6): { fired: boolean; running: boolean; top: number; smoke: number; lowVolts: number; clunks: number; clicks: number } {
  const petrol = isPetrol(specOf(w.truck()));
  w.set('master', 1);
  w.set('stop', petrol ? 1 : 0);
  w.run(0.5);
  let seen = w.sim.state.seq;
  let clunks = 0;
  let clicks = 0;
  let fired = false;
  let top = 0;
  let smoke = 0;
  let lowVolts = 99;
  w.set('starter', 1);
  w.run(seconds, (t) => {
    if (t.engine.running) fired = true;
    if (!fired) {
      top = Math.max(top, t.engine.rpm);
      smoke = Math.max(smoke, exhaustSmoke(t).white);
    }
    lowVolts = Math.min(lowVolts, gaugeReadings(t).volts);
    for (const e of w.sim.state.events) if (e.seq > seen) (e.kind === 'clunk' ? clunks++ : e.kind === 'click' ? clicks++ : 0);
    seen = w.sim.state.seq;
    if (t.engine.running) w.set('starter', 0);
  });
  w.set('starter', 0);
  w.run(2);
  // (A petrol engine caught: run her warm on the choke, then push it back in, as a driver does.)
  if (petrol && w.truck().engine.running) {
    w.run(4);
    w.set('stop', 0);
    w.run(0.5);
  }
  return { fired, running: w.truck().engine.running, top, smoke, lowVolts, clunks, clicks };
}

/** Ten seconds pulling in low first, foot down: does she keep going? */
function underLoad(w: World): boolean {
  w.set('handbrake', 0);
  w.set('range', 0);
  w.set('gear', 1);
  w.set('throttle', 1);
  let alive = true;
  w.run(10, (t) => (alive = alive && t.engine.running));
  w.set('throttle', 0);
  w.set('gear', 0);
  w.set('handbrake', 1);
  w.run(1);
  return alive;
}

/** Her part at `place` out with the spanner and a new one from the board on, bolted up. */
function changePart(w: World, place: string): void {
  const t = w.truck();
  t.bonnet = [true, true];
  // (The Ranger's radiator is under her bonnet's top: off first, and back after.)
  const over = (placeOf(t.spec, place)!.under ?? []).filter((u) => !t.gone.includes(u));
  for (const id of [...over, place]) {
    t.unbolted[id] = allOut(placeOf(t.spec, id)!);
    w.set('partOff', 1);
    w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'partOff', value: 0, ref: id }], 1 / 60);
    const o = Object.values(w.sim.state.parts).find((q) => q.place === id && q.where === 'held')!;
    w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'partLay', value: 0, ref: o.id, args: [t.pos[0] + 5, t.pos[2] + 3, 0] }], 1 / 60);
  }
  w.sim.state.rewards!.total = 10000;
  allInStock(w.sim.state);
  const id = orderPart(w.sim.state, t.spec, place, false)!;
  w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'partTake', value: 0, ref: id }], 1 / 60);
  w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'partFit', value: 0, ref: id }], 1 / 60);
  expect(t.gone, `${place} on`).not.toContain(place);
  delete t.unbolted[place];
  for (const u of over) {
    const o = Object.values(w.sim.state.parts).find((q) => q.place === u && q.from === t.id)!;
    w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'partTake', value: 0, ref: o.id }], 1 / 60);
    w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'partFit', value: 0, ref: o.id }], 1 / 60);
    delete t.unbolted[u];
  }
  t.bonnet = [false, false];
}

/**
 * A new part straight into her slot: for a swapped-in petrol four's carburettor, plugs, distributor
 * and coil, slots of hers but no places to take off yet (change set 188: the parts register
 * follows her kind's drawing). The model is the same: her own part, sound.
 */
function newInSlot(w: World, slot: string): void {
  delete w.truck().fit![slot];
}

/** Bleed the air out: screw open, prime until it runs solid, screw shut. */
function bleed(w: World): void {
  w.set('bleed', 1);
  w.run(0.1);
  for (let i = 0; i < 40; i++) {
    w.set('prime', 1);
    w.run(0.1);
  }
  w.set('bleed', 0);
  w.run(0.1);
}

interface Case {
  /** What she does with the fault (asserted inside). */
  symptoms(w: World): void;
  /** Putting it right, as the hands would. */
  fix(w: World): void;
  /** After the fix: (default) she starts and pulls under load. */
  after?(w: World): void;
}

const startsAndPulls = (w: World): void => {
  const r = crank(w);
  expect(r.fired, 'starts after the fix').toBe(true);
  expect(r.running, 'and keeps running').toBe(true);
  expect(underLoad(w), 'and pulls').toBe(true);
};

/**
 * A new engine in her (a worn or seized one cannot be mended in the field). Until the wrecker's
 * crane lifts engines (PLAN.md P7), this stands in for the swap: her engine slot holds a new one.
 */
function newEngine(w: World): void {
  const t = w.truck();
  t.fit = { ...(t.fit ?? {}), engine: { part: ownPart(t.spec, 'engine')!, wear: 0, faults: {} } };
}

/** A wheel changed for a new one from the board, as the hands do it: the nuts cracked, the jack under, up, the wheel off and the new one on, nuts in, the jack down and away. */
function changeWheel(w: World, k: number): void {
  const t = w.truck();
  const slot = `wheel${k}`;
  w.sim.state.items['jack#t'] = { id: 'jack#t', kind: 'jack', place: 'held', holder: 'p1', hand: 1, amount: 0, on: null };
  w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'jackOn', value: k, ref: 'jack#t' }], 1 / 60);
  const n = placeOf(t.spec, slot)!.bolts.length;
  for (let i = 0; i < n; i++) w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'bolt', value: i, ref: slot, args: [1] }], 1 / 60);
  for (let i = 0; i < 300; i++) w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'jack', value: 1 / 60, args: [k] }], 1 / 60);
  w.run(0.5);
  w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'partOff', value: 0, ref: slot }], 1 / 60);
  expect(t.gone, `${slot} off`).toContain(slot);
  const old = Object.values(w.sim.state.parts).find((q) => q.place === slot && q.where === 'held')!;
  w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'partLay', value: 0, ref: old.id, args: [t.pos[0] + 5, t.pos[2] + 3, 0] }], 1 / 60);
  w.sim.state.rewards!.total = 10000;
  allInStock(w.sim.state);
  const id = orderPart(w.sim.state, t.spec, slot, false)!;
  w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'partTake', value: 0, ref: id }], 1 / 60);
  w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'partFit', value: 0, ref: id }], 1 / 60);
  expect(t.gone, `${slot} on`).not.toContain(slot);
  for (let i = 0; i < n; i++) w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'bolt', value: i, ref: slot, args: [0] }], 1 / 60);
  for (let i = 0; i < 400; i++) w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'jack', value: -1 / 60, args: [k] }], 1 / 60);
  w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'itemTake', value: 1, ref: 'jack#t' }], 1 / 60);
  expect(t.jacks?.[k], 'the jack away').toBeUndefined();
  w.run(1);
}

/** The foot pump on a wheel for `seconds`. */
function pump(w: World, k: number, seconds = 6): void {
  Object.assign(w.sim.state.items.pump, { place: 'held', holder: 'p1', hand: 0 });
  for (let i = 0; i < seconds * 60; i++) w.sim.step([{ playerId: 'p1', targetId: w.truck().id, control: 'inflate', value: 0.01, args: [k] }], 1 / 60);
}

/** An intent with arguments, from the player (the track jobs name a side). */
const send = (w: World, control: string, value: number, args: number[], ref?: string): void => w.sim.step([{ playerId: 'p1', targetId: w.truck().id, control, value, args, ...(ref ? { ref } : {}) }], 1 / 60);
/** A tank driven off in first for `s` seconds with the steering at rest: how far her heading swung (rad) and how far she got (m). */
function driveOff(w: World, s: number, steer = 0): { swung: number; went: number; torque: number } {
  const from = [...w.truck().pos];
  let swung = 0;
  let torque = 0;
  w.set('handbrake', 0);
  w.set('gear', 1);
  w.set('throttle', 1);
  w.set('steer', steer);
  w.run(s, (t) => {
    swung += t.angVel[1] / 60;
    torque = t.engine.torque;
  });
  w.set('throttle', 0);
  w.set('steer', 0);
  w.set('gear', 0);
  w.set('handbrake', 1);
  w.run(2);
  return { swung, went: Math.hypot(w.truck().pos[0] - from[0], w.truck().pos[2] - from[2]), torque };
}
/** A thrown track walked back on: its tensioner backed off, crept straight at tick-over in first, done up again. */
function walkOn(w: World, side: number): void {
  send(w, 'trackSlack', 1, [side]);
  w.set('handbrake', 0);
  w.set('gear', 1);
  // (A little accelerator: at tick-over her clutch is out.)
  w.set('throttle', 0.15);
  w.run(14);
  w.set('throttle', 0);
  w.set('gear', 0);
  w.set('handbrake', 1);
  w.run(1);
  send(w, 'trackSlack', 0, [side]);
}
const runsStraight = (w: World): void => {
  const d = driveOff(w, 5);
  expect(Math.abs(d.swung), 'she runs straight').toBeLessThan(0.08);
  expect(d.went, 'and gets along').toBeGreaterThan(4);
  // And she answers her steering again.
  expect(driveOff(w, 5, -1).swung, 'she steers').toBeGreaterThan(1);
};

const CASES: Record<string, Case> = {
  drownedEngine: {
    symptoms(w) {
      // Locked: the solenoid goes in and nothing turns, however good her batteries.
      const r = crank(w);
      expect(r.fired).toBe(false);
      expect(r.top).toBeLessThan(5);
      expect(r.clunks, 'the solenoid goes in').toBe(1);
      expect(mechanicHint(w.truck(), w.sim.state).notice).toMatch(/water/);
    },
    fix(w) {
      // Bonnet up, the injectors cracked with the spanner, and turned over: the water blows out.
      const t = w.truck();
      t.bonnet = [true, true];
      w.set('crack', 1);
      const r = crank(w, 8);
      expect(r.fired, 'cracked, she cannot fire').toBe(false);
      expect(r.top, 'but she turns').toBeGreaterThan(60);
      expect(faultIn(t, 'engine', 'water')).toBe(0);
      w.set('crack', 0);
      w.run(0.2);
      t.bonnet = [false, false];
    },
  },
  thrownTrack: {
    symptoms(w) {
      expect(crank(w, 10).running, 'she starts as ever').toBe(true);
      // Her right track is off: she drives on her left alone, and no longer answers her steering
      // (her right lever hard back for six seconds, she has hardly turned; with both tracks she would be half way round).
      const d = driveOff(w, 6, 1);
      expect(Math.abs(d.swung), 'she does not answer her steering').toBeLessThan(0.3);
      expect(d.went, 'though she goes').toBeGreaterThan(4);
      // (Her left lever pulled holds back the only track that drives: she stops, and does not turn either. Change set 220.)
      const held = driveOff(w, 4, -1);
      expect(Math.abs(held.swung)).toBeLessThan(0.3);
      expect(held.went).toBeLessThan(1.5);
      // Crept straight with the tensioner still tight, it does not go back on.
      w.set('handbrake', 0);
      w.set('gear', 1);
      w.set('throttle', 0.15);
      w.run(6);
      w.set('throttle', 0);
      w.set('gear', 0);
      w.set('handbrake', 1);
      expect(faultIn(w.truck(), 'trackR', 'thrown')).toBe(1);
    },
    fix: (w) => walkOn(w, 1),
    after: runsStraight,
  },
  brokenTrack: {
    symptoms(w) {
      expect(crank(w, 10).running, 'she starts as ever').toBe(true);
      expect(Math.abs(driveOff(w, 6, 1).swung), 'she does not answer her steering').toBeLessThan(0.3);
      // A parted track does not walk back on, slack or not.
      walkOn(w, 1);
      expect(faultIn(w.truck(), 'trackR', 'thrown')).toBe(1);
    },
    fix(w) {
      // A spare link in the hand, fitted at the break: the track is whole, and still off her.
      w.sim.state.items.link = { ...w.sim.state.items.spanner, id: 'link', kind: 'link', amount: 2, hand: 0 };
      send(w, 'trackLink', 1, [1], 'link');
      expect(w.sim.state.items.link.amount, 'a link used').toBe(1);
      expect(faultIn(w.truck(), 'trackR', 'thrown'), 'whole, but off her').toBe(1);
      walkOn(w, 1);
    },
    after: runsStraight,
  },
  seizedRoadWheel: {
    symptoms(w) {
      expect(crank(w, 10).running, 'she starts as ever').toBe(true);
      const seized = driveOff(w, 6);
      const sound = withFault('seizedRoadWheel');
      for (const k of ['trackL', 'trackR']) if (sound.truck().fit?.[k]) sound.truck().fit![k].faults.seized = 0;
      crank(sound, 10);
      // The engine works much harder to drag the track over the wheel that will not turn; she still runs straight.
      expect(seized.torque, 'she labours').toBeGreaterThan(driveOff(sound, 6).torque + 100);
      expect(Math.abs(seized.swung)).toBeLessThan(0.1);
    },
    fix(w) {
      for (let i = 0; i < 3; i++) send(w, 'wheelOil', 1, [1]);
    },
    after: runsStraight,
  },
  jammedSelector: {
    symptoms(w) {
      crank(w);
      w.set('gear', 1);
      w.run(0.2);
      expect(w.truck().gear, 'the lever will not move').toBe(0);
    },
    fix(w) {
      w.set('selectorOil', 1);
      for (let i = 0; i < 8; i++) {
        w.set('gear', 1);
        w.run(0.1);
      }
      w.set('gear', 0);
      w.run(0.1);
    },
  },
  strippedGearbox: {
    symptoms(w) {
      const r = crank(w);
      expect(r.running, 'she starts as ever').toBe(true);
      const t = w.truck();
      w.set('handbrake', 0);
      w.set('range', 0);
      w.set('gear', 1);
      w.set('throttle', 0.7);
      w.run(3);
      expect(t.gear, 'the lever goes in').toBe(1);
      expect(Math.abs(t.speed), 'and nothing drives her').toBeLessThan(0.05);
      expect(t.engine.rpm, 'the engine revs free').toBeGreaterThan(1200);
      w.set('throttle', 0);
      w.set('gear', 0);
      w.set('stop', 1);
      w.run(3);
    },
    // (A workshop job: the board's gearbox put in her slot stands in for it.)
    fix(w) {
      const t = w.truck();
      t.fit = { ...(t.fit ?? {}), gearbox: { part: ownPart(t.spec, 'gearbox')!, wear: 0, faults: {} } };
    },
  },
  stuckBrakes: {
    symptoms(w) {
      crank(w);
      w.set('handbrake', 0);
      w.set('range', 0);
      w.set('gear', 1);
      w.set('throttle', 0.6);
      w.run(1);
      // (Dragged: the rear wheels turn slower than the front.)
      const t = w.truck();
      expect(Math.abs(t.wheels[2].omega)).toBeLessThan(Math.abs(t.wheels[0].omega) + 0.01);
      w.set('throttle', 0);
      w.set('gear', 0);
    },
    fix(w) {
      // Driven to and fro in low range: they wear free.
      for (const g of [1, -1, 1, -1]) {
        w.set('gear', g);
        w.set('throttle', 0.8);
        w.run(10);
      }
      w.set('throttle', 0);
      w.set('gear', 0);
      w.set('handbrake', 1);
      w.run(1);
    },
    after(w) {
      expect(underLoad(w)).toBe(true);
    },
  },
  slackHandbrake: {
    symptoms(w) {
      // Stood on the proving ground's hill (1 in 6), the handbrake on, out of gear: she rolls away.
      const t = w.truck();
      const there = newTruck(t.id, 40, 10, 0, 'neglected');
      Object.assign(t, { pos: there.pos, quat: there.quat, wheels: there.wheels.map((x, i) => ({ ...x, pressure: t.wheels[i].pressure })) });
      w.set('handbrake', 1);
      w.set('gear', 0);
      const z = t.pos[2];
      w.run(5);
      expect(w.truck().pos[2] - z, 'rolls back down the hill').toBeGreaterThan(3);
    },
    fix(w) {
      // Chocked, and the spanner on the adjuster (four turns); then she holds on her handbrake.
      for (let k = 0; k < 4; k++) w.sim.step([{ playerId: 'p1', targetId: w.truck().id, control: 'handbrakeAdjust', value: 1 }], 1 / 60);
      const t = w.truck();
      const there = newTruck(t.id, 40, 10, 0, 'neglected');
      Object.assign(t, { pos: there.pos, quat: there.quat, vel: [0, 0, 0] });
      w.run(1);
      const z = t.pos[2];
      w.run(4);
      expect(Math.abs(w.truck().pos[2] - z), 'holds').toBeLessThan(0.3);
    },
  },
  flatTyre: {
    symptoms(w) {
      expect(w.truck().wheels[2].pressure).toBe(0);
      expect(mechanicHint(w.truck(), w.sim.state).notice).toMatch(/down on her/);
    },
    fix: (w) => pump(w, 2),
  },
  perishedTyre: {
    symptoms(w) {
      pump(w, 3);
      expect(w.truck().wheels[3].pressure).toBeGreaterThan(0.99);
      w.run(60);
      expect(w.truck().wheels[3].pressure, 'down again').toBeLessThan(0.8);
    },
    fix: (w) => changeWheel(w, 3),
  },
  missingTyre: {
    symptoms(w) {
      pump(w, 1);
      expect(w.truck().wheels[1].pressure, 'nothing to pump up').toBe(0);
    },
    fix: (w) => changeWheel(w, 1),
  },
  brokenWheel: {
    symptoms(w) {
      pump(w, 0);
      expect(w.truck().wheels[0].pressure).toBe(0);
    },
    fix: (w) => changeWheel(w, 0),
  },
  deadCoil: {
    symptoms(w) {
      const r = crank(w);
      expect(r.fired).toBe(false);
      expect(r.top).toBeGreaterThan(150);
      // No spark at any lead; not even the spray lights her.
      expect(sparkAtLead(w.truck(), 24)).toBe(0);
      w.truck().systems.ether = 1.5;
      expect(crank(w).fired).toBe(false);
    },
    fix: (w) => newInSlot(w, 'coil'),
  },
  dirtyPoints: {
    symptoms(w) {
      expect(crank(w).fired).toBe(false);
      expect(sparkAtLead(w.truck(), 24)).toBeLessThan(specOf(w.truck()).engine.ignition.spark.fires);
    },
    fix(w) {
      // The screwdriver to the points, her bonnet up, for a few seconds.
      const t = w.truck();
      t.bonnet = [true, true];
      Object.assign(w.sim.state.items.screwdriver, { place: 'held', holder: 'p1', hand: 0 });
      for (let i = 0; i < 60 * 5; i++) w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'cleanPoints', value: 1 / 60 }], 1 / 60);
      t.bonnet = [false, false];
    },
  },
  crackedCap: {
    symptoms(w) {
      // (She may cough and catch; she does not keep going.)
      const r = crank(w);
      expect(r.running).toBe(false);
    },
    fix: (w) => newInSlot(w, 'distributor'),
  },
  fouledPlugs: {
    symptoms(w) {
      expect(crank(w).fired).toBe(false);
      // (The spark gets to the leads: it is the plugs that do not fire.)
      expect(sparkAtLead(w.truck(), 24)).toBeGreaterThanOrEqual(specOf(w.truck()).engine.ignition.spark.fires);
    },
    fix: (w) => newInSlot(w, 'plugs'),
  },
  lowCompression: {
    symptoms(w) {
      const t = w.truck();
      // She spins over freely, fuel reaching her (white smoke), and never fires cold.
      const r = crank(w);
      expect(r.fired).toBe(false);
      expect(r.top).toBeGreaterThan(165);
      expect(r.smoke).toBeGreaterThan(0.3);
      // A second of starting spray and she catches, and runs on her diesel once warm.
      t.systems.ether = 1;
      const s = crank(w);
      expect(s.fired, 'on the spray').toBe(true);
      w.run(20);
      expect(t.engine.running, 'and runs on').toBe(true);
      // Weak: grey smoke running.
      expect(exhaustSmoke(t).white).toBeGreaterThan(0.1);
      w.set('stop', 1);
      w.run(4);
    },
    fix: newEngine,
  },
  seizedEngine: {
    symptoms(w) {
      const r = crank(w);
      expect(r.fired).toBe(false);
      expect(r.top).toBeLessThan(5);
      expect(r.clunks, 'the solenoid goes in').toBe(1);
      expect(r.clicks).toBe(0);
      // (The starter strains against it: it draws, the volts sag.)
      expect(r.lowVolts).toBeLessThan(23.5);
      // No spray turns her either.
      w.truck().systems.ether = 1.5;
      expect(crank(w).fired).toBe(false);
    },
    fix: newEngine,
  },
  flatBatteries: {
    symptoms(w) {
      const r = crank(w);
      expect(r.fired).toBe(false);
      // (Clicks as the volts collapse, or a groan too slow to fire.)
      expect(r.lowVolts).toBeLessThan(18);
    },
    fix: (w) => w.set('fitBatteries', 1),
  },
  gummedCarb: {
    symptoms(w) {
      // She fires, slowly; but left at tick-over, she misses and dies.
      const t = w.truck();
      t.systems.primed = 0.2;
      const r = crank(w, 10);
      expect(r.fired, 'she fires in the end').toBe(true);
      // (Choke in, at tick-over.)
      w.set('stop', 0);
      w.set('handThrottle', 0);
      w.run(20);
      expect(t.engine.running, 'she will not idle').toBe(false);
    },
    fix: (w) => newInSlot(w, 'carburettor'),
  },
  seizedStarter: {
    symptoms(w) {
      const r = crank(w);
      expect(r.fired).toBe(false);
      expect(r.top).toBeLessThan(5);
      expect(r.clunks).toBe(1);
      expect(r.clicks).toBe(0);
    },
    fix: (w) => changePart(w, 'starter'),
  },
  weakStarter: {
    symptoms(w) {
      const r = crank(w);
      expect(r.fired).toBe(false);
      expect(r.top).toBeGreaterThan(50);
      expect(r.top).toBeLessThan(115);
      expect(r.lowVolts).toBeGreaterThan(23);
    },
    fix: (w) => changePart(w, 'starter'),
  },
  emptyTank: {
    symptoms(w) {
      // (The line is still full: she runs on what is in it, then the lift pump draws air and she dies.)
      crank(w);
      w.set('handThrottle', 0.5);
      w.run(90);
      expect(w.truck().engine.running).toBe(false);
      expect(w.truck().systems.primed).toBeLessThan(0.5);
      w.set('handThrottle', 0);
    },
    fix(w) {
      w.set('addFuel', 40);
      w.run(0.1);
      bleed(w);
    },
    after(w) {
      startsAndPulls(w);
      w.set('handThrottle', 0.5);
      w.run(90);
      expect(w.truck().engine.running).toBe(true);
    },
  },
  airInLine: {
    symptoms(w) {
      const r = crank(w);
      expect(r.fired).toBe(false);
      expect(r.top).toBeGreaterThan(120);
      expect(r.smoke, 'no fuel: no smoke').toBe(0);
    },
    fix: bleed,
  },
  waterInFilter: {
    symptoms(w) {
      const r = crank(w);
      expect(r.fired).toBe(false);
      expect(r.top).toBeGreaterThan(120);
      // (Unlike air, or a stop lever at stop: the water goes through as white mist.)
      expect(r.smoke).toBeGreaterThan(0.3);
    },
    fix(w) {
      w.set('drainTap', 1);
      w.run(12);
      expect(faultIn(w.truck(), 'fuelFilter', 'water')).toBe(0);
      w.set('drainTap', 0);
      w.run(0.1);
      // (Air came in while it ran: she wants bleeding now.)
      expect(w.truck().systems.primed).toBeLessThan(0.95);
      bleed(w);
    },
  },
  seizedStop: {
    symptoms(w) {
      const r = crank(w);
      expect(r.fired).toBe(false);
      expect(r.smoke).toBe(0);
    },
    fix(w) {
      w.set('stopOil', 1);
      for (let i = 0; i < 20; i++) {
        w.set('stopWork', 1);
        w.run(0.05);
      }
    },
  },
  oilLeak: {
    symptoms(w) {
      const t = w.truck();
      t.systems.oilLevel = 0.9;
      w.run(120);
      expect(t.systems.oilLevel, 'standing, she weeps').toBeLessThan(0.88);
      const o0 = t.systems.oilLevel;
      crank(w);
      w.set('handThrottle', 0.5);
      w.run(30);
      w.set('handThrottle', 0);
      expect(o0 - t.systems.oilLevel, 'running, faster').toBeGreaterThan(0.03);
      w.set('stop', 1);
      w.run(3);
    },
    fix(w) {
      // The plug out (the oil runs out of her), and back in with its washer.
      w.set('sumpPlug', 1);
      w.run(60);
      w.set('sumpPlug', 0);
      w.run(0.1);
      // (Fresh oil to the dipstick.)
      w.truck().systems.oilLevel = 0.9;
    },
    after(w) {
      const t = w.truck();
      w.run(180);
      expect(t.systems.oilLevel, 'holds its oil').toBeGreaterThan(0.89);
      startsAndPulls(w);
    },
  },
  radiatorLeak: {
    symptoms(w) {
      const t = w.truck();
      t.systems.coolant = 1;
      w.run(120);
      expect(t.systems.coolant, 'standing, she weeps').toBeLessThan(0.96);
      // Running hot, faster.
      const c0 = t.systems.coolant;
      crank(w);
      t.systems.temp = 95;
      w.set('handThrottle', 0.6);
      w.run(60);
      w.set('handThrottle', 0);
      expect(c0 - t.systems.coolant).toBeGreaterThan((0.04 * 60) / 120);
      w.set('stop', 1);
      w.run(3);
    },
    fix(w) {
      changePart(w, 'radiator');
      // (Filled from the can.)
      w.set('addCoolant', 1);
      w.run(0.1);
    },
    after(w) {
      const t = w.truck();
      expect(t.systems.coolant).toBeGreaterThan(0.95);
      w.run(120);
      expect(t.systems.coolant, 'holds its water').toBeGreaterThan(0.95);
      startsAndPulls(w);
    },
  },
};

describe('the fault model', () => {
  it('has a case here for every fault, and every fault names its system and the part it lives on', () => {
    for (const f of FAULTS) {
      expect(CASES[f.id], `${f.id}: no case`).toBeDefined();
      expect(f.what.length).toBeGreaterThan(10);
      // (Some kind can have it; every kind that can, has its slot.)
      expect(kindFor(f.id), `${f.id}: on no kind`).toBeDefined();
      if (f.slot) for (const kind of Object.keys(SPECS).filter((k) => faultApplies(f, k))) expect(slotOf(kind, f.slot), `${f.id}: ${kind} ${f.slot}`).toBeDefined();
    }
    // Faults live on parts, but for a supply run out.
    expect(FAULTS.filter((f) => !f.slot).map((f) => f.id)).toEqual(['emptyTank']);
  });

  for (const f of FAULTS) {
    it(`${f.id}: its symptoms, and its fix clears it`, () => {
      const w = withFault(f.id);
      const t: TruckState = w.truck();
      expect(faultsOf(t), 'dealt').toContain(f.id);
      CASES[f.id].symptoms(w);
      // The mechanic has something to say about it.
      expect(mechanicHint(t, w.sim.state).notice.length).toBeGreaterThan(10);
      CASES[f.id].fix(w);
      w.run(0.1);
      expect(f.present(t), 'cleared').toBe(0);
      (CASES[f.id].after ?? startsAndPulls)(w);
      expect(faultsOf(t)).not.toContain(f.id);
    });
  }

  it("a fault on a part goes with the part: water in a filter is the filter's, a leak the radiator's", () => {
    const w = withFault('radiatorLeak');
    const t = w.truck();
    t.bonnet = [true, true];
    for (const id of ['bonnetTop', 'radiator']) {
      t.unbolted[id] = allOut(placeOf(t.spec, id)!);
      w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'partOff', value: 0, ref: id }], 1 / 60);
      const o = Object.values(w.sim.state.parts).find((q) => q.place === id && q.where === 'held')!;
      if (id === 'radiator') expect(o.fit?.faults.leak).toBe(1);
      else w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'partLay', value: 0, ref: o.id, args: [t.pos[0] + 5, t.pos[2] + 3, 0] }], 1 / 60);
    }
    expect(faultsOf(t)).not.toContain('radiatorLeak');
  });
});
