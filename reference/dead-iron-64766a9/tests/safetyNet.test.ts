import { describe, expect, it } from 'vitest';
import { worldAt } from './helpers';

/**
 * THE SAFETY NET (docs/MP_BUGS_PLAN.md M1): an action that throws when the simulation applies it
 * is dropped, kept with its words for the app to show, and the world goes on.
 */
describe('the safety net', () => {
  it('an action that throws is dropped and reported, and the rest of the tick and the world go on', () => {
    const w = worldAt(90, 100);
    const sim = w.sim as unknown as { apply: (i: { control: string }) => void; failures: { intent: { control: string }; error: string }[] };
    const real = sim.apply.bind(sim);
    sim.apply = (i) => {
      if (i.control === 'boom') throw new Error('it broke');
      real(i);
    };
    const t0 = w.sim.state.time;
    w.set('boom', 1);
    w.set('master', 1);
    w.run(0.5);
    expect(sim.failures).toHaveLength(1);
    expect(sim.failures[0]).toMatchObject({ intent: { control: 'boom' }, error: 'it broke' });
    // (The intent after it in the same tick still went in, and time went on.)
    expect(w.truck().master).toBe(true);
    expect(w.sim.state.time).toBeGreaterThan(t0 + 0.4);
  });
});

describe('a tipping cab and a press sent twice (docs/MP_BUGS_PLAN.md M3)', () => {
  it('a second press while the cab is still moving does nothing; once it has gone all the way, a press brings it back', async () => {
    const { newTruck } = await import('../src/sim/vehicle');
    const { SPECS } = await import('../src/sim/specs');
    const w = worldAt(90, 100);
    w.sim.state.trucks[w.truck().id] = newTruck(w.truck().id, 90, 100, 0, 'healthy', 0, undefined, 'drover');
    w.run(1);
    const t = w.truck();
    const tilt = SPECS.drover.cabTilt!;
    w.set('cabTilt', 1);
    w.run(0.3);
    expect(t.bonnet).toEqual([true, true]);
    // (The same press again, as a joined player's might arrive: it is still tipping.)
    w.set('cabTilt', 1);
    w.run(0.3);
    expect(t.bonnet).toEqual([true, true]);
    w.run(tilt.deg / tilt.rate);
    w.set('cabTilt', 1);
    w.run(0.3);
    expect(t.bonnet).toEqual([false, false]);
  });
});
