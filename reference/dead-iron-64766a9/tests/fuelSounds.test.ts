import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { WorldEvent } from '../src/sim/world';
import { worldAt } from './helpers';

/**
 * The fuel system's sounds (change set 232): heard from the model, never scripted. A stroke of the
 * priming lever thunks; from an open bleed screw comes what the model says came out (air, froth,
 * then fuel); a seized stop lever squeals as it is worked, and clunks as it gives.
 */
const heard = (w: ReturnType<typeof worldAt>, from: number): WorldEvent[] => w.sim.state.events.filter((e) => e.seq > from);
const last = (w: ReturnType<typeof worldAt>): number => w.sim.state.seq;

describe('the fuel system heard', () => {
  it('each stroke of the primer thunks; the open screw spits air, then froth, then fuel', () => {
    const w = worldAt(90, 100, 0, 'fuel');
    w.truck().systems.tank = 40; // (fuel in her tank, air still in the line)
    w.set('bleed', 1);
    w.run(0.1);
    const spits: number[] = [];
    let strokes = 0;
    for (let k = 0; k < 200; k++) {
      const before = last(w);
      // (One full swing down, in frames, as the lever sends it.)
      for (let f = 0; f < 4; f++) {
        w.set('prime', 0.25);
        w.run(1 / 60);
      }
      for (const e of heard(w, before)) {
        if (e.kind === 'prime') strokes++;
        if (e.kind === 'spit') spits.push(e.mag);
        expect(e.truck).toBe('truck-1');
      }
      if (w.truck().systems.bleedFlow >= 0.99) break;
    }
    expect(strokes).toBeGreaterThan(3);
    expect(spits.length).toBe(strokes);
    // Froth first, fuel at the end: what comes out rises with the model's line.
    expect(spits[0]).toBeLessThan(0.8);
    expect(spits[spits.length - 1]).toBeGreaterThanOrEqual(0.8);
    for (let i = 1; i < spits.length; i++) expect(spits[i]).toBeGreaterThanOrEqual(spits[i - 1] - 1e-9);
  });

  it('with the screw shut the primer only thunks, and a dry tank spits only air', () => {
    const w = worldAt(90, 100, 0, 'fuel');
    w.truck().systems.tank = 0;
    let before = last(w);
    for (let f = 0; f < 8; f++) {
      w.set('prime', 0.25);
      w.run(1 / 60);
    }
    expect(heard(w, before).map((e) => e.kind)).toEqual(['prime', 'prime']);
    w.set('bleed', 1);
    w.run(0.1);
    before = last(w);
    for (let f = 0; f < 4; f++) {
      w.set('prime', 0.25);
      w.run(1 / 60);
    }
    const spit = heard(w, before).find((e) => e.kind === 'spit');
    expect(spit?.mag).toBeLessThan(0.05);
  });

  it('a seized stop lever squeals as it is worked, oiled it gives with a clunk', () => {
    const w = worldAt(90, 100, 0, 'stop');
    w.set('stopOil', 1);
    w.run(0.1);
    const before = last(w);
    for (let k = 0; k < 4000 && w.truck().systems.stopSeized; k++) {
      w.set('stopWork', 0.05);
      w.run(1 / 60);
    }
    expect(w.truck().systems.stopSeized).toBe(false);
    const kinds = heard(w, before).map((e) => e.kind);
    expect(kinds.filter((k) => k === 'squeal').length).toBeGreaterThan(0);
    expect(kinds).toContain('lever');
    expect(CONFIG.audio.layers.fuel.creak).toBeGreaterThan(0);
  });
});
