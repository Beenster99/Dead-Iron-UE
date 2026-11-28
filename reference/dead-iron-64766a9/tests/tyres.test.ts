import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { mechanicHint } from '../src/sim/hints';
import { Simulation } from '../src/sim/simulation';

/** A wreck's tyres and brakes (plan step D3): down on pressure, rusted on, and what puts them right. On the proving ground's hard standing. */
function world() {
  const sim = new Simulation('healthy');
  sim.addPlayer('p1', 'One');
  const t = sim.state.trucks['truck-1'];
  const act = (control: string, value = 1, extra: Partial<Intent> = {}): Intent => ({ playerId: 'p1', targetId: t.id, control, value, ...extra });
  const run = (s: number, intents: Intent[] = []): void => {
    for (let i = 0, n = Math.round(s * 60); i < n; i++) sim.step(i === 0 ? intents : [], 1 / 60);
  };
  const start = (): void => {
    run(4, [act('board'), act('master'), act('starter')]);
    run(0.1, [act('starter', 0), act('handbrake', 0)]);
  };
  /** How far she gets in eight seconds of full throttle in first. */
  const sprint = (): number => {
    const at = [...t.pos];
    run(8, [act('gear', 1), act('throttle', 1)]);
    return Math.hypot(t.pos[0] - at[0], t.pos[2] - at[2]);
  };
  return { sim, t, act, run, start, sprint };
}

describe('tyres and brakes', () => {
  it('a flat tyre: she sits down on that corner, the old mechanic says which, and she rolls harder', () => {
    const sound = world();
    sound.run(3);
    const level = sound.t.pos[1];
    const w = world();
    w.t.wheels[0].pressure = 0.06;
    w.run(3);
    expect(w.t.pos[1]).toBeLessThan(level - 0.015);
    // (Down at her front left: rolled to her left, x is her right.)
    expect(mechanicHint(w.t, w.sim.state).notice).toMatch(/front left tyre/);
    // Coasting from the same speed in neutral, the flat one stops shorter.
    const coast = (g: ReturnType<typeof world>): number => {
      g.start();
      g.run(6, [g.act('gear', 2), g.act('throttle', 1)]);
      const at = [...g.t.pos];
      g.run(12, [g.act('throttle', 0), g.act('gear', 0)]);
      return Math.hypot(g.t.pos[0] - at[0], g.t.pos[2] - at[2]);
    };
    const a = world();
    const b = world();
    for (const x of b.t.wheels) x.pressure = 0.06;
    expect(coast(b)).toBeLessThan(coast(a) * 0.7);
  });

  it('the foot pump puts a tyre right, in the hand of whoever holds it', () => {
    const w = world();
    w.t.wheels[2].pressure = 0.06;
    // Without the pump in your hand: nothing.
    w.run(0.1, [w.act('inflate', 0.3, { args: [2] })]);
    expect(w.t.wheels[2].pressure).toBe(0.06);
    w.run(0.1, [w.act('itemTake', 1, { ref: 'pump' })]);
    for (let i = 0; i < 20; i++) w.run(0.1, [w.act('inflate', 0.07, { args: [2] })]);
    expect(w.t.wheels[2].pressure).toBe(1);
    expect(mechanicHint(w.t, w.sim.state).notice).not.toMatch(/tyre/);
  });

  it('a rear brake rusted on holds her back, and wears free as she is driven', () => {
    const free = world();
    free.start();
    free.run(0.3, [free.act('gear', 1), free.act('throttle', 1)]);
    const clear = free.sprint();
    const w = world();
    w.t.wheels[2].seized = 1;
    w.t.wheels[3].seized = 1;
    w.start();
    w.run(0.3, [w.act('gear', 1), w.act('throttle', 1)]);
    expect(mechanicHint(w.t, w.sim.state).notice).toMatch(/brake has rusted on/);
    const dragged = w.sprint();
    // (They wear free in a few lengths, so over this sprint she is only a little behind.)
    expect(dragged).toBeLessThan(clear - 0.3);
    expect(dragged).toBeGreaterThan(1);
    // Keep at it: they wear free.
    w.run(30);
    expect(w.t.wheels[2].seized).toBe(0);
    expect(w.t.wheels[3].seized).toBe(0);
  });
});
