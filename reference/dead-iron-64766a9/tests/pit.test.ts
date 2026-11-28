import { beforeAll, describe, expect, it } from 'vitest';

/**
 * The barn's inspection pit (change set 284; world/pit.ts, CONFIG.made.barn.pit): a hole in the
 * barn's floor with steps at its back end, that trucks drive over and players climb down into.
 * The game reads its place as it loads, so this file asks for a made estate by its seed first.
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_SEED = '2026';
let W: typeof import('../src/world/region');
let P: typeof import('../src/world/barnPlan');
let Pit: typeof import('../src/world/pit');
let T: typeof import('../src/sim/terrain');
let C: typeof import('../src/config').CONFIG;
let H: typeof import('./helpers');
let S: typeof import('../src/sim/specs');
let L: typeof import('../src/player/locomotion');

beforeAll(async () => {
  W = await import('../src/world/region');
  P = await import('../src/world/barnPlan');
  Pit = await import('../src/world/pit');
  T = await import('../src/sim/terrain');
  C = (await import('../src/config')).CONFIG;
  H = await import('./helpers');
  S = await import('../src/sim/specs');
  L = await import('../src/player/locomotion');
});

describe('the inspection pit', () => {
  it('is a hole in the barn floor: its floor, its steps climbing to the back end, and the floor round it as it was', () => {
    const b = W.REGION.barn!;
    const p = Pit.pitPlan()!;
    const at = (lx: number, lz: number): number => {
      const [x, z] = P.toWorld(b, lx, lz);
      return T.groundHeight(x, z) - T.BARN_FLOOR;
    };
    expect(at(p.x, 0)).toBeCloseTo(-p.depth, 5);
    expect(at(p.x, p.from + 0.05)).toBeCloseTo(-p.depth, 5);
    // Each tread a rise higher than the one before it, the top one a rise below the floor.
    let last = -p.depth;
    for (let k = p.steps - 1; k >= 0; k--) {
      const h = at(p.x, p.to - (k + 0.5) * p.run);
      expect(h).toBeCloseTo(last + p.rise, 5);
      last = h;
    }
    expect(last).toBeCloseTo(-p.rise, 5);
    // Beside it, before it and behind it, the floor.
    for (const [lx, lz] of [[p.x - p.half - 0.05, 0], [p.x + p.half + 0.05, 0], [p.x, p.from - 0.05], [p.x, p.to + 0.05]]) {
      const [x, z] = P.toWorld(b, lx, lz);
      expect(T.groundHeight(x, z)).toBe(T.surveyHeight(x, z));
    }
    // Inside the barn, with its ends kept a 4 m grid square from the walls.
    const B = C.made.barn;
    expect(p.from).toBeGreaterThan(-B.depth / 2 + 4);
    expect(p.to).toBeLessThan(B.depth / 2 - 4);
    expect(Math.abs(p.x) + p.half).toBeLessThan(B.width / 2 - 4);
  });

  it('is narrower than every truck\'s track: lined up, her wheels straddle it', () => {
    const p = Pit.pitPlan()!;
    for (const k of S.POWERED) {
      const s = S.SPECS[k];
      if (s.track) continue;
      for (const a of [s.axles.front, s.axles.rear, s.axles.rear2]) if (a) expect(a.halfTrack - s.wheel.width / 2, k).toBeGreaterThan(p.half + 0.15);
    }
  });

  for (const kind of ['scout', 'ranger', 'colossus']) {
    it(`a ${kind} driven slowly in over it stands level and doesn't drop in`, async () => {
      const V = await import('../src/sim/vehicle');
      const sim = await import('../src/sim/simulation');
      const b = W.REGION.barn!;
      const p = Pit.pitPlan()!;
      // Out in front of the barn on the pit's line, nose in (the barn's yaw faces out of its front).
      const [x, z] = P.toWorld(b, p.x, -C.made.barn.depth / 2 - 8);
      const w = H.worldAt(x, z, b.yaw + Math.PI);
      w.sim.state.trucks[sim.TRUCK_ID] = V.newTruck(sim.TRUCK_ID, x, z, b.yaw + Math.PI, 'healthy', 0, undefined, kind);
      w.run(2);
      H.startEngine(w);
      w.set('handbrake', 0);
      w.set('gear', 1);
      w.set('throttle', 0.25);
      let lowest = Infinity;
      // Steered along the pit's line (barn frame x = p.x).
      w.run(30, (t) => {
        const [lx, lz] = P.toBarn(b, t.pos[0], t.pos[2]);
        const back = Math.atan2(Math.sin(H.heading(t) - b.yaw - Math.PI), Math.cos(H.heading(t) - b.yaw - Math.PI));
        w.set('steer', Math.max(-1, Math.min(1, -(lx - p.x) * 1.2 - back * 3)));
        if (lz > 0.5) w.set('throttle', 0), w.set('brake', 1);
        if (Math.abs(lz) < 3) lowest = Math.min(lowest, t.pos[1] - T.BARN_FLOOR);
      });
      const t = w.truck();
      const [lx, lz] = P.toBarn(b, t.pos[0], t.pos[2]);
      expect(Math.abs(lx - p.x)).toBeLessThan(0.15);
      expect(lz).toBeGreaterThan(-3);
      expect(Math.abs(H.noseDown(t))).toBeLessThan(0.03);
      // (Her middle stays at her ride height over the floor: no wheel went in.)
      const rest = t.pos[1] - T.BARN_FLOOR;
      expect(lowest).toBeGreaterThan(rest - 0.08);
    });
  }

  it('you walk down its steps, are kept between its walls in it, and walk up and out', () => {
    const b = W.REGION.barn!;
    const p = Pit.pitPlan()!;
    const [x0, z0] = P.toWorld(b, p.x, p.to + 1);
    const me = new L.Locomotion(x0, z0, 0);
    // A step of the barn's frame (m), walked over `n` frames.
    const walk = (dx: number, dz: number, n: number): void => {
      const c = Math.cos(b.yaw);
      const s = Math.sin(b.yaw);
      for (let i = 0; i < n; i++) me.walk((dx * c + dz * s) / n, (-dx * s + dz * c) / n, [], 1 / 30);
    };
    walk(0, -4, 120);
    expect(me.feet - T.BARN_FLOOR).toBeLessThan(-p.depth + 0.05);
    // Into its side wall: kept in.
    walk(2, 0, 60);
    let [lx] = P.toBarn(b, me.position.x, me.position.z);
    expect(Math.abs(lx - p.x)).toBeLessThan(p.half);
    expect(me.feet - T.BARN_FLOOR).toBeLessThan(-p.depth + 0.05);
    // Into its front end: kept in.
    walk(0, -8, 120);
    let lz: number;
    [lx, lz] = P.toBarn(b, me.position.x, me.position.z);
    expect(lz).toBeGreaterThan(p.from);
    // Back up the steps and out onto the floor.
    walk(0, 9, 240);
    [lx, lz] = P.toBarn(b, me.position.x, me.position.z);
    expect(lz).toBeGreaterThan(p.to);
    expect(Math.abs(me.feet - T.BARN_FLOOR)).toBeLessThan(0.05);
  });
});
