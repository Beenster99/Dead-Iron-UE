import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { partOf } from '../src/sim/catalogue';
import { Simulation } from '../src/sim/simulation';
import { catalogueStock, dealStock, orderPart, outOfStock, partPrice, stepStock, STOCK_FAMILIES, stockFamily, usedOffer } from '../src/sim/shop';
import type { WorldState } from '../src/sim/world';
import { REGION } from '../src/world/region';

/**
 * The used parts market (owner, 24 Nov 2026; sim/shop.ts, CONFIG.shop.stock and .used): new parts
 * are sometimes out at the makers, by family; Mr. Hughes always has a used one, worn, with what is
 * wrong with it in his note, and only faults a repair kit on the shelves mends.
 */
const DT = 1 / 60;

function game(money = 100000): Simulation {
  const sim = new Simulation([]);
  sim.addPlayer('p1', 'Tester');
  sim.state.rewards!.total = money;
  sim.step([], DT);
  return sim;
}

/** A stream of numbers for dealing: always `x`. */
const always = (x: number) => () => x;

describe('the makers run short', () => {
  it('the stock is dealt on the first tick, and each family is out by its own chance', () => {
    const sim = game();
    expect(sim.state.stock).toBeDefined();
    expect(sim.state.stock!.day).toBe(0);
    // Over many mornings, an engine is out far more often than a fuel filter.
    const s = sim.state;
    const n = { engine: 0, fuelFilter: 0 };
    for (let d = 0; d < 2000; d++) {
      dealStock(s);
      if (s.stock!.out.includes('engine')) n.engine++;
      if (s.stock!.out.includes('fuelFilter')) n.fuelFilter++;
    }
    expect(n.engine / 2000).toBeCloseTo(CONFIG.shop.stock.chance.engine, 1);
    expect(n.fuelFilter / 2000).toBeLessThan(0.1);
    expect(STOCK_FAMILIES).toContain('body');
  });

  it('is dealt again only when the clock passes the morning, and not within a day', () => {
    const s = game().state;
    dealStock(s, always(0.99));
    const day = s.stock!.day;
    s.clock = 10;
    stepStock(s, 9);
    expect(s.stock!.day).toBe(day);
    // Over midnight, still before the morning: the same day's stock.
    s.clock = 1;
    stepStock(s, 23.5);
    expect(s.stock!.day).toBe(day);
    // Past the morning, a new day.
    s.clock = CONFIG.shop.stock.restock + 0.01;
    stepStock(s, CONFIG.shop.stock.restock - 0.01);
    expect(s.stock!.day).toBe(day + 1);
  });

  it('a part out cannot be ordered new nor reconditioned, but Mr. Hughes has one', () => {
    const sim = game();
    const s = sim.state;
    dealStock(s, always(0)); // (everything out)
    expect(outOfStock(s, 'ranger', 'starter')).toBe(true);
    expect(outOfStock(s, 'ranger', 'doorR')).toBe(true);
    // (Add-ons never run short.)
    expect(stockFamily('ranger', 'snorkel')).toBeNull();
    const money = s.rewards!.total;
    expect(orderPart(s, 'ranger', 'starter', 'new')).toBeNull();
    expect(orderPart(s, 'ranger', 'starter', 'recon')).toBeNull();
    expect(s.rewards!.total).toBe(money);
    const id = orderPart(s, 'ranger', 'starter', 'used');
    expect(id).not.toBeNull();
    expect(s.rewards!.total).toBe(money - partPrice('ranger', 'starter', 'used'));
    // Back in: new again.
    dealStock(s, always(0.99));
    expect(orderPart(s, 'ranger', 'starter', 'new')).not.toBeNull();
  });

  it('the board\'s intent orders used with value 2', () => {
    const sim = game();
    sim.step([{ playerId: 'p1', targetId: '', control: 'partOrder', value: 2, ref: 'ranger|starter' }], DT);
    const p = Object.values(sim.state.parts).find((o) => o.place === 'starter')!;
    expect(p.note).toBeTruthy();
    expect(p.fit!.wear).toBeGreaterThanOrEqual(CONFIG.shop.used.wear[0]);
  });
});

