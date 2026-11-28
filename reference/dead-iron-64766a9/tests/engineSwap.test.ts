import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { ownPart, partIn, slotOf } from '../src/sim/catalogue';
import { isPetrol } from '../src/sim/ignition';
import { detachPart } from '../src/sim/parts';
import { Simulation } from '../src/sim/simulation';
import { engineMake, SPECS, specOf } from '../src/sim/specs';
import { fitPetrolFour } from './helpers';

/**
 * THE LOCHABER SCOUT A DIESEL, AND THE PREP FOR ENGINE SWAPS (change set 188; sim/specs.ts
 * `engineMake`, CONFIG.engines). An engine part carries its design; a truck runs on the design in
 * her engine slot: its numbers, its fuel, and the parts that go with it.
 */
const DT = 1 / 60;

function scout() {
  const sim = new Simulation(['healthy'], ['scout']);
  sim.addPlayer('p1', 'Driver');
  const t = sim.state.trucks['truck-1'];
  const act = (control: string, value = 1): Intent => ({ playerId: 'p1', targetId: 'truck-1', control, value });
  const run = (s: number, intents: Intent[] = []): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) sim.step(i === 0 ? intents : [], DT);
  };
  return { sim, t, act, run };
}

describe('the Scout, a diesel', () => {
  it('is a diesel four as the 80s utility 4x4s were: 226 N m at 2200, about 98 hp at 3500, governed at 3600, five gears', () => {
    const S = SPECS.scout;
    expect(isPetrol(S)).toBe(false);
    expect(S.engine.cylinders).toBe(4);
    expect(S.engine.maxRpm).toBe(3600);
    const peak = Math.max(...S.engine.torqueCurve.map((p) => p[1]));
    expect(peak).toBe(226);
    const at3500 = S.engine.torqueCurve.find((p) => p[0] === 3500)![1];
    const hp = (at3500 * 3500 * (Math.PI / 30)) / 745.7;
    expect(hp).toBeGreaterThan(95);
    expect(hp).toBeLessThan(101);
    expect(S.gearbox.gears.length - 2).toBe(5);
    expect(slotOf('scout', 'injection')).toBeDefined();
    for (const s of ['carburettor', 'plugs', 'distributor', 'coil']) expect(slotOf('scout', s), s).toBeUndefined();
  });

  it('starts as a diesel: master on, stop knob in, the starter; and stops on the knob', () => {
    const w = scout();
    w.run(3, [w.act('board'), w.act('master'), w.act('starter')]);
    w.run(1, [w.act('starter', 0)]);
    expect(w.t.engine.running).toBe(true);
    w.run(3, [w.act('stop', 1)]);
    expect(w.t.engine.running).toBe(false);
  });
});

describe('engine swaps: the prep', () => {
  it('her own engine is her own description, unchanged', () => {
    const w = scout();
    expect(engineMake(w.t)).toBe('scout');
    expect(specOf(w.t)).toBe(SPECS.scout);
    // (Her own engine named as hers, as one that came off her and went back, is still her own.)
    w.t.fit = { ...w.t.fit, engine: { part: 'engine:diesel-light', wear: 0.2, faults: {}, make: 'scout' } };
    expect(specOf(w.t)).toBe(SPECS.scout);
  });

  it('with the petrol four in her she is a petrol engine: its numbers, its carburettor, plugs, distributor and coil, no injection pump', () => {
    const w = scout();
    fitPetrolFour(w.t);
    const T = specOf(w.t);
    expect(isPetrol(T)).toBe(true);
    expect(T.engine.maxRpm).toBe(2700);
    expect(Math.max(...T.engine.torqueCurve.map((p) => p[1]))).toBe(230);
    for (const s of ['carburettor', 'plugs', 'distributor', 'coil']) expect(partIn(w.t, s), s).toMatchObject({ part: `${s}:petrol` });
    expect(slotOf(w.t, 'injection')).toBeUndefined();
    expect(partIn(w.t, 'injection')).toBeNull();
    // Her own drive is unchanged: her gearbox, her wheels.
    expect(T.gearbox).toBe(SPECS.scout.gearbox);
    // And the petrol engine runs her: choke out, the starter.
    w.run(0.1, [w.act('board')]);
    w.run(0.1, [w.act('master')]);
    w.run(0.1, [w.act('stop', 1)]);
    w.run(5, [w.act('starter')]);
    w.run(1, [w.act('starter', 0)]);
    expect(w.t.engine.running).toBe(true);
  });

  it('a part with no design named, new off the board, is the design whose part it is', () => {
    const w = scout();
    w.t.fit = { ...w.t.fit, engine: { part: 'engine:petrol-light', wear: 0, faults: {} } };
    expect(engineMake(w.t)).toBe('petrolFour');
    w.t.fit.engine = { part: 'engine:diesel-light', wear: 0, faults: {} };
    expect(engineMake(w.t)).toBe('scout');
  });

  it('an engine taken out keeps its design, so in another truck it is still what it was', () => {
    const w = scout();
    const id = detachPart(w.sim.state, w.t, 'engine', { where: 'lying', holder: null, hand: 0, on: null });
    expect(w.sim.state.parts[id].fit).toMatchObject({ part: ownPart('scout', 'engine'), make: 'scout' });
    // Another kind's design in her: the Wayfarer's turbocharged V8 (her numbers, a turbo).
    w.t.gone = w.t.gone.filter((g) => g !== 'engine');
    w.t.fit = { ...w.t.fit, engine: { part: 'engine:diesel-light', wear: 0, faults: {}, make: 'wayfarer' } };
    expect(specOf(w.t).engine).toBe(SPECS.wayfarer.engine);
    expect(specOf(w.t).engine.turbo.gain).toBeGreaterThan(0);
    expect(specOf(w.t).mass).toBe(SPECS.scout.mass);
  });
});
