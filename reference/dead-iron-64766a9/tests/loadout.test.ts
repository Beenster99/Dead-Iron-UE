import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Intent } from '../src/core/intents';
import { Simulation, TRUCK_ID } from '../src/sim/simulation';

/** What each kind goes out with (CONFIG.kit.loadout; sim/items.ts truckItems, sim/kit.ts newKit). */
const kitOf = (sim: Simulation, truck: string, kind: string) => Object.values(sim.state.kit).filter((k) => k.on === truck && k.kind === kind).length;
const suppliesOf = (sim: Simulation, truck: string) => Object.values(sim.state.items).filter((i) => i.stow === truck).map((i) => i.kind).sort();

describe('each kind her own kit', () => {
  it('the Ranger carries everything the shed has (and starting spray and a jack), and the whole recovery kit', () => {
    const sim = new Simulation('healthy');
    expect(suppliesOf(sim, TRUCK_ID)).toEqual(['batteries', 'booster', 'engineOil', 'jack', 'jerry', 'spray', 'water']);
    for (const [kind, n] of Object.entries(CONFIG.kit.loadout.ranger.kit)) expect(kitOf(sim, TRUCK_ID, kind)).toBe(n);
    // (And the shed still has its own, on the bench.)
    expect(sim.state.items.jerry.place).toBe('home');
  });

  it('every kind carries her own loadout; the wrecker little but her crane', () => {
    const kinds = Object.keys(CONFIG.kit.loadout);
    const sim = new Simulation(kinds.map(() => 'healthy' as const), kinds);
    kinds.forEach((kind, i) => {
      const id = `truck-${i + 1}`;
      expect(sim.state.trucks[id].spec).toBe(kind);
      expect(suppliesOf(sim, id)).toEqual([...CONFIG.kit.loadout[kind].supplies].sort());
      for (const [k, n] of Object.entries(CONFIG.kit.loadout[kind].kit)) expect(kitOf(sim, id, k), `${kind} ${k}`).toBe(n);
    });
    const drover = kinds.indexOf('drover') + 1;
    expect(Object.values(sim.state.kit).filter((k) => k.on === `truck-${drover}`).length).toBeLessThanOrEqual(1);
  });

  it("one of her own, taken off her and poured, goes back on her when let go, not to the shed's bench", () => {
    const sim = new Simulation('healthy');
    sim.addPlayer('p1', 'Tester');
    const t = sim.state.trucks[TRUCK_ID];
    const send = (control: string, value: number, extra: Partial<Intent> = {}) => sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control, value, ...extra }], 1 / 60);
    const id = `jerry@${TRUCK_ID}`;
    t.systems.tank = 2;
    send('fuelCap', 1);
    send('itemTake', 1, { ref: id });
    expect(sim.state.items[id].place).toBe('held');
    for (let i = 0; i < 60; i++) send('pour', 0.05, { ref: id });
    expect(t.systems.tank).toBeGreaterThan(4);
    expect(sim.state.items[id].amount).toBeLessThan(CONFIG.tools.cans.jerry);
    send('itemDrop', 0, { ref: id });
    expect(sim.state.items[id].place).toBe('stowed');
    expect(sim.state.items[id].stow).toBe(TRUCK_ID);
  });

  it("a truck the yard sends out comes with her kind's loadout", () => {
    const sim = new Simulation('healthy');
    sim.addPlayer('p1', 'Tester');
    sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control: 'callTruck', value: 1, ref: 'scout', args: [60, 120, 0] }], 1 / 60);
    const id = Object.values(sim.state.trucks).find((x) => x.called)!.id;
    expect(suppliesOf(sim, id)).toEqual([...CONFIG.kit.loadout.scout.supplies].sort());
    expect(kitOf(sim, id, 'plank')).toBe(CONFIG.kit.loadout.scout.kit.plank);
  });
});
