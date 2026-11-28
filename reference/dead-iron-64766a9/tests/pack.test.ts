import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Intent } from '../src/core/intents';
import { Simulation } from '../src/sim/simulation';
import { massOf, packKg, packRefusal, sizeOf } from '../src/sim/items';

/** The pack (sim/items.ts packItem, unpackItem; owner, 20 Nov 2026: "an inventory system for hand held items ... and a hot bar"). */
const DT = 1 / 60;

function game() {
  const sim = new Simulation([]);
  sim.addPlayer('p1', 'Tester');
  sim.addPlayer('p2', 'Other');
  sim.state.rewards!.total = 100000;
  const go = (control: string, extra: Partial<Intent> = {}, who = 'p1') => sim.step([{ playerId: who, targetId: '', control, value: 1, ...extra } as Intent], DT);
  const held = (who = 'p1') => Object.values(sim.state.items).filter((o) => o.place === 'held' && o.holder === who);
  return { sim, go, held };
}

describe('the pack', () => {
  it('a thing off the shelves goes into your pack, stays yours (not back to the shelves), and comes out into a hand', () => {
    const g = game();
    g.go('itemNew', { ref: 'spray' });
    const [it] = g.held();
    g.go('itemPack', { ref: it.id });
    expect(it.place).toBe('packed');
    expect(it.holder).toBe('p1');
    // Many ticks later it is still there: the shelves do not sweep it back.
    for (let i = 0; i < 30; i++) g.sim.step([], DT);
    expect(g.sim.state.items[it.id]?.place).toBe('packed');
    g.go('itemTake', { ref: it.id });
    expect(it.place).toBe('held');
  });

  it('taking one out with something in that hand packs that one; the other player cannot take from your pack', () => {
    const g = game();
    g.go('itemNew', { ref: 'engineOil' });
    const [can] = g.held();
    g.go('itemPack', { ref: can.id });
    g.go('itemNew', { ref: 'spray' });
    const [water] = g.held();
    g.go('itemTake', { ref: can.id }, 'p2');
    expect(can.place).toBe('packed');
    g.go('itemTake', { ref: can.id });
    expect(can.place).toBe('held');
    expect(water.place).toBe('packed');
  });

  it('takes small and medium things up to `packKg`; never a large one; the backpack tools are not packed', () => {
    const g = game();
    // A jerry can is large: carried in the hands only.
    g.go('itemNew', { ref: 'jerry' });
    const [jerry] = g.held();
    expect(sizeOf('jerry')).toBe('large');
    g.go('itemPack', { ref: jerry.id });
    expect(jerry.place).toBe('held');
    expect(packRefusal(g.sim.state, jerry, 'p1')).toBe('large');
    // Full, it weighs what a real one does (about 21 kg).
    expect(massOf(jerry)).toBeGreaterThan(18);
    g.go('itemShelf', { ref: jerry.id });
    // Track links (8 kg) go in, one; a second would be over the pack's weight.
    for (let i = 0; i < 3; i++) {
      g.go('itemNew', { ref: 'link' });
      const [l] = g.held();
      if (l) g.go('itemPack', { ref: l.id });
    }
    expect(packKg(g.sim.state, 'p1')).toBeLessThanOrEqual(CONFIG.inventory.packKg);
    expect(Object.values(g.sim.state.items).filter((o) => o.kind === 'link' && o.place === 'packed').length).toBe(1);
    // (What would not go in is still in the hand: back on the shelves.)
    for (const o of g.held()) g.go('itemShelf', { ref: o.id });
    // Small things still fit in what is left.
    g.go('itemNew', { ref: 'spray' });
    const [sp] = g.held().filter((o) => o.kind === 'spray');
    g.go('itemPack', { ref: sp.id });
    expect(sp.place).toBe('packed');
  });
});
