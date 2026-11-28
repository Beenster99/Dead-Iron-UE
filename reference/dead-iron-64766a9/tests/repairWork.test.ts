import * as THREE from 'three';
import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { cellOf, dentFlatness, dentOf, holeCells, surfaceCells, thickAt, thickCells, workAt, workShares, type WorkTarget } from '../src/sim/restore';
import { cutFor, holeCut, rustField, thickCut } from '../src/sim/rustField';
import { Simulation } from '../src/sim/simulation';
import { DENTS } from '../src/view/truck/wreckage';
import { REGION } from '../src/world/region';
import type { ItemState, TruckState } from '../src/sim/world';

/**
 * DAMAGE REPAIR (change set 271; owner, 27 Nov 2026): holes ragged where the rust field is
 * lowest (not 20 cm squares), thick scale that the grinder takes and the brush only scratches,
 * the hammer reaching the bottom of a deep dent and beating it fully flat, a choice of paint colour.
 */
const R = CONFIG.restore;
const shop: [number, number, number] = [REGION.bench.x, 0, REGION.bench.z];

function yard(age = 0.8) {
  const sim = new Simulation(['healthy'], ['ranger'], 0);
  sim.addPlayer('p', 'Restorer');
  const t = sim.state.trucks['truck-1'];
  t.decay = { seed: 1, livery: 0, missing: { doors: [false, false], panels: [false, false], parts: [] }, trouble: { coolant: 1, oil: 1 }, tyres: [1, 1, 1, 1], brakes: [false, false], age } as unknown as TruckState['decay'];
  t.gone = t.gone.filter((g) => g !== 'wingR');
  return { sim, t };
}
const tool = (sim: Simulation, kind: 'brush' | 'primer' | 'paint' | 'grinder' | 'welder' | 'hammer'): ItemState => {
  const it: ItemState = sim.state.items[kind] ?? { id: kind, kind, place: 'held', holder: 'p', hand: 1, amount: R.cans, on: null };
  Object.assign(it, { place: 'held', holder: 'p', hand: 1, amount: R.cans });
  sim.state.items[kind] = it;
  return it;
};
const mid = (key: string): [number, number, number] => key.split(',').map((n) => (Number(n) + 0.5) * R.cell) as [number, number, number];

