import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { CONFIG } from '../src/config';
import { Simulation } from '../src/sim/simulation';
import { newTruck } from '../src/sim/vehicle';
import type { TruckState } from '../src/sim/world';
import { keepLine } from './helpers';

/**
 * Central tyre inflation (the big trucks' AIR lever, sim/systems.ts) and what a tyre's
 * pressure does (sim/vehicle.ts): let down, she floats over soft ground; pumped up, she runs
 * freer on hard. On the proving ground: lane A's soft section (z 15 to -45), lane D the
 * hard straight (x = 90).
 */
const DT = 1 / 60;
function surveyorAt(x: number, z: number, kind = 'surveyor') {
  const sim = new Simulation();
  sim.state.trucks['truck-1'] = newTruck('truck-1', x, z, 0, 'healthy', 0, undefined, kind);
  sim.addPlayer('p1', 'Tester');
  const pending: Intent[] = [];
  const truck = (): TruckState => sim.state.trucks['truck-1'];
  const set = (control: string, value: number) => void pending.push({ playerId: 'p1', targetId: 'truck-1', control, value });
  const run = (seconds: number, each?: (t: TruckState) => void) => {
    for (let i = 0, n = Math.round(seconds / DT); i < n; i++) {
      sim.step(pending.splice(0), DT);
      each?.(truck());
    }
  };
  const start = () => {
    set('board', 1);
    set('master', 1);
    set('stop', 0);
    set('starter', 1);
    run(3);
    set('starter', 0);
    run(1.5);
  };
  return { sim, truck, set, run, start };
}

describe('the AIR lever', () => {
  it('lets the tyres down to the floor with the engine off, and only pumps them up with it running', () => {
    const C = CONFIG.vehicles.surveyor.ctis;
    const w = surveyorAt(90, 0);
    w.set('ctis', -1);
    w.run(30);
    for (const wh of w.truck().wheels) expect(wh.pressure).toBeCloseTo(C.floor, 3);
    w.set('ctis', 1);
    w.run(5);
    for (const wh of w.truck().wheels) expect(wh.pressure).toBeCloseTo(C.floor, 3);
    w.start();
    w.set('ctis', 1);
    w.set('handThrottle', 1);
    w.run(30);
    for (const wh of w.truck().wheels) expect(wh.pressure).toBeGreaterThan(0.95);
  });

  it('is not on the Ranger', () => {
    const w = surveyorAt(90, 0, 'ranger');
    w.set('ctis', -1);
    w.run(10);
    for (const wh of w.truck().wheels) expect(wh.pressure).toBe(1);
  });
});

describe('a tyre let down', () => {
  const through = (pressure: number) => {
    const w = surveyorAt(0, 30);
    w.start();
    for (const wh of w.truck().wheels) wh.pressure = pressure;
    w.set('handbrake', 0);
    w.set('range', 1);
    w.set('gear', 2);
    w.set('throttle', 1);
    let deepest = 0;
    w.run(40, (t) => {
      keepLine(w as never, 0)(t);
      // (Measured in the soft section only, before the bog beyond it.)
      if (t.pos[2] > -40 && t.pos[2] < 10) deepest = Math.max(deepest, ...t.wheels.map((wh) => wh.sink));
    });
    return { got: 30 - w.truck().pos[2], deepest };
  };

  it('floats over soft ground: sinks less and gets further through it', () => {
    const hard = through(1);
    const soft = through(0.35);
    expect(soft.deepest).toBeLessThan(hard.deepest * 0.85);
    expect(soft.got).toBeGreaterThan(hard.got);
  });

  it('runs heavier on hard ground', () => {
    const top = (pressure: number) => {
      const w = surveyorAt(90, 150);
      w.start();
      for (const wh of w.truck().wheels) wh.pressure = pressure;
      w.set('handbrake', 0);
      w.set('gear', 2);
      w.set('throttle', 0.5);
      w.run(20, (t) => keepLine(w as never, 90)(t));
      return Math.abs(w.truck().speed);
    };
    const full = top(1);
    const down = top(0.35);
    expect(down).toBeLessThan(full);
  });
});
