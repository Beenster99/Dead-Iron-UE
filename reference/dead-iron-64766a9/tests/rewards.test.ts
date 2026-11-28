import { beforeAll, describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';

/**
 * Pay for the work (sim/rewards.ts) on a made estate: getting her running, the marker posts and
 * the far gate on the road up, a lost truck brought home, a dry hinge oiled. Each once a game.
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_SEED = '12345';
let S: typeof import('../src/sim/simulation');
let RW: typeof import('../src/sim/rewards');
let W: typeof import('../src/world/region');
let C: typeof import('../src/config');
let D: typeof import('../src/sim/decay');
let T: typeof import('../src/sim/terrain');

beforeAll(async () => {
  S = await import('../src/sim/simulation');
  RW = await import('../src/sim/rewards');
  W = await import('../src/world/region');
  C = await import('../src/config');
  D = await import('../src/sim/decay');
  T = await import('../src/sim/terrain');
});

function game() {
  const sim = new S.Simulation('healthy');
  sim.addPlayer('p1', 'Tester');
  const t = sim.state.trucks[S.TRUCK_ID];
  const run = (s: number, intents: Intent[] = []): void => {
    for (let i = 0, n = Math.round(s * 60); i < n; i++) sim.step(i === 0 ? intents : [], 1 / 60);
  };
  const mine = (control: string, value = 1, extra: Partial<Intent> = {}): Intent => ({ playerId: 'p1', targetId: t.id, control, value, ...extra });
  const paid = () => sim.state.rewards!.got;
  return { sim, t, run, mine, paid };
}

describe('pay for the work', () => {
  it('there are marker posts up the road, in order, between the gates', () => {
    expect(RW.MARKERS.length).toBeGreaterThan(1);
    RW.MARKERS.forEach((m, i) => expect(m.n).toBe(i + 1));
  });

  it('getting her running is paid once', () => {
    const g = game();
    g.run(1, [g.mine('board'), g.mine('master', 1)]);
    expect(g.paid()).not.toContain(`runs:${S.TRUCK_ID}`);
    g.run(3, [g.mine('starter', 1)]);
    g.run(1, [g.mine('starter', 0)]);
    expect(g.t.engine.running).toBe(true);
    expect(g.paid()).toContain(`runs:${S.TRUCK_ID}`);
    expect(g.sim.state.rewards!.total).toBe(C.CONFIG.rewards.runs);
    g.run(2);
    expect(g.sim.state.rewards!.log.filter((r) => r.id === `runs:${S.TRUCK_ID}`).length).toBe(1);
  });

  it('a marker post and the far gate are paid when a truck being driven reaches them, not when she stands there empty', () => {
    const g = game();
    const m = RW.MARKERS[0];
    g.t.pos = [m.x, T.groundHeight(m.x, m.z) + 1.2, m.z];
    g.run(0.5);
    expect(g.paid()).not.toContain('marker:1');
    g.run(0.5, [g.mine('board')]);
    expect(g.paid()).toContain('marker:1');
    expect(g.paid()).not.toContain('marker:2');
    const F = W.REGION.finish;
    g.t.pos = [F.x, T.groundHeight(F.x, F.z) + 1.2, F.z];
    g.run(0.5);
    expect(g.paid()).toContain('farGate');
  });

  it('a truck in trouble brought home is paid; a dry hinge oiled is paid, a quiet one is not', () => {
    const g = game();
    const lost = g.sim.state.trucks[RW.LOST];
    expect(lost).toBeTruthy();
    lost.pos = [W.REGION.start.x + 6, T.groundHeight(W.REGION.start.x + 6, W.REGION.start.z) + 1.4, W.REGION.start.z];
    lost.vel = [0, 0, 0];
    lost.angVel = [0, 0, 0];
    lost.quat = [0, 0, 0, 1];
    lost.engine.running = false;
    g.run(3);
    expect(g.paid()).toContain(`home:${RW.LOST}`);
    g.t.decay = D.dealDecay(3, [1, 1]);
    g.t.hinges = undefined;
    g.run(0.1);
    const before = g.sim.state.rewards!.total;
    g.run(0.1, [g.mine('oilHinge', 1, { ref: 'doorL' })]);
    expect(g.sim.state.rewards!.total).toBe(before + C.CONFIG.rewards.oil);
    g.run(0.1, [g.mine('oilHinge', 1, { ref: 'doorL' })]);
    expect(g.sim.state.rewards!.total).toBe(before + C.CONFIG.rewards.oil);
  });

  it('a new game starts with nothing paid', () => {
    const g = game();
    S.Simulation.prototype.reset.call(g.sim, 'healthy');
    expect(g.sim.state.rewards).toEqual(RW.newRewards());
  });
});
