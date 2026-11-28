import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Intent } from '../src/core/intents';
import { TRUCK_ID } from '../src/sim/simulation';
import type { Condition } from '../src/sim/world';
import { DT, worldAt } from './helpers';

type World = ReturnType<typeof worldAt>;
const yard = (c: Condition): World => worldAt(90, 100, 0, c);
/** An intent with an item in it. */
const item = (w: World, control: string, ref: string, value = 1): void => {
  const i: Intent = { playerId: 'p1', targetId: TRUCK_ID, control, value, ref };
  w.run(DT); // (what was set before this goes first)
  w.sim.step([i], DT);
};
const tryStart = (w: World, seconds = 6): boolean => {
  w.set('master', 1);
  w.set('stop', 0);
  w.run(0.5);
  w.set('starter', 1);
  let fired = false;
  w.run(seconds, (t) => (fired ||= t.engine.running));
  w.set('starter', 0);
  w.run(0.5);
  return fired;
};

describe('tools and supplies', () => {
  it('a thing let go of goes home; a hand holds one thing', () => {
    const w = yard('neglected');
    item(w, 'itemTake', 'spanner', 1);
    expect(w.sim.state.items.spanner).toMatchObject({ place: 'held', holder: 'p1', hand: 1 });
    item(w, 'itemTake', 'oilcan', 1);
    expect(w.sim.state.items.spanner.place).toBe('home');
    expect(w.sim.state.items.oilcan.place).toBe('held');
    item(w, 'itemTake', 'multimeter', 0);
    expect(w.sim.state.items.oilcan.place).toBe('held');
    item(w, 'itemDrop', 'oilcan', 0);
    expect(w.sim.state.items.oilcan.place).toBe('home');
  });

  it('the booster pack goes on only with the locker open, starts her, and comes off in the hand', () => {
    const w = yard('batteries');
    w.truck().systems.charge = 0.1;
    item(w, 'itemTake', 'booster', 1);
    item(w, 'itemDrop', 'booster', 1); // let go at the locker, but its lid is shut
    expect(w.sim.state.items.booster.place).toBe('home');
    expect(tryStart(w, 4)).toBe(false);
    w.set('locker', 1);
    item(w, 'itemTake', 'booster', 1);
    item(w, 'itemDrop', 'booster', 1);
    expect(w.sim.state.items.booster.place).toBe('fitted');
    expect(w.truck().systems.boost).toBe(true);
    expect(tryStart(w)).toBe(true);
    item(w, 'itemTake', 'booster', 0);
    expect(w.truck().systems.boost).toBe(false);
  });

  it('driven off with the booster still on, its leads pull off', () => {
    const w = yard('batteries');
    w.set('locker', 1);
    item(w, 'itemTake', 'booster', 1);
    item(w, 'itemDrop', 'booster', 1);
    tryStart(w);
    w.set('handbrake', 0);
    w.set('gear', 2);
    w.set('throttle', 0.8);
    w.run(8);
    expect(w.truck().speed).toBeGreaterThan(CONFIG.tools.boosterSlipSpeed);
    expect(w.truck().systems.boost).toBe(false);
    expect(w.sim.state.items.booster.place).toBe('home');
  });

  it('the charged pair, fitted, cures flat batteries for good', () => {
    const w = yard('batteries');
    w.truck().systems.charge = 0.1;
    w.set('locker', 1);
    item(w, 'itemTake', 'batteries', 1);
    item(w, 'itemDrop', 'batteries', 1);
    expect(w.sim.state.items.batteries.place).toBe('fitted');
    item(w, 'itemTake', 'batteries', 1); // they stay in
    expect(w.sim.state.items.batteries.place).toBe('fitted');
    expect(tryStart(w)).toBe(true);
    w.set('stop', 1);
    w.run(8);
    expect(tryStart(w)).toBe(true);
  });

  it('a can pours only into its own filler, and only with the cap off', () => {
    const w = yard('fuel');
    item(w, 'itemTake', 'jerry', 1);
    item(w, 'pour', 'jerry', 5);
    expect(w.truck().systems.tank).toBe(0); // the cap is on
    w.set('radCap', 1);
    item(w, 'pour', 'jerry', 5);
    expect(w.truck().systems.coolant).toBeLessThan(0.5); // diesel does not go in the radiator
    w.set('fuelCap', 1);
    item(w, 'pour', 'jerry', 5);
    expect(w.truck().systems.tank).toBeCloseTo(5, 5);
    for (let i = 0; i < 10; i++) item(w, 'pour', 'jerry', 5);
    expect(w.truck().systems.tank).toBeCloseTo(CONFIG.tools.cans.jerry, 5); // the can is empty
    expect(w.sim.state.items.jerry.amount).toBeCloseTo(0, 5);
    item(w, 'itemTake', 'water', 1);
    for (let i = 0; i < 20; i++) item(w, 'pour', 'water', 1);
    expect(w.truck().systems.coolant).toBeGreaterThan(0.95);
    w.set('oilCap', 1);
    item(w, 'itemTake', 'engineOil', 0);
    for (let i = 0; i < 20; i++) item(w, 'pour', 'engineOil', 0.5);
    expect(w.truck().systems.oilLevel).toBeGreaterThan(0.9);
  });

  it('the whole fuel fix by hand: fill, open the screw, pump to solid fuel, shut it, start', () => {
    const w = yard('fuel');
    w.set('fuelCap', 1);
    item(w, 'itemTake', 'jerry', 1);
    for (let i = 0; i < 8; i++) item(w, 'pour', 'jerry', 2.5);
    item(w, 'itemDrop', 'jerry', 0);
    w.set('fuelCap', 0);
    w.set('bleed', 1);
    const before = w.truck().systems.bleedStrokes;
    for (let i = 0; i < 16; i++) w.set('prime', 1);
    w.run(0.5);
    expect(w.truck().systems.bleedStrokes - before).toBe(16);
    expect(w.truck().systems.bleedFlow).toBeGreaterThan(0.95);
    w.set('bleed', 0);
    expect(tryStart(w)).toBe(true);
  });
});
