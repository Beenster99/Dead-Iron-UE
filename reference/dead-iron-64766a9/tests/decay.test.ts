import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { applyDecay, dealDecay } from '../src/sim/decay';
import { SPECS } from '../src/sim/specs';
import { newSystems } from '../src/sim/systems';
import { newTruck } from '../src/sim/vehicle';

/** A wreck's decay (sim/decay.ts): dealt from a seed, driven by her age. */
describe('decay', () => {
  it('is the same wreck for the same seed, and a different one for another', () => {
    expect(dealDecay(4242, [0.2, 0.9])).toEqual(dealDecay(4242, [0.2, 0.9]));
    const many = Array.from({ length: 40 }, (_, i) => dealDecay(1000 + i * 7, [0, 1]));
    expect(new Set(many.map((d) => d.livery)).size).toBe(CONFIG.decay.liveries.length);
    expect(new Set(many.map((d) => JSON.stringify(d.missing))).size).toBeGreaterThan(4);
    for (const d of many) expect(d.age).toBeGreaterThanOrEqual(0), expect(d.age).toBeLessThanOrEqual(1);
  });

  it('a young wreck has all her panels; old ones have lost some', () => {
    const young = Array.from({ length: 60 }, (_, i) => dealDecay(50 + i, [0, CONFIG.decay.missingFrom]));
    expect(young.every((d) => ![...d.missing.doors, ...d.missing.panels].some(Boolean))).toBe(true);
    const old = Array.from({ length: 60 }, (_, i) => dealDecay(50 + i, [0.9, 1]));
    const gone = old.reduce((n, d) => n + [...d.missing.doors, ...d.missing.panels].filter(Boolean).length, 0);
    // The other panels and fittings: a young wreck keeps them, old ones have lost several, and only ones that are on the list.
    expect(young.every((d) => d.missing.parts.every((p) => p === 'load' || p === 'hoops' || p === 'lampL' || p === 'lampR'))).toBe(true);
    expect(dealDecay(1, [0, 0.1]).missing.parts).toEqual([]);
    const names = new Set<string>(CONFIG.decay.parts.map((p) => p.id));
    expect(old.every((d) => d.missing.parts.every((p) => names.has(p)))).toBe(true);
    expect(old.reduce((n, d) => n + d.missing.parts.length, 0) / old.length).toBeGreaterThan(4);
    expect(gone).toBeGreaterThan(60); // of 240 chances
    expect(gone).toBeLessThan(220);
  });

  it('age lowers her water and oil, and never stops her starting by itself', () => {
    const fresh = newSystems(SPECS.ranger, 'stuck');
    const old = newSystems(SPECS.ranger, 'stuck');
    applyDecay(SPECS.ranger, old, { ...dealDecay(9, [1, 1]), trouble: { coolant: 1, oil: 1 } });
    expect(old.coolant).toBeLessThan(fresh.coolant - 0.3);
    expect(old.oilLevel).toBeLessThan(fresh.oilLevel - 0.2);
    expect(old.stopSeized).toBe(false);
    expect(old.primed).toBe(1);
  });

  it('a door or bonnet panel that has gone is as good as open, and stays so', () => {
    const d = { ...dealDecay(3, [1, 1]), missing: { doors: [true, false] as [boolean, boolean], panels: [false, true] as [boolean, boolean], parts: ['hoops'] } };
    const t = newTruck('wreck', 0, 70, 0, 'stuck', 0, d);
    expect(t.doors).toEqual([true, false]);
    expect(t.bonnet).toEqual([false, true]);
    expect(t.decay).toEqual(d);
    // A truck that is nobody's wreck has no decay.
    expect(newTruck('mine', 0, 70, 0, 'healthy').decay).toBeUndefined();
  });
});
