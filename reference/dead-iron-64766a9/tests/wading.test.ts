import { beforeAll, describe, expect, it } from 'vitest';
import type { TruckState } from '../src/sim/world';

/**
 * WATER WITH DEPTH (W2): the rivers and fords a made estate is given, and what water does to a
 * truck: it buoys her up (her wheels lose their grip), its current pushes her, and water drawn
 * in through her air intake drowns her engine.
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;
env.DEAD_IRON_PLACE = 'made';
env.DEAD_IRON_SEED = '12345';
type Helpers = typeof import('./helpers');
let H: Helpers;
let R: typeof import('../src/world/region');
let Wt: typeof import('../src/sim/water');
let V: typeof import('../src/sim/vehicle');
let C: typeof import('../src/sim/catalogue');
let CONFIG: typeof import('../src/config').CONFIG;

beforeAll(async () => {
  H = await import('./helpers');
  R = await import('../src/world/region');
  Wt = await import('../src/sim/water');
  V = await import('../src/sim/vehicle');
  C = await import('../src/sim/catalogue');
  CONFIG = (await import('../src/config')).CONFIG;
});

/** The deepest place along the river, well away from its ends (x, z, depth, the current there); or the deepest no deeper than `most`. */
function deepest(most = Infinity): { x: number; z: number; depth: number; current: [number, number] } {
  const river = R.REGION.streams[0];
  let best = { x: 0, z: 0, depth: 0, current: [0, 0] as [number, number] };
  for (let i = 5; i < river.pts.length - 5; i++) {
    const [x, z] = river.pts[i];
    const w = Wt.waterAt(x, z);
    // (Not under a bridge: W3.)
    const bridged = (R.REGION.bridges ?? []).some((b) => Math.hypot((b.x0 + b.x1) / 2 - x, (b.z0 + b.z1) / 2 - z) < 30);
    if (!bridged && w && w.depth > best.depth && w.depth <= most && Math.abs(x) < 1200 && Math.abs(z) < 1200) best = { x, z, depth: w.depth, current: [...w.current] };
  }
  return best;
}

/** Her heading to face along (cx, cz) (0 faces north, -z). */
const facing = (c: [number, number]): number => Math.atan2(-c[0], -c[1]);

/** A world with a truck of this kind standing at (x, z), heading along `yaw`. */
function standing(kind: string, x: number, z: number, yaw = 0): ReturnType<Helpers['worldAt']> {
  const w = H.worldAt(x, z, yaw);
  w.sim.state.trucks[w.truck().id] = V.newTruck(w.truck().id, x, z, yaw, 'healthy', 0, undefined, kind);
  return w;
}

/** Her weight on her wheels now, as a share of her weight. */
const onWheels = (t: TruckState, mass: number): number => t.wheels.reduce((a, w) => a + w.load, 0) / (mass * 9.81);

describe('rivers and fords on a made estate', () => {
  it('the river is deep in its channel, and the side burns shallow', () => {
    expect(deepest().depth).toBeGreaterThan(0.8);
    const side = R.REGION.streams[1];
    const [x, z] = side.pts[Math.floor(side.pts.length / 2)];
    expect(Wt.waterDepth(x, z)).toBeLessThan(0.6);
  });

  it('where a track crosses a burn it goes down to a ford with a little water over it', () => {
    const fords = R.REGION.fords ?? [];
    expect(fords.length, 'the estate has fords').toBeGreaterThan(0);
    // (A ford: a foot or so of water over the track at its middle; a side burn's is the burn's own depth.)
    const depths = fords.map((f) => Wt.waterDepth(f.x, f.z));
    expect(depths.some((d) => d > 0.1 && d < 0.5)).toBe(true);
    expect(Math.max(...depths)).toBeLessThan(0.6);
  });

  it('runs: a current down the river, faster in spate', async () => {
    const d = deepest();
    expect(Math.hypot(...d.current)).toBeGreaterThan(0.3);
    const { useWeather, newWeather } = await import('../src/sim/weather');
    const wx = newWeather(1);
    wx.flood = 1;
    useWeather(wx);
    expect(Math.hypot(...Wt.waterAt(d.x, d.z)!.current)).toBeGreaterThan(Math.hypot(...d.current) * 1.8);
    useWeather(undefined);
  });
});

