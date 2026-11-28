import { describe, expect, it } from 'vitest';
import { SPECS } from '../src/sim/specs';
import { newTruck } from '../src/sim/vehicle';
import { TRUCK_ID } from '../src/sim/simulation';
import { worksOf } from '../src/view/truck/works';
import { hookTo, startEngine, worldAt } from './helpers';

/**
 * THE SURVEYOR'S WINCH PULLS FROM BEHIND (owner, 23 Nov 2026: "the tow hook on the back of the
 * truck doesn't seem to be active, only the winch at the front"): her cable leaves over the
 * sheave at her jib's head, behind her, and its IN / OUT box is at her tail.
 */
describe("the Surveyor's winch at her tail", () => {
  it('pays out over her jib behind her, worked from a box at her tail', () => {
    const S = SPECS.surveyor;
    expect(S.winch.fairlead[2]).toBeGreaterThan(4);
    expect(S.winch.hookRest[2]).toBeGreaterThan(4);
    expect(worksOf('surveyor').winchBox).toMatchObject({ face: 'aft' });
    // (The Ranger's is still at her front.)
    expect(SPECS.ranger.winch.fairlead[2]).toBeLessThan(0);
  });

  it('hooked to a tree behind her and wound in, she is drawn backwards toward it', () => {
    const w = worldAt(0, -158, 0);
    // (Facing north, her tail to the south: the tree at z -136 is behind her.)
    w.sim.state.trucks[TRUCK_ID] = newTruck(TRUCK_ID, 0, -158, 0, 'healthy', 0, undefined, 'surveyor');
    w.run(1);
    startEngine(w);
    w.set('handbrake', 0);
    hookTo(w, 'tree-1', [0, 1, -136]);
    const z0 = w.truck().pos[2];
    w.set('winch', 1);
    w.run(35);
    // (The slack comes in first, at the winch's 0.18 m/s; then she follows.)
    expect(w.truck().pos[2] - z0).toBeGreaterThan(2.5);
  });
});