describe("Mr. Hughes's used parts", () => {
  it('cost a quarter of new, less than reconditioned', () => {
    for (const [k, p] of [['ranger', 'starter'], ['ranger', 'engine'], ['scout', 'doorR']]) {
      expect(partPrice(k, p, 'used')).toBeLessThan(partPrice(k, p, 'recon'));
      expect(partPrice(k, p, 'used')).toBeCloseTo(partPrice(k, p, 'new') * CONFIG.shop.used.price, -1);
    }
  });

  it('every part the board sells, on many days: worn, and every fault one a shelf kit mends, named in his note', () => {
    const s = game().state;
    const kits = Object.values(CONFIG.restore.kits as Record<string, { family: string; fixes: string[] }>);
    const parts = catalogueStock();
    let faulty = 0;
    for (let d = 0; d < 30; d++) {
      dealStock(s);
      for (const c of parts) {
        const o = usedOffer(s, c.kinds[0], c.slot);
        expect(o.note.length).toBeGreaterThan(5);
        expect(o.age).toBeGreaterThanOrEqual(CONFIG.shop.used.wear[0]);
        const fam = partOf(o.fit!.part)!.family;
        for (const f of Object.keys(o.fit!.faults)) {
          faulty++;
          expect(kits.some((k) => k.family === fam && k.fixes.includes(f)), `${fam}:${f}`).toBe(true);
          expect(o.note).toContain('Wants');
        }
        if (!Object.keys(o.fit!.faults).length) expect(o.note).toContain('Tired');
      }
    }
    // (Some of them do come faulty: starters, radiators, engines.)
    expect(faulty).toBeGreaterThan(20);
  });

  it('the part that comes is the one the board showed, and the next he has may differ', () => {
    const s = game().state;
    dealStock(s);
    const shown = usedOffer(s, 'ranger', 'starter');
    const id = orderPart(s, 'ranger', 'starter', 'used')!;
    const got = s.parts[id];
    expect(got.note).toBe(shown.note);
    expect(got.fit).toEqual(shown.fit);
    expect(got.look!.age).toBe(shown.age);
    // His offer moved on to his next one.
    expect(s.stock!.sold['ranger|starter']).toBe(1);
    // And the same on another machine with the same stock (a joiner reads the host's).
    const other = structuredClone(s) as WorldState;
    expect(usedOffer(other, 'ranger', 'starter')).toEqual(usedOffer(s, 'ranger', 'starter'));
  });

  it('a faulty used starter is mended by the starter rebuild kit (its note goes)', async () => {
    const R = await import('../src/sim/rebuild');
    const s = game().state;
    // Find a day he has a starter with something wrong with it.
    let id = '';
    for (let d = 0; d < 50 && !id; d++) {
      dealStock(s);
      if (Object.keys(usedOffer(s, 'ranger', 'starter').fit!.faults).length) id = orderPart(s, 'ranger', 'starter', 'used')!;
    }
    expect(id).not.toBe('');
    const p = s.parts[id];
    p.fit!.grime = 0;
    const kitId = 'kitStarter#1';
    s.items[kitId] = { id: kitId, kind: 'kitStarter', place: 'held', holder: 'p1', hand: 1, amount: 0, on: null } as never;
    // (Laid in the workshop, by the bench: where the rebuild is done.)
    p.at = [REGION.bench.x + 2, REGION.bench.z + 2];
    expect(R.rebuildRefusal(s, s.items[kitId], p)).toBeNull();
    let r = 'working';
    for (let k = 0; k < 400 && r === 'working'; k++) r = R.rebuild(s, 'p1', id, 0.1);
    expect(r).toBe('done');
    expect(Object.keys(p.fit!.faults)).toHaveLength(0);
    expect(p.note).toBeUndefined();
  });
});
