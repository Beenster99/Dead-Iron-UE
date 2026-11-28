import { describe, expect, it } from 'vitest';
import { gatePattern, gearSlots, hGate } from '../src/controls/GearStick';
import { gearTopSpeed } from '../src/sim/engine';
import { SPECS } from '../src/sim/specs';
import { startEngine, worldAt } from './helpers';

/**
 * Each kind her own gearbox (docs/GEARING_PLAN.md; the owner, 16 Nov 2026: "go for realism"):
 * her real counterpart's number of gears and top speed, evenly stepped, with first gear in low
 * range still a walking-pace crawl; and the gear stick's gate for four, five or six.
 */
const forward = (kind: string) => SPECS[kind].gearbox.gears.length - 2;
const top = (kind: string) => gearTopSpeed(SPECS[kind], forward(kind), 1) * 3.6;
const crawl = (kind: string) => gearTopSpeed(SPECS[kind], 1, 0) * 3.6;

describe('each kind her own gearbox', () => {
  it('as many gears as her kind had, and her kind\'s top speed', () => {
    const want: Record<string, [number, number]> = { ranger: [5, 70], surveyor: [5, 55], carrier: [6, 80], drover: [6, 80], scout: [5, 109], wayfarer: [5, 134] };
    for (const [kind, [n, v]] of Object.entries(want)) {
      expect(forward(kind), kind).toBe(n);
      expect(top(kind), kind).toBeCloseTo(v, -1);
    }
  });

  it('first gear in low range is still a crawl (the trucks about 3 km/h, the cars a short 4x4\'s)', () => {
    for (const kind of ['ranger', 'surveyor', 'carrier', 'drover']) {
      expect(crawl(kind), kind).toBeGreaterThan(2.4);
      expect(crawl(kind), kind).toBeLessThan(3.7);
    }
    expect(crawl('scout')).toBeLessThan(7);
    expect(crawl('wayfarer')).toBeLessThan(10.5);
  });

  it('evenly stepped: no gap between gears much wider than the rest (the third-to-top gap was the trouble)', () => {
    for (const kind of Object.keys(SPECS)) {
      const g = SPECS[kind].gearbox.gears.slice(2);
      const steps = g.slice(1).map((r, i) => g[i] / r);
      expect(Math.max(...steps) / Math.min(...steps), kind).toBeLessThan(1.05);
    }
  });

  it('the cab takes no gear she has not got', () => {
    const w = worldAt(90, 150);
    startEngine(w);
    w.set('gear', 6);
    w.run(0.2);
    expect(w.truck().gear).toBe(forward('ranger'));
  });

});

describe('the gear stick\'s gate', () => {
  it('a pull straight back from third that drifts a little sideways still finds fourth (the Scout\'s short stick)', () => {
    const slots = gearSlots(4);
    let at = { plane: 1, depth: 1 };
    // Back through the crossway, the hand wandered a third of a plane toward first and second (1.7 cm on the Scout's stick) and staying there.
    for (let d = 1; d >= -1.001; d -= 0.1) at = hGate(at, { plane: d > 0.5 ? 1 : 0.65, depth: d }, slots);
    expect(hGate(at, { plane: at.plane, depth: -1 }, slots).gear).toBe(4);
    // But a hand that goes most of the way across goes to the other plane: 1 and 2.
    at = { plane: 1, depth: 1 };
    for (let d = 1; d >= -1.001; d -= 0.1) at = hGate(at, { plane: 1 - 0.7 * (1 - Math.abs(d)) - (d < 0 ? 0.7 : 0), depth: d }, slots);
    expect(hGate(at, { plane: at.plane, depth: -1 }, slots).gear).toBe(2);
  });

  it('lays out four, five and six', () => {
    expect(gatePattern(4)).toBe('R | 1 2 | 3 4');
    expect(gatePattern(5)).toBe('R | 1 2 | 3 4 | 5');
    expect(gatePattern(6)).toBe('R | 1 2 | 3 4 | 5 6');
    expect(gearSlots(6)[5]).toEqual({ plane: 2, depth: 1 });
    expect(gearSlots(6)[6]).toEqual({ plane: 2, depth: -1 });
  });

  it('goes across to the fifth plane only on a box that has it, and a lone fifth only forward', () => {
    const neutral = { plane: 0, depth: 0 };
    // Across the crossway as far as she can go, then forward and back.
    const across = (slots: ReturnType<typeof gearSlots>) => hGate(neutral, { plane: 3, depth: 0 }, slots);
    expect(across(gearSlots(4)).plane).toBe(1);
    expect(across(gearSlots(6)).plane).toBe(2);
    const at5 = across(gearSlots(5));
    expect(hGate(at5, { plane: 2, depth: 1 }, gearSlots(5)).gear).toBe(5);
    expect(hGate(at5, { plane: 2, depth: -1 }, gearSlots(5)).gear).toBe(0);
    const at6 = across(gearSlots(6));
    expect(hGate(at6, { plane: 2, depth: -1 }, gearSlots(6)).gear).toBe(6);
  });
});
