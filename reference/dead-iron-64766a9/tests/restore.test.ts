import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { placeOf } from '../src/sim/parts';
import { cellOf, conditionOf, dentOf, holeCells, holesOf, inWorkshop, placeAt, refusal, rustyHoleAt, stepRestore, surfaceCells, workAt, workShares, type WorkTarget } from '../src/sim/restore';
import { Simulation } from '../src/sim/simulation';
import { REGION } from '../src/world/region';
import type { ItemState, TruckState, WorkMap } from '../src/sim/world';

/**
 * RESTORATION (run 3, S1; sim/restore.ts): a part's surface in cells, the wire brush, primer and
 * paint, bare metal rusting again, a part restored. On the proving ground, whose workshop is by
 * its bench.
 */
const R = CONFIG.restore;

function yard(age = 0.8) {
  const sim = new Simulation(['healthy'], ['ranger'], 0);
  sim.addPlayer('p', 'Restorer');
  const t = sim.state.trucks['truck-1'];
  // An old truck's wing: rusty.
  t.decay = { ...(t.decay ?? { seed: 1, livery: 0, missing: { doors: [false, false], panels: [false, false], parts: [] }, trouble: { coolant: 1, oil: 1 }, tyres: [1, 1, 1, 1], brakes: [false, false] }), age } as TruckState['decay'];
  t.gone = t.gone.filter((g) => g !== 'wingR');
  return { sim, t };
}
const tool = (sim: Simulation, kind: 'brush' | 'primer' | 'paint' | 'grinder' | 'welder' | 'hammer' | 'patchKit'): ItemState => {
  const it: ItemState = sim.state.items[kind] ?? { id: kind, kind, place: 'held', holder: 'p', hand: 1, amount: R.cans, on: null };
  Object.assign(it, { place: 'held', holder: 'p', hand: 1 });
  if (kind === 'primer' || kind === 'paint' || kind === 'patchKit') it.amount = R.cans;
  sim.state.items[kind] = it;
  return it;
};
/** Every cell of the part's surface, its middle (her design frame). */
const middles = (kind: string, place: string): [number, number, number][] =>
  [...surfaceCells(kind, place)!.keys].map((k) => k.split(',').map((n) => (Number(n) + 0.5) * R.cell) as [number, number, number]);
/** A tool worked over the whole part, cell by cell, long enough for each. */
function over(sim: Simulation, w: WorkTarget, it: ItemState, where: [number, number, number], kind: string, place: string): void {
  // (Each cell held just long enough: the tool's time, a little over.)
  // (And passed over each part of it once: a cell already done is not gone over again, as a player's passes would not.)
  const dt = R[it.kind as 'brush' | 'primer' | 'paint' | 'grinder'].time * 1.05;
  const want = it.kind === 'brush' || it.kind === 'grinder' ? 1 : it.kind === 'primer' ? 2 : 3;
  const map = (): WorkMap | undefined => ('truck' in w ? w.truck.work?.[w.place] : w.part.work);
  for (const p of middles(kind, place)) if ((map()?.[cellOf(...p)]?.[0] ?? 0) !== want) workAt(sim.state, w, it, p, dt, where);
}

