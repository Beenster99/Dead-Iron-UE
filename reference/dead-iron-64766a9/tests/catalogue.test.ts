import { describe, expect, it } from 'vitest';
import { CATALOGUE, faultIn, fits, ownPart, partIn, partOf, setFault, slotOf, slotsOf } from '../src/sim/catalogue';
import { mechanicHint } from '../src/sim/hints';
import { allOut, placeOf } from '../src/sim/parts';
import { catalogueStock, orderPart, partPrice } from '../src/sim/shop';
import { Simulation } from '../src/sim/simulation';
import { SPECS, POWERED } from '../src/sim/specs';
import { gaugeReadings } from '../src/sim/gauges';
import { newTruck } from '../src/sim/vehicle';
import type { TruckState } from '../src/sim/world';
import { allInStock } from './helpers';

/**
 * THE PARTS CATALOGUE (run 2, piece P1; sim/catalogue.ts, CONFIG.catalogue): every kind made of
 * slots that take shared parts by their tags, a part keeping its faults wherever it goes, and the
 * first mechanical part that comes off: the starter motor.
 */
const DT = 1 / 60;
// (Every kind with an engine: a trailer has no slots.)
const KINDS = [...POWERED];
const HEAVY = ['ranger', 'surveyor', 'carrier', 'drover', 'colossus'];
const LIGHT = ['scout', 'wayfarer'];

/** A world of trucks of these kinds, all sound, standing in a row; the player 'p' holds the spanner. */
function yard(kinds: string[]): { sim: Simulation; trucks: TruckState[]; send: (control: string, truck: string, ref?: string, value?: number, args?: number[]) => void; run: (s: number) => void } {
  const sim = new Simulation(kinds.map(() => 'healthy'), kinds);
  sim.addPlayer('p', 'Tester');
  Object.assign(sim.state.items.spanner, { place: 'held', holder: 'p', hand: 1 });
  const send = (control: string, truck: string, ref?: string, value = 1, args?: number[]) => sim.step([{ playerId: 'p', targetId: truck, control, value, ...(ref !== undefined ? { ref } : {}), ...(args ? { args } : {}) }], DT);
  const run = (s: number) => {
    for (let i = 0; i < Math.round(s / DT); i++) sim.step([], DT);
  };
  return { sim, trucks: kinds.map((_, i) => sim.state.trucks[`truck-${i + 1}`]), send, run };
}

/** Her starter out with the spanner (bonnet open: her cab tipped, for a Drover) into the player's right hand. Returns the loose part's id. */
function starterOff(w: ReturnType<typeof yard>, t: TruckState): string {
  t.bonnet = [true, true];
  const p = placeOf(t.spec, 'starter')!;
  for (let i = 0; i < p.bolts.length; i++) w.send('bolt', t.id, 'starter', i, [1]);
  w.send('partOff', t.id, 'starter', 1);
  const id = Object.keys(w.sim.state.parts).find((k) => w.sim.state.parts[k].from === t.id && w.sim.state.parts[k].where === 'held');
  expect(id, `${t.spec}'s starter off`).toBeDefined();
  return id!;
}

/** A held part onto her, and its bolts in. */
function starterOn(w: ReturnType<typeof yard>, t: TruckState, id: string): void {
  t.bonnet = [true, true];
  w.send('partFit', t.id, id);
  expect(t.gone, `on ${t.spec}`).not.toContain('starter');
  expect(t.unbolted.starter, 'goes on loose').toBe(allOut(placeOf(t.spec, 'starter')!));
  for (let i = 0; i < placeOf(t.spec, 'starter')!.bolts.length; i++) w.send('bolt', t.id, 'starter', i, [0]);
  expect(t.unbolted.starter ?? 0).toBe(0);
  t.bonnet = [false, false];
}

