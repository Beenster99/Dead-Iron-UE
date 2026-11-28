import { beforeAll, describe, expect, it } from 'vitest';
import type { TruckState } from '../src/sim/world';

/**
 * HOW BAD A WRECK IS (run 2, P6; sim/severity.ts): every fault's class of job, a truck's class
 * from what is wrong with her now, an estate's trucks in trouble dealt different classes from its
 * seed, and the scout's report (and its fee when she is home). On a made estate, so this file
 * asks for one before anything is loaded.
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_SEED = '7';
let SV: typeof import('../src/sim/severity');
let F: typeof import('../src/sim/faults');
let S: typeof import('../src/sim/simulation');
let V: typeof import('../src/sim/vehicle');
let SP: typeof import('../src/sim/specs');
let G: typeof import('../src/world/generate');
let R: typeof import('../src/world/region');
let C: typeof import('../src/config');
let T: typeof import('../src/sim/terrain');

beforeAll(async () => {
  SV = await import('../src/sim/severity');
  F = await import('../src/sim/faults');
  S = await import('../src/sim/simulation');
  V = await import('../src/sim/vehicle');
  SP = await import('../src/sim/specs');
  G = await import('../src/world/generate');
  R = await import('../src/world/region');
  C = await import('../src/config');
  T = await import('../src/sim/terrain');
});

describe('classes of job', () => {
  it('every fault says what putting it right takes, and every class has faults', () => {
    for (const f of F.FAULTS) expect([1, 2, 3, 4], f.id).toContain(f.needs);
    for (const cls of [1, 2, 3, 4]) expect(F.FAULTS.some((f) => f.needs === cls), `class ${cls}`).toBe(true);
    expect(C.CONFIG.severity.classes.length).toBe(4);
  });

  it('a truck is the worst of what is wrong with her now', () => {
    const t = (c: Parameters<typeof V.newTruck>[4]): TruckState => V.newTruck('t', 0, 0, 0, c, 0, undefined, 'ranger');
    expect(SV.severityOf(t('healthy'))).toBe(0);
    expect(SV.severityOf(t('batteries'))).toBe(1);
    expect(SV.severityOf(t('abandoned'))).toBe(1);
    expect(SV.severityOf(t('starter'))).toBe(2);
    expect(SV.severityOf(t('broken'))).toBe(2);
    expect(SV.severityOf(t('seized'))).toBe(3);
    expect(SV.severityOf(t('stripped'))).toBe(4);
    // A part missing from a slot: a carried part; a major one, a crane job.
    const a = t('healthy');
    a.gone.push('radiator');
    expect(SV.severityOf(a)).toBe(2);
    a.gone.push('engine');
    expect(SV.severityOf(a)).toBe(3);
    // Put right, she is less.
    const b = t('starter');
    b.fit!.starter.faults = {};
    expect(SV.severityOf(b)).toBe(0);
  });

  it('any kind can be dealt any class, exactly', () => {
    for (const kind of SP.POWERED)
      for (const cls of [1, 2, 3, 4] as const) {
        const t = V.newTruck('t', 0, 0, 0, 'healthy', 0, undefined, kind);
        SV.dealClass(t, cls, 1234 + cls);
        expect(SV.severityOf(t), `${kind} ${cls}`).toBe(cls);
        expect(t.found?.cls).toBe(cls);
      }
  });
});

describe('the mechanic and a stripped gearbox', () => {
  it('says her teeth are stripped once she runs, and how to get her home', async () => {
    const H = await import('../src/sim/hints');
    const sim = new S.Simulation('stripped');
    const t = sim.state.trucks[S.TRUCK_ID];
    t.engine.running = true;
    t.engine.rpm = 700;
    const h = H.mechanicHint(t, sim.state);
    expect(h.notice).toMatch(/stripped/);
    expect(h.todo).toMatch(/tow/);
  });
});

describe("an estate's trucks in trouble", () => {
  const SEEDS = [1, 7, 12345, 40404, 99999, 2024];
  it('are dealt different classes, the same for the same seed, and every class turns up', () => {
    const seen = new Set<number>();
    for (const seed of SEEDS) {
      const region = G.generate(seed).region;
      const make = () => {
        const out: TruckState[] = [];
        if (region.lost) out.push(V.newTruck('truck-lost', region.lost.x, region.lost.z, region.lost.yaw, 'abandoned', 0, undefined, 'ranger'));
        // (Not the wrecks with a story, W5: dealt apart, after these.)
        for (const j of region.jobs.filter((q) => q.kind !== 'depot' && q.kind !== 'fell')) out.push(V.newTruck(j.id, j.x, j.z, j.yaw, j.kind === 'rolled' ? 'rolled' : 'stuck', j.roll, undefined, 'ranger'));
        SV.dealJobs(out);
        return out;
      };
      const trucks = make();
      const classes = trucks.map((t) => t.found!.cls);
      expect(new Set(classes).size, `seed ${seed}: ${classes}`).toBe(trucks.length);
      for (const t of trucks) expect(SV.severityOf(t)).toBe(t.found!.cls);
      expect(make().map((t) => t.found!.cls), 'the same seed, the same jobs').toEqual(classes);
      classes.forEach((c) => seen.add(c));
    }
    expect([...seen].sort()).toEqual([1, 2, 3, 4]);
    // (Six estates made: slow on a small machine.)
  }, 120000);

  it('in a game: each found where she lies, with her class', () => {
    const sim = new S.Simulation('healthy');
    const out = [S.LOST_ID, ...R.REGION.jobs.map((j) => j.id)].map((id) => sim.state.trucks[id]).filter(Boolean);
    // (The three trucks, and the tank: run 4, H2; and the wrecks with a story, W5. The three are dealt different classes; the others apart.)
    expect(out.length).toBe(4 + R.REGION.jobs.filter((j) => j.kind === 'depot' || j.kind === 'fell').length);
    for (const t of out) {
      expect(t.found).toBeDefined();
      expect(t.found!.cls).toBeGreaterThanOrEqual(1);
    }
    expect(new Set(out.filter((t) => t.spec !== 'thane').map((t) => t.found!.cls)).size).toBe(3);
  });
});

describe("the scout's report", () => {
  it('is taken while she lies where she was found, stands once she is moved, and pays when she is home if it was right', () => {
    const sim = new S.Simulation('healthy');
    sim.addPlayer('p1', 'Scout');
    const t = sim.state.trucks[S.LOST_ID];
    const send = (cls: number): void => sim.step([{ playerId: 'p1', targetId: t.id, control: 'report', value: cls, ref: t.id }], 1 / 60);
    const wrong = (t.found!.cls % 4) + 1;
    send(wrong);
    expect(sim.state.reports?.[t.id]).toBe(wrong);
    send(t.found!.cls);
    expect(sim.state.reports?.[t.id]).toBe(t.found!.cls);
    // Moved off (as a tow would), the report stands.
    const home = R.REGION.start;
    t.pos = [home.x + 3, T.groundHeight(home.x + 3, home.z + 3) + 1.3, home.z + 3];
    send(wrong);
    expect(sim.state.reports?.[t.id], 'locked once she is moved').toBe(t.found!.cls);
    // Home: stood in the yard, stopped.
    t.pos = [home.x + 3, T.groundHeight(home.x + 3, home.z + 3) + 1.3, home.z + 3];
    t.quat = [0, 0, 0, 1];
    t.vel = [0, 0, 0];
    t.angVel = [0, 0, 0];
    for (let i = 0; i < 240; i++) sim.step([], 1 / 60);
    expect(sim.state.rewards?.got).toContain(`home:${t.id}`);
    expect(sim.state.rewards?.got).toContain(`scouted:${t.id}`);
  });

  it('pays nothing for a wrong one', () => {
    const sim = new S.Simulation('healthy');
    sim.addPlayer('p1', 'Scout');
    const t = sim.state.trucks[S.LOST_ID];
    sim.step([{ playerId: 'p1', targetId: t.id, control: 'report', value: (t.found!.cls % 4) + 1, ref: t.id }], 1 / 60);
    const home = R.REGION.start;
    t.pos = [home.x + 3, T.groundHeight(home.x + 3, home.z + 3) + 1.3, home.z + 3];
    t.quat = [0, 0, 0, 1];
    t.vel = [0, 0, 0];
    for (let i = 0; i < 240; i++) sim.step([], 1 / 60);
    expect(sim.state.rewards?.got).toContain(`home:${t.id}`);
    expect(sim.state.rewards?.got).not.toContain(`scouted:${t.id}`);
  });
});
