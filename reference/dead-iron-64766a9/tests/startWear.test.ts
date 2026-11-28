import { describe, expect, it } from 'vitest';
import { Simulation } from '../src/sim/simulation';

// The start trucks' wear (parkTrucks, sim/decay.ts): dealt from a number, each truck her own;
// a truck with nothing wrong with her only looks her age.
describe('the start trucks come worn', () => {
  it('each has a record of her own, the same for the same number, and none without one', () => {
    const a = new Simulation(['fuel', 'fuel'], [], 1234).state.trucks;
    const b = new Simulation(['fuel', 'fuel'], [], 1234).state.trucks;
    const c = new Simulation(['fuel', 'fuel'], [], 99).state.trucks;
    expect(a['truck-1'].decay).toBeDefined();
    expect(JSON.stringify(a['truck-1'].decay)).toBe(JSON.stringify(b['truck-1'].decay));
    expect(JSON.stringify(a['truck-1'].decay)).not.toBe(JSON.stringify(a['truck-2'].decay));
    expect(JSON.stringify(a['truck-1'].decay)).not.toBe(JSON.stringify(c['truck-1'].decay));
    expect(new Simulation(['fuel']).state.trucks['truck-1'].decay).toBeUndefined();
  });

  it('a truck with nothing wrong with her looks her age but is sound, whatever was dealt', () => {
    for (let seed = 1; seed < 40; seed++) {
      const worn = new Simulation(['healthy'], [], seed).state.trucks['truck-1'];
      const fresh = new Simulation(['healthy']).state.trucks['truck-1'];
      expect(worn.decay).toBeDefined();
      expect(worn.wheels.every((w) => w.pressure === 1 && w.seized === 0)).toBe(true);
      expect(worn.systems.coolant).toBe(fresh.systems.coolant);
      expect(worn.systems.oilLevel).toBe(fresh.systems.oilLevel);
    }
  });

  it('she starts and drives off', () => {
    const sim = new Simulation(['healthy'], [], 7);
    sim.addPlayer('p1', 'One');
    const t = sim.state.trucks['truck-1'];
    const go = (control: string, value: number) => ({ playerId: 'p1', targetId: 'truck-1', control, value });
    sim.step([go('board', 1), go('master', 1), go('stop', 0), go('starter', 1)], 1 / 60);
    for (let i = 0; i < 300; i++) sim.step([], 1 / 60);
    expect(t.engine.running).toBe(true);
    sim.step([go('starter', 0), go('handbrake', 0), go('gear', 2), go('throttle', 0.8)], 1 / 60);
    for (let i = 0; i < 300; i++) sim.step([], 1 / 60);
    expect(Math.abs(t.speed)).toBeGreaterThan(1);
  });
});
