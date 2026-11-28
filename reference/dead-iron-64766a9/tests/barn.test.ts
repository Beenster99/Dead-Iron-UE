import { beforeAll, describe, expect, it } from 'vitest';

/**
 * The barn on a made estate (world/barnPlan.ts, sim/shop.ts): the home base the game starts in.
 * The game reads its place as it loads, so this file asks for a made estate by its seed first.
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_SEED = '2026';
let W: typeof import('../src/world/region');
let P: typeof import('../src/world/barnPlan');
let T: typeof import('../src/sim/terrain');
let Sim: typeof import('../src/sim/simulation').Simulation;
let C: typeof import('../src/config').CONFIG;

beforeAll(async () => {
  W = await import('../src/world/region');
  P = await import('../src/world/barnPlan');
  T = await import('../src/sim/terrain');
  Sim = (await import('../src/sim/simulation')).Simulation;
  C = (await import('../src/config')).CONFIG;
});

describe('an engine ordered from the board (run 2, P7)', () => {
  it('arrives out in front of the barn, standing, where a crane hook can find its eye; a starter on the pallets inside', async () => {
    const shop = await import('../src/sim/shop');
    const H = await import('../src/sim/hoist');
    const sim = new Sim([]);
    sim.state.rewards!.total = 100000;
    const b = W.REGION.barn!;
    const e = shop.orderPart(sim.state, 'ranger', 'engine', false)!;
    const s = shop.orderPart(sim.state, 'ranger', 'starter', false)!;
    const engine = sim.state.parts[e];
    expect(P.insideBarn(b, engine.at[0], engine.at[1])).toBe(false);
    expect(P.insideBarn(b, sim.state.parts[s].at[0], sim.state.parts[s].at[1])).toBe(true);
    expect(H.partEyes(sim.state).some((p) => p.id === `part:${e}`)).toBe(true);
  });
});

describe('the barn', () => {
  it('stands on level, firm ground off the road, with no shed beside it, and the bench inside', () => {
    const b = W.REGION.barn!;
    expect(b).toBeTruthy();
    expect(W.REGION.shed).toBeNull();
    const B = C.made.barn;
    const h0 = T.groundHeight(b.x, b.z);
    for (const [lx, lz] of [[-B.width / 2 + 0.3, -B.depth / 2 + 0.3], [B.width / 2 - 0.3, B.depth / 2 - 0.3], [0, B.depth / 2 - 0.3], [-B.width / 2 + 0.3, B.depth / 2 - 0.3]]) {
      const [x, z] = P.toWorld(b, lx, lz);
      expect(Math.abs(T.groundHeight(x, z) - h0), `floor at ${lx}, ${lz}`).toBeLessThan(0.05);
      expect(T.softnessAt(x, z)).toBeLessThan(0.1);
    }
    expect(P.insideBarn(b, W.REGION.bench.x, W.REGION.bench.z)).toBe(true);
    // Its walls are solid; its open front is not.
    const [bx, bz] = P.toWorld(b, 0, B.depth / 2);
    expect(T.obstaclesNear(bx, bz, 1).length).toBeGreaterThan(0);
    const [fx, fz] = P.toWorld(b, 0, -B.depth / 2);
    expect(T.obstaclesNear(fx, fz, 1.5).length).toBe(0);
  });

  it('a game starts with none of your own trucks; one bought stands in its first bay, nose out to the road, inside it', () => {
    const sim = new Sim([]);
    sim.addPlayer('p1', 'Tester');
    sim.state.rewards!.total = 50000;
    expect(Object.keys(sim.state.trucks).filter((id) => /^truck-\d+$/.test(id))).toHaveLength(0);
    for (const kind of ['carrier', 'scout']) sim.step([{ playerId: 'p1', targetId: '', control: 'buy', value: 1, ref: kind, args: [0, 0, 1] }], 1 / 60);
    const b = W.REGION.barn!;
    const [carrier, scout] = ['truck-1', 'truck-2'].map((id) => sim.state.trucks[id]);
    for (const t of [carrier, scout]) expect(P.insideBarn(b, t.pos[0], t.pos[2])).toBe(true);
    const bay0 = P.bayAt(b, 0);
    expect(Math.hypot(carrier.pos[0] - bay0.x, carrier.pos[2] - bay0.z)).toBeLessThan(0.3);
    // The Carrier, the longest, fits: her tail short of the back wall.
    const tail = [carrier.pos[0] + Math.sin(b.yaw) * 7.3, carrier.pos[2] + Math.cos(b.yaw) * 7.3];
    expect(P.insideBarn(b, tail[0], tail[1], -0.5)).toBe(true);
    // Settled, she stands where she was put, on her wheels.
    for (let i = 0; i < 120; i++) sim.step([], 1 / 60);
    expect(Math.hypot(carrier.pos[0] - bay0.x, carrier.pos[2] - bay0.z)).toBeLessThan(0.3);
  });
});

describe('a barn on every estate', () => {
  it('finds room for one even where the yard has none beside it (estates that had no barn, so no shop)', async () => {
    const { generate } = await import('../src/world/generate');
    // (Each had none before change set 108: the road beside the yard was all burn, track or buildings.)
    for (const seed of [7442, 14734, 42120, 179971]) {
      const r = generate(seed).region;
      expect(r.barn, `estate ${seed}`).toBeTruthy();
      expect(r.shed, `estate ${seed}: no shed with a barn`).toBeNull();
      // Within reach of the yard's start.
      expect(Math.hypot(r.barn!.x - r.start.x, r.barn!.z - r.start.z), `estate ${seed}`).toBeLessThan(120);
    }
  });
});

describe('the barn\'s engine crane (change set 243)', () => {
  it('stands in the barn from the start, by the work stands, clear of the bays; not one of your trucks nor a job; not sold', async () => {
    const shop = await import('../src/sim/shop');
    const R = await import('../src/sim/rewards');
    const sim = new Sim([]);
    const b = W.REGION.barn!;
    const crane = sim.state.trucks[C.barnCrane.id];
    expect(crane?.spec).toBe('kelso');
    expect(P.insideBarn(b, crane.pos[0], crane.pos[2])).toBe(true);
    // (Clear of every bay, so a truck bought still stands in the first.)
    for (let k = 0; k < C.made.barn.bays; k++) {
      const bay = P.bayAt(b, k);
      expect(Math.hypot(crane.pos[0] - bay.x, crane.pos[2] - bay.z)).toBeGreaterThan(C.net.spacing);
    }
    expect(R.outTrucks(sim.state).some((t) => t.id === crane.id)).toBe(false);
    expect(shop.SOLD_KINDS()).not.toContain('kelso');
    expect(shop.buyRefusal(sim.state, 'kelso', 'restored', false)).toBeTruthy();
    // She stands still where she was put.
    const at = [...crane.pos];
    for (let k = 0; k < 120; k++) sim.step([], 1 / 60);
    expect(Math.hypot(sim.state.trucks[C.barnCrane.id].pos[0] - at[0], sim.state.trucks[C.barnCrane.id].pos[2] - at[2])).toBeLessThan(0.01);
  });

  it('the board refuses what the purchase would refuse, and says why', async () => {
    const shop = await import('../src/sim/shop');
    const sim = new Sim([]);
    sim.state.rewards!.total = 100;
    expect(shop.buyRefusal(sim.state, 'ranger', 'restored', false)).toMatch(/money/);
    sim.state.rewards!.total = 1e7;
    expect(shop.buyRefusal(sim.state, 'ranger', 'restored', false)).toBeNull();
    let bought = 0;
    while (shop.buyRefusal(sim.state, 'scout', 'wreck', false) === null && bought < 20) {
      expect(shop.buyTruck(sim.state, 'scout', 0, 'wreck', false)).not.toBeNull();
      bought++;
    }
    // (Whatever stopped it, the purchase itself refuses too: never a silent "she is in the barn".)
    expect(shop.buyRefusal(sim.state, 'scout', 'wreck', false)).toMatch(/trucks|room/);
    expect(shop.buyTruck(sim.state, 'scout', 0, 'wreck', false)).toBeNull();
  });
});
