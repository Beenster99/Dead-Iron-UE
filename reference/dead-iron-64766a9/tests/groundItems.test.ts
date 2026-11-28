import { describe, expect, it } from 'vitest';
import { Simulation } from '../src/sim/simulation';
import { groundHeight } from '../src/sim/terrain';

/** Things put down anywhere (owner, 21 Nov 2026: "if you forget it on the ground, that's your bad luck"). */
describe('things put down on the ground', () => {
  it('a can laid down lies there, stays, and is picked up again', () => {
    const sim = new Simulation(['healthy'], ['ranger']);
    sim.addPlayer('p', 'A');
    sim.addPlayer('q', 'B');
    const t = sim.state.trucks['truck-1'];
    const go = (player: string, control: string, value: number, extra: object = {}) => sim.step([{ playerId: player, targetId: t.id, control, value, ...extra }], 1 / 60);
    const can = sim.state.items.jerry;
    go('p', 'itemTake', 1, { ref: 'jerry' });
    expect(can.place).toBe('held');
    go('p', 'itemLay', 1, { ref: 'jerry', args: [95, 120, 0.5] });
    expect(can.place).toBe('ground');
    expect(can.at![1]).toBeCloseTo(groundHeight(95, 120), 5);
    for (let i = 0; i < 600; i++) sim.step([], 1 / 60);
    expect(can.place, 'still there ten seconds on').toBe('ground');
    // Someone else picks it up, with no truck needed.
    sim.step([{ playerId: 'q', targetId: '', control: 'itemTake', value: 1, ref: 'jerry' }], 1 / 60);
    expect(can.place).toBe('held');
    expect(can.holder).toBe('q');
  });
});
