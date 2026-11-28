import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Intent } from '../src/core/intents';
import { gearTopSpeed } from '../src/sim/engine';
import { Simulation } from '../src/sim/simulation';
import { DEFAULT_SPEC, SPECS, specOf, type VehicleSpec } from '../src/sim/specs';
import { groundHeight } from '../src/sim/terrain';
import { designToWorld, kitOf, newTruck, wheelMountsDesign } from '../src/sim/vehicle';

/**
 * Which vehicle? (sim/specs.ts.) A second kind of vehicle, made up here for the test and
 * never seen in the game, stands and drives beside the Ranger in one world: each by her own
 * numbers. On the proving ground's hard standing (round x = 0, z = 70).
 */
const heavy: VehicleSpec = structuredClone(SPECS.ranger);
Object.assign(heavy, { id: 'test-heavy', name: 'Test heavy', mass: 12500, com: [0, 1.3, -0.1] });
heavy.axles.front.z = -2.5;
heavy.axles.rear.z = 2.7;
heavy.wheel.radius = 0.64;
heavy.suspension.front.stiffness *= 1.8;
heavy.suspension.rear.stiffness *= 1.8;
heavy.gearbox.axle *= 1.5;
SPECS[heavy.id] = heavy;

function world() {
  const sim = new Simulation('healthy');
  sim.addPlayer('p1', 'One');
  sim.addPlayer('p2', 'Two');
  const a = sim.state.trucks['truck-1'];
  Object.assign(a, { pos: [-6, a.pos[1], 70] });
  const b = (sim.state.trucks['big'] = newTruck('big', 6, 70, 0, 'healthy', 0, undefined, heavy.id));
  const run = (s: number, intents: Intent[] = []): void => {
    for (let i = 0, n = Math.round(s * 60); i < n; i++) sim.step(i === 0 ? intents : [], 1 / 60);
  };
  return { sim, a, b, run };
}

