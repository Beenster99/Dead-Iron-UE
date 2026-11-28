import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { Simulation, TRUCK_ID } from '../src/sim/simulation';
import { cannotSendBack } from '../src/sim/shop';
import { SPECS } from '../src/sim/specs';

/** Sending a called truck back from the menu (sim/shop.ts `sendBack`; owner, 23 Nov 2026: "sometimes I spawn in the wrong truck"). */
const idOf = (kind: string): string => `truck-${CONFIG.call.idFrom + Object.keys(SPECS).indexOf(kind)}`;

function game() {
  const sim = new Simulation('healthy');
  sim.addPlayer('p1', 'Tester');
  const act = (control: string, ref: string, args?: number[]) => sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control, value: 1, ref, args }], 1 / 60);
  const run = (s: number) => {
    for (let i = 0; i < Math.round(s * 60); i++) sim.step([], 1 / 60);
  };
  return { sim, act, run };
}

describe('sending a called truck back', () => {
  it('takes her and her kit away, and gives the fee back when she goes soon after the call', () => {
    const g = game();
    g.act('callTruck', 'drover', [60, 120, 0]);
    const id = idOf('drover');
    expect(g.sim.state.trucks[id]).toBeTruthy();
    expect(g.sim.state.rewards!.total).toBe(-CONFIG.call.cost);
    g.run(2);
    g.act('sendBack', id);
    expect(g.sim.state.trucks[id]).toBeUndefined();
    expect(Object.values(g.sim.state.kit).some((k) => k.on === id)).toBe(false);
    expect(Object.values(g.sim.state.items).some((it) => it.stow === id)).toBe(false);
    expect(g.sim.state.rewards!.total).toBe(0);
    // (And she can be called again: a new one.)
    g.act('callTruck', 'drover', [60, 120, 0]);
    expect(g.sim.state.trucks[id]).toBeTruthy();
  });

  it('later, she goes but the fee stays paid', () => {
    const g = game();
    g.act('callTruck', 'scout', [60, 120, 0]);
    g.sim.state.time += CONFIG.call.refund + 1;
    g.act('sendBack', idOf('scout'));
    expect(g.sim.state.trucks[idOf('scout')]).toBeUndefined();
    expect(g.sim.state.rewards!.total).toBe(-CONFIG.call.cost);
  });

  it('not with someone in her, and never one the yard did not send', () => {
    const g = game();
    g.act('callTruck', 'scout', [60, 120, 0]);
    const t = g.sim.state.trucks[idOf('scout')];
    t.driver = 'p1';
    expect(cannotSendBack(g.sim.state, t.id)).toBe('someone is aboard');
    g.act('sendBack', t.id);
    expect(g.sim.state.trucks[t.id]).toBeTruthy();
    g.act('sendBack', TRUCK_ID);
    expect(g.sim.state.trucks[TRUCK_ID]).toBeTruthy();
  });
});
