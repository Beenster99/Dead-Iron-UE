import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { TRUCK_ID } from '../src/sim/simulation';
import { softnessAt, surfaceAt } from '../src/sim/terrain';
import { newTruck } from '../src/sim/vehicle';
import { startEngine, worldAt } from './helpers';

/**
 * Turf (CONFIG.truck.mud.turf; owner, 17 Nov 2026: grass "wasn't leaving any damage or
 * tracks"). On the proving ground's grass between lane A (x = 0) and lane B (x = 40): firm,
 * too firm for the mud to dig.
 */
const X = 20;
const TF = CONFIG.truck.mud.turf;

describe('turf', () => {
  it('the test ground is grass, and firmer than digs', () => {
    for (const z of [30, 10, -10]) {
      expect(surfaceAt(X, z)).toBe(0);
      expect(softnessAt(X, z)).toBeLessThan(CONFIG.truck.mud.digFrom);
    }
  });

  it('a truck rolling over firm grass leaves her tracks flattened into it, and no deeper', () => {
    const w = worldAt(X, 30);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('gear', 2);
    w.set('throttle', 0.35);
    w.run(8, (t) => w.set('steer', Math.max(-1, Math.min(1, (X - t.pos[0]) * 0.6))));
    const z = 18;
    expect(w.truck().pos[2]).toBeLessThan(z - 3);
    for (const side of [-0.95, 0.95]) {
      const d = w.sim.dig.depthAt(X + side, z);
      expect(d).toBeGreaterThan(TF.press * 0.6);
      expect(d).toBeLessThan(0.03);
    }
    // Between the tracks the grass stands as it was.
    expect(w.sim.dig.depthAt(X, z)).toBe(0);
  });

  it('a skid on locked wheels tears the turf up, deeper than a track', () => {
    const w = worldAt(X, 30);
    const t = w.truck();
    // Coming down the field at 10 m/s, and the brakes jammed on.
    w.sim.state.trucks[TRUCK_ID] = newTruck(TRUCK_ID, X, 30, 0, 'healthy');
    w.sim.state.trucks[TRUCK_ID].vel = [0, 0, -10];
    for (const wh of w.sim.state.trucks[TRUCK_ID].wheels) wh.omega = 0;
    void t;
    w.set('brake', 1);
    w.set('handbrake', 1);
    w.run(4);
    let deepest = 0;
    for (let z = 29; z > w.truck().pos[2]; z -= 0.25) for (const side of [-0.95, 0.95]) deepest = Math.max(deepest, w.sim.dig.depthAt(X + side, z));
    expect(deepest).toBeGreaterThan(0.025);
    expect(deepest).toBeLessThanOrEqual(TF.tear + 0.005);
  });
});