/** Master on, stop in, the starter held: what happened. */
function crank(w: ReturnType<typeof yard>, t: TruckState, seconds = 5): { fired: boolean; top: number; lowVolts: number; clicks: number; clunks: number } {
  w.send('master', t.id);
  w.send('stop', t.id, undefined, 0);
  w.run(0.5);
  let clicks = 0;
  let clunks = 0;
  let seen = w.sim.state.seq;
  w.send('starter', t.id);
  let top = 0;
  let lowVolts = 99;
  let fired = false;
  for (let i = 0; i < Math.round(seconds / DT); i++) {
    w.sim.step([], DT);
    if (t.engine.running) fired = true;
    if (!fired) top = Math.max(top, t.engine.rpm);
    lowVolts = Math.min(lowVolts, gaugeReadings(t).volts);
    // (Events are kept only for a while: count each as it comes.)
    for (const e of w.sim.state.events) if (e.seq > seen) (e.kind === 'click' ? clicks++ : e.kind === 'clunk' ? clunks++ : 0);
    seen = w.sim.state.seq;
  }
  w.send('starter', t.id, undefined, 0);
  return { fired, top, lowVolts, clicks, clunks };
}

describe('the parts catalogue', () => {
  it('is small enough to read in one sitting', () => {
    const families = new Set(CATALOGUE.map((p) => p.family));
    expect(families.size).toBeLessThanOrEqual(16);
    // (31 since run 4, H2: a tank's track is a part too. Still one sitting.)
    expect(CATALOGUE.length).toBeLessThanOrEqual(32);
    for (const p of CATALOGUE) {
      expect(p.mass, p.id).toBeGreaterThan(0);
      expect(p.price, p.id).toBeGreaterThan(0);
      expect(p.name.length, p.id).toBeGreaterThan(3);
    }
    // (The brief's list: engine, starter, dynamo or alternator, battery, radiator, fuel pump and filter, carburettor or injection pump, plugs, distributor, gearbox, axles, wheels and tyres.)
    for (const f of ['engine', 'starter', 'charging', 'battery', 'radiator', 'fuelPump', 'fuelFilter', 'injection', 'carburettor', 'plugs', 'distributor', 'coil', 'gearbox', 'axle', 'wheel']) expect(families.has(f), f).toBe(true);
    expect(partOf('charging:dynamo') && partOf('charging:alternator')).toBeTruthy();
    expect(partOf('engine:diesel-heavy') && partOf('engine:petrol-light')).toBeTruthy();
  });

  it('defines every kind as slots, each filled by a part of the catalogue', () => {
    for (const kind of KINDS) {
      const slots = slotsOf(kind);
      // (A tracked kind has no axles and no wheels that come off: nine slots.)
      expect(slots.length, kind).toBeGreaterThanOrEqual(SPECS[kind].track ? 9 : 15);
      for (const s of slots) expect(ownPart(kind, s.id), `${kind} ${s.id}`).toBeDefined();
      // One wheel slot for each of her wheels.
      const t = newTruck('t', 0, 0, 0, 'healthy', 0, undefined, kind);
      expect(slots.filter((s) => s.family === 'wheel').length, kind).toBe(SPECS[kind].track ? 0 : t.wheels.length);
      for (const f of ['engine', 'starter', 'charging', 'battery', 'radiator', 'gearbox']) expect(slots.some((s) => s.family === f), `${kind} ${f}`).toBe(true);
    }
  });

  it('fits by tags: a heavy starter fits every heavy truck and no light one', () => {
    for (const kind of HEAVY) {
      expect(fits('starter:heavy', slotOf(kind, 'starter')!), kind).toBe(true);
      expect(fits('starter:light', slotOf(kind, 'starter')!), kind).toBe(false);
    }
    for (const kind of LIGHT) {
      expect(fits('starter:light', slotOf(kind, 'starter')!), kind).toBe(true);
      expect(fits('starter:heavy', slotOf(kind, 'starter')!), kind).toBe(false);
    }
    // Not across families.
    expect(fits('battery:heavy', slotOf('ranger', 'starter')!)).toBe(false);
  });

  it('keeps nothing for a truck whose parts are all her own (the snapshot stays as it was)', () => {
    for (const kind of KINDS) {
      const t = newTruck('t', 0, 0, 0, 'neglected', 0, undefined, kind);
      expect(t.fit, kind).toBeUndefined();
      expect(partIn(t, 'starter')).toMatchObject({ part: ownPart(kind, 'starter'), faults: {} });
    }
    // A fault is a record of the part's own.
    const t = newTruck('t', 0, 0, 0, 'starter');
    expect(t.fit?.starter.faults.seized).toBe(1);
    expect(faultIn(t, 'starter', 'seized')).toBe(1);
  });
});

