import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { setFault } from '../src/sim/catalogue';
import { underLoad } from '../src/sim/kit';
import { groundHeight } from '../src/sim/terrain';
import { designToWorld } from '../src/sim/vehicle';
import type { KitPiece, TruckState } from '../src/sim/world';
import { startEngine, worldAt } from './helpers';

/**
 * DRIVE-UP RAMPS (change set 229; sim/kit.ts `rampHold`, CONFIG.kit.ramp): a pair carried on
 * the Ranger. Driven up, she stands raised on their flat tops with room under her; laid with a
 * ramp's tall end against a tyre on a slope, it holds her as a chock.
 *
 * On the proving ground: lane D (x = 90) is level hard standing; lane B (x = 40) climbs 1 in 6
 * northward from z = 25 to z = -5.
 */
type W = ReturnType<typeof worldAt>;
const RP = CONFIG.kit.ramp;
const ramps = (w: W): KitPiece[] => Object.values(w.sim.state.kit).filter((k) => k.kind === 'ramp');
const lay = (k: KitPiece, x: number, z: number, yaw = 0): void => void Object.assign(k, { place: 'laid', holder: null, at: [x, z], yaw, sink: 0 });
/** A wheel's place on the ground (world x, z): 0, 1 front left and right; 2, 3 rear. */
const wheelAt = (t: TruckState, i: number): [number, number] => {
  const A = CONFIG.truck.axles;
  const p = designToWorld(t, [(i % 2 ? 1 : -1) * A.front.halfTrack, 0, i < 2 ? A.front.z : A.rear.z]);
  return [p[0], p[2]];
};
/** How high her front axle's middle stands above the ground under it (m). */
const frontHeight = (t: TruckState): number => {
  const p = designToWorld(t, [0, 0, CONFIG.truck.axles.front.z]);
  return p[1] - groundHeight(p[0], p[2]);
};
/** How far along the hill she has gone since `z0` (m; positive: rolled back down, south). */
const rolled = (t: TruckState, z0: number): number => t.pos[2] - z0;

/** A tyre against a ramp's tall end: how far (m) from the wheel's centre to that end along the ground. */
const R = CONFIG.truck.wheel.radius;
const TOUCH = Math.sqrt(R * R - (R - RP.height - RP.stop) ** 2) + 0.01;

describe('drive-up ramps', () => {
  it('the Ranger carries a pair', () => {
    const w = worldAt(90, 100);
    expect(ramps(w).length).toBe(2);
    expect(ramps(w).every((k) => k.place === 'stowed' && k.on === 'truck-1')).toBe(true);
  });

  it('driven up a pair, she stands raised on their flat tops by their height, and stays there', () => {
    const w = worldAt(90, 100);
    w.run(2);
    const low = frontHeight(w.truck());
    // A ramp ahead of each front wheel, its toe just ahead of the tyre, rising away from her (north: yaw 0).
    for (const i of [0, 1]) {
      const [x, z] = wheelAt(w.truck(), i);
      lay(ramps(w)[i], x, z - RP.toe - RP.length / 2, 0);
    }
    startEngine(w);
    for (const [c, v] of [['handbrake', 0], ['fourWD', 1], ['range', 0], ['gear', 1], ['throttle', 0.35]] as [string, number][]) w.set(c, v);
    // (As a driver would: creep on until her nose has risen by the ramps' height, then off the throttle and on the brake.)
    // (Then she rolls on a little at idle into the cradle before the brake bites.)
    let up = -1;
    let n = 0;
    w.run(15, (t) => {
      n++;
      if (up < 0 && frontHeight(t) - low > RP.height - 0.02) {
        up = n;
        w.set('throttle', 0);
      }
      if (up > 0 && n === up + 30) w.set('brake', 1);
    });
    expect(up).toBeGreaterThan(0);
    const t = w.truck();
    const raised = frontHeight(t) - low;
    expect(raised).toBeGreaterThan(RP.height - 0.05);
    expect(raised).toBeLessThan(RP.height + 0.05);
    // Her front tyres are on the flat tops: not past the stops, not back on the slope.
    for (const i of [0, 1]) {
      const k = ramps(w)[i];
      const [x, z] = wheelAt(t, i);
      const a = (x - k.at[0]) * -Math.sin(k.yaw) + (z - k.at[1]) * -Math.cos(k.yaw) + RP.length / 2;
      expect(a).toBeGreaterThan(RP.slope - 0.02);
      expect(a).toBeLessThan(RP.length - RP.stopLen + 0.02);
    }
    // Brakes off, in neutral, engine stopped: she stays up there (the stops in front, the slope behind).
    w.set('brake', 0);
    w.set('gear', 0);
    w.set('master', 0);
    w.set('handbrake', 1);
    const z0 = t.pos[2];
    w.run(5);
    expect(Math.abs(w.truck().pos[2] - z0)).toBeLessThan(0.05);
    expect(frontHeight(w.truck()) - low).toBeGreaterThan(RP.height - 0.05);
  });

  it("on a 1 in 6 slope with a handbrake that does not hold, she rolls back; a ramp's tall end behind each rear wheel holds her", () => {
    // (The fault `slackHandbrake` at its worst: the lever up, holding nothing.)
    const slack = (w: W): void => setFault(w.truck(), 'axleRear', 'slack', 1);
    const free = worldAt(40, 10);
    slack(free);
    free.set('handbrake', 1);
    const z0 = free.truck().pos[2];
    free.run(6);
    expect(rolled(free.truck(), z0)).toBeGreaterThan(3);

    const held = worldAt(40, 10);
    held.run(1);
    slack(held);
    held.set('handbrake', 1);
    // Behind each rear wheel (downhill, south), pointing at the wheel (north), its tall end against the tyre.
    for (const i of [2, 3]) {
      const k = ramps(held)[i - 2];
      const [x, z] = wheelAt(held.truck(), i);
      lay(k, x, z + TOUCH + RP.length / 2, 0);
    }
    const z1 = held.truck().pos[2];
    held.run(8);
    expect(rolled(held.truck(), z1)).toBeLessThan(0.15);
    expect(Math.abs(held.truck().speed)).toBeLessThan(0.05);
    // And the ramps are doing work: pack up leaves them where they are.
    expect(ramps(held).every((k) => underLoad(held.sim.state, k))).toBe(true);
  });

  it('pointing the other way (its slope at the tyre), a ramp still stops a slow roll part way up its slope', () => {
    const w = worldAt(40, 10);
    w.run(1);
    setFault(w.truck(), 'axleRear', 'slack', 1);
    w.set('handbrake', 1);
    for (const i of [2, 3]) {
      const k = ramps(w)[i - 2];
      const [x, z] = wheelAt(w.truck(), i);
      // (Rising south, away from the wheel: yaw pi. Its toe a hand's breadth behind the tyre.)
      lay(k, x, z + 0.1 + RP.length / 2, Math.PI);
    }
    const z1 = w.truck().pos[2];
    w.run(8);
    expect(rolled(w.truck(), z1)).toBeLessThan(RP.slope + 0.1);
    expect(Math.abs(w.truck().speed)).toBeLessThan(0.05);
  });
});
