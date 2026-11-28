import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { Simulation } from '../src/sim/simulation';
import { kitValue, partPrice, truckPrice } from '../src/sim/shop';
import { ownLook } from '../src/sim/parts';
import { allInStock } from './helpers';
import type { Intent } from '../src/core/intents';

/** The home base's shop and shelves (sim/shop.ts, CONFIG.shop): trucks, kit and parts bought with the game's money. */
const DT = 1 / 60;

function game(money = 100000) {
  const sim = new Simulation([]);
  sim.addPlayer('p1', 'Tester');
  sim.state.rewards!.total = money;
  const go = (control: string, extra: Partial<Intent> = {}) => sim.step([{ playerId: 'p1', targetId: '', control, value: 1, ...extra } as Intent], DT);
  const buy = (kind: string, colour = 0, condition = 0, kit = 1) => go('buy', { ref: kind, args: [colour, condition, kit] });
  const mine = () => Object.values(sim.state.trucks).filter((t) => /^truck-\d+$/.test(t.id));
  return { sim, go, buy, mine };
}

describe('the shop: trucks', () => {
  it('starts with no trucks of your own, and sells one, in her colour, standing in the first free place, paid for', () => {
    const g = game();
    expect(g.mine()).toHaveLength(0);
    g.buy('drover', 1, 0, 1);
    const [t] = g.mine();
    expect(t.spec).toBe('drover');
    expect(t.paint).toBe('drover:1');
    expect(ownLook(t).paint).toBe('drover:1');
    expect(t.engine.running).toBe(false);
    expect(g.sim.state.rewards!.total).toBe(100000 - truckPrice('drover', 'restored', true));
    // Her kit came with her.
    expect(Object.values(g.sim.state.kit).some((k) => k.on === t.id && k.kind === 'strap')).toBe(true);
    // A second stands in the next place, not on her.
    g.buy('ranger');
    const [a, b] = g.mine();
    expect(Math.hypot(a.pos[0] - b.pos[0], a.pos[2] - b.pos[2])).toBeGreaterThan(CONFIG.net.spacing * 0.8);
  });

  it('a restored one runs and is as new; a rough one runs but looks her age; a wreck will not start', () => {
    for (const [cond, runs] of [[0, true], [1, true], [2, false]] as const) {
      const g = game();
      g.buy('ranger', 0, cond, 1);
      const [t] = g.mine();
      if (cond === 0) expect(t.decay).toBeUndefined();
      else expect(t.decay!.age).toBeGreaterThan(cond === 1 ? 0.35 : 0.7);
      t.master = true;
      t.stop = false;
      for (let i = 0; i < 6 * 60; i++) g.sim.step(i < 4 * 60 ? [{ playerId: 'p1', targetId: t.id, control: 'starter', value: 1 }] : [], DT);
      expect(t.engine.running, `condition ${cond}`).toBe(runs);
    }
  });

  it('sold bare, she carries nothing; equipped costs her kit more', () => {
    const g = game();
    g.buy('ranger', 0, 0, 0);
    const [t] = g.mine();
    expect(Object.values(g.sim.state.kit).some((k) => k.on === t.id)).toBe(false);
    expect(Object.values(g.sim.state.items).some((it) => it.stow === t.id)).toBe(false);
    expect(truckPrice('ranger', 'restored', true) - truckPrice('ranger', 'restored', false)).toBe(kitValue('ranger'));
    expect(kitValue('ranger')).toBeGreaterThan(kitValue('drover'));
  });

  it('will not sell what there is not the money for', () => {
    const g = game(truckPrice('scout', 'restored', true) - 1);
    g.buy('scout');
    expect(g.mine()).toHaveLength(0);
    g.buy('scout', 0, 2, 0);
    expect(g.mine()).toHaveLength(1);
  });

  it('a bought truck brought back goes to her own place', () => {
    const g = game();
    g.buy('scout');
    const [t] = g.mine();
    const home = [t.pos[0], t.pos[2]];
    t.pos = [t.pos[0] + 300, t.pos[1], t.pos[2] + 200];
    g.sim.step([{ playerId: 'p1', targetId: t.id, control: 'recover', value: 1 }], DT);
    expect(Math.hypot(t.pos[0] - home[0], t.pos[2] - home[1])).toBeLessThan(0.5);
  });
});

describe('the shelves', () => {
  it('a plank off the shelves, paid for, stowed on a bare truck: she carries it; another put back is paid back', () => {
    const g = game();
    g.buy('ranger', 0, 0, 0);
    const [t] = g.mine();
    const before = g.sim.state.rewards!.total;
    g.go('kitNew', { ref: 'plank', value: 1 });
    const p = Object.values(g.sim.state.kit).find((k) => k.holder === 'p1')!;
    expect(p.kind).toBe('plank');
    expect(g.sim.state.rewards!.total).toBe(before - CONFIG.shop.kit.plank);
    g.go('kitStow', { targetId: t.id, ref: p.id });
    expect(p.place).toBe('stowed');
    expect(p.on).toBe(t.id);
    g.go('kitNew', { ref: 'shovel', value: 1 });
    const sh = Object.values(g.sim.state.kit).find((k) => k.holder === 'p1')!;
    g.go('kitShelf', { ref: sh.id });
    expect(g.sim.state.kit[sh.id]).toBeUndefined();
    expect(g.sim.state.rewards!.total).toBe(before - CONFIG.shop.kit.plank);
  });

  it('a jerry can off the shelves, put on her load floor: she carries it; one let go anywhere else goes back on the shelves', () => {
    const g = game();
    g.buy('ranger', 0, 0, 0);
    const [t] = g.mine();
    g.go('itemNew', { ref: 'jerry', value: 1 });
    const j = Object.values(g.sim.state.items).find((it) => it.holder === 'p1')!;
    expect(j.kind).toBe('jerry');
    g.go('itemStow', { targetId: t.id, ref: j.id });
    expect(j.place).toBe('stowed');
    expect(j.stow).toBe(t.id);
    // Taken off her and let go: back on her, as her own things go.
    g.go('itemTake', { targetId: t.id, ref: j.id, value: 1 });
    g.go('itemDrop', { targetId: t.id, ref: j.id, value: 0 });
    expect(j.place).toBe('stowed');
    // Another, let go in the open: back on the shelves, paid back.
    const before = g.sim.state.rewards!.total;
    g.go('itemNew', { ref: 'water', value: 1 });
    const w = Object.values(g.sim.state.items).find((it) => it.holder === 'p1')!;
    g.go('itemDrop', { targetId: t.id, ref: w.id, value: 0 });
    expect(g.sim.state.items[w.id]).toBeUndefined();
    expect(g.sim.state.rewards!.total).toBe(before);
  });
});

describe('ordering parts', () => {
  it('a part ordered arrives lying, paid for by its weight; reconditioned costs less and looks older', () => {
    const g = game();
    const before = g.sim.state.rewards!.total;
    g.go('partOrder', { ref: 'ranger|doorR', value: 0 });
    allInStock(g.sim.state);
    g.go('partOrder', { ref: 'ranger|doorR', value: 1 });
    const [a, b] = Object.values(g.sim.state.parts);
    expect(a.where).toBe('lying');
    expect(a.look!.age).toBe(0);
    expect(b.look!.age).toBeGreaterThan(0.2);
    expect(partPrice('ranger', 'doorR', true)).toBeLessThan(partPrice('ranger', 'doorR', false));
    expect(g.sim.state.rewards!.total).toBe(before - partPrice('ranger', 'doorR', false) - partPrice('ranger', 'doorR', true));
  });
});
