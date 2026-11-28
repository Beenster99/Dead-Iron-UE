import { describe, expect, it } from 'vitest';
import { dealDecay } from '../src/sim/decay';
import { dryness, HINGES, hingesAtStart } from '../src/sim/hinges';
import { Simulation, TRUCK_ID } from '../src/sim/simulation';

/** Squeaky hinges (sim/hinges.ts): dry by a wreck's age, wetted by penetrating oil. */
describe('squeaky hinges', () => {
  it('a truck that is nobody wreck has none dry; an old wreck most, a young one few', () => {
    const sim = new Simulation();
    sim.step([], 1 / 60);
    const t = sim.state.trucks[TRUCK_ID];
    for (const id of HINGES) expect(dryness(t, id)).toBe(0);
    const mean = (ages: [number, number]) => {
      let sum = 0;
      for (let i = 0; i < 40; i++) {
        const h = hingesAtStart({ ...t, decay: dealDecay(100 + i, ages) });
        for (const id of HINGES) sum += h[id];
      }
      return sum / (40 * HINGES.length);
    };
    expect(mean([0.9, 1])).toBeGreaterThan(0.7);
    expect(mean([0, 0.2])).toBeLessThan(0.1);
  });

  it('each hinge has its own luck, and it is the same each time', () => {
    const d = dealDecay(7, [0.6, 0.6]);
    const t = new Simulation().state.trucks[TRUCK_ID];
    const a = hingesAtStart({ ...t, decay: d });
    expect(hingesAtStart({ ...t, decay: d })).toEqual(a);
    expect(new Set(Object.values(a)).size).toBeGreaterThan(1);
  });

  it('a squirt of oil on a hinge quiets it; two put it right; a made-up hinge is nothing', () => {
    const sim = new Simulation();
    sim.addPlayer('p1', 'Tester');
    const t = sim.state.trucks[TRUCK_ID];
    t.decay = dealDecay(3, [1, 1]);
    sim.step([], 1 / 60);
    expect(dryness(t, 'doorL')).toBeGreaterThan(0.75);
    sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control: 'oilHinge', value: 1, ref: 'doorL' }], 1 / 60);
    expect(dryness(t, 'doorL')).toBeLessThan(0.35);
    expect(dryness(t, 'doorR')).toBeGreaterThan(0.75);
    sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control: 'oilHinge', value: 1, ref: 'doorL' }], 1 / 60);
    expect(dryness(t, 'doorL')).toBe(0);
    sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control: 'oilHinge', value: 1, ref: 'boot' }], 1 / 60);
    expect(t.hinges?.boot).toBeUndefined();
  });
});