describe('the starter motor', () => {
  it('a sound one starts her, with a clunk as it goes in', () => {
    for (const kind of KINDS) {
      const w = yard([kind]);
      const r = crank(w, w.trucks[0]);
      expect(r.fired, kind).toBe(true);
      expect(r.clunks, kind).toBeGreaterThanOrEqual(1);
    }
  });

  it('seized: a clunk, the volts sag and hold, nothing turns, and she does not start; the batteries were never the trouble', () => {
    for (const kind of ['ranger', 'scout', 'drover']) {
      const w = yard([kind]);
      const t = w.trucks[0];
      setFault(t, 'starter', 'seized', 1);
      const rest = t.systems.volts;
      const r = crank(w, t);
      expect(r.fired, kind).toBe(false);
      expect(r.top, kind).toBeLessThan(5);
      expect(r.clunks, kind).toBe(1);
      // (Flat batteries click on and on as the volts collapse; this holds in.)
      expect(r.clicks, kind).toBe(0);
      expect(r.lowVolts, kind).toBeLessThan(23);
      expect(r.lowVolts, kind).toBeGreaterThan(18);
      expect(rest).toBeGreaterThan(24);
      expect(t.engine.cranking).toBe(false);
    }
  });

  it('seized, she still bump-starts: rolled in gear, the wheels turn her', () => {
    const w = yard(['ranger']);
    const t = w.trucks[0];
    setFault(t, 'starter', 'seized', 1);
    w.send('master', t.id);
    w.send('stop', t.id, undefined, 0);
    w.send('handbrake', t.id, undefined, 0);
    w.send('gear', t.id, undefined, 2);
    // (Towed: as another truck's rope would pull her, at about 12 km/h.)
    const yaw = 0;
    let fired = false;
    for (let i = 0; i < 360 && !fired; i++) {
      t.vel = [-Math.sin(yaw) * 3.4, t.vel[1], -Math.cos(yaw) * 3.4];
      w.sim.step([], DT);
      fired = t.engine.running;
    }
    expect(fired).toBe(true);
  });

  it('weak: she groans over slowly on good batteries, the volts hardly dip, and she will not fire (the booster does not help)', () => {
    for (const kind of KINDS) {
      const w = yard([kind]);
      const t = w.trucks[0];
      setFault(t, 'starter', 'weak', 0.85);
      const r = crank(w, t, 6);
      expect(r.fired, kind).toBe(false);
      expect(r.top, kind).toBeGreaterThan(50);
      expect(r.top, kind).toBeLessThan(115);
      expect(r.lowVolts, kind).toBeGreaterThan(23.3);
      expect(r.clicks, kind).toBe(0);
    }
    // A booster pack on her (good) batteries changes nothing.
    const w = yard(['ranger']);
    const t = w.trucks[0];
    setFault(t, 'starter', 'weak', 0.85);
    t.systems.boost = true;
    expect(crank(w, t, 6).fired).toBe(false);
    // Less worn, she is slow but she goes.
    const w2 = yard(['ranger']);
    setFault(w2.trucks[0], 'starter', 'weak', 0.3);
    expect(crank(w2, w2.trucks[0]).fired).toBe(true);
  });

  it('none at all: not a sound, the volts as at rest', () => {
    const w = yard(['ranger']);
    const t = w.trucks[0];
    starterOff(w, t);
    const r = crank(w, t);
    expect(r.fired).toBe(false);
    expect(r.top).toBeLessThan(1);
    expect(r.clicks + r.clunks).toBe(0);
    expect(r.lowVolts).toBeGreaterThan(25);
  });

  it('comes off one truck with its faults, and a sound one off another fits and starts her (heavy to heavy, across kinds)', () => {
    // A Drover with a seized starter, and a sound Ranger beside her.
    const w = yard(['drover', 'ranger']);
    const [drover, ranger] = w.trucks;
    setFault(drover, 'starter', 'seized', 1);
    expect(crank(w, drover).fired).toBe(false);
    w.send('master', drover.id, undefined, 0);
    // Her seized one out: it takes its fault with it.
    const bad = starterOff(w, drover);
    expect(w.sim.state.parts[bad].fit).toMatchObject({ part: 'starter:heavy', faults: { seized: 1 } });
    expect(drover.fit?.starter).toBeUndefined();
    expect(faultIn(drover, 'starter', 'seized')).toBe(0);
    w.send('partLay', drover.id, bad, 1, [drover.pos[0] + 4, drover.pos[2], 0]);
    // The Ranger's out, onto the Drover, bolted up.
    const good = starterOff(w, ranger);
    starterOn(w, drover, good);
    expect(partIn(drover, 'starter')).toMatchObject({ part: 'starter:heavy', faults: {} });
    expect(crank(w, drover).fired).toBe(true);
    // And the seized one on the Ranger: now she will not turn.
    w.send('partTake', ranger.id, bad, 1);
    starterOn(w, ranger, bad);
    expect(faultIn(ranger, 'starter', 'seized')).toBe(1);
    const r = crank(w, ranger);
    expect(r.fired).toBe(false);
    expect(r.top).toBeLessThan(5);
  });

  it('put on with its bolts out it whirs and turns nothing', () => {
    const w = yard(['ranger', 'ranger']);
    const [a, b] = w.trucks;
    const id = starterOff(w, a);
    starterOff(w, b);
    const held = Object.values(w.sim.state.parts).find((o) => o.id === id)!;
    // (Both off: the second went into the right hand and the first was put down; take it up again.)
    if (held.where !== 'held') w.send('partTake', a.id, id, 0);
    a.bonnet = [true, true];
    w.send('partFit', a.id, id);
    expect(a.gone).not.toContain('starter');
    a.bonnet = [false, false];
    const r = crank(w, a);
    expect(r.fired).toBe(false);
    expect(r.top).toBeLessThan(1);
    expect(mechanicHint(a, w.sim.state).notice).toMatch(/not bolted/);
  });

  it('does not go on a truck it does not fit: a light starter on a heavy truck, a heavy one on a light', () => {
    const w = yard(['scout', 'ranger']);
    const [scout, ranger] = w.trucks;
    const light = starterOff(w, scout);
    w.send('partLay', scout.id, light, 1, [scout.pos[0] + 3, scout.pos[2], 0]);
    const heavy = starterOff(w, ranger);
    // The Ranger's heavy one to the Scout: no.
    scout.bonnet = [true, true];
    w.send('partFit', scout.id, heavy);
    expect(scout.gone).toContain('starter');
    // The Scout's light one to the Ranger: no.
    w.send('partLay', ranger.id, heavy, 1, [ranger.pos[0] + 3, ranger.pos[2], 0]);
    w.send('partTake', ranger.id, light, 1);
    ranger.bonnet = [true, true];
    w.send('partFit', ranger.id, light);
    expect(ranger.gone).toContain('starter');
    // Its own back on: yes.
    w.send('partFit', scout.id, light);
    expect(scout.gone).not.toContain('starter');
  });

  it("the mechanic tells a seized or worn-out starter, and a missing one, from flat batteries", () => {
    const w = yard(['ranger']);
    const t = w.trucks[0];
    t.master = true;
    t.stop = false;
    setFault(t, 'starter', 'seized', 1);
    expect(mechanicHint(t, w.sim.state).notice).toMatch(/seized/);
    setFault(t, 'starter', 'seized', 0);
    setFault(t, 'starter', 'weak', 0.9);
    expect(mechanicHint(t, w.sim.state).notice).toMatch(/worn out/);
    // Flat batteries are still flat batteries, whatever the starter.
    t.systems.charge = 0.1;
    expect(mechanicHint(t, w.sim.state).notice).toMatch(/batteries are flat/);
    t.systems.charge = 1;
    starterOff(w, t);
    expect(mechanicHint(t, w.sim.state).notice).toMatch(/no starter motor/);
  });

  it('starts a game truck with a seized or worn-out starter when dealt one', () => {
    expect(faultIn(newTruck('t', 0, 0, 0, 'starter'), 'starter', 'seized')).toBe(1);
    const weak = faultIn(newTruck('t', 0, 0, 0, 'weakStarter', 0, undefined, 'scout'), 'starter', 'weak');
    expect(weak).toBeGreaterThan(0.8);
    expect(weak).toBeLessThanOrEqual(1);
  });
});

