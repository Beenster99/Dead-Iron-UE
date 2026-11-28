import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { addKnock, skinOf } from '../src/sim/damage';
import { comDesign, newTruck } from '../src/sim/vehicle';
import { SPECS } from '../src/sim/specs';
import { groundHeight } from '../src/sim/terrain';
import type { Quat } from '../src/core/math';
import { worldAt } from './helpers';

// (The dent rule is for a kind with no soft body: since change set 177 every kind but the tank has
// one. The Ranger stands in for such a kind here, her soft body taken off for this file.)
(SPECS.ranger as { soft: unknown }).soft = null;

/** Her upside down, her roof `h` m over the ground at (x, z), dropped from rest. */
function dropOnRoof(h: number, x = 90, z = 100) {
  const w = worldAt(x, z);
  const t = w.truck();
  const com = comDesign(SPECS.ranger);
  // (Turned half round about her length: her roof down.)
  t.quat = [0, 0, 1, 0] as Quat;
  t.pos = [x, groundHeight(x, z) + h + (2.65 - com[1]), z];
  t.vel = [0, 0, 0];
  t.angVel = [0, 0, 0];
  return w;
}

describe('dynamic damage (sim/damage.ts)', () => {
  it('every kind but the tank has a damage skin round her, the tank none', () => {
    for (const k of ['ranger', 'surveyor', 'carrier', 'drover', 'scout', 'wayfarer', 'colossus', 'sixty']) expect(skinOf(k).length, k).toBeGreaterThan(60);
    expect(skinOf('thane').length).toBe(0);
  });

  it('standing, and rolling down the hill on her wheels, she takes no knocks', () => {
    const w = worldAt(90, 100);
    w.run(5);
    expect(w.truck().knocks ?? []).toHaveLength(0);
    const h = worldAt(40, -15);
    h.run(2);
    h.set('handbrake', 0);
    h.run(12);
    expect(h.truck().knocks ?? []).toHaveLength(0);
  });

  it('a truck made on her side (the rolled job) is not knocked by being found so', () => {
    const w = worldAt(90, 100);
    w.sim.state.trucks['truck-1'] = newTruck('truck-1', 90, 100, 0, 'healthy', Math.PI / 2);
    w.run(4);
    expect(w.truck().knocks ?? []).toHaveLength(0);
  });

  it('forgiving: dropped on her roof from 30 cm she is not dented', () => {
    const w = dropOnRoof(0.3);
    w.run(3);
    expect(w.truck().knocks ?? []).toHaveLength(0);
  });

  it('dropped on her roof from 2 m, her roof is dented, the way into her, and a crunch is heard from her', () => {
    const w = dropOnRoof(2);
    w.run(3);
    const k = w.truck().knocks ?? [];
    expect(k.length).toBeGreaterThan(0);
    for (const d of k) {
      // (On her roof, pressed down into her: her design frame's "up" is down into her from the roof.)
      expect(d.at[1]).toBeGreaterThan(2.3);
      expect(d.into[1]).toBeLessThan(-0.7);
      expect(d.depth).toBeGreaterThanOrEqual(CONFIG.damage.least);
      expect(d.depth).toBeLessThanOrEqual(CONFIG.damage.deepest * 1.5);
    }
    expect(w.sim.state.events.some((e) => e.kind === 'crunch' && e.truck === 'truck-1')).toBe(true);
  });

  it('a harder fall dents her deeper', () => {
    const deepest = (h: number) => {
      const w = dropOnRoof(h);
      w.run(3);
      return Math.max(0, ...(w.truck().knocks ?? []).map((k) => k.depth));
    };
    expect(deepest(2.2)).toBeGreaterThan(deepest(1.2));
  });

  it('a knock close to one she has deepens it; she keeps at most `most`', () => {
    const t = newTruck('truck-1', 0, 0, 0);
    addKnock(t, [1, 2, 0], [-1, 0, 0], 0.05, 1);
    addKnock(t, [1, 2, 0.1], [-1, 0, 0], 0.05, 2);
    expect(t.knocks).toHaveLength(1);
    expect(t.knocks![0].depth).toBeCloseTo(0.05 + 0.05 * CONFIG.damage.deepen, 3);
    for (let i = 0; i < 100; i++) addKnock(t, [i * 0.5, 1, 0], [0, -1, 0], 0.03, i);
    expect(t.knocks!.length).toBeLessThanOrEqual(CONFIG.damage.most);
  });
});
