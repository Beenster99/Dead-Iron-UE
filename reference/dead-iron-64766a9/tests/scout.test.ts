import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { Simulation } from '../src/sim/simulation';
import { SPECS } from '../src/sim/specs';
import { groundHeight, softnessAt } from '../src/sim/terrain';
import { designToWorld } from '../src/sim/vehicle';
import type { TruckState } from '../src/sim/world';

/** The Lochaber Scout (CONFIG.vehicles.scout): a short-wheelbase utility 4x4 on her own layout. */
const DT = 1 / 60;
const S = SPECS.scout;
const R = SPECS.ranger;

function world(kind = 'scout', x = 90, z = 100) {
  const sim = new Simulation(['healthy'], [kind]);
  sim.addPlayer('p1', 'Driver');
  const t = sim.state.trucks['truck-1'];
  t.pos = [x, groundHeight(x, z) + t.pos[1] - groundHeight(t.pos[0], t.pos[2]), z];
  const act = (control: string, value = 1): Intent => ({ playerId: 'p1', targetId: 'truck-1', control, value });
  const run = (s: number, intents: Intent[] = [], each?: (t: TruckState) => void): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) {
      sim.step(i === 0 ? intents : [], DT);
      each?.(t);
    }
  };
  const start = (): void => {
    run(3, [act('board'), act('master'), act('starter')]);
    run(1, [act('starter', 0)]);
  };
  return { sim, t, act, run, start };
}

describe('the scout', () => {
  it('is laid out to the real proportions of her kind, on her own numbers', () => {
    // A short-wheelbase utility 4x4: the real ones are 2.24 to 2.36 m in the wheelbase, 1.68 to 1.79 m wide, about 1.4 to 1.7 t.
    const wheelbase = S.axles.rear.z - S.axles.front.z;
    expect(wheelbase).toBeGreaterThan(2.2);
    expect(wheelbase).toBeLessThan(2.4);
    expect(S.axles.front.halfTrack * 2).toBeGreaterThan(1.3);
    expect(S.axles.front.halfTrack * 2).toBeLessThan(1.5);
    expect(S.wheel.radius * 2).toBeGreaterThan(0.72);
    expect(S.wheel.radius * 2).toBeLessThan(0.82);
    expect(S.mass).toBeGreaterThan(1400);
    expect(S.mass).toBeLessThan(1800);
    expect(S.engine.cylinders).toBe(4);
    // Her length over the bumper and tail, and her width over the tyres.
    expect(S.body.rub.ends[1] - S.body.rub.ends[0]).toBeGreaterThan(3.6);
    expect(S.body.rub.ends[1] - S.body.rub.ends[0]).toBeLessThan(4.0);
    expect((S.axles.front.halfTrack + S.wheel.width / 2) * 2).toBeLessThan(1.8);
    // The driver sits about a metre and a half behind the front axle, eyes about 1.6 m up.
    expect(S.driverEye[2] - S.axles.front.z).toBeGreaterThan(1.2);
    expect(S.driverEye[2] - S.axles.front.z).toBeLessThan(1.6);
    expect(S.driverEye[1]).toBeGreaterThan(1.5);
    expect(S.driverEye[1]).toBeLessThan(1.7);
    // The Ranger herself is untouched.
    expect(R.wheel.radius).toBe(0.61);
  });

  it('her bonnet is one lid: lifted, both sides of her engine are open', () => {
    const w = world();
    w.run(DT, [w.act('bonnetLid', 1)]);
    expect(w.t.bonnet).toEqual([true, true]);
    w.run(DT, [w.act('bonnetLid', 0)]);
    expect(w.t.bonnet).toEqual([false, false]);
  });

  it('stands level on her four wheels at her own height', () => {
    const w = world();
    w.run(3);
    expect(w.t.wheels.length).toBe(4);
    expect(w.t.wheels.every((x) => x.contact)).toBe(true);
    // Her wheels' feet are on the ground, and her weight is on them.
    const foot = designToWorld(w.t, [0, 0, 0]);
    expect(Math.abs(foot[1] - groundHeight(foot[0], foot[2]))).toBeLessThan(0.04);
    const load = w.t.wheels.reduce((n, x) => n + x.load, 0);
    expect(load / (S.mass * 9.81)).toBeGreaterThan(0.95);
    expect(load / (S.mass * 9.81)).toBeLessThan(1.05);
    expect(Math.hypot(...w.t.vel)).toBeLessThan(0.05);
  });

  it('starts, and is the quicker of the two: about 50 km/h through the gears in twenty seconds, ahead of the Ranger', () => {
    const run = (kind: string): number => {
      const w = world(kind, 90, 150);
      w.start();
      expect(w.t.engine.running).toBe(true);
      w.run(DT, [w.act('handbrake', 0), w.act('throttle', 1)]);
      for (const [gear, s] of [[1, 2.5], [2, 4], [3, 6], [4, 7]] as [number, number][]) w.run(s, [w.act('gear', gear)]);
      return w.t.speed * 3.6;
    };
    const scout = run('scout');
    const ranger = run('ranger');
    expect(scout).toBeGreaterThan(45);
    expect(scout).toBeLessThan(100);
    expect(ranger).toBeLessThan(scout - 3);
  });

  it('stops from 50 km/h in a car\'s distance, and stays the right way up doing it', () => {
    const w = world('scout', 90, 150);
    w.start();
    w.run(DT, [w.act('handbrake', 0), w.act('throttle', 1)]);
    for (const [gear, s] of [[1, 2.5], [2, 4], [3, 5]] as [number, number][]) w.run(s, [w.act('gear', gear)]);
    expect(w.t.speed * 3.6).toBeGreaterThan(40);
    const v = w.t.speed;
    const z0 = w.t.pos[2];
    w.run(6, [w.act('throttle', 0), w.act('brake', 1), w.act('gear', 0)]);
    expect(Math.abs(w.t.speed)).toBeLessThan(0.3);
    // (At 0.6 g she would stop in v squared over 12 m; allow her half as much again.)
    expect(z0 - w.t.pos[2]).toBeLessThan(((v * v) / 12) * 1.6 + 2);
    expect(1 - 2 * (w.t.quat[0] ** 2 + w.t.quat[2] ** 2)).toBeGreaterThan(0.98);
  });

  it('is light on soft ground: she settles into the soft section far less than the Ranger', () => {
    const sink = (kind: string): number => {
      const w = world(kind, 0, -15);
      expect(softnessAt(0, -15)).toBeGreaterThan(0.45);
      w.run(4);
      return Math.max(...w.t.wheels.map((x) => x.sink));
    };
    // (On her narrow tyres she presses the ground about two thirds as hard as the Ranger does.)
    expect(sink('scout')).toBeLessThan(sink('ranger') * 0.75);
  });
});

