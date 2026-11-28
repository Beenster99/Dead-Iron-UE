import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { faultIn } from '../src/sim/catalogue';
import { allOut, placeOf } from '../src/sim/parts';
import { grimeOf, rebuildRefusal, washerAt } from '../src/sim/rebuild';
import { SHELF_SUPPLIES } from '../src/sim/shop';
import { Simulation } from '../src/sim/simulation';
import { REGION } from '../src/world/region';
import type { ItemState, LoosePart, TruckState } from '../src/sim/world';

/**
 * MECHANICAL REBUILDS (run 3, S3; sim/rebuild.ts): a worn part off a truck, washed in the parts
 * washer, rebuilt with its kit in the workshop. On the proving ground, whose workshop is by its
 * bench (and its washer beside it).
 */
const W = CONFIG.restore;
const DT = 1 / 60;

function yard(condition: Parameters<typeof Simulation.prototype.reset>[0] = 'weakStarter', kind = 'ranger') {
  const sim = new Simulation([condition as 'weakStarter'], [kind], 0);
  sim.addPlayer('p', 'Fitter');
  const t = sim.state.trucks['truck-1'];
  // Her parked by the bench: the workshop.
  t.pos = [REGION.bench.x + 4, t.pos[1], REGION.bench.z];
  const go = (control: string, value: number, extra: object = {}) => sim.step([{ playerId: 'p', targetId: t.id, control, value, ...extra }], DT);
  return { sim, t, go };
}

/** A part off her by hand (its bolts out, her bonnet up), in the player's hand. */
function off(w: ReturnType<typeof yard>, place: string): LoosePart {
  const { t, go, sim } = w;
  t.bonnet = [true, true];
  for (const u of placeOf(t.spec, place)!.under ?? []) {
    t.unbolted[u] = allOut(placeOf(t.spec, u)!);
    go('partOff', 0, { ref: u });
    const o = Object.values(sim.state.parts).find((q) => q.place === u)!;
    go('partLay', 0, { ref: o.id, args: [t.pos[0] + 6, t.pos[2] + 3, 0] });
  }
  t.unbolted[place] = allOut(placeOf(t.spec, place)!);
  go('partOff', 1, { ref: place });
  return Object.values(sim.state.parts).find((q) => q.place === place)!;
}

/** A catalogue part of no truck's in the player's hand. */
function inHand(w: ReturnType<typeof yard>, place: string, part: string, faults: Record<string, number>): LoosePart {
  const id = `${place}@x#1`;
  w.sim.state.parts[id] = { id, kind: 'scout', place, from: 'truck-1', where: 'held', holder: 'p', hand: 1, at: [REGION.bench.x + 1, REGION.bench.z], yaw: 0, on: null, fit: { part, wear: 0.6, faults } };
  return w.sim.state.parts[id];
}

/** A kit in the player's hand (as off the shelves). */
function kit(sim: Simulation, kind: string): ItemState {
  const it: ItemState = { id: `${kind}#1`, kind: kind as ItemState['kind'], place: 'held', holder: 'p', hand: 0, amount: 0, on: null };
  sim.state.items[it.id] = it;
  return it;
}

