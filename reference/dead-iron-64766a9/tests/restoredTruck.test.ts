import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Vec3 } from '../src/core/math';
import { isGone, ownLook, placesOf } from '../src/sim/parts';
import { cellOf, placeAt, refusal, restorable, SHELL, surfaceCells, workAt, type WorkTarget, thickAt } from '../src/sim/restore';
import { partPrice, truckPrice } from '../src/sim/shop';
import { Simulation } from '../src/sim/simulation';
import { REGION } from '../src/world/region';
import type { ItemState, TruckState, WorkMap } from '../src/sim/world';

/**
 * RESTORED TRUCKS (run 3, S4; sim/restore.ts SHELL): her shell (the metal of hers that never
 * comes off) is worked as a part is and its look is hers; a truck whose shell and parts are
 * restored looks restored; and restoring costs much less than new, in time and small things.
 */
const R = CONFIG.restore;
const K = CONFIG.shop.kit;
const KINDS = ['ranger', 'scout', 'wayfarer', 'drover', 'carrier', 'surveyor', 'thane'];
const SHOP: Vec3 = [REGION.bench.x + 1, 0, REGION.bench.z];

function oldTruck(kind = 'ranger', age = 0.8) {
  const sim = new Simulation(['healthy'], [kind], 0);
  sim.addPlayer('p', 'Restorer');
  const t = sim.state.trucks['truck-1'];
  t.decay = { seed: 1, livery: 0, age, missing: { doors: [false, false], panels: [false, false], parts: [] }, trouble: { coolant: 1, oil: 1 }, tyres: [1, 1, 1, 1], brakes: [false, false] } as unknown as TruckState['decay'];
  t.gone = [];
  return { sim, t };
}
const tool = (sim: Simulation, kind: ItemState['kind']): ItemState => {
  const it: ItemState = { id: kind, kind, place: 'held', holder: 'p', hand: 1, amount: R.cans, on: null };
  sim.state.items[kind] = it;
  return it;
};
const middle = (key: string): Vec3 => key.split(',').map((n) => (Number(n) + 0.5) * R.cell) as Vec3;

/** A cell of her shell well clear of any of her parts (so a tool there is on her shell). */
function clearOfParts(kind: string, ok: (k: string) => boolean = () => true): string {
  const parts = placesOf(kind).filter((p) => restorable(p) && surfaceCells(kind, p.id)).map((p) => surfaceCells(kind, p.id)!.keys);
  const near = (k: string) => {
    const [i, j, l] = k.split(',').map(Number);
    for (let a = -2; a <= 2; a++) for (let b = -2; b <= 2; b++) for (let c = -2; c <= 2; c++) if (parts.some((s) => s.has(`${i + a},${j + b},${l + c}`))) return true;
    return false;
  };
  return [...surfaceCells(kind, SHELL)!.keys].find((k) => ok(k) && !near(k))!;
}

/** A target painted all over but one primed cell; then the paint gun on that one finishes it. */
function paintOver(sim: Simulation, t: TruckState, place: string): void {
  const keys = [...surfaceCells(t.spec, place)!.keys];
  const map: WorkMap = {};
  for (const k of keys) map[k] = [3, sim.state.time, 0];
  map[keys[0]] = [2, sim.state.time, 0];
  (t.work ??= {})[place] = map;
  const w: WorkTarget = { truck: t, place };
  workAt(sim.state, w, tool(sim, 'paint'), middle(keys[0]), 1, SHOP);
}

