import { describe, expect, it } from 'vitest';
import { Simulation } from '../src/sim/simulation';

/** A two-hinged bonnet (CONFIG.truck.bonnetFold; owner, 21 Nov 2026): a side panel lifts, then its half of the top folds up about the centre hinge. */
describe('the two-hinged bonnet', () => {
  function truck(kind = 'ranger') {
    const sim = new Simulation(['healthy'], [kind]);
    sim.addPlayer('p', 'T');
    const t = sim.state.trucks['truck-1'];
    const go = (control: string, value: number) => sim.step([{ playerId: 'p', targetId: t.id, control, value }], 1 / 60);
    return { sim, t, go };
  }

  it('a half folds up only with its side panel open, and shutting the panel brings it down', () => {
    const { t, go } = truck();
    go('bonnetFoldLeft', 1);
    expect(t.bonnetUp?.[0] ?? false, 'not with the panel shut').toBe(false);
    go('bonnetLeft', 1);
    go('bonnetFoldLeft', 1);
    expect(t.bonnetUp?.[0]).toBe(true);
    expect(t.bonnetUp?.[1]).toBe(false);
    go('bonnetFoldLeft', 0);
    expect(t.bonnetUp?.[0]).toBe(false);
    go('bonnetFoldLeft', 1);
    go('bonnetLeft', 0);
    expect(t.bonnet[0]).toBe(false);
    expect(t.bonnetUp?.[0]).toBe(false);
  });

  it('not with the top off her, and not on a kind whose cab tips', () => {
    const a = truck();
    a.t.gone = [...(a.t.gone ?? []), 'bonnetTop'];
    a.go('bonnetRight', 1);
    a.go('bonnetFoldRight', 1);
    expect(a.t.bonnetUp?.[1] ?? false).toBe(false);
    const b = truck('drover');
    b.go('bonnetFoldLeft', 1);
    expect(b.t.bonnetUp?.[0] ?? false).toBe(false);
  });
});