describe('which vehicle?', () => {
  it('a truck is the Ranger unless told otherwise, and an unknown kind is an error', () => {
    const w = world();
    expect(w.a.spec).toBe(DEFAULT_SPEC);
    expect(specOf(w.a)).toBe(SPECS.ranger);
    expect(specOf(w.b)).toBe(heavy);
    expect(() => specOf({ spec: 'no-such' })).toThrow();
  });

  it('each stands by her own weight, wheelbase and wheels: level, her axles one wheel radius up', () => {
    const w = world();
    w.run(4);
    for (const t of [w.a, w.b]) {
      const T = specOf(t);
      const K = kitOf(T);
      // Her weight is on her four wheels.
      expect(t.wheels.reduce((n, x) => n + x.load, 0)).toBeCloseTo(T.mass * 9.81, -3);
      // The ground point under her design origin is on the ground; each wheel's hub one radius above it.
      const origin = designToWorld(t, [0, 0, 0]);
      expect(origin[1]).toBeCloseTo(groundHeight(origin[0], origin[2]), 1);
      wheelMountsDesign(T).forEach((m, i) => {
        const hub = designToWorld(t, [m[0], m[1] - t.wheels[i].length, m[2]]);
        expect(hub[1] - groundHeight(hub[0], hub[2])).toBeCloseTo(T.wheel.radius, 1);
      });
      expect(K.WHEELBASE).toBeCloseTo(T.axles.rear.z - T.axles.front.z, 6);
    }
    // And they are not the same vehicle.
    expect(kitOf(heavy).WHEELBASE).toBeGreaterThan(kitOf(SPECS.ranger).WHEELBASE + 1);
    expect(w.b.pos[1] - groundHeight(6, 70)).toBeGreaterThan(w.a.pos[1] - groundHeight(-6, 70) + 0.1);
  });

  it('each drives by her own gearing: side by side in first, the lower-geared one is left behind', () => {
    const w = world();
    expect(gearTopSpeed(heavy, 1, 1)).toBeLessThan(gearTopSpeed(SPECS.ranger, 1, 1) * 0.8);
    const go = (id: string, player: string): Intent[] => ['board', 'master', 'starter'].map((control) => ({ playerId: player, targetId: id, control, value: 1 }));
    w.run(4, [...go(w.a.id, 'p1'), ...go(w.b.id, 'p2')]);
    expect(w.a.engine.running && w.b.engine.running).toBe(true);
    const drive = (id: string, player: string): Intent[] => [
      { playerId: player, targetId: id, control: 'starter', value: 0 },
      { playerId: player, targetId: id, control: 'handbrake', value: 0 },
      { playerId: player, targetId: id, control: 'gear', value: 1 },
      { playerId: player, targetId: id, control: 'throttle', value: 1 },
    ];
    const za = w.a.pos[2];
    const zb = w.b.pos[2];
    w.run(8, [...drive(w.a.id, 'p1'), ...drive(w.b.id, 'p2')]);
    const wentA = za - w.a.pos[2];
    const wentB = zb - w.b.pos[2];
    expect(wentA).toBeGreaterThan(8);
    expect(wentB).toBeGreaterThan(4);
    expect(wentB).toBeLessThan(wentA * 0.85);
    // Each near her own top speed in first.
    expect(Math.abs(w.a.speed)).toBeCloseTo(gearTopSpeed(SPECS.ranger, 1, 1), 0);
    expect(Math.abs(w.b.speed)).toBeCloseTo(gearTopSpeed(heavy, 1, 1), 0);
  });

  it("the Ranger's numbers are still the ones in the settings (so a biome's changes reach her)", () => {
    expect(SPECS.ranger).toBe(CONFIG.truck as unknown as VehicleSpec);
  });

  it('the Surveyor: six wheels, her weight on them, all six driven, slower and stronger than the Ranger', () => {
    const S = SPECS.surveyor;
    expect(S.name).toBe('Carrick Surveyor');
    const sim = new Simulation('healthy', ['surveyor']);
    sim.addPlayer('p1', 'One');
    const t = sim.state.trucks['truck-1'];
    const run = (s: number, intents: Intent[] = []): void => {
      for (let i = 0, n = Math.round(s * 60); i < n; i++) sim.step(i === 0 ? intents : [], 1 / 60);
    };
    const act = (control: string, value = 1): Intent => ({ playerId: 'p1', targetId: t.id, control, value });
    expect(t.spec).toBe('surveyor');
    expect(t.wheels).toHaveLength(6);
    run(4);
    // Level on six wheels, each carrying its share: the four of the bogie alike, the front pair more.
    expect(t.wheels.every((w) => w.contact)).toBe(true);
    expect(t.wheels.reduce((n, w) => n + w.load, 0)).toBeCloseTo(S.mass * 9.81, -3);
    expect(t.wheels[2].load).toBeCloseTo(t.wheels[4].load, -3);
    expect(t.wheels[0].load).toBeGreaterThan(t.wheels[2].load * 1.3);
    const up = 1 - 2 * (t.quat[0] * t.quat[0] + t.quat[2] * t.quat[2]);
    expect(up).toBeGreaterThan(0.999);
    // She starts and drives: in first, every rear wheel turns at the same speed (the bogie is geared together), near her top speed in that gear.
    run(4, [act('board'), act('master'), act('starter')]);
    expect(t.engine.running).toBe(true);
    const z0 = t.pos[2];
    run(10, [act('starter', 0), act('handbrake', 0), act('gear', 1), act('throttle', 1)]);
    expect(z0 - t.pos[2]).toBeGreaterThan(8);
    expect(Math.abs(t.speed)).toBeCloseTo(gearTopSpeed(S, 1, 1), 0);
    for (const i of [3, 4, 5]) expect(t.wheels[i].omega).toBeCloseTo(t.wheels[2].omega, 1);
    // Geared lower than the Ranger, with nearly twice her winch.
    // (In each one's top gear.)
    const top = (T: typeof S) => gearTopSpeed(T, T.gearbox.gears.length - 2, 1);
    expect(top(S) * 3.6).toBeGreaterThan(40);
    expect(top(S)).toBeLessThan(top(SPECS.ranger) * 0.85);
    expect(S.winch.pull).toBeGreaterThan(SPECS.ranger.winch.pull * 1.8);
    // And she turns: half a minute on full lock brings her round.
    const heading = (): number => Math.atan2(2 * (t.quat[3] * t.quat[1] + t.quat[0] * t.quat[2]), 1 - 2 * (t.quat[1] * t.quat[1] + t.quat[0] * t.quat[0]));
    const h0 = heading();
    run(6, [act('steer', 1), act('throttle', 0.5)]);
    expect(Math.abs(heading() - h0)).toBeGreaterThan(0.5);
  });
});
