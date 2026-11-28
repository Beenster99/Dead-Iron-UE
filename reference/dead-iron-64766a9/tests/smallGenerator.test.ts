import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { smallGenId } from '../src/sim/cargo';
import { genPlug, genPour, genStart, genVolts, isSmallGen, newGen, placeGen, powerFor, socketVolts, stepGen } from '../src/sim/generator';
import { refusal } from '../src/sim/restore';
import { Simulation } from '../src/sim/simulation';
import type { GenState } from '../src/sim/world';
import { REGION } from '../src/world/region';

/**
 * THE SMALL GENERATOR (change set 283; CONFIG.generator.small; owner: "fits in the scouts and
 * powers the welder and work light ... should still need fuel but that's all"): one button starts
 * it, the same button stops it, diesel is its only upkeep, it carries the welder, and a Scout goes
 * out with one on her floor.
 */
const G = CONFIG.generator;
const S = G.small;
const DT = 1 / 240;

function run(g: GenState, seconds: number, draw = 0): void {
  for (let t = 0; t < seconds; t += DT) {
    g.draw = draw;
    stepGen(g, DT);
  }
}

/** Its button pressed (the world's rule, on a world of one generator). */
function press(g: GenState): 'start' | 'stop' | null {
  const s = { parts: { g: { id: 'g', kind: 'generator', place: 'small' } }, gens: { g } } as never;
  return genStart(s, 'g');
}

describe('the small generator', () => {
  it('starts on one press of its button with diesel in it, and runs at its governed speed', () => {
    const g = newGen(S.tank, true);
    expect(press(g)).toBe('start');
    run(g, 5);
    expect(g.running).toBe(true);
    expect(Math.abs(g.rpm - G.governed)).toBeLessThan(120);
    expect(genVolts(g)).toBeGreaterThan(G.volts * 0.93);
    expect(g.crank, 'its starter has let go').toBe(0);
  });

  it('dry, its starter turns it but it never fires; with diesel poured in, the next press starts it', () => {
    const g = newGen(0, true);
    press(g);
    run(g, 0.5);
    expect(g.rpm, 'the starter turns it').toBeGreaterThan(150);
    run(g, 5);
    expect(g.running).toBe(false);
    expect(g.rpm, 'the starter gave up and it stood still').toBeLessThan(1);
    const s = { parts: { g: { id: 'g', kind: 'generator', place: 'small' } }, gens: { g }, items: { j: { id: 'j', kind: 'jerry', place: 'held', holder: 'p', amount: 20 } } } as never;
    expect(genPour(s, 'g', 'j', 'p', 50), 'its tank takes only its own few litres').toBeCloseTo(S.tank, 6);
    run(g, 3);
    press(g);
    run(g, 5);
    expect(g.running).toBe(true);
  });

  it('the same button stops it, and it starts again after', () => {
    const g = newGen(S.tank, true);
    press(g);
    run(g, 5);
    expect(press(g)).toBe('stop');
    run(g, 5);
    expect(g.running).toBe(false);
    expect(g.rpm).toBeLessThan(1);
    expect(press(g)).toBe('start');
    run(g, 5);
    expect(g.running).toBe(true);
  });

  it('wants no oil: its sump is sealed, and no oil can be poured in', () => {
    const g = newGen(S.tank, true);
    g.oil = 0;
    press(g);
    run(g, 30);
    expect(g.running, 'no low-oil switch acts').toBe(true);
    const s = { parts: { g: { id: 'g', kind: 'generator', place: 'small' } }, gens: { g }, items: { o: { id: 'o', kind: 'engineOil', place: 'held', holder: 'p', amount: 4 } } } as never;
    expect(genPour(s, 'g', 'o', 'p', 1)).toBe(0);
  });

  it('carries the welder alone for ten minutes without tripping; the welder and the lamp together trip it', () => {
    const g = newGen(S.tank, true);
    press(g);
    run(g, 5);
    run(g, 600, G.weld.watts);
    expect(g.tripped).toBe(false);
    expect(g.running).toBe(true);
    expect(socketVolts(g)).toBeGreaterThan(G.weld.minVolts);
    run(g, 120, G.weld.watts + G.lamp.watts);
    expect(g.tripped).toBe(true);
  });

  it('runs dry: three hours or so of welding on a full tank (about 1.5 litres an hour), then it stops', () => {
    const g = newGen(S.tank, true);
    press(g);
    run(g, 5);
    let t = 0;
    // (Seconds a step here, to keep the test quick: the breaker's heat and the governor settle well within that.)
    while (g.running && t < 4 * 3600) {
      for (let k = 0; k < 240; k++) {
        g.draw = G.weld.watts;
        stepGen(g, DT);
      }
      t++;
    }
    expect(g.running).toBe(false);
    expect(t / 3600).toBeGreaterThan(2);
    expect(t / 3600).toBeLessThan(5);
  });

  it('a Scout goes out with one on her floor; started there, it powers the welder on its lead, out on the field', () => {
    const sim = new Simulation(['healthy'], ['scout'], 0);
    sim.addPlayer('p', 'Welder');
    const s = sim.state;
    const t = s.trucks['truck-1'];
    const id = smallGenId(t.id);
    const o = s.parts[id];
    expect(isSmallGen(o)).toBe(true);
    expect(o.where).toBe('carried');
    expect(o.on).toBe(t.id);
    expect(s.gens![id].fuel).toBeCloseTo(S.comesWith, 6);
    // Her weight takes it.
    sim.step([], 1 / 60);
    expect(t.cargo ?? 0).toBeGreaterThanOrEqual(S.mass);
    // Its button pressed where it rides.
    sim.step([{ playerId: 'p', targetId: t.id, control: 'genStart', value: 1, ref: id }], 1 / 60);
    for (let k = 0; k < 300; k++) sim.step([], 1 / 60);
    expect(s.gens![id].running).toBe(true);
    // The welder's lead into it, standing beside her: it stays in, and gives the welder power.
    const w = s.items.welder;
    Object.assign(w, { place: 'held', holder: 'p', hand: 1 });
    s.players.p.pose = { position: [t.pos[0] + 3, 1.6, t.pos[2]], quat: [0, 0, 0, 1] } as never;
    expect(genPlug(s, id, w.id, 'p', true)).toBe(true);
    for (let k = 0; k < 60; k++) sim.step([], 1 / 60);
    expect(w.plug, 'the lead stays in: measured from where it is on her').toBe(id);
    expect(powerFor(s, w)).toBeGreaterThan(G.weld.minVolts);
    const where: [number, number, number] = [t.pos[0] + 3, 1, t.pos[2]];
    expect(refusal({ truck: t, place: 'doorL' }, w, where, s)).toBeNull();
    // Pressed again: it stops.
    sim.step([{ playerId: 'p', targetId: t.id, control: 'genStart', value: 1, ref: id }], 1 / 60);
    for (let k = 0; k < 300; k++) sim.step([], 1 / 60);
    expect(s.gens![id].running).toBe(false);
  });

  it('one stands where it is put down, as `?smallgen=` does, and is a small one', () => {
    const sim = new Simulation(['healthy'], ['ranger']);
    const id = placeGen(sim.state, REGION.bench.x + 20, REGION.bench.z, 0, 2, true);
    expect(isSmallGen(sim.state.parts[id])).toBe(true);
    expect(sim.state.gens![id].small).toBe(true);
  });
});
