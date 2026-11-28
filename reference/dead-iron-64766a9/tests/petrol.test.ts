import { describe, expect, it } from 'vitest';
import { faultIn, ownPart, slotOf } from '../src/sim/catalogue';
import { conditionFits, faultDef, faultsAtStart } from '../src/sim/faults';
import { mechanicHint } from '../src/sim/hints';
import { isPetrol, sparkAtLead } from '../src/sim/ignition';
import { Simulation, TRUCK_ID } from '../src/sim/simulation';
import { SPECS, specOf } from '../src/sim/specs';
import { exhaustSmoke } from '../src/sim/systems';
import { newTruck } from '../src/sim/vehicle';
import type { Condition, TruckState } from '../src/sim/world';
import { fitPetrolFour, PETROL_FOUR } from './helpers';

/**
 * THE PETROL ENGINE (run 2, P4; sim/ignition.ts, CONFIG engine.ignition): the petrol four
 * (CONFIG.engines.petrolFour: the Lochaber Scout's engine until change set 188, when she became a
 * diesel; here put into a Scout, as an engine swap will) is lit by a spark. Her ignition (the master switch) stops her; her choke starts her cold; her
 * carburettor fills itself as she cranks; and her spark can fail at the coil, the points, the cap
 * or the plugs: the spark tester tells which.
 */
const DT = 1 / 60;

function scout(condition: Condition = 'neglected'): { sim: Simulation; t: () => TruckState; set: (c: string, v: number, ref?: string) => void; run: (s: number, each?: (t: TruckState) => void) => void } {
  const sim = new Simulation();
  sim.state.trucks[TRUCK_ID] = fitPetrolFour(newTruck(TRUCK_ID, 90, 100, 0, condition, 0, undefined, 'scout'));
  sim.addPlayer('p', 'T');
  const t = () => sim.state.trucks[TRUCK_ID];
  const set = (c: string, v: number, ref?: string) => sim.step([{ playerId: 'p', targetId: TRUCK_ID, control: c, value: v, ...(ref ? { ref } : {}) }], DT);
  const run = (s: number, each?: (t: TruckState) => void) => {
    for (let i = 0; i < Math.round(s / DT); i++) {
      sim.step([], DT);
      each?.(t());
    }
  };
  return { sim, t, set, run };
}

/** Ignition on, the choke as asked, the starter held until she fires: did she, and is she running after. */
function start(w: ReturnType<typeof scout>, choke: boolean, seconds = 6): { fired: boolean; running: boolean } {
  w.set('master', 1);
  w.set('stop', choke ? 1 : 0);
  w.set('starter', 1);
  let fired = false;
  w.run(seconds, (t) => {
    if (t.engine.running && !fired) {
      fired = true;
      w.set('starter', 0);
    }
  });
  w.set('starter', 0);
  w.run(2);
  return { fired, running: w.t().engine.running };
}

describe('the petrol engine', () => {
  it('no kind is petrol; the petrol four brings its carburettor, plugs, distributor and coil with it, in place of the injection pump', () => {
    for (const kind of Object.keys(SPECS)) expect(isPetrol(SPECS[kind]), kind).toBe(false);
    expect(ownPart('scout', 'engine')).toBe('engine:diesel-light');
    expect(slotOf('scout', 'injection')).toBeDefined();
    expect(slotOf('scout', 'carburettor')).toBeUndefined();
    const t = scout().t();
    expect(isPetrol(specOf(t))).toBe(true);
    for (const s of ['carburettor', 'plugs', 'distributor', 'coil']) expect(slotOf(t, s), s).toBeDefined();
    expect(slotOf(t, 'injection')).toBeUndefined();
    expect(ownPart(t, 'coil')).toBe('coil:petrol');
    expect(slotOf('ranger', 'plugs')).toBeUndefined();
  });

  it('starts cold on her choke, will not with it in, and runs rich and black if it is left out warm', () => {
    expect(start(scout(), false).fired, 'choke in, cold').toBe(false);
    const w = scout();
    expect(start(w, true)).toEqual({ fired: true, running: true });
    w.run(6);
    // Warm, choke still out: black smoke.
    expect(exhaustSmoke(w.t()).black).toBeGreaterThan(0.3);
    expect(mechanicHint(w.t(), w.sim.state).notice).toMatch(/choke/);
    w.set('stop', 0);
    w.run(1);
    expect(exhaustSmoke(w.t()).black).toBeLessThan(0.3);
  });

  it('stops when her ignition goes off (no stop lever on a petrol engine)', () => {
    const w = scout('healthy');
    expect(start(w, false).running).toBe(true);
    const stops = w.sim.state.events.length;
    w.set('master', 0);
    w.run(3);
    expect(w.t().engine.running).toBe(false);
    expect(w.sim.state.events.slice(stops).some((e) => e.kind === 'stop')).toBe(true);
    // (Pulling the knob, her choke, does not stop her.)
    const v = scout('healthy');
    start(v, false);
    v.set('stop', 1);
    v.run(3);
    expect(v.t().engine.running).toBe(true);
  });

  it('a dry carburettor fills as she cranks: no bleeding, she catches after a few seconds', () => {
    const w = scout();
    w.t().systems.primed = 0;
    expect(start(w, true, 8)).toEqual({ fired: true, running: true });
  });

  it('starting spray lights a petrol engine only with a spark', () => {
    const w = scout();
    faultDef('deadCoil')!.deal(w.t(), () => 1);
    w.t().systems.ether = 1.5;
    expect(start(w, true).fired).toBe(false);
    const v = scout();
    v.t().systems.primed = 0;
    v.t().systems.tank = 0;
    v.t().systems.ether = 1.5;
    expect(start(v, true).fired, 'no fuel, but a spark and the spray').toBe(true);
  });
});

