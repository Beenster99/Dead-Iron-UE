import { afterAll, beforeAll, describe, expect, it } from 'vitest';
import { worksOf } from '../src/view/truck/works';

/**
 * THE SNORKEL (an add-on part: CONFIG.truck.snorkel and each kind's own; sim/parts.ts `addon`,
 * view/truck/snorkel.ts). No truck comes with one; the shop's board sells one made for each kind,
 * and it bolts on as any part does. With it on, her engine takes its air at the snorkel's head,
 * so water drowns her engine only when it comes up to there, not to her own intake under the bonnet.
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
let P: typeof import('../src/sim/parts');
let Sh: typeof import('../src/sim/shop');
let S: typeof import('../src/sim/specs');
let Re: typeof import('../src/sim/restore');
let Wx: typeof import('../src/sim/weather');

beforeAll(async () => {
  H = await import('./helpers');
  R = await import('../src/world/region');
  Wt = await import('../src/sim/water');
  V = await import('../src/sim/vehicle');
  C = await import('../src/sim/catalogue');
  P = await import('../src/sim/parts');
  Sh = await import('../src/sim/shop');
  S = await import('../src/sim/specs');
  Re = await import('../src/sim/restore');
  Wx = await import('../src/sim/weather');
});

/** The deepest place along the river no deeper than `most`, away from its ends and its bridges. */
function deepest(most: number): { x: number; z: number; depth: number } {
  const river = R.REGION.streams[0];
  let best = { x: 0, z: 0, depth: 0 };
  for (let i = 5; i < river.pts.length - 5; i++) {
    const [x, z] = river.pts[i];
    const w = Wt.waterAt(x, z);
    const bridged = (R.REGION.bridges ?? []).some((b) => Math.hypot((b.x0 + b.x1) / 2 - x, (b.z0 + b.z1) / 2 - z) < 30);
    if (!bridged && w && w.depth > best.depth && w.depth <= most && Math.abs(x) < 1200 && Math.abs(z) < 1200) best = { x, z, depth: w.depth };
  }
  return best;
}

/** A Scout standing in the river, her snorkel on or not, her engine started and revved (the river then up in spate, if asked). */
function inTheRiver(snorkel: boolean, spate: boolean, roll = 0) {
  // (The river as it stands, not as the last test left it in spate.)
  Wx.useWeather(undefined);
  const d = deepest(0.7);
  const w = H.worldAt(d.x, d.z, 0);
  w.sim.state.trucks[w.truck().id] = V.newTruck(w.truck().id, d.x, d.z, 0, 'healthy', roll, undefined, 'scout');
  const t = w.truck();
  if (snorkel) t.gone = t.gone.filter((g) => g !== 'snorkel');
  w.set('handbrake', 1);
  w.set('master', 1);
  w.set('stop', 0); // (her stop knob in: a diesel since change set 188)
  w.set('starter', 1);
  w.run(4, (tt) => tt.engine.running && w.set('starter', 0));
  w.set('starter', 0);
  w.run(4);
  w.set('stop', 0);
  w.run(1);
  if (spate) {
    w.sim.startWeather(1);
    w.sim.state.weather!.spells = [{ kind: 'dry', from: 0, to: 1e4 }];
    w.sim.state.weather!.flood = 1;
    w.sim.state.clockRate = 0;
  }
  w.set('throttle', 0.5);
  w.run(4);
  return t;
}

afterAll(() => Wx.useWeather(undefined));

