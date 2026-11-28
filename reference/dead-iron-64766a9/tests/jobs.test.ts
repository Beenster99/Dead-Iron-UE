import { beforeAll, describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import type { TruckState } from '../src/sim/world';

/**
 * The recovery jobs on a made estate (world/generate.ts stage 5b): a truck bogged to her axles
 * and a truck on her side. Each has to be truly stuck, and truly recoverable with the other
 * truck's winch. The game reads its place as it loads, so this file asks for its estate first.
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_SEED = '7';
let S: typeof import('../src/sim/simulation');
let T: typeof import('../src/sim/terrain');
let V: typeof import('../src/sim/vehicle');
let W: typeof import('../src/world/region');
let HINT: typeof import('../src/sim/hints');

beforeAll(async () => {
  // (The jobs as they lie, without the classes of fault an estate deals them: run 2, P6, tests/severity.test.ts.)
  (await import('../src/config')).CONFIG.severity.estate.length = 0;
  S = await import('../src/sim/simulation');
  T = await import('../src/sim/terrain');
  V = await import('../src/sim/vehicle');
  W = await import('../src/world/region');
  HINT = await import('../src/sim/hints');
});

/** How upright she is: 1 on her wheels, 0 on her side. */
const upright = (t: TruckState): number => 1 - 2 * (t.quat[0] * t.quat[0] + t.quat[2] * t.quat[2]);

function game(kind: 'bogged' | 'rolled') {
  const sim = new S.Simulation('healthy');
  sim.addPlayer('p1', 'Recovery');
  const job = W.REGION.jobs.find((j) => j.kind === kind)!;
  const a = sim.state.trucks[S.TRUCK_ID];
  const b = sim.state.trucks[job.id];
  const run = (s: number, intents: Intent[] = []): void => {
    for (let i = 0, n = Math.round(s * 60); i < n; i++) sim.step(i === 0 ? intents : [], 1 / 60);
  };
  const mine = (control: string, value = 1, extra: Partial<Intent> = {}): Intent => ({ playerId: 'p1', targetId: a.id, control, value, ...extra });
  const hers = (control: string, value = 1): Intent => ({ playerId: 'p1', targetId: b.id, control, value });
  /** The player's truck put down at a place, as if driven there. */
  const drive = (x: number, z: number, yaw: number): void => {
    a.pos = [x, T.groundHeight(x, z) + 1.3, z];
    a.quat = [0, Math.sin(yaw / 2), 0, Math.cos(yaw / 2)];
    a.vel = [0, 0, 0];
    a.angVel = [0, 0, 0];
    run(3, [mine('handbrake', 1)]);
  };
  const hookOn = (ref: string): void => {
    const p = V.towPointWorld(sim.state.trucks, ref)!.at;
    run(1 / 60, [mine('hookTake', 1)]);
    run(1 / 60, [mine('hookAt', 1, { args: p })]);
    run(1 / 60, [mine('hookAttach', 1, { ref })]);
    expect(a.winch.hook).toBe('anchored');
  };
  return { sim, job, a, b, run, mine, hers, drive, hookOn };
}

describe('the recovery jobs', () => {
  it('bogged: she will not drive out by herself, and comes out on the other truck\'s winch', () => {
    const g = game('bogged');
    g.run(6);
    expect(T.softnessAt(g.job.x, g.job.z)).toBeGreaterThan(0.9);
    // By herself: started, low range, four-wheel drive, the diff locked, back the way she came.
    const at = [...g.b.pos];
    g.run(0.1, [g.hers('board'), g.hers('master'), g.hers('stop', 0)]);
    g.run(4, [g.hers('starter', 1)]);
    g.run(0.2, [g.hers('starter', 0), g.hers('fourWD', 1), g.hers('range', 0), g.hers('diffLock', 1), g.hers('handbrake', 0), g.hers('gear', -1)]);
    expect(g.b.engine.running).toBe(true);
    g.run(25, [g.hers('throttle', 0.7)]);
    expect(Math.hypot(g.b.pos[0] - at[0], g.b.pos[2] - at[2])).toBeLessThan(3);
    // The old mechanic knows what he is looking at.
    expect(HINT.mechanicHint(g.b, g.sim.state).notice).toMatch(/down to her axles/);
    g.run(1, [g.hers('throttle', 0), g.hers('gear', 0), g.hers('leave')]);
    // The other truck on the road behind her, its hook on her rear tow hook, its driver's foot on the brake, winding in.
    g.drive(g.job.x + Math.sin(g.job.yaw) * 23, g.job.z + Math.cos(g.job.yaw) * 23, g.job.yaw);
    g.hookOn(`${g.b.id}/rear`);
    const from = [...g.b.pos];
    const a0 = [...g.a.pos];
    g.run(4, [g.mine('board'), g.mine('master'), g.mine('starter', 1)]);
    g.run(1 / 60, [g.mine('starter', 0), g.mine('winch', 1), g.mine('handThrottle', 0.75), g.mine('brake', 1)]);
    g.run(40);
    // (Without the foot brake the winching truck is dragged toward her instead.)
    expect(Math.hypot(g.a.pos[0] - a0[0], g.a.pos[2] - a0[2])).toBeLessThan(5);
    expect(Math.hypot(g.b.pos[0] - from[0], g.b.pos[2] - from[2])).toBeGreaterThan(8);
  }, 120000);

  it('rolled: she lies on her side below the track, is pulled onto her wheels from it, then bled and started', () => {
    const g = game('rolled');
    g.run(6);
    expect(Math.abs(upright(g.b))).toBeLessThan(0.5);
    expect(Math.hypot(g.b.pos[0] - g.job.x, g.b.pos[2] - g.job.z)).toBeLessThan(3);
    expect(HINT.mechanicHint(g.b, g.sim.state).notice).toMatch(/on her side/);
    // The other truck on the track above, nose toward her; its hook on her high side.
    g.drive(g.job.x - Math.cos(g.job.yaw) * 11, g.job.z + Math.sin(g.job.yaw) * 11, g.job.yaw - Math.PI / 2);
    g.hookOn(`${g.b.id}/roofLeft`);
    g.run(4, [g.mine('board'), g.mine('master'), g.mine('starter', 1)]);
    g.run(1 / 60, [g.mine('starter', 0), g.mine('winch', 1), g.mine('handThrottle', 0.75)]);
    for (let t = 0; t < 60 && upright(g.b) < 0.95; t++) g.run(1);
    expect(upright(g.b)).toBeGreaterThan(0.95);
    expect(upright(g.a)).toBeGreaterThan(0.9); // and the one pulling is still on her own
    g.run(2, [g.mine('winch', 0), g.mine('hookDrop', 1)]);
    // She cranks but will not fire: lying over let air into her fuel line.
    g.run(0.1, [g.hers('board'), g.hers('master'), g.hers('stop', 0)]);
    g.run(5, [g.hers('starter', 1)]);
    expect(g.b.engine.running).toBe(false);
    expect(HINT.mechanicHint(g.b, g.sim.state).notice).toMatch(/air in the line/);
    g.run(0.2, [g.hers('starter', 0), g.hers('bleed', 1)]);
    for (let i = 0; i < 60 && g.b.systems.primed < 0.99; i++) g.run(0.1, [g.hers('prime')]);
    g.run(0.2, [g.hers('bleed', 0)]);
    g.run(6, [g.hers('starter', 1)]);
    expect(g.b.engine.running).toBe(true);
  }, 120000);

  it('a truck standing dead with nobody at her is left asleep, and wakes when she is touched', () => {
    const g = game('rolled');
    g.run(12);
    const at = [...g.b.pos];
    const q = [...g.b.quat];
    g.run(5);
    expect(g.b.pos).toEqual(at);
    expect(g.b.quat).toEqual(q);
    // (Boarded, she is stepped again: the master switch works.)
    g.run(1, [g.hers('board'), g.hers('master')]);
    expect(g.b.master).toBe(true);
    expect(g.b.systems.volts).toBeGreaterThan(20);
  }, 60000);
});