describe('a truck in deep water', () => {
  it('is buoyed up: her wheels carry less of her, and the current carries her downstream', async () => {
    const d = deepest();
    // (Facing downstream, so she can roll with it: sideways her tyres hold her.)
    const w = standing('ranger', d.x, d.z, facing(d.current));
    const mass = CONFIG.truck.mass;
    w.set('handbrake', 0);
    w.run(3);
    expect(onWheels(w.truck(), mass)).toBeLessThan(0.85);
    // On dry ground she stands on her wheels.
    const dry = standing('ranger', R.REGION.start.x, R.REGION.start.z);
    dry.run(3);
    expect(onWheels(dry.truck(), mass)).toBeGreaterThan(0.95);
    // In spate (the river higher and running two and a half times as fast), out of gear and
    // brakes off, she is carried downstream. (As designed, her wheels in the soft bed hold her.)
    w.sim.startWeather(1);
    w.sim.state.weather!.spells = [{ kind: 'dry', from: 0, to: 1e4 }];
    w.sim.state.weather!.flood = 1;
    w.sim.state.clockRate = 0;
    const at = [...w.truck().pos];
    w.run(10);
    const moved = [w.truck().pos[0] - at[0], w.truck().pos[2] - at[2]];
    const c = Math.hypot(...d.current);
    expect((moved[0] * d.current[0] + moved[1] * d.current[1]) / c).toBeGreaterThan(0.3);
    (await import('../src/sim/weather')).useWeather(undefined);
  });

  it('drowns her engine when the water reaches her air intake: locked solid, and a rod bent if she was going fast', async () => {
    // (Water the Scout can stand in with her intake clear: a spate puts it over.)
    const d = deepest(0.7);
    const w = standing('scout', d.x, d.z, 0);
    const t = w.truck();
    w.set('handbrake', 1);
    // Started in the river (her intake clear of the water as it stands), and revved in neutral.
    w.set('master', 1);
    w.set('stop', 0); // (her stop knob in: a diesel since change set 188)
    w.set('starter', 1);
    w.run(4, (tt) => tt.engine.running && w.set('starter', 0));
    w.set('starter', 0);
    w.run(4);
    w.set('stop', 0);
    w.run(1);
    expect(t.engine.running, 'she runs, her intake clear').toBe(true);
    expect(C.faultIn(t, 'engine', 'water')).toBe(0);
    w.set('throttle', 1);
    w.run(2);
    expect(t.engine.rpm).toBeGreaterThan(CONFIG.truck.engine.drown.bendRpm);
    // The river comes up in spate over her intake.
    w.sim.startWeather(1);
    w.sim.state.weather!.spells = [{ kind: 'dry', from: 0, to: 1e4 }];
    w.sim.state.weather!.flood = 1;
    w.sim.state.clockRate = 0;
    w.run(3);
    expect(t.wading).toBeGreaterThan(0);
    expect(t.engine.running, 'drowned').toBe(false);
    expect(C.faultIn(t, 'engine', 'water')).toBeGreaterThanOrEqual(CONFIG.truck.engine.drown.lockAt);
    expect(C.faultIn(t, 'engine', 'compression'), 'a rod bent').toBeGreaterThan(0.2);
    const { useWeather } = await import('../src/sim/weather');
    useWeather(undefined);
  });

  it('cranked with the intake under water, she drinks it and locks; slowly, no rod is bent', async () => {
    const d = deepest(0.7);
    const w = standing('scout', d.x, d.z, 0);
    const t = w.truck();
    w.sim.startWeather(1);
    w.sim.state.weather!.spells = [{ kind: 'dry', from: 0, to: 1e4 }];
    w.sim.state.weather!.flood = 1;
    w.sim.state.clockRate = 0;
    w.set('master', 1);
    w.set('stop', 0);
    w.set('starter', 1);
    w.run(5);
    expect(t.engine.running).toBe(false);
    expect(C.faultIn(t, 'engine', 'water')).toBeGreaterThanOrEqual(CONFIG.truck.engine.drown.lockAt);
    expect(C.faultIn(t, 'engine', 'compression')).toBe(0);
    expect(Math.abs(t.engine.rpm)).toBeLessThan(5);
    (await import('../src/sim/weather')).useWeather(undefined);
  });
});

describe('a bow wave is no higher than the water is deep', () => {
  it('a Scout (her intake the lowest) at speed through a ford only centimetres deep does not drown', () => {
    // (The owner, 24 Nov 2026: the Scout's engine "conked out" at a ford. The bow wave was 0.04 v^2
    // however shallow the water: over a metre at 37 km/h through 11 cm.)
    const ford = [...(R.REGION.fords ?? [])].map((f) => ({ f, d: Wt.waterDepth(f.x, f.z) })).filter((o) => o.d > 0.05 && o.d < 0.3).sort((a, b) => b.d - a.d)[0];
    expect(ford, 'a shallow ford on the estate').toBeTruthy();
    const { f } = ford;
    const x = f.x + Math.sin(f.yaw) * 25;
    const z = f.z + Math.cos(f.yaw) * 25;
    const w = standing('scout', x, z, f.yaw);
    w.run(2);
    w.set('master', 1);
    w.set('starter', 1);
    w.run(3);
    w.set('starter', 0);
    w.run(2);
    w.set('handbrake', 0);
    w.set('gear', 3);
    w.set('throttle', 1);
    let most = 0;
    let fastest = 0;
    w.run(30, (t) => {
      most = Math.max(most, t.wading ?? 0);
      fastest = Math.max(fastest, t.speed);
    });
    expect(fastest * 3.6, 'she went through fast').toBeGreaterThan(25);
    expect(most, 'her intake never wet').toBe(0);
    expect(w.truck().engine.running).toBe(true);
  });
});
