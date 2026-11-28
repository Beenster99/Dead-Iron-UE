import { describe, expect, it } from 'vitest';
import { mechanicHint } from '../src/sim/hints';
import type { Condition } from '../src/sim/world';
import { worldAt } from './helpers';

const hint = (c: Condition, prepare?: (w: ReturnType<typeof worldAt>) => void): string => {
  const w = worldAt(90, 100, 0, c);
  prepare?.(w);
  const h = mechanicHint(w.truck(), w.sim.state);
  return `${h.notice} ${h.todo}`;
};
const ready = (w: ReturnType<typeof worldAt>): void => {
  w.set('tarp', 0);
  w.set('master', 1);
  w.set('stop', 0);
  w.run(0.5);
};

/** The cheat you ask for: it reads the truck's state and names the one thing most in the way. */
describe("the old mechanic's opinion", () => {
  it('starts with the master switch, then the stop knob (and the tarpaulin first, when she is under one)', () => {
    expect(hint('neglected', (w) => (w.truck().parts.tarp = true))).toMatch(/tarpaulin/);
    expect(hint('neglected', (w) => (w.set('tarp', 0), w.run(0.1)))).toMatch(/master switch/);
    expect(hint('neglected', (w) => (w.set('tarp', 0), w.set('master', 1), w.run(0.1)))).toMatch(/stop knob/);
    // (Her radiator taken out, renovation: nothing to hold her water.)
    expect(hint('neglected', (w) => (w.set('tarp', 0), w.truck().gone.push('radiator')))).toMatch(/no radiator.*board in the barn/);
    expect(hint('neglected', ready)).toMatch(/Hold the starter/);
  });

  it('a truck riding on a transporter: says so, and how to set her down', () => {
    expect(hint('neglected', (w) => (w.truck().carried = { by: 'truck-9', s: 8, end: 'front', s0: 0, from: null }))).toMatch(/on the lorry.*pay the deck winch out/);
  });

  it('names each fault', () => {
    expect(hint('batteries', ready)).toMatch(/batteries are flat/);
    expect(hint('fuel', ready)).toMatch(/tank is dry/);
    expect(hint('stop', ready)).toMatch(/stop lever .* rusted solid/);
  });

  it('the truck abandoned on the hill: one thing at a time, the stop lever and then the air in her fuel line', () => {
    const first = hint('abandoned', ready);
    expect(first).toMatch(/stop lever .* rusted solid|air in the line/);
    const second = hint('abandoned', (w) => {
      ready(w);
      w.set('stopOil', 1);
      w.run(0.2);
      for (let i = 0; i < 40 && w.truck().systems.stopSeized; i++) (w.set('stopWork', 1), w.run(0.1));
    });
    expect(second).toMatch(/air in the line/);
  });

  it('follows the fuel fix step by step', () => {
    expect(hint('fuel', (w) => (ready(w), w.set('addFuel', 20), w.run(0.1)))).toMatch(/air in the line/);
    expect(hint('fuel', (w) => (ready(w), w.set('addFuel', 20), w.set('bleed', 1), w.run(0.1)))).toMatch(/bleed screw .* is open/);
  });

  it('names the bodges and the low coolant once she runs, and the boiling when it comes', () => {
    const run = (w: ReturnType<typeof worldAt>): void => {
      ready(w);
      w.set('starter', 1);
      w.run(8);
      w.set('starter', 0);
      w.run(8);
    };
    expect(hint('rushed', run)).toMatch(/air in the fuel line/);
    expect(hint('jumped')).toMatch(/old batteries/);
    expect(hint('neglected', run)).toMatch(/radiator/);
    expect(hint('neglected', (w) => (run(w), (w.truck().systems.temp = 115)))).toMatch(/boiled/);
    expect(hint('healthy', (w) => (w.set('master', 1), w.set('starter', 1), w.run(4)))).toMatch(/Nothing wrong/);
  });
});