describe('the snorkel', () => {
  it('is on no truck as she comes, wreck or new; it is a part of every kind that has an engine but the tank', () => {
    for (const kind of ['ranger', 'surveyor', 'carrier', 'scout', 'wayfarer', 'drover', 'colossus']) {
      const p = P.placeOf(kind, 'snorkel');
      expect(p?.addon, kind).toBe(true);
      expect(p?.fixing, kind).toBe('bolts');
      expect(V.newTruck('truck-1', 0, 0, 0, 'healthy', 0, undefined, kind).gone, kind).toContain('snorkel');
      // (Its head is above her own intake: that is what it is for.)
      expect(S.SPECS[kind].snorkel!.head[1], kind).toBeGreaterThan(worksOf(kind).engine.intake[1] + 0.6);
    }
    expect(P.placeOf('thane', 'snorkel')).toBeUndefined();
    expect(P.placeOf('sixty', 'snorkel')).toBeUndefined();
  });

  it("weighs on her only when it is on, and the board sells one for each kind at its own price", () => {
    const t = V.newTruck('truck-1', 0, 0, 0, 'healthy', 0, undefined, 'drover');
    expect(P.goneMass(t)).toBe(0);
    t.gone = t.gone.filter((g) => g !== 'snorkel');
    expect(P.goneMass(t)).toBe(-S.SPECS.drover.snorkel!.mass);
    expect(Sh.partPrice('scout', 'snorkel', false)).toBe(S.SPECS.scout.snorkel!.price);
    expect(Sh.partPrice('drover', 'snorkel', false)).toBe(S.SPECS.drover.snorkel!.price);
  });

  it('keeps the river out of her engine: in a spate over her own intake she runs on, with it on', () => {
    // Without it: drowned (tests/wading.test.ts: the same river, the same spate).
    const bare = inTheRiver(false, true);
    expect(bare.wading).toBeGreaterThan(0);
    expect(bare.engine.running).toBe(false);
    expect(C.faultIn(bare, 'engine', 'water')).toBeGreaterThan(0);
    // With it on: the water is still well up her (over her own intake), but not at the snorkel's head.
    const snorkelled = inTheRiver(true, true);
    const intake = V.designToWorld(snorkelled, worksOf('scout').engine.intake);
    expect(Wt.waterAt(intake[0], intake[2])!.surface, 'the water is over her own intake').toBeGreaterThan(intake[1]);
    expect(snorkelled.wading).toBe(0);
    expect(snorkelled.engine.running, 'she runs').toBe(true);
    expect(C.faultIn(snorkelled, 'engine', 'water')).toBe(0);
  });

  it('drowns her all the same when the water comes up to its head (on her side, with it down in the river)', () => {
    // Laid on her right side, the snorkel's side: its head is in the water.
    Wx.useWeather(undefined);
    const d = deepest(0.7);
    const w = H.worldAt(d.x, d.z, 0);
    const t = (w.sim.state.trucks[w.truck().id] = V.newTruck(w.truck().id, d.x, d.z, 0, 'healthy', Math.PI / 2, undefined, 'scout'));
    t.gone = t.gone.filter((g) => g !== 'snorkel');
    w.run(3);
    const head = V.designToWorld(t, S.SPECS.scout.snorkel!.head);
    expect(Wt.waterAt(head[0], head[2])!.surface).toBeGreaterThan(head[1]);
    expect(t.wading).toBeGreaterThan(0);
  });

  it('is ordered from the board, comes on the pallets, and goes on her as any part does: on loose, then bolted', async () => {
    const { Simulation } = await import('../src/sim/simulation');
    const sim = new Simulation(['healthy'], ['scout']);
    sim.addPlayer('p', 'Fitter');
    const t = sim.state.trucks['truck-1'];
    const go = (control: string, ref: string, value = 1, args?: number[]) => sim.step([{ playerId: 'p', targetId: t.id, control, value, ref, ...(args ? { args } : {}) }], 1 / 60);
    // (A budget to buy it with.)
    (await import('../src/sim/rewards')).charge(sim.state, 'Budget', -1000);
    const money = Sh.money(sim.state);
    const id = Sh.orderPart(sim.state, 'scout', 'snorkel', false)!;
    expect(id).toBeTruthy();
    expect(Sh.money(sim.state)).toBe(money - S.SPECS.scout.snorkel!.price);
    expect(sim.state.parts[id]).toMatchObject({ place: 'snorkel', kind: 'scout', where: 'lying' });
    go('partTake', id, 1);
    expect(sim.state.parts[id].where).toBe('held');
    go('partFit', id);
    expect(t.gone).not.toContain('snorkel');
    const n = P.placeOf('scout', 'snorkel')!.bolts.length;
    expect(t.unbolted.snorkel, 'on, but loose').toBe((1 << n) - 1);
    go('itemTake', 'spanner', 0);
    for (let i = 0; i < n; i++) go('bolt', 'snorkel', i, [0]);
    expect(t.unbolted.snorkel, 'bolted on').toBeUndefined();
  });

  it('is black plastic: nothing on it to rust, and the restoring tools are refused', () => {
    const tool = { kind: 'brush', amount: 1 } as unknown as Parameters<typeof Re.refusal>[1];
    const t = V.newTruck('truck-1', 0, 0, 0, 'healthy', 0, undefined, 'wayfarer');
    expect(Re.refusal({ truck: t, place: 'snorkel' }, tool, [0, 0, 0])).toBe('plastic');
  });
});