describe('mechanical rebuilds', () => {
  it('a worn starter comes off grimy; the parts washer cleans it, held in it', () => {
    const w = yard();
    const o = off(w, 'starter');
    expect(o.fit).toBeTruthy();
    expect(grimeOf(o.fit!)).toBeGreaterThan(0.3);
    const at = washerAt();
    // Away from the washer, nothing.
    w.go('wash', 1, { ref: o.id, args: [at[0] + 5, at[1], at[2]] });
    expect(grimeOf(o.fit!)).toBeGreaterThan(0.3);
    for (let i = 0; i < 60 * W.wash.time; i++) w.go('wash', DT, { ref: o.id, args: at });
    expect(grimeOf(o.fit!)).toBe(0);
  });

  it('a starter rebuild kit, worked on it clean in the workshop, mends worn brushes; the kit is used up', () => {
    const w = yard();
    const o = off(w, 'starter');
    expect(faultIn({ ...w.t, fit: { starter: o.fit! }, gone: [] } as TruckState, 'starter', 'weak')).toBeGreaterThan(0);
    w.go('partLay', 0, { ref: o.id, args: [REGION.bench.x + 1, REGION.bench.z + 1, 0] });
    const k = kit(w.sim, 'kitStarter');
    expect(rebuildRefusal(w.sim.state, k, o), 'grimy').toBe('dirty');
    o.fit!.grime = 0;
    // The wrong kit will not do.
    expect(rebuildRefusal(w.sim.state, kit(w.sim, 'kitCarb'), o)).toBe('wrong');
    delete w.sim.state.items['kitCarb#1'];
    for (let i = 0; i < 60 * (W.kits.kitStarter.time + 1); i++) w.go('rebuild', DT, { ref: o.id });
    expect(o.fit!.faults.weak).toBeUndefined();
    expect(o.fit!.wear).toBeLessThanOrEqual(W.rebuilt);
    expect(w.sim.state.items[k.id], 'used up').toBeUndefined();
  });

  it('a rebuild is the workshop\'s: out in the field, no', () => {
    const w = yard();
    const o = off(w, 'starter');
    o.fit!.grime = 0;
    w.go('partLay', 0, { ref: o.id, args: [REGION.bench.x + 300, REGION.bench.z + 300, 0] });
    expect(rebuildRefusal(w.sim.state, kit(w.sim, 'kitStarter'), o)).toBe('workshop');
  });

  it('a rebuilt starter, fitted back, turns her briskly', () => {
    const w = yard();
    const o = off(w, 'starter');
    o.fit!.grime = 0;
    w.go('partLay', 0, { ref: o.id, args: [REGION.bench.x + 1, REGION.bench.z + 1, 0] });
    kit(w.sim, 'kitStarter');
    for (let i = 0; i < 60 * (W.kits.kitStarter.time + 1); i++) w.go('rebuild', DT, { ref: o.id });
    w.go('partTake', 0, { ref: o.id });
    w.go('partFit', 0, { ref: o.id });
    expect(w.t.gone).not.toContain('starter');
    expect(faultIn(w.t, 'starter', 'weak')).toBe(0);
  });

  it('fouled plugs come clean in the washer; a gummed carburettor and a worn engine rebuild with their kits', () => {
    // A petrol four's plugs (CONFIG.engines.petrolFour: no kind's own since change set 188, and its
    // plugs and carburettor no places to take off, so put in the hand as off a swapped engine).
    {
      const w = yard();
      const o = inHand(w, 'plugs', 'plugs:petrol', { fouled: 1 });
      const at = washerAt();
      for (let i = 0; i < 60 * (W.wash.time + 1); i++) w.go('wash', DT, { ref: o.id, args: at });
      expect(o.fit!.faults.fouled).toBeUndefined();
    }
    // Its carburettor.
    {
      const w = yard();
      const o = inHand(w, 'carburettor', 'carburettor:petrol', { gummed: 1 });
      o.fit!.grime = 0;
      w.go('partLay', 0, { ref: o.id, args: [REGION.bench.x + 1, REGION.bench.z + 1, 0] });
      kit(w.sim, 'kitCarb');
      for (let i = 0; i < 60 * (W.kits.kitCarb.time + 1); i++) w.go('rebuild', DT, { ref: o.id });
      expect(o.fit!.faults.gummed).toBeUndefined();
    }
    // A worn engine, out by crane and lying in the workshop.
    {
      const w = yard('worn');
      const sim = w.sim;
      const id = 'engine@x#1';
      sim.state.parts[id] = { id, kind: 'ranger', place: 'engine', from: 'truck-1', where: 'lying', holder: null, hand: 0, at: [REGION.bench.x + 2, REGION.bench.z], yaw: 0, on: null, fit: { part: 'engine:diesel-heavy', wear: 0.6, faults: { compression: 0.7 }, grime: 0 } };
      kit(sim, 'kitEngine');
      for (let i = 0; i < 60 * (W.kits.kitEngine.time + 1); i++) w.go('rebuild', DT, { ref: id });
      expect(sim.state.parts[id].fit!.faults.compression).toBeUndefined();
    }
  });

  it('the kits are on the shelves, for much less than a new part', () => {
    for (const k of Object.keys(W.kits)) expect(SHELF_SUPPLIES).toContain(k);
    expect(CONFIG.shop.kit.kitStarter).toBeLessThan(CONFIG.catalogue.starter.variants.heavy.price / 3);
    expect(CONFIG.shop.kit.kitEngine).toBeLessThan(CONFIG.catalogue.engine.variants['diesel-heavy'].price / 3);
  });
});