describe('restoration: condition, the wire brush, primer and paint', () => {
  it('a wheel on her is ground, primed and painted as a panel is (change set 290)', () => {
    const { sim, t } = yard();
    const w = { truck: t, place: 'wheel1' };
    const shop: [number, number, number] = [REGION.bench.x, 0, REGION.bench.z];
    expect(holesOf(w), 'thick wheel steel').toBe(0);
    expect(refusal(w, tool(sim, 'grinder'), shop)).toBeNull();
    for (const k of ['grinder', 'primer', 'paint'] as const) over(sim, w, tool(sim, k), shop, 'ranger', 'wheel1');
    // Restored: a look of its own, as new, its work done; and no holes in thick wheel steel.
    expect(t.work?.wheel1).toBeUndefined();
    expect(t.looks!.wheel1.age).toBe(0);
  });

  it("a part's surface is cut into cells, and a point on it is found to be that part", () => {
    const { t } = yard();
    const c = surfaceCells('ranger', 'wingR')!;
    expect(c.keys.size).toBeGreaterThan(100);
    const [p] = middles('ranger', 'wingR');
    expect(placeAt(t, p)).toBe('wingR');
    // Not glass, nor a wheel, nor the engine.
    expect(surfaceCells('ranger', 'screenR')).toBeNull();
    // (A wheel's painted steel is worked too, change set 290; a car's plain unpainted wheel has none.)
    expect(surfaceCells('ranger', 'wheel0')!.keys.size).toBeGreaterThan(100);
    expect(surfaceCells('scout', 'wheel0')).toBeNull();
    expect(surfaceCells('ranger', 'engine')).toBeNull();
  });

  it('the wire brush takes rust back to bare metal where it is held, in the field too; left bare, it rusts again', () => {
    const { sim, t } = yard();
    const brush = tool(sim, 'brush');
    const [p] = middles('ranger', 'wingR');
    const field: [number, number, number] = [REGION.bench.x + 200, 0, REGION.bench.z + 200];
    expect(inWorkshop(field[0], field[2])).toBe(false);
    const w = { truck: t, place: 'wingR' };
    // A moment is not enough; held there, the cells under it go bare.
    workAt(sim.state, w, brush, p, R.brush.time * 0.4, field);
    expect(workShares(w).bare).toBe(0);
    workAt(sim.state, w, brush, p, R.brush.time * 0.7, field);
    const bare = workShares(w).bare;
    expect(bare).toBeGreaterThan(0);
    expect(t.work!.wingR[cellOf(...p)][0]).toBe(1);
    // It has its own look now (drawn apart from her).
    expect(t.looks?.wingR).toBeTruthy();
    // Left: it rusts again.
    sim.state.time += R.rerust + 1;
    stepRestore(sim.state);
    expect(workShares(w).bare).toBe(0);
  });

  it('primer and paint work anywhere (the backpack\'s since change set 270): primer only on bare metal, paint only on primer; painted all over, it is restored', () => {
    // (Old, but not yet rusted through nor scaled: holes are S2's, thick scale the grinder's. Since
    // change set 297 rust starts at a wing's edges and lower lip, so a 0.42 wing has scale there.)
    const { sim, t } = yard(0.3);
    const w = { truck: t, place: 'wingR' };
    const shop: [number, number, number] = [REGION.bench.x, 0, REGION.bench.z];
    const field: [number, number, number] = [REGION.bench.x + 200, 0, REGION.bench.z + 200];
    const [p] = middles('ranger', 'wingR');
    // Primer on rust does nothing; paint on bare metal does nothing.
    expect(workAt(sim.state, w, tool(sim, 'primer'), p, 1, shop)).toBe(0);
    workAt(sim.state, w, tool(sim, 'brush'), p, 1, shop);
    expect(workAt(sim.state, w, tool(sim, 'paint'), p, 1, shop)).toBe(0);
    // In the field too (the backpack's).
    expect(workAt(sim.state, w, tool(sim, 'primer'), p, 1, field)).toBeGreaterThan(0);
    expect(t.work!.wingR[cellOf(...p)][0]).toBe(2);
    expect(workAt(sim.state, w, tool(sim, 'paint'), p, 1, shop)).toBeGreaterThan(0);
    expect(t.work!.wingR[cellOf(...p)][0]).toBe(3);
    // The whole wing: brushed, primed, painted.
    over(sim, w, tool(sim, 'brush'), shop, 'ranger', 'wingR');
    expect(workShares(w).bare).toBeGreaterThan(0.95);
    over(sim, w, tool(sim, 'primer'), shop, 'ranger', 'wingR');
    over(sim, w, tool(sim, 'paint'), shop, 'ranger', 'wingR');
    const look = t.looks!.wingR;
    expect(look.age).toBe(0);
    expect(conditionOf(look).rust).toBe(0);
    expect(t.work?.wingR, 'its work done').toBeUndefined();
  });

  it('the backpack\'s cans never run out: what they spray is charged as it goes (change set 270)', () => {
    const { sim, t } = yard();
    const w = { truck: t, place: 'wingR' };
    const shop: [number, number, number] = [REGION.bench.x, 0, REGION.bench.z];
    over(sim, w, tool(sim, 'brush'), shop, 'ranger', 'wingR');
    sim.state.rewards!.total = 1000;
    const primer = tool(sim, 'primer');
    primer.amount = 2;
    over(sim, w, primer, shop, 'ranger', 'wingR');
    expect(primer.amount).toBe(2);
    expect(workShares(w).primed).toBeGreaterThan(0.5);
    // (Charged as it mounts: what is owed so far, in pounds, CONFIG.restore.chargeEvery at a time.)
    expect((sim.state.spend?.primer ?? 0) + (1000 - sim.state.rewards!.total)).toBeGreaterThan(0);
    // (The quick patch's tin still runs out.)
    const tin = tool(sim, 'patchKit');
    tin.amount = 0;
    expect(refusal(w, tin, shop, sim.state)).toBe('empty');
  });

  it('by the hands: a held brush on her through the intent; taken off, the part keeps its work, and on a loose part it goes on', () => {
    const { sim, t } = yard();
    tool(sim, 'brush');
    const [p] = middles('ranger', 'wingR');
    for (let i = 0; i < 8; i++) sim.step([{ playerId: 'p', targetId: t.id, control: 'restore', value: 0.1, args: p }], 1 / 60);
    expect(workShares({ truck: t, place: 'wingR' }).bare).toBeGreaterThan(0);
    // Off her (its bolts out), the work goes with it.
    t.unbolted.wingR = (1 << placeOf('ranger', 'wingR')!.bolts.length) - 1;
    sim.state.items.brush.place = 'home';
    sim.step([{ playerId: 'p', targetId: t.id, control: 'partOff', value: 0, ref: 'wingR' }], 1 / 60);
    const o = Object.values(sim.state.parts).find((q) => q.place === 'wingR')!;
    expect(o.work && Object.keys(o.work).length).toBeGreaterThan(0);
    expect(t.work?.wingR).toBeUndefined();
    // Laid down and brushed some more, as a loose part.
    sim.step([{ playerId: 'p', targetId: t.id, control: 'partLay', value: 0, ref: o.id, args: [t.pos[0] + 4, t.pos[2], 0] }], 1 / 60);
    tool(sim, 'brush');
    const n0 = Object.keys(o.work!).length;
    const q = middles('ranger', 'wingR')[40];
    for (let i = 0; i < 8; i++) sim.step([{ playerId: 'p', targetId: t.id, control: 'restore', value: 0.1, ref: `part:${o.id}`, args: q }], 1 / 60);
    expect(Object.keys(o.work!).length).toBeGreaterThan(n0);
  });
});

