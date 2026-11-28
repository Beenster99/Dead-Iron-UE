import { beforeAll, describe, expect, it } from 'vitest';
import type { PlayerPose } from '../src/sim/world';

/**
 * Rumoured wrecks on a real place (change set 275; sim/rumours.ts): dealt from the place's own
 * pool of sites, somewhere new each game, heard of on the radio, found by going to them.
 */
(globalThis as unknown as { process: { env: Record<string, string> } }).process.env.DEAD_IRON_PLACE = 'saddell';
let Sim: typeof import('../src/sim/simulation');
let R: typeof import('../src/sim/rumours');
let REGION: (typeof import('../src/world/region'))['REGION'];
let CONFIG: (typeof import('../src/config'))['CONFIG'];
let T: typeof import('../src/sim/terrain');
let rewards: typeof import('../src/sim/rewards');

beforeAll(async () => {
  Sim = await import('../src/sim/simulation');
  R = await import('../src/sim/rumours');
  REGION = (await import('../src/world/region')).REGION;
  CONFIG = (await import('../src/config')).CONFIG;
  T = await import('../src/sim/terrain');
  rewards = await import('../src/sim/rewards');
});

const pose = (x: number, z: number): PlayerPose => ({ position: [x, 0, z], head: [x, 1.7, z, 0, 0, 0, 1], left: null, right: null });

describe('rumoured wrecks on Saddell', () => {
  it('has a pool of sites: level, off the tracks, clear of trees, away from the barn', () => {
    const sites = R.wreckSites();
    expect(sites.length).toBeGreaterThan(40);
    const B = REGION.barn!;
    for (const s of sites) {
      expect(Math.hypot(s.x - B.x, s.z - B.z)).toBeGreaterThanOrEqual(CONFIG.rumours.sites.fromBarn);
      expect(T.surfaceAt(s.x, s.z)).toBe(0);
    }
    // (Of more than one sort.)
    expect(new Set(sites.map((s) => s.setting)).size).toBeGreaterThan(1);
  });

  it('deals projects and donors, apart, and somewhere else in another game', () => {
    const a = new Sim.Simulation([], [], 12345).state;
    const b = new Sim.Simulation([], [], 999).state;
    const wa = R.wrecks(a);
    expect(wa.filter((t) => t.wreck === 'project').length).toBe(CONFIG.rumours.projects);
    expect(wa.filter((t) => t.wreck === 'donor').length).toBe(CONFIG.rumours.donors);
    for (const t of wa) for (const u of wa) if (t !== u) expect(Math.hypot(t.pos[0] - u.pos[0], t.pos[2] - u.pos[2])).toBeGreaterThanOrEqual(CONFIG.rumours.apart - 1);
    const wb = R.wrecks(b);
    expect(wb.map((t) => `${t.pos[0]},${t.pos[2]}`).join()).not.toBe(wa.map((t) => `${t.pos[0]},${t.pos[2]}`).join());
    // (A donor's engine has gone solid; a project's job is a light one.)
    for (const t of wa.filter((t) => t.wreck === 'donor')) expect(t.found!.cls).toBeGreaterThanOrEqual(3);
    for (const t of wa.filter((t) => t.wreck === 'project')) expect(t.found!.cls).toBeLessThanOrEqual(2);
    // (Nothing in the tests' worlds made without a game's number.)
    expect(R.wrecks(new Sim.Simulation().state).length).toBe(0);
  });

  it('the radio is heard only at the barn or in a cab, one tip at a time, and its wedge holds her', () => {
    const sim = new Sim.Simulation([], [], 4242);
    sim.addPlayer('p1', 'Scout');
    const s = sim.state;
    const listen = (): void => {
      sim.step([{ playerId: 'p1', targetId: 'radio', control: 'listen', value: 1 }], 1 / 60);
    };
    // Far from the barn, on foot: nothing.
    s.players.p1.pose = pose(-1200, 1200);
    listen();
    expect(Object.keys(s.rumours ?? {}).length).toBe(0);
    // In the barn: a tip; then another; then no more until one is found.
    const B = REGION.barn!;
    s.players.p1.pose = pose(B.x, B.z);
    listen();
    listen();
    listen();
    const tips = Object.values(s.rumours!);
    expect(tips.length).toBe(CONFIG.rumours.open);
    for (const tip of tips) {
      const t = s.trucks[tip.truck];
      const dx = t.pos[0] - B.x;
      const dz = t.pos[2] - B.z;
      const deg = ((Math.atan2(dx, -dz) * 180) / Math.PI + 360) % 360;
      const [lo, hi] = tip.sector!.bearing;
      const inside = ((deg - lo + 720) % 360) <= ((hi - lo + 720) % 360);
      expect(inside).toBe(true);
      const d = Math.hypot(dx, dz);
      expect(d).toBeGreaterThanOrEqual(tip.sector!.dist[0]);
      expect(d).toBeLessThanOrEqual(tip.sector!.dist[1]);
      expect(tip.text).toMatch(/of the barn/);
      expect(R.unseen(s, t)).toBe(true);
    }
    // Walk to the first: she is found, paid for, and one of the trucks to bring home.
    const first = s.trucks[tips[0].truck];
    s.players.p1.pose = pose(first.pos[0] + 10, first.pos[2]);
    for (let i = 0; i < 40; i++) sim.step([], 1 / 60);
    expect(tips[0].found).toBe(true);
    expect(R.unseen(s, first)).toBe(false);
    expect(s.rewards?.got).toContain(`foundWreck:${first.id}`);
    expect(rewards.outTrucks(s)).toContain(first);
    // Back at the barn the radio has another.
    s.players.p1.pose = pose(B.x, B.z);
    listen();
    expect(Object.keys(s.rumours!).length).toBe(CONFIG.rumours.open + 1);
  });

  it('a wreck come upon with no tip is put down as found', () => {
    const sim = new Sim.Simulation([], [], 777);
    sim.addPlayer('p1', 'Walker');
    const t = R.wrecks(sim.state)[0];
    sim.state.players.p1.pose = pose(t.pos[0], t.pos[2] + 8);
    for (let i = 0; i < 40; i++) sim.step([], 1 / 60);
    const r = R.rumourOf(sim.state, t.id)!;
    expect(r.found && r.chance).toBe(true);
  });

  it('a wreck stands where she was dealt (she does not slide off her site)', () => {
    const sim = new Sim.Simulation([], [], 31337);
    const at = R.wrecks(sim.state).map((t) => [t.pos[0], t.pos[2]]);
    for (let i = 0; i < 60 * 8; i++) sim.step([], 1 / 60);
    R.wrecks(sim.state).forEach((t, i) => expect(Math.hypot(t.pos[0] - at[i][0], t.pos[2] - at[i][1])).toBeLessThan(1.5));
  });
});
