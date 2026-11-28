import { beforeAll, describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import type { TruckState } from '../src/sim/world';

/**
 * The real place: Saddell forest (src/world/saddell.json, from LiDAR and the mapped track).
 * The game's code reads its place when it loads, so this file asks for Saddell first.
 */
(globalThis as unknown as { process: { env: Record<string, string> } }).process.env.DEAD_IRON_PLACE = 'saddell';
type Helpers = typeof import('./helpers');
type Terrain = typeof import('../src/sim/terrain');
let H: Helpers;
let T: Terrain;
let REGION: (typeof import('../src/world/region'))['REGION'];
let route: [number, number][];
let TRUCK_ID: string;

beforeAll(async () => {
  H = await import('./helpers');
  T = await import('../src/sim/terrain');
  REGION = (await import('../src/world/region')).REGION;
  TRUCK_ID = (await import('../src/sim/simulation')).TRUCK_ID;
  route = (await import('../src/world/saddell.json')).default.route as [number, number][];
});

/** How far along the route (m) the truck is, and how far off its line. */
function progress(t: TruckState): { along: number; off: number } {
  let best = 1e9;
  let at = 0;
  route.forEach(([x, z], i) => {
    const d = Math.hypot(t.pos[0] - x, t.pos[2] - z);
    if (d < best) [best, at] = [d, i];
  });
  return { along: at * 5, off: best };
}

/** A driver who follows the track: steers at a point 9 m ahead on the route. */
function follow(w: ReturnType<Helpers['worldAt']>): (t: TruckState) => void {
  return (t) => {
    const i = Math.min(route.length - 1, Math.round(progress(t).along / 5) + 2);
    const [tx, tz] = route[i];
    const want = Math.atan2(-(tx - t.pos[0]), -(tz - t.pos[2]));
    let err = want - H.heading(t);
    err = Math.atan2(Math.sin(err), Math.cos(err));
    w.set('steer', Math.max(-1, Math.min(1, -err * 2.2)));
  };
}

function start(w: ReturnType<Helpers['worldAt']>): void {
  H.startEngine(w);
  w.set('handbrake', 0);
}

describe('Saddell forest', () => {
  it('is real ground: a hillside, with the yard level and firm and the track climbing through it', () => {
    expect(REGION.id).toBe('saddell');
    expect(REGION.sizeX).toBeGreaterThan(900);
    const s = REGION.start;
    // The yard: level within a hand's breadth over the truck's length, and hard.
    expect(Math.abs(T.groundHeight(s.x + 3, s.z) - T.groundHeight(s.x - 3, s.z))).toBeLessThan(0.25);
    expect(T.softnessAt(s.x, s.z)).toBeLessThan(0.1);
    // The track rises about 60 m in its kilometre.
    const [ax, az] = route[2];
    const [bx, bz] = route[route.length - 3];
    expect(T.groundHeight(bx, bz) - T.groundHeight(ax, az)).toBeGreaterThan(50);
    // It is a bench: across the track the ground is nearly level even where the hill is steep.
    let worst = 0;
    for (let i = 20; i < route.length - 20; i += 4) {
      const [x, z] = route[i];
      const [nx, nz] = route[i + 1];
      const l = Math.hypot(nx - x, nz - z);
      const px = (-(nz - z) / l) * 1.2;
      const pz = ((nx - x) / l) * 1.2;
      worst = Math.max(worst, Math.abs(T.groundHeight(x + px, z + pz) - T.groundHeight(x - px, z - pz)));
    }
    expect(worst).toBeLessThan(0.45);
    // Firm on the track, soft off it, a bog on it part way up.
    const soft = route.map(([x, z]) => T.softnessAt(x, z));
    expect(soft[10]).toBeLessThan(0.1);
    expect(Math.max(...soft)).toBeGreaterThan(0.8);
    const [mx, mz] = route[30];
    expect(T.softnessAt(mx + 14, mz + 14)).toBeGreaterThan(0.3);
  });

  it('she sits level in the yard and holds on the handbrake', () => {
    const s = REGION.start;
    const w = H.worldAt(s.x, s.z, s.yaw);
    w.run(4);
    const a = [...w.truck().pos];
    w.run(10);
    expect(Math.hypot(w.truck().pos[0] - a[0], w.truck().pos[2] - a[2])).toBeLessThan(0.02);
    expect(Math.abs(H.noseDown(w.truck()))).toBeLessThan(0.06);
  });

  it('climbs the firm track in rear-wheel drive, as far as the soft stretch, and is stopped or slowed there', () => {
    const s = REGION.start;
    const w = H.worldAt(s.x, s.z, s.yaw);
    start(w);
    w.set('gear', 2);
    w.set('throttle', 1);
    let worstOff = 0;
    w.run(150, (t) => {
      follow(w)(t);
      if (progress(t).along < 320) worstOff = Math.max(worstOff, progress(t).off);
    });
    const p = progress(w.truck());
    expect(worstOff).toBeLessThan(3.2); // she kept to the track (it is 4.2 m wide, and this driver cuts the bends)
    expect(p.along).toBeGreaterThan(300); // she got up to the soft stretch
    expect(p.along).toBeLessThan(700); // but not through everything in high range and two-wheel drive
  });

  it('with low range, four-wheel drive and the lock she gets through the soft stretch, beds down in the bog, and winches out', () => {
    const [x, z] = route[60]; // 300 m up, just before the soft stretch
    const [nx, nz] = route[61];
    const w = H.worldAt(x, z, Math.atan2(-(nx - x), -(nz - z)));
    start(w);
    w.set('range', 0);
    w.set('fourWD', 1);
    w.set('diffLock', 1);
    w.set('gear', 2);
    w.set('throttle', 1);
    w.run(340, follow(w));
    const stuck = progress(w.truck()).along;
    expect(stuck).toBeGreaterThan(430); // through the soft stretch (330 to 420 m)
    expect(stuck).toBeLessThan(740); // in the bog (690 to 728 m)
    expect(Math.abs(w.truck().speed)).toBeLessThan(0.3);
    // The winch: to the nearest tree ahead within the cable's reach.
    const t = w.truck();
    const ahead = REGION.anchors
      .map((a) => ({ a, d: Math.hypot(a.x - t.pos[0], a.z - t.pos[2]), along: progress({ ...t, pos: [a.x, 0, a.z] } as TruckState).along }))
      .filter((c) => c.along > stuck + 8)
      .sort((p, q) => p.d - q.d)[0];
    expect(ahead.d).toBeLessThan(40);
    const at = T.anchorPoint(ahead.a);
    const step = (control: string, extra: Partial<Intent> = {}) => w.sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control, value: 1, ...extra }], H.DT);
    step('hookTake');
    step('hookAt', { args: at });
    step('hookAttach', { ref: ahead.a.id });
    w.set('winch', 1);
    w.set('gear', 1);
    w.run(120, follow(w));
    expect(progress(w.truck()).along).toBeGreaterThan(stuck + 10);
  });

  it('the climb finds out the radiator: left low she is near boiling by the bog, topped up she is not', () => {
    const climb = (coolant: number) => {
      const s = REGION.start;
      const w = H.worldAt(s.x, s.z, s.yaw, 'neglected');
      w.truck().systems.coolant = coolant;
      w.set('tarp', 0);
      w.set('master', 1);
      w.set('stop', 0);
      w.set('starter', 1);
      w.run(8);
      w.set('starter', 0);
      w.set('handbrake', 0);
      w.set('range', 0);
      w.set('fourWD', 1);
      w.set('gear', 3);
      w.set('throttle', 1);
      let hottest = 0;
      let boiledAt = -1;
      let t = 0;
      w.run(400, (tr) => {
        follow(w)(tr);
        t += H.DT;
        hottest = Math.max(hottest, tr.systems.temp);
        if (boiledAt < 0 && tr.systems.temp > 108) boiledAt = progress(tr).along;
        if (progress(tr).along > 660) w.set('throttle', 0), w.set('brake', 1);
      });
      return { hottest, boiledAt, along: progress(w.truck()).along, running: w.truck().engine.running };
    };
    const low = climb(0.45);
    const full = climb(1);
    // Topped up she sits at her thermostat all the way. Left low she is past 98 C and still
    // climbing by the time she reaches the bog, where the hard work will boil her.
    expect(full.hottest).toBeLessThan(92);
    expect(full.along).toBeGreaterThan(640);
    expect(low.hottest).toBeGreaterThan(98);
    expect(low.hottest - full.hottest).toBeGreaterThan(10);
    expect(low.boiledAt).toBe(-1); // but not before it: there is time to notice the gauge
  });
});
