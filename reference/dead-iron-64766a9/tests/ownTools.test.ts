import { describe, expect, it } from 'vitest';
import { isBackpackTool, ownTool } from '../src/sim/items';
import { worldAt } from './helpers';

/**
 * A SET OF TOOLS FOR EACH PLAYER (docs/MP_BUGS_PLAN.md M5): the owner, "only one person at a time
 * can use a tool". The first player's tools keep their names; each player after has their own.
 */
describe('a set of tools for each player', () => {
  it('on your own, nothing changes: one set, by its own names', () => {
    const w = worldAt(90, 100);
    expect(Object.keys(w.sim.state.items).filter((k) => k.includes('~'))).toEqual([]);
    expect(ownTool(w.sim.state, 'p1', 'spanner')).toBe('spanner');
  });

  it('two players each take "the spanner" and the pump at once, and each has their own', () => {
    const w = worldAt(90, 100);
    w.sim.addPlayer('p2', 'Mate');
    const s = w.sim.state;
    expect(s.items['spanner~p2']).toBeDefined();
    expect(isBackpackTool(s.items['spanner~p2'])).toBe(true);
    const step = (playerId: string, control: string, value: number, ref?: string, args?: number[]) => w.sim.step([{ playerId, targetId: w.truck().id, control, value, ...(ref ? { ref } : {}), ...(args ? { args } : {}) }], 1 / 60);
    step('p1', 'itemTake', 1, 'spanner');
    step('p2', 'itemTake', 1, 'spanner');
    expect(s.items.spanner).toMatchObject({ place: 'held', holder: 'p1' });
    expect(s.items['spanner~p2']).toMatchObject({ place: 'held', holder: 'p2' });
    // The foot pump: each with their own, each pumping a tyre.
    const t = w.truck();
    t.wheels[0].pressure = t.wheels[1].pressure = 0.3;
    step('p1', 'itemTake', 0, 'pump');
    step('p2', 'itemTake', 0, 'pump');
    step('p1', 'inflate', 0.2, undefined, [0]);
    step('p2', 'inflate', 0.2, undefined, [1]);
    expect(t.wheels[0].pressure).toBeCloseTo(0.5);
    expect(t.wheels[1].pressure).toBeCloseTo(0.5);
  });

  it('a player who leaves takes their set with them; a new game keeps a set for each player', () => {
    const w = worldAt(90, 100);
    w.sim.addPlayer('p2', 'Mate');
    w.sim.addPlayer('p3', 'Other');
    w.sim.removePlayer('p3');
    expect(Object.keys(w.sim.state.items).some((k) => k.endsWith('~p3'))).toBe(false);
    w.sim.reset('healthy');
    expect(w.sim.state.items['spanner~p2']).toBeDefined();
    expect(w.sim.state.items.spanner).toBeDefined();
  });

  it('picked up off the ground, the first player\'s spanner is the one the second player then holds and puts down', () => {
    const w = worldAt(90, 100);
    w.sim.addPlayer('p2', 'Mate');
    const s = w.sim.state;
    Object.assign(s.items.spanner, { place: 'ground', holder: null, at: [92, 0, 100] });
    w.sim.step([{ playerId: 'p2', targetId: w.truck().id, control: 'itemTake', value: 1, ref: 'spanner' }], 1 / 60);
    expect(s.items.spanner).toMatchObject({ place: 'held', holder: 'p2' });
    expect(s.items['spanner~p2'].place).toBe('home');
  });
});
