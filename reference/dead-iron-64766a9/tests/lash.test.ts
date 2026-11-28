import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { homeOnDeck } from '../src/sim/deck';
import { isLashed, lashCount } from '../src/sim/lash';
import { Simulation } from '../src/sim/simulation';
import { groundHeight } from '../src/sim/terrain';
import { towPointWorld } from '../src/sim/vehicle';
import type { TruckState } from '../src/sim/world';
import { lashAll } from './helpers';

/** Wheel straps (sim/lash.ts): a Carrier with a Ranger loaded on her, as tests/deck.test.ts does. */
const DT = 1 / 60;

function loaded() {
  const sim = new Simulation(['healthy', 'healthy'], ['carrier', 'ranger']);
  sim.addPlayer('p1', 'Driver');
  const a = sim.state.trucks['truck-1'];
  const b = sim.state.trucks['truck-2'];
  const act = (control: string, value: number, extra: Partial<Intent> = {}): Intent => ({ playerId: 'p1', targetId: 'truck-1', control, value, ...extra });
  const run = (s: number, intents: Intent[] = []): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) sim.step(i === 0 ? intents : [], DT);
  };
  const place = (t: TruckState, x: number, z: number): void => {
    t.quat = [0, 0, 0, 1];
    t.pos = [x, groundHeight(x, z) + t.pos[1] - groundHeight(t.pos[0], t.pos[2]), z];
    t.vel = [0, 0, 0];
    t.angVel = [0, 0, 0];
  };
  place(a, 0, 60);
  place(b, 0, 82);
  run(1, [{ playerId: 'p1', targetId: 'truck-2', control: 'handbrake', value: 0 }, act('ramps', 1)]);
  run(4, [act('board', 1), act('master', 1), act('starter', 1)]);
  run(DT, [act('starter', 0), act('handThrottle', 0.75)]);
  const p = towPointWorld(sim.state.trucks, 'truck-2/front')!.at;
  run(DT, [act('hookTake', 1)]);
  run(DT, [act('hookAt', 1, { args: p })]);
  run(DT, [act('hookAttach', 1, { ref: 'truck-2/front' })]);
  run(DT, [act('winch', 1)]);
  for (let i = 0; i < 240 * 60 && !homeOnDeck(a, b); i++) run(DT);
  run(DT, [act('winch', 0)]);
  run(2);
  return { sim, a, b, act, run };
}

describe('wheel straps', () => {
  it('the Carrier carries six, one for each wheel of what she takes; a Ranger wants four', () => {
    const w = loaded();
    const mine = Object.values(w.sim.state.kit).filter((k) => k.kind === 'lash' && k.on === 'truck-1');
    expect(mine.length).toBe(6);
    expect(lashCount(w.b)).toBe(4);
    expect(w.b.carried?.lashed).toBe(false);
  });

  it('a truck is lashed only with a strap on every wheel; a strap comes off with a take', () => {
    const w = loaded();
    lashAll(w.sim, 'truck-1', 'truck-2');
    w.run(DT);
    expect(isLashed(w.sim.state, w.b)).toBe(true);
    expect(w.b.carried?.lashed).toBe(true);
    // One strap off a wheel: not lashed.
    const on = Object.values(w.sim.state.kit).find((k) => k.kind === 'lash' && k.place === 'rigged')!;
    w.run(DT, [{ playerId: 'p1', targetId: 'truck-1', control: 'kitTake', value: 0, ref: on.id }]);
    w.run(DT);
    expect(on.place).toBe('held');
    expect(w.b.carried?.lashed).toBe(false);
  });

  it('strapped, she cannot be paid out down the ramps; unstrapped she can', () => {
    const w = loaded();
    lashAll(w.sim, 'truck-1', 'truck-2');
    w.run(DT, [w.act('winch', -1)]);
    const s = w.b.carried!.s;
    w.run(4);
    expect(w.b.carried!.s).toBeCloseTo(s, 5);
    const on = Object.values(w.sim.state.kit).find((k) => k.kind === 'lash' && k.place === 'rigged')!;
    w.run(DT, [{ playerId: 'p1', targetId: 'truck-1', control: 'kitTake', value: 0, ref: on.id }]);
    w.run(3);
    // (Lowered on the rails, or already let go as a truck on the ramps.)
    expect(w.b.carried ? w.b.carried.s : -99).toBeLessThan(s - 0.3);
  });

  it('driven off with no straps on her wheels she is let go and slides; with them she rides', () => {
    const away = (strapped: boolean): boolean => {
      const w = loaded();
      if (strapped) lashAll(w.sim, 'truck-1', 'truck-2');
      w.run(DT, [w.act('ramps', 0)]);
      w.run(8, [w.act('handbrake', 0), w.act('handThrottle', 0), w.act('gear', 4), w.act('throttle', 1)]);
      return !!w.b.carried;
    };
    expect(away(true), 'strapped she rides').toBe(true);
    expect(away(false), 'loose she is let go').toBe(false);
  });

  it('her own handbrake holds her as the straps do: she rides, and cannot be paid out down the ramps until it is off', () => {
    const w = loaded();
    w.run(DT, [{ playerId: 'p1', targetId: 'truck-2', control: 'handbrake', value: 1 }]);
    w.run(DT, [w.act('ramps', 0)]);
    w.run(8, [w.act('handbrake', 0), w.act('handThrottle', 0), w.act('gear', 4), w.act('throttle', 1)]);
    expect(w.b.carried, 'she rides').toBeTruthy();
    expect(w.b.carried!.lashed).toBe(true);
  });

  it('with her handbrake on the winch will not let her down; off, it does', () => {
    const w = loaded();
    w.run(DT, [{ playerId: 'p1', targetId: 'truck-2', control: 'handbrake', value: 1 }]);
    w.run(3, [w.act('winch', -1)]);
    expect(w.b.carried, 'held by her handbrake').toBeTruthy();
    w.run(DT, [{ playerId: 'p1', targetId: 'truck-2', control: 'handbrake', value: 0 }]);
    w.run(20, [w.act('winch', -1)]);
    expect(w.b.carried, 'let down').toBeNull();
  });

  it('a strap on a wheel of a truck that is not on a deck will not go on', () => {
    const w = loaded();
    const piece = 'lash-1@truck-1';
    w.sim.step([{ playerId: 'p1', targetId: 'truck-1', control: 'kitTake', value: 0, ref: piece }], DT);
    // (A truck with no one carried: the lorry herself.)
    w.sim.step([{ playerId: 'p1', targetId: 'truck-1', control: 'kitLash', value: 1, ref: `${piece}|truck-1/lash0` }], DT);
    expect(w.sim.state.kit[piece].place).toBe('held');
  });
});