describe('the radiator, a catalogue part too', () => {
  it("goes from a Drover onto a Ranger (both heavy), and not onto a Scout; she is then to be filled", () => {
    const w = yard(['drover', 'ranger', 'scout']);
    const [drover, ranger, scout] = w.trucks;
    const off = (t: TruckState): string => {
      t.bonnet = [true, true];
      // (The Ranger's bonnet top comes off first; the Scout's lid.)
      for (const id of ['bonnetTop', 'lid', 'radiator']) {
        const p = placeOf(t.spec, id);
        if (!p) continue;
        for (let i = 0; i < p.bolts.length; i++) w.send('bolt', t.id, id, i, [1]);
        w.send('partOff', t.id, id, 1);
        if (id !== 'radiator') {
          const o = Object.values(w.sim.state.parts).find((q) => q.place === id && q.where === 'held')!;
          w.send('partLay', t.id, o.id, 1, [t.pos[0] + 5, t.pos[2] + 2, 0]);
        }
      }
      return Object.values(w.sim.state.parts).find((q) => q.place === 'radiator' && q.from === t.id)!.id;
    };
    const fromDrover = off(drover);
    expect(w.sim.state.parts[fromDrover].fit?.part).toBe('radiator:heavy');
    w.send('partLay', drover.id, fromDrover, 1, [drover.pos[0] + 4, drover.pos[2], 0]);
    const fromRanger = off(ranger);
    w.send('partLay', ranger.id, fromRanger, 1, [ranger.pos[0] + 4, ranger.pos[2], 0]);
    off(scout);
    w.send('partTake', ranger.id, fromDrover, 1);
    w.send('partFit', scout.id, fromDrover);
    expect(scout.gone).toContain('radiator');
    w.send('partFit', ranger.id, fromDrover);
    expect(ranger.gone).not.toContain('radiator');
    expect(ranger.systems.coolant).toBe(0);
  });
});

