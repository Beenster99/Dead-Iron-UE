import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { handBite, handPullOf, newTruck } from '../src/sim/vehicle';
import { worksOf } from '../src/view/truck/works';
import { worldAt } from './helpers';

/**
 * A CAR'S HANDBRAKE (change set 285; controls/CarHandbrake.ts, `CONFIG.controls.carHandbrake`,
 * `CONFIG.truck.brakes.bite`): the Scout's lever pulls up a click at a time, and the rear brakes
 * hold harder the further up it is. On the proving ground's lane B (x = 40), a 1 in 6 climb.
 */
const scoutOnHill = () => {
  const w = worldAt(40, 10);
  w.sim.state.trucks['truck-1'] = newTruck('truck-1', 40, 10, 0, 'healthy', 0, undefined, 'scout');
  w.run(1);
  return w;
};
const H = CONFIG.controls.carHandbrake;
const click = (n: number) => n / H.teeth;

describe("the Scout's car handbrake", () => {
  it('is a car handbrake on the Scout only of the trucks and cars', () => {
    expect(worksOf('scout').cab.carHandbrake).toBe(true);
    expect(worksOf('ranger').cab.carHandbrake).toBeFalsy();
  });

  it('a pull part way is kept, right up or right down is the plain on and off', () => {
    const w = scoutOnHill();
    w.set('handbrake', click(3));
    w.run(0.1);
    expect(w.truck().handbrake).toBe(true);
    expect(handPullOf(w.truck())).toBeCloseTo(click(3), 5);
    w.set('handbrake', 1);
    w.run(0.1);
    expect(w.truck().handPull).toBeUndefined();
    expect(handPullOf(w.truck())).toBe(1);
    w.set('handbrake', 0);
    w.run(0.1);
    expect(w.truck().handbrake).toBe(false);
    expect(handPullOf(w.truck())).toBe(0);
  });

  it('bites more the further up: the first click holds nothing, five of seven hold fully', () => {
    const bite = CONFIG.truck.brakes.bite;
    expect(handBite(click(1), bite)).toBe(0);
    expect(handBite(click(3), bite)).toBeGreaterThan(0.3);
    expect(handBite(click(3), bite)).toBeLessThan(0.7);
    expect(handBite(click(5), bite)).toBe(1);
  });

  it('on a 1 in 6 slope one click lets her roll back; five hold her', () => {
    const one = scoutOnHill();
    one.set('handbrake', click(1));
    const z0 = one.truck().pos[2];
    one.run(5);
    expect(one.truck().pos[2] - z0).toBeGreaterThan(2);

    const five = scoutOnHill();
    five.set('handbrake', click(5));
    const z1 = five.truck().pos[2];
    five.run(5);
    expect(Math.abs(five.truck().pos[2] - z1)).toBeLessThan(0.1);
  });
});