describe('restored trucks', () => {
  it('every kind has a shell: the metal of hers that is no part of its own, found where none of her parts is', () => {
    for (const kind of KINDS) {
      const sh = surfaceCells(kind, SHELL)!;
      expect(sh, kind).toBeTruthy();
      // (Since change set 269 her cab and body panels are parts too: her shell is what is left, her frame, bulkhead and floor. A Wayfarer's is the least, about 3,300 cells.)
      expect(sh.keys.size, kind).toBeGreaterThan(2500);
      // A point of it well clear of her parts is her shell.
      const { t } = oldTruck(kind);
      expect(placeAt(t, middle(clearOfParts(kind))), kind).toBe(SHELL);
    }
  });

  it('her shell is worked on her with the wire brush, as a part is', () => {
    const { sim, t } = oldTruck();
    // (Not where her rust is thick scale or rusted through: the brush only scratches that, change set 271.)
    const key = clearOfParts('ranger', (k) => !thickAt({ truck: t, place: SHELL }, middle(k)));
    const before = JSON.stringify(ownLook(t));
    tool(sim, 'brush');
    for (let i = 0; i < 10; i++) sim.step([{ playerId: 'p', targetId: t.id, control: 'restore', value: 0.1, args: middle(key) }], 1 / 60);
    expect(t.work?.[SHELL]?.[key]?.[0]).toBe(1);
    // (Being worked, she looks as she did.)
    expect(JSON.stringify(ownLook(t))).toBe(before);
  });

  it('her shell restored, she looks restored; her parts not yet done keep their old look, and those restored go back to being drawn with her', () => {
    const { sim, t } = oldTruck();
    // Her right wing restored first: a look of its own, fresh.
    paintOver(sim, t, 'wingR');
    expect(t.looks?.wingR?.age).toBe(0);
    expect(t.work?.wingR).toBeUndefined();
    // Then her shell.
    paintOver(sim, t, SHELL);
    expect(t.work?.[SHELL]).toBeUndefined();
    expect(ownLook(t).age).toBe(0);
    expect(ownLook(t).rust).toBe(0);
    // Her right door, not touched: as old as it was.
    expect(t.looks?.doorR?.age).toBe(0.8);
    // Her wing, restored as she is: no look apart from hers any more (one shape with her).
    expect(t.looks?.wingR).toBeUndefined();
    // Every part on her has a look: hers, or its own.
    for (const p of placesOf('ranger')) if (!isGone(t, p.id)) expect(t.looks?.[p.id] ?? ownLook(t)).toBeTruthy();
    // The door restored after: it too goes back to her.
    paintOver(sim, t, 'doorR');
    expect(t.looks?.doorR).toBeUndefined();
  });

  it('her shell is never too far gone to weld: new steel is let in. A part rusted through that far is not saved', () => {
    const { sim, t } = oldTruck('ranger', 1);
    const welder = tool(sim, 'welder');
    expect(refusal({ truck: t, place: SHELL }, welder, SHOP)).toBeNull();
    expect(refusal({ truck: t, place: 'wingR' }, welder, SHOP)).toBe('gone');
  });

  it('restoring costs much less than new: each part at its worst, and her shell against a restored truck', () => {
    // At the most: every cell ground with the grinder (the brush costs nothing), holes over all it
    // can have and still be saved welded, primed and painted with the cans, each tool moved over it
    // in passes half again as many as its reach needs.
    const per = (r: number) => (Math.PI * (r / R.cell) ** 2) / 1.5;
    const worst = (n: number, shell: boolean) => {
      const holes = n * R.holeShare * (shell ? 1 : R.saveable);
      return (n / per(R.grinder.radius)) * R.grinder.time * R.grinder.cost + (holes / per(R.welder.radius)) * R.welder.time * R.welder.cost + ((n / per(R.primer.radius)) * R.primer.time * K.primer) / R.cans + ((n / per(R.paint.radius)) * R.paint.time * K.paint) / R.cans;
    };
    for (const kind of KINDS) {
      for (const p of placesOf(kind)) {
        if (!restorable(p) || !surfaceCells(kind, p.id)) continue;
        const n = surfaceCells(kind, p.id)!.keys.size;
        expect(worst(n, false), `${kind} ${p.id}`).toBeLessThan(0.65 * partPrice(kind, p.id, false));
      }
      const shell = worst(surfaceCells(kind, SHELL)!.keys.size, true);
      expect(shell, `${kind}'s shell`).toBeLessThan(0.5 * (truckPrice(kind, 'restored', false) - truckPrice(kind, 'wreck', false)));
    }
  });

  it("a cell's key is the same whichever way it is worked out (the packed sampling and cellOf agree)", () => {
    const keys = surfaceCells('scout', 'wingR')!.keys;
    for (const k of [...keys].slice(0, 50)) expect(cellOf(...middle(k))).toBe(k);
  });
});
