import { beforeAll, describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';

/**
 * The map table (docs/REAL_PLACES_PLAN.md R3; CONFIG.mapTable): the whole real place on a table
 * in the barn, drawn on by everyone, a line measured and graded for each kind. On Saddell, the
 * real ground: the game reads its place as it loads, so this file asks for it first.
 */
(globalThis as unknown as { process: { env: Record<string, string> } }).process.env.DEAD_IRON_PLACE = 'saddell';
const DT = 1 / 60;
const tick = () => new Promise<void>((r) => setTimeout(r, 0));
const say = (playerId: string, control: string, value: number, ref?: string, args?: number[]): Intent => ({ playerId, targetId: 'truck-1', control, value, ...(ref !== undefined ? { ref } : {}), ...(args ? { args } : {}) });

let Sim: typeof import('../src/sim/simulation');
let PB: typeof import('../src/sim/planBoard');
let RM: typeof import('../src/sim/routeMeasure');
let MT: typeof import('../src/sim/mapTable');
let REGION: (typeof import('../src/world/region'))['REGION'];
let barn: typeof import('../src/world/barnPlan');
let CONFIG: (typeof import('../src/config'))['CONFIG'];
let POWERED: readonly string[];
let groundHeight: (x: number, z: number) => number;
let route: [number, number][];

beforeAll(async () => {
  Sim = await import('../src/sim/simulation');
  PB = await import('../src/sim/planBoard');
  RM = await import('../src/sim/routeMeasure');
  MT = await import('../src/sim/mapTable');
  REGION = (await import('../src/world/region')).REGION;
  barn = await import('../src/world/barnPlan');
  CONFIG = (await import('../src/config')).CONFIG;
  POWERED = (await import('../src/sim/specs')).POWERED;
  groundHeight = (await import('../src/sim/terrain')).groundHeight;
  route = (await import('../src/world/saddell.json')).default.route as [number, number][];
});

/** A list of points (world m) as a line's centimetres. */
const cm = (pts: [number, number][]): number[] => pts.flatMap(([x, z]) => [Math.round(x * 100), Math.round(z * 100)]);

describe('the map table (R3)', () => {
  it('stands in the barn from the first tick: the whole map, nobody\'s, never rolled up, never a drone photo', () => {
    const sim = new Sim.Simulation(['healthy']);
    sim.addPlayer('a', 'A');
    sim.step([], DT);
    const t = sim.state.plans![PB.TABLE_ID];
    expect(t).toMatchObject({ table: true, owner: '', rolled: false, on: null, centre: [0, 0] });
    expect(REGION.barn).toBeTruthy();
    expect(barn.insideBarn(REGION.barn!, t.at[0], t.at[2])).toBe(true);
    // (Its square takes in the whole place.)
    expect(t.span).toBeGreaterThan(Math.max(REGION.sizeX, REGION.sizeZ));
    // Nobody rolls it up; a drone shot does not go onto it.
    sim.step([say('a', 'planRoll', 0, PB.TABLE_ID), say('a', 'planShot', 1, '', [t.at[0], t.at[2], 60])], DT);
    expect(sim.state.plans![PB.TABLE_ID]).toMatchObject({ rolled: false, shot: false, photo: 1 });
    // After a new game it is there again.
    sim.reset(['healthy']);
    sim.step([], DT);
    expect(sim.state.plans![PB.TABLE_ID].table).toBe(true);
  });

  it('takes everyone\'s lines, kilometres long, its points spaced by the map', () => {
    const sim = new Sim.Simulation(['healthy']);
    sim.addPlayer('a', 'A');
    sim.addPlayer('b', 'B');
    sim.step([], DT);
    const id = PB.TABLE_ID;
    const step = PB.stepOf(sim.state.plans![id]);
    expect(step).toBeGreaterThan(CONFIG.plan.step);
    // A drives the track's line; B draws a straight way across the hill.
    const along = route.slice(0, 400);
    sim.step([say('a', 'planDraw', 0, id, [1, ...along.flat()])], DT);
    sim.step([say('b', 'planDraw', 2, id, [1, -1200, -800, -600, -300, 0, 200])], DT);
    const lines = sim.state.plans![id].lines;
    expect(lines.map((l) => l.id)).toEqual(['a#1', 'b#1']);
    // (Every point kept is at least a step from the one before: the whole of a 2 km line fits.)
    const a = lines[0].pts;
    for (let i = 2; i + 1 < a.length; i += 2) expect(Math.hypot(a[i] - a[i - 2], a[i + 1] - a[i - 1]) / 100).toBeGreaterThanOrEqual(step - 0.01);
    expect(a.length / 2).toBeLessThan(CONFIG.mapTable.most);
    const end = along[along.length - 1];
    expect(Math.hypot(a[a.length - 2] / 100 - end[0], a[a.length - 1] / 100 - end[1])).toBeLessThan(step * 2);
    // Anyone may undo their own; nobody else's.
    sim.step([say('b', 'planUndo', 0, id)], DT);
    expect(sim.state.plans![id].lines.map((l) => l.id)).toEqual(['a#1']);
  });

  it('reaches a joined player with its lines', async () => {
    const { ClientSession } = await import('../src/net/clientSession');
    const { HostSession } = await import('../src/net/hostSession');
    const { LoopbackHost } = await import('../src/net/transport');
    const sim = new Sim.Simulation(['healthy']);
    sim.addPlayer('player-1', 'Host');
    const wire = new LoopbackHost();
    const host = new HostSession(sim, wire, '12345');
    const client = new ClientSession(wire.client(), 'Mate', 1, () => 0);
    await tick();
    await tick();
    sim.step([], DT);
    sim.step([say('player-1', 'planDraw', 0, PB.TABLE_ID, [1, 0, 0, 100, 0])], DT);
    host.tick(1);
    await tick();
    expect(client.latest!.plans![PB.TABLE_ID]).toMatchObject({ table: true });
    expect(client.latest!.plans![PB.TABLE_ID].lines.map((l) => l.pts)).toEqual([[0, 0, 10000, 0]]);
    client.sendIntents([say('player-2', 'planDraw', 1, PB.TABLE_ID, [1, 50, 50, 300, 50])]);
    await tick();
    sim.step(host.takeIntents(), DT);
    host.tick(1);
    await tick();
    expect(client.latest!.plans![PB.TABLE_ID].lines.map((l) => l.id)).toEqual(['player-1#1', 'player-2#1']);
  });

  it('measures a line along the ground and grades it for every kind', () => {
    // The track's first two kilometres or so.
    const along = route.slice(0, 400);
    const m = RM.measureLine(cm(along));
    let flat = 0;
    for (let i = 1; i < along.length; i++) flat += Math.hypot(along[i][0] - along[i - 1][0], along[i][1] - along[i - 1][1]);
    // Over the ground is a little longer than over the map, never shorter.
    expect(m.length).toBeGreaterThanOrEqual(flat * 0.99);
    expect(m.length).toBeLessThan(flat * 1.08);
    expect(m.climb).toBeGreaterThan(0);
    expect(Math.abs(m.steepest)).toBeLessThan(0.6);
    // (On the made track nearly all the way.)
    expect(m.off).toBeLessThan(m.length * 0.35);
    expect(m.grades.map((g) => g.kind).sort()).toEqual([...POWERED].sort());
    for (const g of m.grades) expect(['easy', 'fair', 'hard', 'very hard', 'extreme']).toContain(g.rating);
    expect(RM.measureWords(m)).toHaveLength(3);
  });

  it('finds the steepest pitch, and a straight line over the hill is off the tracks and harder for the Ranger than the track', () => {
    // Straight up the steepest ground near the yard: from the lowest to the highest point within 300 m of the start.
    const [sx, sz] = [REGION.start.x, REGION.start.z];
    let lo: [number, number] = [sx, sz];
    let hi: [number, number] = [sx, sz];
    const H = groundHeight;
    for (let dx = -300; dx <= 300; dx += 20)
      for (let dz = -300; dz <= 300; dz += 20) {
        if (H(sx + dx, sz + dz) < H(...lo)) lo = [sx + dx, sz + dz];
        if (H(sx + dx, sz + dz) > H(...hi)) hi = [sx + dx, sz + dz];
      }
    const up = RM.measureLine(cm([lo, hi]));
    expect(up.climb).toBeGreaterThan(up.drop);
    expect(up.steepest).toBeGreaterThan(0.05);
    expect(up.off).toBeGreaterThan(up.length * 0.4);
    const track = RM.measureLine(cm(route.slice(0, 120)));
    const rank = (r: string) => ['easy', 'fair', 'hard', 'very hard', 'extreme'].indexOf(r);
    const ranger = (m: typeof up) => m.grades.find((g) => g.kind === 'ranger')!;
    expect(rank(ranger(up).rating)).toBeGreaterThanOrEqual(rank(ranger(track).rating));
    // The same line drawn backwards drops what it climbed.
    const down = RM.measureLine(cm([hi, lo]));
    expect(down.drop).toBeCloseTo(up.climb, 0);
    expect(down.steepest).toBeLessThan(0);
  });

  it('shows a rumour but not the wreck it is about until she is found', () => {
    const sim = new Sim.Simulation(['healthy', 'abandoned']);
    const t = Object.values(sim.state.trucks)[1];
    const s = sim.state;
    expect(MT.hiddenOnTable(s, t)).toBe(false);
    const rumour = { id: 'rumour-1', truck: t.id, text: 'An old army truck in the trees above the burn.', heard: 0, x: t.pos[0] + 120, z: t.pos[2] - 80, r: 300, what: 'project' as const, title: 'An old army truck', found: false };
    s.rumours = { 'rumour-1': rumour };
    expect(MT.tableRumours(s)).toHaveLength(1);
    expect(MT.hiddenOnTable(s, t)).toBe(true);
    rumour.found = true;
    expect(MT.hiddenOnTable(s, t)).toBe(false);
    expect(MT.rumourKey(s)).toBe('rumour-1+');
  });
});
