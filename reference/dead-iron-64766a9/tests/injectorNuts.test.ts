import { describe, expect, it } from 'vitest';
import { Simulation } from '../src/sim/simulation';

/** A diesel's injector pipe nuts, each undone with the spanner (owner, 21 Nov 2026). */
describe("the injectors' nuts", () => {
  it('each is cracked and done up on its own; she counts as cracked while any is', () => {
    const sim = new Simulation(['healthy'], ['ranger']);
    sim.addPlayer('p', 'T');
    const t = sim.state.trucks['truck-1'];
    const go = (control: string, value: number, args?: number[]) => sim.step([{ playerId: 'p', targetId: t.id, control, value, args }], 1 / 60);
    go('crack', 1, [2]);
    expect(t.systems.cracked ?? false, 'not with the bonnet shut').toBe(false);
    go('bonnetLeft', 1);
    go('crack', 1, [2]);
    expect(t.systems.crackedNuts).toBe(1 << 2);
    expect(t.systems.cracked).toBe(true);
    go('crack', 1, [0]);
    go('crack', 0, [2]);
    expect(t.systems.crackedNuts).toBe(1);
    expect(t.systems.cracked).toBe(true);
    go('crack', 0, [0]);
    expect(t.systems.cracked).toBe(false);
    // (Without a cylinder named: all of them, as before.)
    go('crack', 1);
    expect(t.systems.crackedNuts).toBe((1 << 6) - 1);
    go('crack', 0);
    expect(t.systems.cracked).toBe(false);
  });
});
