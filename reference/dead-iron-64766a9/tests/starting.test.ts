import { describe, expect, it } from 'vitest';
import { faultIn, setFault } from '../src/sim/catalogue';
import { faultDef } from '../src/sim/faults';
import { compressionAt, wearShare } from '../src/sim/items';
import { mechanicHint } from '../src/sim/hints';
import type { TruckState } from '../src/sim/world';
import { worldAt } from './helpers';

/**
 * STARTING SPRAY AND THE COMPRESSION GAUGE (run 2, P3; owner, 20 Nov 2026: "spray Easy Start
 * into the carburetor or the air intake ... a key part of starting old vehicles"). The spray is
 * a help and a test: she fires on it whatever the diesel is doing, so firing on it and dying
 * says the fuel is not reaching her, and not firing even on it says turning or compression.
 */
type World = ReturnType<typeof worldAt>;

function truck(fault?: string): World {
  const w = worldAt(90, 100, 0, 'neglected');
  if (fault) faultDef(fault)!.deal(w.truck(), () => 1);
  return w;
}

/** Hold the starter `seconds` with `ether` seconds of spray in her: did she fire, is she running after, and how many hard knocks. */
function crankOnSpray(w: World, ether: number, seconds = 5): { fired: boolean; runningAfter: boolean; knocks: number } {
  w.set('master', 1);
  w.set('stop', 0);
  w.run(0.3);
  w.truck().systems.ether = ether;
  w.set('starter', 1);
  let fired = false;
  let knocks = 0;
  let seen = w.sim.state.seq;
  w.run(seconds, (t) => {
    fired ||= t.engine.running;
    for (const e of w.sim.state.events) if (e.seq > seen && e.kind === 'knock') knocks++;
    seen = w.sim.state.seq;
  });
  w.set('starter', 0);
  w.run(10);
  return { fired, runningAfter: w.truck().engine.running, knocks };
}

describe('starting spray', () => {
  it('fires a cylinder whatever the diesel is doing: with no fuel reaching her she barks on it and dies (so the fault is the fuel)', () => {
    for (const fault of ['airInLine', 'seizedStop', 'waterInFilter']) {
      const r = crankOnSpray(truck(fault), 1.5);
      expect(r.fired, `${fault}: fires on the spray`).toBe(true);
      expect(r.runningAfter, `${fault}: and dies when it is gone`).toBe(false);
    }
  });

  it('gets a worn engine going, and she runs on her own diesel after', () => {
    const r = crankOnSpray(truck('lowCompression'), 1.5);
    expect(r.fired).toBe(true);
    expect(r.runningAfter).toBe(true);
    expect(r.knocks).toBe(0);
  });

  it('cannot turn what will not turn: a seized engine or starter, or no starter at all', () => {
    expect(crankOnSpray(truck('seizedEngine'), 1.5).fired).toBe(false);
    expect(crankOnSpray(truck('seizedStarter'), 1.5).fired).toBe(false);
  });

  it('too much and she knocks hard, and every knock wears her compression', () => {
    const w = truck();
    const r = crankOnSpray(w, 6);
    expect(r.knocks).toBeGreaterThan(5);
    const worn = faultIn(w.truck(), 'engine', 'compression');
    expect(worn).toBeGreaterThan(0.01);
    expect(worn, 'a hard lesson, not a ruin').toBeLessThan(0.25);
    // A second or two does no harm.
    const ok = truck();
    expect(crankOnSpray(ok, 1.5).knocks).toBe(0);
    expect(faultIn(ok.truck(), 'engine', 'compression')).toBe(0);
  });

  it('blows away if she is not cranked', () => {
    const w = truck();
    w.truck().systems.ether = 1.5;
    w.run(8);
    expect(w.truck().systems.ether).toBe(0);
  });

  it('comes from a can held at her intake: the can empties, she has it', () => {
    const w = truck();
    const can = Object.values(w.sim.state.items).find((i) => i.kind === 'spray');
    // (The bench's world has no can; the shelves' or a truck's does. Make one in the hand.)
    const id = can?.id ?? 'spray#1';
    w.sim.state.items[id] = { id, kind: 'spray', place: 'held', holder: 'p1', hand: 1, amount: 40, on: null };
    for (let i = 0; i < 60; i++) w.sim.step([{ playerId: 'p1', targetId: w.truck().id, control: 'ether', value: 1 / 60, ref: id }], 1 / 60);
    expect(w.sim.state.items[id].amount).toBeCloseTo(39, 1);
    expect(w.truck().systems.ether).toBeGreaterThan(0.5);
    // Not from a can someone else holds, nor one put down.
    w.sim.state.items[id].holder = 'p2';
    const before = w.truck().systems.ether!;
    w.sim.step([{ playerId: 'p1', targetId: w.truck().id, control: 'ether', value: 0.5, ref: id }], 1 / 60);
    expect(w.truck().systems.ether).toBeLessThan(before);
  });

  it("the mechanic warns when there is too much in her", () => {
    const w = truck();
    const t = w.truck();
    t.master = true;
    t.stop = false;
    t.systems.ether = 4;
    expect(mechanicHint(t, w.sim.state).notice).toMatch(/knock/);
  });
});