describe("the Scout's diff lock locks front and back (owner, 21 Nov 2026)", () => {
  /** Four-wheel drive, low range, the lock as given, first gear, turning hard for a few seconds: the front wheels' speeds. */
  function turning(kind: string, lock: boolean): { left: number; right: number; rearL: number; rearR: number } {
    const w = world(kind);
    w.start();
    w.run(0.5, [w.act('handbrake', 0), w.act('fourWD', 1), w.act('range', 0), w.act('diffLock', lock ? 1 : 0), w.act('gear', 1), w.act('steer', 1), w.act('throttle', 0.6)]);
    w.run(4);
    const [fl, fr, rl, rr] = w.t.wheels;
    return { left: fl.omega, right: fr.omega, rearL: rl.omega, rearR: rr.omega };
  }

  it('is front and back on her, rear only on the Ranger', () => {
    expect(S.diffLock.front).toBe(true);
    expect(R.diffLock.front).toBe(false);
  });

  it('open, her front wheels turn at different speeds in a turn; locked, as one, front and back', () => {
    const open = turning('scout', false);
    expect(Math.abs(open.left - open.right)).toBeGreaterThan(0.05 * Math.abs(open.left));
    const locked = turning('scout', true);
    expect(Math.abs(locked.left)).toBeGreaterThan(0.5);
    expect(Math.abs(locked.left - locked.right)).toBeLessThan(0.01 * Math.abs(locked.left));
    expect(Math.abs(locked.rearL - locked.rearR)).toBeLessThan(0.01 * Math.abs(locked.rearL));
  });

  it("the Ranger's lock still leaves her front differential open", () => {
    const r = turning('ranger', true);
    expect(Math.abs(r.left - r.right)).toBeGreaterThan(0.05 * Math.abs(r.left));
    expect(Math.abs(r.rearL - r.rearR)).toBeLessThan(0.01 * Math.abs(r.rearL));
  });
});