describe('repair work: the rust field, thick scale, dents, colours', () => {
  it('the rust field is the same everywhere it is asked, and its cuts give the shares asked for', () => {
    expect(rustField(0.3, 1.1, -0.7)).toBe(rustField(0.3, 1.1, -0.7));
    for (const share of [0.05, 0.2, 0.5]) {
      const cut = cutFor(share);
      let under = 0;
      for (let i = 0; i < 4000; i++) if (rustField(Math.sin(i) * 2.3, Math.cos(i * 1.7) * 2.1, Math.sin(i * 0.37) * 2.6) < cut) under++;
      expect(Math.abs(under / 4000 - share)).toBeLessThan(0.05);
    }
    // No holes on sound metal; the thick cut always above the holes'.
    expect(holeCut(0)).toBe(-1);
    expect(thickCut(0.9, 0.5)).toBeGreaterThan(holeCut(0.5));
  });

  it('holes are ragged: they open out from the deepest rust as it grows, and are not laid on a grid of squares', () => {
    const small = holeCells('ranger', 'wingR', 0.3);
    const big = holeCells('ranger', 'wingR', 0.8);
    expect(small.size).toBeGreaterThan(0);
    expect(big.size).toBeGreaterThan(small.size);
    for (const k of small) expect(big.has(k)).toBe(true);
    // (On the old 20 cm squares every block of 5 cells a side was all hole or none: now the holes' edges cross the blocks.)
    const surf = surfaceCells('ranger', 'wingR')!;
    const blocks = new Map<string, [number, number]>();
    for (const k of surf.keys) {
      const b = k.split(',').map((n) => Math.floor(Number(n) / 5)).join(',');
      const v = blocks.get(b) ?? [0, 0];
      v[0]++;
      if (big.has(k)) v[1]++;
      blocks.set(b, v);
    }
    const mixed = [...blocks.values()].filter(([n, h]) => h > 0 && h < n).length;
    expect(mixed).toBeGreaterThan(3);
  });

  it('thick scale: the wire brush only scratches it, the grinder takes it back to bare metal', () => {
    const { sim, t } = yard(0.9);
    const w: WorkTarget = { truck: t, place: 'wingR' };
    const thick = [...thickCells('ranger', 'wingR', 0.9, workHoles(0.9))].filter((k) => !holeCells('ranger', 'wingR', workHoles(0.9)).has(k));
    expect(thick.length).toBeGreaterThan(10);
    const p = mid(thick[0]);
    expect(thickAt(w, p)).toBe(true);
    // Held there as long as it takes to brush ordinary rust, it is still rusty.
    workAt(sim.state, w, tool(sim, 'brush'), p, R.brush.time * 1.05, shop);
    expect(t.work?.wingR?.[thick[0]]?.[0] ?? 0).toBe(0);
    // The grinder: bare in its own time.
    workAt(sim.state, w, tool(sim, 'grinder'), p, R.grinder.time * 1.05, shop);
    expect(t.work!.wingR[thick[0]][0]).toBe(1);
    expect(thickAt(w, p)).toBe(false);
  });

  it("the hammer meets a deep dent's bottom, off her surface as made, and beats it out there", () => {
    const { sim, t } = yard(0.3);
    const w: WorkTarget = { truck: t, place: 'wingR' };
    const [key] = [...surfaceCells('ranger', 'wingR')!.keys];
    const p = mid(key);
    // Struck 15 cm in from her surface (where a deep dent's floor is): the cells nearest still take it.
    const into: [number, number, number] = [p[0] - 0.15, p[1], p[2]];
    t.looks = { wingR: { age: 0.3, livery: 0, dents: t.id } };
    expect(workAt(sim.state, w, tool(sim, 'hammer'), into, R.hammer.time * 1.05, shop)).toBeGreaterThan(0);
    // (The cells beaten are the panel's own nearest the blow.)
    const beaten = Object.keys(t.work!.wingR).map((k) => mid(k));
    expect(Math.min(...beaten.map((b) => Math.hypot(b[0] - into[0], b[1] - into[1], b[2] - into[2])))).toBeLessThan(R.hammer.reach);
  });

  it('a dent is beaten fully flat, counted on its own panel, and a part restored with its dents beaten out has none', () => {
    const { sim, t } = yard(0.3);
    const w: WorkTarget = { truck: t, place: 'wingR' };
    const surf = [...surfaceCells('ranger', 'wingR')!.keys];
    const at = new THREE.Vector3(...mid(surf[Math.floor(surf.length / 2)]));
    const dent = { at, into: new THREE.Vector3(0, -1, 0), r: 0.3, depth: 0.12 };
    DENTS.set(t.id, [dent]);
    t.looks = { wingR: { age: 0.3, livery: 0, dents: t.id } };
    expect(dentFlatness('ranger', 'wingR', t.work?.wingR, dent)).toBe(0);
    expect(dentOf(w)).toBe(1);
    // Beaten all over where it is, a blow at each cell of its panel.
    const ham = tool(sim, 'hammer');
    for (const k of surf) {
      const p = mid(k);
      if (new THREE.Vector3(...p).distanceTo(at) < dent.r) workAt(sim.state, w, ham, p, R.hammer.time * 1.05, shop);
    }
    expect(dentFlatness('ranger', 'wingR', t.work?.wingR, dent)).toBe(1);
    expect(dentOf(w)).toBe(0);
    DENTS.delete(t.id);
  });

  it('a paint can tinted at the colour card paints its colour, and a part restored in it keeps it', () => {
    const { sim, t } = yard(0.2);
    const w: WorkTarget = { truck: t, place: 'wingR' };
    const paint = tool(sim, 'paint');
    const red = CONFIG.restore.colours.findIndex((c) => c.name === 'Poppy red');
    expect(red).toBeGreaterThan(0);
    sim.step([{ playerId: 'p', targetId: t.id, control: 'paintColour', value: red, ref: paint.id }], 1 / 60);
    expect(paint.colour).toBe(red);
    const cells = [...surfaceCells('ranger', 'wingR')!.keys];
    for (const k of cells) workAt(sim.state, w, tool(sim, 'grinder'), mid(k), R.grinder.time * 1.05, shop);
    for (const k of cells) workAt(sim.state, w, tool(sim, 'primer'), mid(k), R.primer.time * 1.05, shop);
    // Part way: the painted cells carry the colour.
    const half = cells.slice(0, Math.floor(cells.length / 2));
    for (const k of half) workAt(sim.state, w, tool(sim, 'paint'), mid(k), R.paint.time * 1.05, shop);
    expect(t.work!.wingR[half[0]][0]).toBe(3);
    expect(t.work!.wingR[half[0]][4]).toBe(red);
    expect(workShares(w).painted).toBeGreaterThan(0.3);
    for (const k of cells) workAt(sim.state, w, tool(sim, 'paint'), mid(k), R.paint.time * 1.05, shop);
    const states: Record<number, number> = {};
    for (const c of Object.values(t.work?.wingR ?? {})) states[c[0]] = (states[c[0]] ?? 0) + 1;
    expect(t.work?.wingR, `restored (${JSON.stringify(states)})`).toBeUndefined();
    expect(t.looks!.wingR.paint).toBe(`ranger:#${CONFIG.restore.colours[red].colour!.toString(16).padStart(6, '0')}`);
    // (A can only ever tinted by the one holding it.)
    paint.holder = 'someone else';
    sim.step([{ playerId: 'p', targetId: t.id, control: 'paintColour', value: 1, ref: paint.id }], 1 / 60);
    expect(paint.colour).toBe(red);
    expect(cellOf(0, 0, 0)).toBe('0,0,0');
  });
});

/** A wreck's rust-through at this age (as conditionOf works it out). */
function workHoles(age: number): number {
  const D = CONFIG.decay;
  return Math.max(0, (age - D.holesFrom) / (1 - D.holesFrom));
}
