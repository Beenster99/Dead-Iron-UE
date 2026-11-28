import * as THREE from 'three';
import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { dentLeftNear, dentMarks, surfaceCells, truckDentMarks, workAt, type DentMark, type WorkTarget } from '../src/sim/restore';
import { latticeOf } from '../src/sim/softBody';
import { Simulation } from '../src/sim/simulation';
import { DENTS } from '../src/view/truck/wreckage';
import { REGION } from '../src/world/region';
import type { ItemState, TruckState } from '../src/sim/world';

/**
 * WHERE TO HIT (change set 299; owner, 28 Nov 2026: "I'm not really getting good feedback where to
 * hit in order to straighten the panel"): the hammer's dots are on the cells the model beats out,
 * thinning as they are beaten and gone when the dent is flat; a soft body's bends are marked too.
 */
const R = CONFIG.restore;
const shop: [number, number, number] = [REGION.bench.x, 0, REGION.bench.z];
const mid = (key: string): [number, number, number] => key.split(',').map((n) => (Number(n) + 0.5) * R.cell) as [number, number, number];

function dented() {
  const sim = new Simulation(['healthy'], ['ranger'], 0);
  sim.addPlayer('p', 'Restorer');
  const t = sim.state.trucks['truck-1'];
  t.decay = { seed: 1, livery: 0, missing: { doors: [false, false], panels: [false, false], parts: [] }, trouble: { coolant: 1, oil: 1 }, tyres: [1, 1, 1, 1], brakes: [false, false], age: 0.3 } as unknown as TruckState['decay'];
  t.gone = t.gone.filter((g) => g !== 'wingR');
  const surf = [...surfaceCells('ranger', 'wingR')!.keys];
  const at = new THREE.Vector3(...mid(surf[Math.floor(surf.length / 2)]));
  const dent = { at, into: new THREE.Vector3(0, -1, 0), r: 0.3, depth: 0.12 };
  DENTS.set(t.id, [dent]);
  t.looks = { wingR: { age: 0.3, livery: 0, dents: t.id } };
  const ham: ItemState = { id: 'hammer', kind: 'hammer', place: 'held', holder: 'p', hand: 1, amount: 1, on: null } as ItemState;
  sim.state.items.hammer = ham;
  return { sim, t, dent, surf, ham, w: { truck: t, place: 'wingR' } as WorkTarget };
}

describe('the hammer: where to hit', () => {
  it('marks a dent where it is, deepest in its middle, facing out of her', () => {
    const { t, dent } = dented();
    const marks: DentMark[] = [];
    dentMarks({ truck: t, place: 'wingR' }, marks, 5000);
    expect(marks.length).toBeGreaterThan(10);
    for (const m of marks) {
      expect(new THREE.Vector3(...m.at).distanceTo(dent.at)).toBeLessThan(dent.r + R.cell);
      expect(m.n).toEqual([-0, 1, -0]);
    }
    const deepest = marks.reduce((a, b) => (b.left > a.left ? b : a));
    expect(new THREE.Vector3(...deepest.at).distanceTo(dent.at)).toBeLessThan(0.06);
    // (What the hammer meets: deep in the middle, nothing well away from the dent.)
    expect(dentLeftNear(marks, [dent.at.x, dent.at.y - 0.1, dent.at.z])).toBeGreaterThan(0.8);
    expect(dentLeftNear(marks, [dent.at.x + 0.6, dent.at.y, dent.at.z])).toBe(0);
    DENTS.delete(t.id);
  });

  it('a spot beaten loses its dots there, and the dent beaten flat has none', () => {
    const { sim, t, dent, surf, ham, w } = dented();
    // (Her wing's own: the dent reaches her shell's metal beside it too, which is its own work.)
    const count = (): DentMark[] => {
      const out: DentMark[] = [];
      dentMarks(w, out, 5000);
      return out;
    };
    const all: DentMark[] = [];
    truckDentMarks(t, all, 5000);
    expect(all.length).toBeGreaterThanOrEqual(count().length);
    const before = count();
    // One blow at its middle: the dots there go, those at its edge stay.
    workAt(sim.state, w, ham, [dent.at.x, dent.at.y, dent.at.z], R.hammer.time * 1.05, shop);
    const after = count();
    expect(after.length).toBeLessThan(before.length);
    expect(dentLeftNear(after, [dent.at.x, dent.at.y, dent.at.z])).toBeLessThan(dentLeftNear(before, [dent.at.x, dent.at.y, dent.at.z]));
    expect(after.length).toBeGreaterThan(0);
    // Beaten where each dot was: nothing left to mark.
    for (let n = 0; n < 4 && count().length; n++) for (const m of count()) workAt(sim.state, w, ham, m.at, R.hammer.time * 1.05, shop);
    expect(count().length).toBe(0);
    expect(surf.length).toBeGreaterThan(0);
    DENTS.delete(t.id);
  });

  it("never marks her shell's metal where it lies behind a part of hers (the hammer lands on the part there)", () => {
    const { t } = dented();
    const side = surfaceCells('ranger', 'bedSideR')!;
    const keys = [...side.keys];
    const at = new THREE.Vector3(...mid(keys[Math.floor(keys.length / 2)]));
    DENTS.set(t.id, [{ at, into: new THREE.Vector3(-1, 0, 0), r: 0.5, depth: 0.12 }]);
    const shell: DentMark[] = [];
    dentMarks({ truck: t, place: 'shell' }, shell, 5000);
    const near = (m: DentMark): boolean => {
      const [i, j, k] = m.at.map((v) => Math.floor(v / R.cell));
      for (let a = -1; a <= 1; a++) for (let b = -1; b <= 1; b++) for (let c = -1; c <= 1; c++) if (side.keys.has(`${i + a},${j + b},${k + c}`)) return true;
      return false;
    };
    expect(shell.filter(near)).toEqual([]);
    const own: DentMark[] = [];
    dentMarks({ truck: t, place: 'bedSideR' }, own, 5000);
    expect(own.length).toBeGreaterThan(20);
    DENTS.delete(t.id);
  });

  it("marks a soft body's bends where they lie now, and not once beaten back", () => {
    const sim = new Simulation(['healthy'], ['scout'], 0);
    const t = sim.state.trucks['truck-1'];
    const lat = latticeOf('scout')!;
    // A node pushed 4 cm into her, along the way into her there.
    const i = 7;
    const n: [number, number, number] = [lat.normal[3 * i], lat.normal[3 * i + 1], lat.normal[3 * i + 2]];
    t.soft = [i, Math.round(-n[0] * 40), Math.round(-n[1] * 40), Math.round(-n[2] * 40)];
    const out: DentMark[] = [];
    truckDentMarks(t, out, 5000);
    expect(out.length).toBe(1);
    expect(out[0].at[0]).toBeCloseTo(lat.orig[3 * i] - n[0] * 0.04, 2);
    expect(out[0].left).toBeCloseTo(0.04 / R.hammer.marks.softFull, 1);
    t.soft = [];
    const none: DentMark[] = [];
    truckDentMarks(t, none, 5000);
    expect(none.length).toBe(0);
  });
});