describe('the board sells the catalogue', () => {
  it('lists each starter once, for the kinds it fits, at its own price', () => {
    const stock = catalogueStock();
    const heavy = stock.find((c) => c.part.id === 'starter:heavy')!;
    const light = stock.find((c) => c.part.id === 'starter:light')!;
    expect(heavy.kinds.sort()).toEqual([...HEAVY].sort());
    expect(light.kinds.sort()).toEqual([...LIGHT].sort());
    expect(partPrice('ranger', 'starter', false)).toBe(partOf('starter:heavy')!.price);
    expect(partPrice('drover', 'starter', true)).toBeLessThan(partOf('starter:heavy')!.price);
  });

  it('an ordered starter arrives new, with nothing wrong, and fits any truck of its size', () => {
    const w = yard(['wayfarer', 'scout']);
    w.sim.state.rewards!.total = 1000;
    allInStock(w.sim.state);
    const id = orderPart(w.sim.state, 'wayfarer', 'starter', false)!;
    expect(w.sim.state.parts[id].fit).toEqual({ part: 'starter:light', wear: 0, faults: {} });
    // The Scout's own off, the new one on.
    const scout = w.trucks[1];
    const old = starterOff(w, scout);
    w.send('partLay', scout.id, old, 1, [scout.pos[0] + 3, scout.pos[2], 0]);
    w.send('partTake', scout.id, id, 1);
    starterOn(w, scout, id);
    expect(crank(w, scout).fired).toBe(true);
  });
});