describe('restoration S2: holes and dents', () => {
  const shop: [number, number, number] = [REGION.bench.x, 0, REGION.bench.z];
  const field: [number, number, number] = [REGION.bench.x + 200, 0, REGION.bench.z + 200];
  const holesOfWing = (t: TruckState) => holeCells('ranger', 'wingR', conditionOf(t.looks?.wingR ?? { age: t.decay!.age, livery: 0 }).holes);

  it('a wing rusted through has its holes as cells, the same each time, more the further gone', () => {
    const a = yard(0.6).t;
    const b = yard(0.85).t;
    const ha = holesOfWing(a);
    expect(ha.size).toBeGreaterThan(0);
    expect(holesOfWing(b).size).toBeGreaterThan(ha.size);
    expect([...holesOfWing(yard(0.6).t)]).toEqual([...ha]);
    // Nothing to brush, prime or paint in a hole.
    const { sim, t } = yard(0.6);
    const [hole] = [...holesOfWing(t)];
    const p = hole.split(',').map((n) => (Number(n) + 0.5) * R.cell) as [number, number, number];
    const w = { truck: t, place: 'wingR' };
    workAt(sim.state, w, tool(sim, 'brush'), p, 1, shop);
    expect(t.work?.wingR?.[hole]).toBeUndefined();
  });

  it('the welder (the workshop\'s) patches holes; the quick patch fills small ones anywhere; too far gone, nothing saves it', () => {
    // Medium holes: welded in the barn, not in the field; too big for filler.
    {
      const { sim, t } = yard(0.75);
      const w = { truck: t, place: 'wingR' };
      const [hole] = [...holesOfWing(t)];
      const p = hole.split(',').map((n) => (Number(n) + 0.5) * R.cell) as [number, number, number];
      expect(workAt(sim.state, w, tool(sim, 'welder'), p, 1, field)).toBe(0);
      expect(workAt(sim.state, w, tool(sim, 'patchKit'), p, 1, field), 'too big for filler').toBe(0);
      // (Change set 290: the weld does not take on rust; the grinder takes it back to a clean hole first.)
      expect(rustyHoleAt(w, p)).toBe(true);
      expect(workAt(sim.state, w, tool(sim, 'welder'), p, 1, shop), 'rusty edge').toBe(0);
      expect(workAt(sim.state, w, tool(sim, 'grinder'), p, R.grinder.time * 1.05, shop)).toBeGreaterThan(0);
      expect(t.work!.wingR[hole][0]).toBe(7);
      expect(rustyHoleAt(w, p)).toBe(false);
      expect(workShares(w).open, 'a clean hole is still a hole').toBeGreaterThan(0);
      expect(workAt(sim.state, w, tool(sim, 'welder'), p, 1, shop)).toBeGreaterThan(0);
      expect(t.work!.wingR[hole][0]).toBe(4);
      // (And primer goes on the patch.)
      workAt(sim.state, w, tool(sim, 'primer'), p, 1, shop);
      expect(t.work!.wingR[hole][0]).toBe(2);
    }
    // Small holes: filled in the field.
    {
      const { sim, t } = yard(0.58);
      const w = { truck: t, place: 'wingR' };
      const [hole] = [...holesOfWing(t)];
      const p = hole.split(',').map((n) => (Number(n) + 0.5) * R.cell) as [number, number, number];
      expect(workAt(sim.state, w, tool(sim, 'patchKit'), p, 1, field), 'rusty edge').toBe(0);
      workAt(sim.state, w, tool(sim, 'grinder'), p, R.grinder.time * 1.05, field);
      expect(workAt(sim.state, w, tool(sim, 'patchKit'), p, 1, field)).toBeGreaterThan(0);
      expect(t.work!.wingR[hole][0]).toBe(6);
    }
    // Too far gone.
    {
      const { sim, t } = yard(0.97);
      const w = { truck: t, place: 'wingR' };
      expect(refusal(w, tool(sim, 'welder'), shop)).toBe('gone');
      const [hole] = [...holesOfWing(t)];
      const p = hole.split(',').map((n) => (Number(n) + 0.5) * R.cell) as [number, number, number];
      expect(workAt(sim.state, w, tool(sim, 'welder'), p, 1, shop)).toBe(0);
    }
  });

  it('painted all over with holes still open, it is not restored; welded, ground, beaten, primed and painted, it is: no holes, no rust, its dents out', () => {
    const { sim, t } = yard(0.75);
    const w = { truck: t, place: 'wingR' };
    over(sim, w, tool(sim, 'grinder'), shop, 'ranger', 'wingR');
    over(sim, w, tool(sim, 'primer'), shop, 'ranger', 'wingR');
    over(sim, w, tool(sim, 'paint'), shop, 'ranger', 'wingR');
    expect(workShares(w).open, 'holes still open').toBeGreaterThan(0);
    expect(t.work?.wingR, 'not done').toBeDefined();
    expect(t.looks!.wingR.age).toBeGreaterThan(0);
    // The holes welded; the dents beaten out (that cracks the paint there); ground, primed, painted again.
    for (const k of holesOfWing(t)) workAt(sim.state, w, tool(sim, 'welder'), k.split(',').map((n) => (Number(n) + 0.5) * R.cell) as [number, number, number], R.welder.time * 1.05, shop);
    expect(workShares(w).open).toBe(0);
    const ham = tool(sim, 'hammer');
    for (const p of middles('ranger', 'wingR')) workAt(sim.state, w, ham, p, R.hammer.time * 1.05, shop);
    expect(dentOf(w)).toBe(0);
    over(sim, w, tool(sim, 'grinder'), shop, 'ranger', 'wingR');
    over(sim, w, tool(sim, 'primer'), shop, 'ranger', 'wingR');
    over(sim, w, tool(sim, 'paint'), shop, 'ranger', 'wingR');
    const look = t.looks!.wingR;
    expect(t.work?.wingR, 'restored').toBeUndefined();
    expect(conditionOf(look).holes).toBe(0);
    expect(conditionOf(look).rust).toBe(0);
    expect(look.dent).toBe(0);
  });

  it('the hammer cracks paint where it beats; the grinder and the welder cost money as they are used', () => {
    const { sim, t } = yard(0.75);
    const w = { truck: t, place: 'wingR' };
    const [p] = middles('ranger', 'wingR').filter((q) => !holesOfWing(t).has(cellOf(...q)));
    workAt(sim.state, w, tool(sim, 'brush'), p, 1, shop);
    workAt(sim.state, w, tool(sim, 'primer'), p, 1, shop);
    workAt(sim.state, w, tool(sim, 'paint'), p, 1, shop);
    expect(t.work!.wingR[cellOf(...p)][0]).toBe(3);
    workAt(sim.state, w, tool(sim, 'hammer'), p, 1, shop);
    expect(t.work!.wingR[cellOf(...p)][0]).toBe(1);
    sim.state.rewards!.total = 1000;
    const grinder = tool(sim, 'grinder');
    // (Rust to grind each time: what is already bare costs nothing to go over.)
    for (let i = 0; i < 800; i++) {
      delete t.work!.wingR;
      workAt(sim.state, w, grinder, middles('ranger', 'wingR')[i % 300], 0.1, shop);
    }
    expect(sim.state.rewards!.total).toBeLessThan(1000);
    expect(sim.state.rewards!.log.some((l) => /discs/.test(l.label))).toBe(true);
  });
});
