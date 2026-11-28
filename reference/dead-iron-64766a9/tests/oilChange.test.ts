import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Intent } from '../src/core/intents';
import { mechanicHint } from '../src/sim/hints';
import { oilPlaces, panUnder } from '../src/sim/oilChange';
import { POWERED } from '../src/sim/specs';
import { TRUCK_ID } from '../src/sim/simulation';
import type { Condition } from '../src/sim/world';
import { DT, startEngine, worldAt } from './helpers';

/**
 * THE OIL CHANGE (change set 233; sim/oilChange.ts): her oil and filter wear and thin her
 * pressure; a pan under her, the sump plug out, the old filter off and a new one on, the plug in,
 * fresh oil in. From the model: nothing is scripted.
 */
type World = ReturnType<typeof worldAt>;
const yard = (c: Condition = 'healthy'): World => worldAt(90, 100, 0, c);
const item = (w: World, control: string, ref: string | undefined, value = 1): void => {
  const i: Intent = { playerId: 'p1', targetId: TRUCK_ID, control, value, ...(ref ? { ref } : {}) };
  w.run(DT);
  w.sim.step([i], DT);
};
const L = CONFIG.tools.cans.sump;

describe('the oil change', () => {
  it('every vehicle with an engine in the parts register has a sump plug and a filter, on her', () => {
    // (The tank's engine is no register place yet: no oil change for her.)
    expect(oilPlaces('thane')).toBeNull();
    for (const kind of POWERED.filter((k) => k !== 'thane')) {
      const P = oilPlaces(kind);
      expect(P, kind).not.toBeNull();
      for (const p of [P!.plug, P!.filter]) {
        expect(p[1], kind).toBeGreaterThan(0.1);
        expect(Math.abs(p[0]), kind).toBeLessThan(1.5);
      }
    }
  });

  it('her oil wears as she runs; worn oil and a clogged filter thin her pressure', () => {
    const fresh = yard();
    const old = yard();
    old.truck().systems.oilAge = 1;
    old.truck().systems.filterAge = 1;
    for (const w of [fresh, old]) {
      startEngine(w);
      w.run(10);
    }
    expect(fresh.truck().systems.oilAge ?? 0).toBeGreaterThan(0);
    expect(old.truck().systems.oilPressure).toBeLessThan(fresh.truck().systems.oilPressure * 0.6);
  });

  it('wrecks start with old oil; the start trucks with fresh', () => {
    expect(yard('neglected').truck().systems.oilAge).toBeGreaterThan(0.7);
    expect(yard().truck().systems.oilAge ?? 0).toBe(0);
  });

  it('the whole change: pan under, plug out, the oil into the pan, a new filter, plug in, fresh oil', () => {
    const w = yard('neglected');
    const sy = () => w.truck().systems;
    const before = sy().oilLevel;
    expect(sy().oilAge).toBeGreaterThan(0.7);
    // The pan under her.
    item(w, 'itemTake', 'drainPan', 1);
    item(w, 'panUnder', 'drainPan', 1);
    expect(panUnder(w.sim.state, w.truck())?.id).toBe('drainPan');
    // The plug out: she drains into the pan, and stays awake to do it with nobody at her.
    item(w, 'sumpPlug', undefined, 1);
    expect(sy().sumpOpen).toBe(true);
    w.run(90);
    expect(sy().oilLevel).toBeLessThan(0.02);
    expect(w.sim.state.items.drainPan.amount).toBeCloseTo(Math.min(CONFIG.oilChange.pan.litres, (before - sy().oilLevel) * L), 1);
    // The old filter off, the new one on (used up).
    item(w, 'itemTake', 'oilFilter', 0);
    item(w, 'oilFilter', undefined, 1);
    expect(sy().filterOff).toBe(true);
    item(w, 'oilFilter', 'oilFilter', 0);
    expect(sy().filterOff).toBe(false);
    expect(sy().filterAge).toBe(0);
    expect(w.sim.state.items.oilFilter).toBeUndefined();
    // The plug in, fresh oil: the oil is nearly as good as new (what was left mixes in).
    item(w, 'sumpPlug', undefined, 0);
    expect(sy().sumpOpen).toBe(false);
    w.set('oilCap', 1);
    item(w, 'itemTake', 'engineOil', 1);
    for (let k = 0; k < 200; k++) item(w, 'pour', 'engineOil', 0.05);
    expect(sy().oilLevel).toBeGreaterThan(0.4);
    expect(sy().oilAge).toBeLessThan(0.05);
  });

  it('with no pan under her the oil goes on the ground; with the plug out and her running she pumps it out fast', () => {
    const still = yard();
    const running = yard();
    startEngine(running);
    for (const w of [still, running]) item(w, 'sumpPlug', undefined, 1);
    still.run(3);
    running.run(3);
    expect(running.truck().systems.oilLevel).toBeLessThan(still.truck().systems.oilLevel - 0.1);
    expect(still.sim.state.items.drainPan.amount).toBe(0);
    // The old mechanic says so.
    expect(mechanicHint(running.truck(), running.sim.state).notice).toMatch(/sump plug is out/);
  });

  it('fresh oil into old mixes: only as good as the draining', () => {
    const w = yard();
    Object.assign(w.truck().systems, { oilAge: 1, oilLevel: 0.5 });
    w.set('oilCap', 1);
    item(w, 'itemTake', 'engineOil', 1);
    for (let k = 0; k < 200; k++) item(w, 'pour', 'engineOil', 0.05);
    expect(w.truck().systems.oilAge).toBeGreaterThan(0.4);
    expect(w.truck().systems.oilAge).toBeLessThan(0.6);
  });

  it('a pan back at the bench is emptied', () => {
    const w = yard();
    item(w, 'itemTake', 'drainPan', 1);
    item(w, 'panUnder', 'drainPan', 1);
    item(w, 'sumpPlug', undefined, 1);
    w.run(5);
    expect(w.sim.state.items.drainPan.amount).toBeGreaterThan(1);
    item(w, 'itemTake', 'drainPan', 1);
    item(w, 'itemDrop', 'drainPan', 0);
    expect(w.sim.state.items.drainPan.place).toBe('home');
    expect(w.sim.state.items.drainPan.amount).toBe(0);
  });
});
