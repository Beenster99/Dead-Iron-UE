import { describe, expect, it } from 'vitest';
import { coupling, solveDriveline } from '../src/sim/driveline';

/** Things: 0 the engine, 1 and 2 two wheels on one axle. */
const I = [2, 10, 10];
const dt = 1 / 240;

describe('the driveline solver', () => {
  it('an open differential gives both wheels the same torque, so the free one spins up', () => {
    // The engine is driven with 100 N m through a clutch and a 10:1 gear to the axle. Wheel 1
    // is held by a strong "tyre"; wheel 2 has none (on ice).
    let w = [0, 0, 0];
    let clutch = coupling([1, -5, -5], 0, 5000, 1000);
    for (let i = 0; i < 240; i++) {
      clutch = coupling([1, -5, -5], 0, 5000, 1000);
      w = solveDriveline(I, w, [100, 0, 0], [clutch, coupling([0, 1, 0], 0, 1e6, 300)], dt);
    }
    expect(Math.abs(w[1])).toBeLessThan(0.01);
    // 100 N m x 5 on the free wheel, which also has to spin the engine up through the gear:
    // 500 / (10 + 2 x 5 x 5) = 8.3 rad/s2, for one second.
    expect(w[2]).toBeCloseTo(8.33, 1);
    // The gearing holds: the engine turns 10 x the mean of the wheels.
    expect(w[0]).toBeCloseTo((10 * (w[1] + w[2])) / 2, 1);
    // The held wheel gets only what it takes to spin the free one up: far less than the
    // 300 N m its tyre could carry.
    expect(Math.abs(clutch.out)).toBeLessThan(100);
  });

  it('a locked differential turns both wheels together and puts the drive where the grip is', () => {
    let w = [0, 0, 0];
    let tyre = coupling([0, 1, 0], 0, 500, 1e6);
    for (let i = 0; i < 480; i++) {
      tyre = coupling([0, 1, 0], 0, 500, 1e6);
      w = solveDriveline(I, w, [100, 0, 0], [coupling([1, -5, -5], 0, 5000, 1000), coupling([0, 1, -1], 0, 4e5, Infinity), tyre], dt);
    }
    expect(w[1]).toBeCloseTo(w[2], 2);
    // In the end all the engine's torque, geared up tenfold, goes through the one tyre.
    expect(tyre.out).toBeGreaterThan(900);
  });

  it('a coupling asked for more than its limit slips at the limit', () => {
    const brake = coupling([0, 1, 0], 0, 1e8, 50);
    const w = solveDriveline(I, [0, 10, 0], [0, 0, 0], [brake], dt);
    expect(brake.slipping).toBe(true);
    expect(brake.out).toBeCloseTo(50, 6);
    // 50 N m on 10 kg m2 for 1/240 s.
    expect(w[1]).toBeCloseTo(10 - (50 / 10) * dt, 6);
  });

  it('a brake that is strong enough holds a wheel dead still', () => {
    const brake = coupling([0, 1, 0], 0, 1e8, 5000);
    const w = solveDriveline(I, [0, 0, 0], [0, 800, 0], [brake], dt);
    expect(Math.abs(w[1])).toBeLessThan(1e-4);
    expect(brake.out).toBeCloseTo(800, 0);
  });
});
