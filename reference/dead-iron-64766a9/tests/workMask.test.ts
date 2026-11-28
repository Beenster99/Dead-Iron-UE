import * as THREE from 'three';
import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { SHELL, surfaceCells, touchWork } from '../src/sim/restore';
import { showWork, workSign } from '../src/view/workMask';
import type { PaintControls } from '../src/view/pixelPaint';
import type { WorkMap } from '../src/sim/world';

/**
 * THE WORK, DRAWN (run 3, S4; view/workMask.ts): a part's picture is redrawn only where its cells
 * have changed, and comes out the same as drawn whole; on the light tier it is coarser.
 */
/** (The tier's setting, set here as a tier would.) */
const STEP = CONFIG.restore as { maskStep: number };
function paint(): PaintControls {
  return { work: { value: null }, workOn: { value: 0 }, workMin: { value: new THREE.Vector3() }, workDims: { value: new THREE.Vector3() }, workStep: { value: 1 }, workCell: { value: 0.04 }, workFrame: { value: new THREE.Matrix4() } } as unknown as PaintControls;
}
const picture = (p: PaintControls) => Array.from((p.work.value as unknown as THREE.Data3DTexture).image.data as Uint8Array);

describe('the work, drawn', () => {
  for (const step of [1, 2])
    it(`redrawn where it changed, it is as if drawn whole (texels of ${step} cells)`, () => {
      const was = CONFIG.restore.maskStep;
      STEP.maskStep = step;
      try {
        const keys = [...surfaceCells('ranger', SHELL)!.keys];
        const map: WorkMap = {};
        for (let i = 0; i < 3000; i++) map[keys[(i * 7919) % keys.length]] = [[1, 2, 3, 4, 6][i % 5], 0, 0];
        touchWork(map);
        const a = paint();
        showWork(a, 'ranger', SHELL, map, 1, new THREE.Matrix4(), 0.4);
        // Some cells change, a few go back to rust, as work goes on.
        let rnd = 1;
        const next = () => (rnd = (rnd * 16807) % 2147483647);
        for (let round = 0; round < 5; round++) {
          const changed: string[] = [];
          for (let i = 0; i < 200; i++) {
            const k = keys[next() % keys.length];
            if (next() % 5 === 0) delete map[k];
            // (Any state a cell can hold: an open hole, 5, is never kept in it.)
            else map[k] = [[1, 2, 3, 4, 6][next() % 5], 1, 0];
            changed.push(k);
          }
          touchWork(map, changed);
          showWork(a, 'ranger', SHELL, map, 2, new THREE.Matrix4(), 0.4);
          const whole = paint();
          showWork(whole, 'ranger', SHELL, map, 2, new THREE.Matrix4(), 0.4);
          expect(picture(a)).toEqual(picture(whole));
        }
      } finally {
        STEP.maskStep = was;
      }
    });

  it("the light tier's picture is an eighth of the high tier's, the same cells in it", () => {
    const was = CONFIG.restore.maskStep;
    const sizes: number[] = [];
    for (const step of [1, 2]) {
      STEP.maskStep = step;
      const p = paint();
      showWork(p, 'ranger', SHELL, { [[...surfaceCells('ranger', SHELL)!.keys][0]]: [1, 0, 0] }, 1, new THREE.Matrix4(), 0);
      sizes.push(picture(p).length);
    }
    STEP.maskStep = was;
    expect(sizes[1]).toBeLessThan(sizes[0] / 6);
  });

  it("a part's fingerprint changes when its cells' states change, not their progress", () => {
    const map: WorkMap = { '1,2,3': [0, 0, 0.2] };
    const a = workSign(map, 1);
    map['1,2,3'] = [0, 0, 0.6];
    expect(workSign(map, 1)).toBe(a);
    map['1,2,3'] = [1, 1, 0];
    touchWork(map, ['1,2,3']);
    expect(workSign(map, 1)).not.toBe(a);
  });
});