describe('the spark tester and the ignition faults', () => {
  /** What the tester clipped on a lead sees, as the model gives it (her ignition on). */
  const spark = (t: TruckState): number => {
    t.master = true;
    return sparkAtLead(t, 24);
  };
  const fires = specOf({ spec: 'scout' }).engine.ignition.spark.fires;

  it('clips on a petrol engine\'s plug lead only, with her bonnet up', () => {
    const w = scout();
    w.t().bonnet = [true, true];
    Object.assign(w.sim.state.items.tester, { place: 'held', holder: 'p', hand: 1 });
    w.set('gaugeOn', 2, 'tester');
    expect(w.sim.state.items.tester).toMatchObject({ place: 'fitted', cyl: 2 });
    // Not on a diesel.
    const sim = new Simulation('neglected');
    sim.state.trucks[TRUCK_ID].bonnet = [true, true];
    Object.assign(sim.state.items.tester, { place: 'held', holder: 'p', hand: 1 });
    sim.step([{ playerId: 'p', targetId: TRUCK_ID, control: 'gaugeOn', value: 0, ref: 'tester' }], DT);
    expect(sim.state.items.tester.place).toBe('held');
  });

  it('tells them apart: dead coil and dirty points give no spark at the lead; fouled plugs a good one', () => {
    expect(spark(scout().t())).toBeGreaterThanOrEqual(fires);
    const coil = scout();
    faultDef('deadCoil')!.deal(coil.t(), () => 1);
    expect(spark(coil.t())).toBe(0);
    const points = scout();
    faultDef('dirtyPoints')!.deal(points.t(), () => 1);
    expect(spark(points.t())).toBeLessThan(fires);
    const plugs = scout();
    faultDef('fouledPlugs')!.deal(plugs.t(), () => 1);
    expect(spark(plugs.t())).toBeGreaterThanOrEqual(fires);
    // And the ignition off: nothing.
    const off = scout();
    expect(sparkAtLead(off.t(), 24)).toBe(0);
  });

  it('the points are cleaned with the screwdriver in your hand, her bonnet up', () => {
    const w = scout();
    faultDef('dirtyPoints')!.deal(w.t(), () => 1);
    // No screwdriver: nothing.
    w.t().bonnet = [true, true];
    for (let i = 0; i < 60; i++) w.set('cleanPoints', DT);
    expect(faultIn(w.t(), 'distributor', 'points')).toBe(1);
    Object.assign(w.sim.state.items.screwdriver, { place: 'held', holder: 'p', hand: 1 });
    for (let i = 0; i < 60 * 5; i++) w.set('cleanPoints', DT);
    expect(faultIn(w.t(), 'distributor', 'points')).toBe(0);
    expect(spark(w.t())).toBeGreaterThanOrEqual(fires);
  });

  it('fouled plugs: she will not start; a new set in and she does', () => {
    // (A swapped-in petrol four's plugs are slots of hers but no place to take off yet (change set
    // 177: the register follows her kind's drawing), so the new set is put straight in.)
    const w = scout();
    faultDef('fouledPlugs')!.deal(w.t(), () => 1);
    expect(start(w, true).fired).toBe(false);
    delete w.t().fit!.plugs;
    expect(faultIn(w.t(), 'plugs', 'fouled')).toBe(0);
    expect(start(w, true).running).toBe(true);
  });

  it('the mechanic names each by what the tester shows', () => {
    for (const [f, words] of [['deadCoil', /coil is dead/], ['dirtyPoints', /points/], ['crackedCap', /cap is cracked/], ['fouledPlugs', /fouled/]] as const) {
      const w = scout();
      faultDef(f)!.deal(w.t(), () => 1);
      w.t().master = true;
      expect(mechanicHint(w.t(), w.sim.state).notice, f).toMatch(words);
    }
  });
});

describe('which faults a kind can have', () => {
  it('a petrol engine\'s ignition faults are never dealt to a diesel, nor a stop lever to a petrol engine (her points are dirty instead)', () => {
    const petrol = { spec: 'scout', fit: { engine: PETROL_FOUR } };
    for (const c of ['coil', 'points', 'cap', 'plugs'] as Condition[]) {
      expect(conditionFits(c, petrol), c).toBe(true);
      expect(conditionFits(c, 'ranger'), c).toBe(false);
      expect(conditionFits(c, 'scout'), `${c}: the diesel Scout`).toBe(false);
    }
    const t = fitPetrolFour(newTruck('t', 0, 0, 0, 'neglected', 0, undefined, 'scout'));
    faultsAtStart(t, 'stop');
    expect(t.systems.stopSeized).toBe(false);
    expect(faultIn(t, 'distributor', 'points')).toBeGreaterThan(0.8);
    expect(conditionFits('stop', petrol)).toBe(true);
  });
});
