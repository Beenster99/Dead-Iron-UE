import { beforeAll, describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import type { TruckState } from '../src/sim/world';

/**
 * Driving a made estate (world/generate.ts): the slice has to play on ground the game made
 * for itself, as it did on the surveyed place. The game reads its place as it loads, so this
 * file asks for a made estate by its seed first.
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_SEED = '12345';
type Helpers = typeof import('./helpers');
let H: Helpers;
let T: typeof import('../src/sim/terrain');
let W: typeof import('../src/world/region');
let TRUCK_ID: string;
let route: [number, number][];

beforeAll(async () => {
  H = await import('./helpers');
  T = await import('../src/sim/terrain');
  W = await import('../src/world/region');
  TRUCK_ID = (await import('../src/sim/simulation')).TRUCK_ID;
  route = W.MADE!.route;
});

/** How far along the drive (m) she is, and how far off its line. */
function progress(t: { pos: number[] }): { along: number; off: number } {
  let best = 1e9;
  let at = 0;
  for (let i = 0; i < route.length; i += 2) {
    const d = Math.hypot(t.pos[0] - route[i][0], t.pos[2] - route[i][1]);
    if (d < best) [best, at] = [d, i];
  }
  return { along: at, off: best };
}

/** A driver who follows the track: steers at a point 9 m ahead on it. */
function follow(w: ReturnType<Helpers['worldAt']>): (t: TruckState) => void {
  return (t) => {
    const [tx, tz] = route[Math.min(route.length - 1, progress(t).along + 9)];
    let err = Math.atan2(-(tx - t.pos[0]), -(tz - t.pos[2])) - H.heading(t);
    err = Math.atan2(Math.sin(err), Math.cos(err));
    w.set('steer', Math.max(-1, Math.min(1, -err * 2.2)));
  };
}

describe('a made estate, driven', () => {
  it('is the game\'s place, and she stands level in its yard on her handbrake', () => {
    expect(W.REGION.id).toBe('made');
    expect(W.REGION.name).toBe('Forest hills 12345');
    const s = W.REGION.start;
    const w = H.worldAt(s.x, s.z, s.yaw);
    w.run(4);
    const a = [...w.truck().pos];
    w.run(8);
    expect(Math.hypot(w.truck().pos[0] - a[0], w.truck().pos[2] - a[2])).toBeLessThan(0.03);
    expect(Math.abs(H.noseDown(w.truck()))).toBeLessThan(0.06);
  });

  it('in low range, four-wheel drive and the lock she climbs the track through the soft stretch, beds down in the bog, and winches out', () => {
    const L = (await0()).made.layout;
    const n = route.length - 1;
    const s = W.REGION.start;
    const w = H.worldAt(s.x, s.z, s.yaw);
    H.startEngine(w);
    w.set('handbrake', 0);
    w.set('range', 0);
    w.set('fourWD', 1);
    w.set('diffLock', 1);
    // (Third in low on her five-speed box goes as second did on the four-speed.)
    w.set('gear', 3);
    w.set('throttle', 1);
    let worstOff = 0;
    w.run(520, (t) => {
      follow(w)(t);
      worstOff = Math.max(worstOff, progress(t).off);
    });
    const stuck = progress(w.truck()).along;
    expect(worstOff).toBeLessThan(3.5); // she kept to the track
    expect(stuck).toBeGreaterThan(n * L.soft[1]); // through the soft stretch
    expect(stuck).toBeGreaterThan(n * L.bog - 8);
    expect(stuck).toBeLessThan(n * L.bog + L.bogLength + 12); // and bedded in the bog
    expect(Math.abs(w.truck().speed)).toBeLessThan(0.3);
    // The winch, to the nearest tree a truck's length or more ahead.
    const t = w.truck();
    const ahead = W.REGION.anchors
      .map((a) => ({ a, d: Math.hypot(a.x - t.pos[0], a.z - t.pos[2]), along: progress({ pos: [a.x, 0, a.z] }).along }))
      .filter((c) => c.along > stuck + 18)
      .sort((p, q) => p.d - q.d)[0];
    expect(ahead.d).toBeLessThan(44); // (the cable is 45 m)
    const step = (control: string, extra: Partial<Intent> = {}) => w.sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control, value: 1, ...extra }], H.DT);
    step('hookTake');
    step('hookAt', { args: T.anchorPoint(ahead.a) });
    step('hookAttach', { ref: ahead.a.id });
    w.set('winch', 1);
    w.set('gear', 1);
    w.run(120, follow(w));
    expect(progress(w.truck()).along).toBeGreaterThan(stuck + 10);
  }, 90000); // (ten minutes of driving: slow when the other test files are running too)

  it('the Drover climbs from the yard at a heavy truck\'s pace, not a crawl: in her six gears, a 1980s recovery truck\'s engine', async () => {
    // (docs/GEARING_PLAN.md: with four gears and 225 hp she sat in third at about 19 km/h up the 8 to 10 % climbs.)
    const { Simulation } = await import('../src/sim/simulation');
    const { newTruck } = await import('../src/sim/vehicle');
    const { SPECS } = await import('../src/sim/specs');
    const s = W.REGION.start;
    const sim = new Simulation();
    sim.state.trucks[TRUCK_ID] = newTruck(TRUCK_ID, s.x, s.z, s.yaw, 'healthy', 0, undefined, 'drover');
    sim.addPlayer('p1', 'Tester');
    const pending: Intent[] = [];
    const set = (control: string, value: number) => void pending.push({ playerId: 'p1', targetId: TRUCK_ID, control, value });
    const w = { set, truck: () => sim.state.trucks[TRUCK_ID] } as unknown as ReturnType<Helpers['worldAt']>;
    const T = SPECS.drover;
    set('master', 1);
    set('starter', 1);
    for (let i = 0; i < 4 / H.DT; i++) sim.step(pending.splice(0), H.DT);
    set('starter', 0);
    set('handbrake', 0);
    set('range', 1);
    set('fourWD', 1);
    set('throttle', 1);
    // A driver who changes up near the top of the revs and down when they sag, no more than once in 2 s.
    let gear = 1;
    let since = 0;
    set('gear', gear);
    let sum = 0;
    let n = 0;
    for (let i = 0; i < 75 / H.DT; i++) {
      const t = sim.state.trucks[TRUCK_ID];
      follow(w)(t);
      since += H.DT;
      if (since > 2 && t.engine.rpm > 0.9 * T.engine.maxRpm && gear < 6) [gear, since] = [gear + 1, 0];
      else if (since > 2 && t.engine.rpm < 0.42 * T.engine.maxRpm && gear > 1) [gear, since] = [gear - 1, 0];
      set('gear', gear);
      sim.step(pending.splice(0), H.DT);
      // (Her speed on the firm climb from the yard: after the first 15 s, before the soft stretch.)
      if (i * H.DT > 15 && Math.max(...t.wheels.map((wh) => wh.soft)) < 0.2 && progress(t).along < 700) [sum, n] = [sum + Math.abs(t.speed) * 3.6, n + 1];
    }
    expect(sum / n).toBeGreaterThan(22);
  }, 90000);
});

