import { describe, expect, it } from 'vitest';
import { workSpots } from '../src/app/workSpots';
import { POWERED } from '../src/sim/specs';
import { newTruck } from '../src/sim/vehicle';
import type { Condition, ItemKind, TruckState } from '../src/sim/world';

/**
 * Where the thing in your hand goes (change set 231, app/workSpots.ts): every place a tool works
 * at on her, ringed and named. It must say WHERE a tool is used, never what is wrong: the places
 * are the same on a sound truck as on a broken one.
 */
const KINDS: ItemKind[] = ['multimeter', 'booster', 'batteries', 'jerry', 'water', 'engineOil', 'spanner', 'screwdriver', 'oilcan', 'spray', 'gauge', 'tester', 'pump', 'tyreGauge'];
const truck = (spec: string, c: Condition = 'healthy'): TruckState => newTruck('truck-1', 0, 0, 0, c, 0, undefined, spec);
const names = (kind: ItemKind | null, t: TruckState): string[] => workSpots(kind, t).map((s) => s.name);
const places = (kind: ItemKind | null, t: TruckState): string => JSON.stringify(workSpots(kind, t).map((s) => [s.name, s.at]));

describe('where tools go', () => {
  it('the spanner names the bleed screw and the injector nuts on every diesel; the oil can the stop lever', () => {
    for (const spec of POWERED) {
      const t = truck(spec);
      if (spec === 'thane') {
        expect(names('spanner', t)).toContain('Track tensioner');
        continue;
      }
      expect(names('spanner', t), spec).toContain('Bleed screw');
      expect(names('spanner', t), spec).toContain('Injector nuts');
      expect(names('oilcan', t), spec).toContain('Stop lever');
      expect(names('spray', t), spec).toEqual(['Air intake']);
      expect(names('jerry', t), spec).toEqual(['Fuel filler']);
      expect(names('multimeter', t), spec).toEqual(['Batteries']);
    }
  });

  it('the places are the same on a sound truck as on a broken one: nothing names a fault', () => {
    for (const spec of POWERED)
      for (const c of ['neglected', 'batteries', 'fuel', 'stop', 'abandoned'] as Condition[])
        for (const k of KINDS) expect(places(k, truck(spec, c)), `${spec} ${c} ${k}`).toBe(places(k, truck(spec)));
  });

  it('says what to open first, and the priming lever only once the bleed screw is open', () => {
    const t = truck('ranger');
    t.bonnet = [false, false];
    t.parts.locker = false;
    expect(workSpots('spanner', t).find((s) => s.name === 'Bleed screw')?.shut).toMatch(/bonnet/);
    expect(workSpots('multimeter', t)[0].shut).toMatch(/locker/);
    expect(names(null, t)).toEqual([]);
    t.bonnet = [true, false];
    t.parts.locker = true;
    expect(workSpots('spanner', t).find((s) => s.name === 'Bleed screw')?.shut).toBeNull();
    expect(workSpots('multimeter', t)[0].shut).toBeNull();
    t.systems.bleedOpen = true;
    // (Pumped by hand: with empty hands too, and with the spanner still in hand.)
    expect(names(null, t)).toEqual(['Priming lever']);
    expect(names('spanner', t)).toContain('Priming lever');
  });

  it('every place lies on her, within her body', () => {
    for (const spec of POWERED)
      for (const k of KINDS)
        for (const s of workSpots(k, truck(spec))) {
          expect(s.at.every(Number.isFinite), `${spec} ${k} ${s.name}`).toBe(true);
          expect(Math.abs(s.at[0]), `${spec} ${k} ${s.name}`).toBeLessThan(2.2);
          expect(s.at[1], `${spec} ${k} ${s.name}`).toBeGreaterThan(-0.2);
          expect(s.at[1], `${spec} ${k} ${s.name}`).toBeLessThan(4);
        }
  });
});