describe('the compression gauge', () => {
  /** The gauge in this hand screwed into cylinder `cyl` (her bonnet up), then the starter held `seconds`: the held reading. */
  function test(w: World, cyl: number, seconds = 3): number {
    const t = w.truck();
    t.bonnet = [true, true];
    Object.assign(w.sim.state.items.gauge, { place: 'held', holder: 'p1', hand: 1 });
    w.sim.step([{ playerId: 'p1', targetId: t.id, control: 'gaugeOn', value: cyl, ref: 'gauge' }], 1 / 60);
    expect(w.sim.state.items.gauge).toMatchObject({ place: 'fitted', on: t.id, cyl });
    w.set('master', 1);
    w.set('stop', 1); // (fuel off: a compression test is made cranking, not running)
    w.set('starter', 1);
    w.run(seconds);
    w.set('starter', 0);
    w.run(2);
    // (Its needle holds the highest it read, for the one who cranked to come round and read it.)
    return w.sim.state.items.gauge.peak ?? -1;
  }

  it('reads about 30 bar on every cylinder of a sound engine, and holds it after the cranking stops', () => {
    const w = truck();
    for (let c = 0; c < 6; c++) expect(test(w, c), `cylinder ${c}`).toBeGreaterThan(27);
  });

  it('reads low and uneven on a worn engine, cylinder by cylinder', () => {
    const w = truck('lowCompression');
    const t: TruckState = w.truck();
    const readings = [0, 1, 2, 3, 4, 5].map((c) => test(w, c));
    for (const r of readings) expect(r).toBeLessThan(23);
    expect(Math.max(...readings) - Math.min(...readings), 'not all the same').toBeGreaterThan(1);
    // Each as the model says: her wear, that cylinder's share of it.
    for (let c = 0; c < 6; c++) expect(readings[c]).toBeCloseTo(compressionAt(t, c, 999), 0);
    expect(wearShare(t, 0)).toBeGreaterThanOrEqual(0.5);
  });

  it('reads nothing on a seized engine (she does not turn)', () => {
    expect(test(truck('seizedEngine'), 0)).toBe(0);
  });

  it('drops back when unscrewed, goes in only with her bonnet open, and is pulled out if she is driven off', () => {
    const w = truck();
    test(w, 2);
    w.sim.step([{ playerId: 'p1', targetId: w.truck().id, control: 'itemTake', value: 1, ref: 'gauge' }], 1 / 60);
    expect(w.sim.state.items.gauge.peak).toBeUndefined();
    const shut = truck();
    shut.truck().bonnet = [false, false];
    Object.assign(shut.sim.state.items.gauge, { place: 'held', holder: 'p1', hand: 1 });
    shut.sim.step([{ playerId: 'p1', targetId: shut.truck().id, control: 'gaugeOn', value: 0, ref: 'gauge' }], 1 / 60);
    expect(shut.sim.state.items.gauge.place).toBe('held');
    // Fitted, and she drives away.
    const d = truck();
    test(d, 1);
    d.truck().vel = [0, 0, -3];
    d.truck().speed = 3;
    d.sim.step([], 1 / 60);
    expect(d.sim.state.items.gauge.place).not.toBe('fitted');
  });

  it('a worn engine gets a little worse every time it is knocked with too much spray (the gauge shows it)', () => {
    const w = truck();
    setFault(w.truck(), 'engine', 'compression', 0.2);
    const before = compressionAt(w.truck(), 0, 999);
    crankOnSpray(w, 6);
    expect(compressionAt(w.truck(), 0, 999)).toBeLessThan(before);
  });
});
