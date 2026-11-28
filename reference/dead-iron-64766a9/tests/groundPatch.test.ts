import { describe, expect, it } from 'vitest';
import * as THREE from 'three';
import { CONFIG } from '../src/config';
import { GroundPatch } from '../src/view/groundPatch';
import { startEngine, worldAt } from './helpers';

/**
 * THE GROUND PATCH KEPT CHEAP (change set 230; view/groundPatch.ts): the rutted ground round
 * you is worked out a little at a time as you move and as wheels mark it, and must end up
 * exactly as one worked out from nothing in the same place. A truck turning hard on the test
 * field marks the ground every tick (her tyres scrub), and her patch steps as she goes.
 */
describe('the ground patch', () => {
  it('worked out a little at a time, is the same as one made from nothing; and a step is never all done in one frame', () => {
    const w = worldAt(90, 60, 0);
    const t = w.truck();
    startEngine(w);
    w.set('handbrake', 0);
    w.set('gear', 3);
    w.set('throttle', 1);
    w.run(4);
    w.set('steer', 1);
    const mat = new THREE.MeshBasicMaterial();
    const patch = new GroundPatch(mat) as unknown as { update: GroundPatch['update']; box: THREE.Vector3; moving: unknown; now: { positions: Float32Array; normals: Float32Array } };
    const eye = new THREE.Vector3();
    const side = Math.round(CONFIG.dig.patch.span / CONFIG.dig.patch.cell) + 1;
    let steps = 0;
    let marks = 0;
    for (let i = 0; i < 480; i++) {
      w.run(1 / 60);
      marks += w.sim.dig.touched.length / 2;
      eye.set(t.pos[0], 2, t.pos[2]);
      const was = patch.moving;
      patch.update(eye, w.sim.dig);
      // (A step begun: the new ground is still to be worked out, the old patch drawn meanwhile.)
      if (i > 0 && !was && patch.moving) steps++;
      w.sim.dig.touched.length = 0;
      w.sim.dig.wiped = false;
    }
    for (let i = 0; i < 300 && patch.moving; i++) patch.update(eye, w.sim.dig);
    expect(marks, 'her tyres marked the ground').toBeGreaterThan(500);
    expect(steps, 'the patch stepped as she went').toBeGreaterThan(1);
    const fresh = new GroundPatch(mat) as unknown as typeof patch;
    fresh.update(new THREE.Vector3(patch.box.x, 2, patch.box.y), w.sim.dig);
    expect(patch.now.positions.length).toBe(side * side * 3);
    let dp = 0;
    let dn = 0;
    for (let k = 0; k < patch.now.positions.length; k++) {
      dp = Math.max(dp, Math.abs(patch.now.positions[k] - fresh.now.positions[k]));
      dn = Math.max(dn, Math.abs(patch.now.normals[k] - fresh.now.normals[k]));
    }
    expect(dp, 'heights').toBeLessThan(1e-5);
    expect(dn, 'normals').toBeLessThan(1e-4);
  });
});
