import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { genBreaker, genPlug, lampLit, newGen, placeGen, powerFor, socketVolts, stepGen } from '../src/sim/generator';
import { refusal } from '../src/sim/restore';
import { Simulation } from '../src/sim/simulation';
import type { GenState } from '../src/sim/world';
import { REGION } from '../src/world/region';

/**
 * GE2, POWER FROM THE GENERATOR (docs/GENERATOR_PLAN.md; CONFIG.generator.lead, breaker, weld): a
 * tool's lead in its socket, the welder working out of the workshop on it, its draw loading the
 * engine, the breaker's heat, a lead pulled out beyond its length.
 */
const G = CONFIG.generator;
const DT = 1 / 240;

/** A generator running at its governed speed. */
function running(): GenState {
  const g = newGen(G.tank);
  for (let t = 0; t < 3; t += DT) stepGen(g, DT);
  g.decomp = true;
  g.pull = 3;
  g.puller = 'p';
  for (let t = 0; t < 2 && g.cord < G.cord.length; t += DT) stepGen(g, DT);
  g.pull = 0;
  g.puller = null;
  for (let t = 0; t < 6; t += DT) stepGen(g, DT);
  return g;
}

/** Run it `seconds` with the welder drawing on it. */
function weld(g: GenState, seconds: number): void {
  for (let t = 0; t < seconds; t += DT) {
    g.draw = G.weld.watts;
    stepGen(g, DT);
  }
}

describe('power from the generator (GE2)', () => {
  it('the welder loads it: the rack opens and the revs sag, but it keeps running', () => {
    const g = running();
    const [rpm0, rack0] = [g.rpm, g.rack];
    weld(g, 3);
    expect(g.running).toBe(true);
    expect(g.rack).toBeGreaterThan(rack0 + 0.2);
    expect(g.rpm).toBeLessThan(rpm0);
    expect(socketVolts(g)).toBeGreaterThan(G.weld.minVolts);
  });

  it('welding on and on trips the breaker, which goes back in only once cooled', () => {
    const g = running();
    weld(g, 5);
    expect(g.tripped, 'not after a few seconds').toBe(false);
    let t = 5;
    while (!g.tripped && t < 120) {
      weld(g, 1);
      t++;
    }
    expect(g.tripped, `tripped after ${t} s`).toBe(true);
    expect(t).toBeGreaterThan(10);
    expect(socketVolts(g), 'its sockets dead').toBe(0);
    const s = { gens: { g } } as never;
    expect(genBreaker(s, 'g'), 'still hot: it will not go in').toBe(false);
    for (let k = 0; k < 60 * 240; k++) stepGen(g, DT);
    expect(genBreaker(s, 'g'), 'cooled: it goes in').toBe(true);
    expect(socketVolts(g)).toBeGreaterThan(G.weld.minVolts);
  });

  it('the welder plugs in, works out of the workshop on it, and its lead pulls out beyond its length', () => {
    const sim = new Simulation(['healthy'], ['ranger']);
    sim.addPlayer('p', 'Welder');
    const s = sim.state;
    // Out on the field, well away from the bench (no barn on the proving ground: the workshop is by the bench).
    const [x, z] = [REGION.bench.x + 40, REGION.bench.z + 40];
    const id = placeGen(s, x, z, 0, G.tank);
    s.gens![id] = running();
    const w = s.items.welder;
    Object.assign(w, { place: 'held', holder: 'p', hand: 1 });
    s.players.p.pose = { position: [x + 2, 1.6, z], quat: [0, 0, 0, 1] } as never;
    const t = s.trucks['truck-1'];
    const target = { truck: t, place: 'doorL' };
    const where: [number, number, number] = [x + 2, 1, z];
    expect(refusal(target, w, where, s), 'unplugged: no power out here').toBe('power');
    expect(genPlug(s, id, w.id, 'p', true)).toBe(true);
    expect(powerFor(s, w)).toBeGreaterThan(G.weld.minVolts);
    expect(refusal(target, w, where, s)).toBeNull();
    // Walk off with it, beyond the lead: it pulls out.
    s.players.p.pose = { position: [x + G.lead + 3, 1.6, z], quat: [0, 0, 0, 1] } as never;
    sim.step([], 1 / 60);
    expect(w.plug ?? null).toBeNull();
  });

  it('the battery charger, clamped on her batteries with its lead in, charges them; unplugged, it does not', () => {
    const sim = new Simulation(['healthy'], ['ranger']);
    const s = sim.state;
    const t = s.trucks['truck-1'];
    const id = placeGen(s, t.pos[0] + 4, t.pos[2], 0, G.tank);
    s.gens![id] = running();
    const c = s.items.charger;
    t.systems.charge = 0.1;
    Object.assign(c, { place: 'fitted', on: t.id, holder: null, plug: null });
    for (let k = 0; k < 120; k++) sim.step([], 1 / 60);
    expect(t.systems.charge, 'unplugged: nothing').toBeCloseTo(0.1, 3);
    c.plug = id;
    for (let k = 0; k < 600; k++) sim.step([], 1 / 60);
    expect(t.systems.charge, 'ten seconds on it').toBeGreaterThan(0.1 + 0.8 * G.charger.rate * 10);
    expect(t.systems.charge).toBeLessThanOrEqual(t.systems.health);
  });

  it('the work lamp lights on the ground with its lead in a running generator, and not without', () => {
    const sim = new Simulation(['healthy'], ['ranger']);
    const s = sim.state;
    const id = placeGen(s, REGION.bench.x + 30, REGION.bench.z, 0, G.tank);
    s.gens![id] = running();
    const l = s.items.lamp;
    Object.assign(l, { place: 'ground', holder: null, at: [REGION.bench.x + 33, 0, REGION.bench.z], yaw: 0, plug: id });
    expect(lampLit(s, l)).toBeGreaterThan(0.8);
    s.gens![id].stop = true;
    for (let k = 0; k < 600; k++) sim.step([], 1 / 60);
    expect(lampLit(s, l), 'its generator stopped').toBe(0);
    l.plug = null;
    expect(lampLit(s, l)).toBe(0);
  });
});