describe('the truck abandoned out on the estate', () => {
  it('stands on the hill track beyond the far gate, will not start as found, and is got going with what is in a backpack', async () => {
    const { Simulation, LOST_ID } = await import('../src/sim/simulation');
    const sim = new Simulation(['healthy']);
    sim.addPlayer('p1', 'Finder');
    const lost = sim.state.trucks[LOST_ID];
    expect(lost).toBeDefined();
    const L = W.REGION.lost!;
    // Beyond the far gate, well away from the yard, and inside the map's pencilled ring.
    expect(Math.hypot(L.x - W.REGION.start.x, L.z - W.REGION.start.z)).toBeGreaterThan(300);
    expect(Math.hypot(L.x - W.REGION.finish.x, L.z - W.REGION.finish.z)).toBeGreaterThan(100);
    expect(Math.hypot(L.x - L.seen.x, L.z - L.seen.z)).toBeLessThan(L.seen.r);
    const act = (control: string, value = 1): Intent => ({ playerId: 'p1', targetId: LOST_ID, control, value });
    const run = (s: number, intents: Intent[] = []): void => {
      for (let i = 0, n = Math.round(s / H.DT); i < n; i++) sim.step(i === 0 ? intents : [], H.DT);
    };
    // She stands where she was left.
    run(4);
    const at = [...lost.pos];
    run(6);
    expect(Math.hypot(lost.pos[0] - at[0], lost.pos[2] - at[2])).toBeLessThan(0.05);
    // As found: she turns over and does not fire.
    run(8, [act('board'), act('master'), act('stop', 0), act('starter')]);
    expect(lost.engine.running).toBe(false);
    run(0.5, [act('starter', 0)]);
    // The stop lever, oiled and worked free; the fuel line bled at the screw with the primer.
    run(0.2, [act('stopOil')]);
    for (let i = 0; i < 40 && lost.systems.stopSeized; i++) run(0.1, [act('stopWork')]);
    expect(lost.systems.stopSeized).toBe(false);
    run(0.2, [act('bleed', 1)]);
    for (let i = 0; i < 60 && lost.systems.primed < 0.99; i++) run(0.1, [act('prime')]);
    run(0.2, [act('bleed', 0)]);
    expect(lost.systems.primed).toBeGreaterThan(0.95);
    run(10, [act('stop', 0), act('starter')]);
    expect(lost.engine.running).toBe(true);
  });
});

function await0(): (typeof import('../src/config'))['CONFIG'] {
  return CONFIG_;
}
let CONFIG_: (typeof import('../src/config'))['CONFIG'];
beforeAll(async () => {
  CONFIG_ = (await import('../src/config')).CONFIG;
});
