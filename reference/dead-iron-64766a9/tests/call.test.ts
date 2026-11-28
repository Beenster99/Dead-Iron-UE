import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { Simulation, TRUCK_ID } from '../src/sim/simulation';
import { SPECS } from '../src/sim/specs';

/** Calling the yard (sim/simulation.ts `callTruck`, CONFIG.call): a truck of any kind sent out to you. */
const idOf = (kind: string): string => `truck-${CONFIG.call.idFrom + Object.keys(SPECS).indexOf(kind)}`;

function game() {
  const sim = new Simulation('healthy');
  sim.addPlayer('p1', 'Tester');
  const call = (kind: string, x: number, z: number, yaw = 0) => sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control: 'callTruck', value: 1, ref: kind, args: [x, z, yaw] }], 1 / 60);
  return { sim, call };
}

describe('calling the yard', () => {
  it('sends a new, healthy truck of the kind asked for to stand where asked, with her own kit, and charges for it', () => {
    const g = game();
    g.call('drover', 60, 120, 0.5);
    const t = g.sim.state.trucks[idOf('drover')];
    expect(t).toBeTruthy();
    expect(t.spec).toBe('drover');
    expect(t.called).toBe(true);
    expect(Math.hypot(t.pos[0] - 60, t.pos[2] - 120)).toBeLessThan(0.5);
    expect(t.driver).toBeNull();
    expect(Object.values(g.sim.state.kit).some((k) => k.on === t.id && k.kind === 'strap')).toBe(true);
    expect(g.sim.state.rewards!.total).toBe(-CONFIG.call.cost);
  });

  it('calling a kind already out brings that same truck again, not a second one; not while someone is in her', () => {
    const g = game();
    g.call('scout', 60, 120);
    const n = Object.keys(g.sim.state.trucks).length;
    g.call('scout', 70, 130);
    expect(Object.keys(g.sim.state.trucks).length).toBe(n);
    const t = g.sim.state.trucks[idOf('scout')];
    expect(Math.hypot(t.pos[0] - 70, t.pos[2] - 130)).toBeLessThan(0.5);
    t.driver = 'p1';
    g.call('scout', 80, 140);
    expect(Math.hypot(t.pos[0] - 70, t.pos[2] - 130)).toBeLessThan(2);
  });

  it('a made-up kind, or a place off the field, sends nothing', () => {
    const g = game();
    const n = Object.keys(g.sim.state.trucks).length;
    g.call('hovercraft', 60, 120);
    g.call('ranger', 1e6, 0);
    g.call('ranger', NaN, 0);
    expect(Object.keys(g.sim.state.trucks).length).toBe(n);
    expect(g.sim.state.rewards!.total).toBe(0);
  });

  it('a called truck is not paid for as one got running, and goes back to the yard with her driver', () => {
    const g = game();
    g.call('ranger', 60, 120);
    const id = idOf('ranger');
    const step = (control: string, value: number) => g.sim.step([{ playerId: 'p1', targetId: id, control, value }], 1 / 60);
    step('board', 1);
    step('master', 1);
    step('starter', 1);
    for (let i = 0; i < 240; i++) g.sim.step([], 1 / 60);
    step('starter', 0);
    for (let i = 0; i < 60; i++) g.sim.step([], 1 / 60);
    expect(g.sim.state.trucks[id].engine.running).toBe(true);
    expect(g.sim.state.rewards!.got).not.toContain(`runs:${id}`);
    step('recover', 1);
    const t = g.sim.state.trucks[id];
    expect(t.driver).toBe('p1');
    expect(Math.hypot(t.pos[0] - 60, t.pos[2] - 120)).toBeGreaterThan(5);
  });
});
