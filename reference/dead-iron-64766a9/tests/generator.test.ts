import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { genVolts, newGen, placeGen, pushPace, stepGen } from '../src/sim/generator';
import { orderPart } from '../src/sim/shop';
import { Simulation } from '../src/sim/simulation';
import type { GenState } from '../src/sim/world';

/**
 * The field generator's engine (sim/generator.ts, CONFIG.generator; docs/GENERATOR_PLAN.md GE1):
 * started by hand with its pull cord, governed, fed by gravity from its tank, stopped by its stop
 * lever, by running dry, or by its low-oil switch.
 */
const G = CONFIG.generator;
const DT = 1 / 240;

/** Run it `seconds`. */
function run(g: GenState, seconds: number, each?: (g: GenState) => void): void {
  for (let t = 0; t < seconds; t += DT) {
    stepGen(g, DT);
    each?.(g);
  }
}

/** One pull of its cord at `speed` m/s, to the cord's end, then let go. */
function pull(g: GenState, speed: number): void {
  g.pull = speed;
  g.puller = 'p1';
  for (let t = 0; t < 2 && g.cord < G.cord.length; t += DT) stepGen(g, DT);
  g.pull = 0;
  g.puller = null;
}

function fuelled(): GenState {
  const g = newGen(G.tank);
  run(g, 3);
  return g;
}

describe('the field generator', () => {
  it('starts on a brisk pull with the decompressor set, and runs at its governed speed', () => {
    const g = fuelled();
    g.decomp = true;
    pull(g, 3);
    expect(g.decomp, 'the decompressor drops partway').toBe(false);
    run(g, 6);
    expect(g.running).toBe(true);
    expect(Math.abs(g.rpm - G.governed)).toBeLessThan(120);
    expect(genVolts(g)).toBeGreaterThan(G.volts * 0.93);
  });

  it('will not start pulled against compression, nor on a weak pull', () => {
    const g = fuelled();
    pull(g, 3);
    run(g, 2);
    expect(g.running, 'no decompressor: compression holds it').toBe(false);
    const h = fuelled();
    h.decomp = true;
    pull(h, 0.8);
    run(h, 2);
    expect(h.running, 'a weak pull: too slow to fire').toBe(false);
    expect(h.rpm).toBeLessThan(5);
  });

  it('will not start dry, and stops when its tank runs dry; filled, it starts again', () => {
    const dry = newGen(0);
    dry.decomp = true;
    pull(dry, 3);
    run(dry, 2);
    expect(dry.running).toBe(false);
    const g = newGen(0.01);
    run(g, 3);
    g.decomp = true;
    pull(g, 3);
    let ran = 0;
    run(g, 600, (x) => (ran += x.running ? DT : 0));
    expect(ran, 'it ran a while').toBeGreaterThan(20);
    expect(g.running, 'then stopped').toBe(false);
    expect(g.fuel).toBe(0);
    g.fuel = 2;
    run(g, 4);
    g.decomp = true;
    pull(g, 3);
    run(g, 4);
    expect(g.running).toBe(true);
  });

  it('stops on its stop lever and runs down', () => {
    const g = fuelled();
    g.decomp = true;
    pull(g, 3);
    run(g, 5);
    g.stop = true;
    run(g, 6);
    expect(g.running).toBe(false);
    expect(g.rpm).toBe(0);
  });

  it('starts low on oil, then its low-oil switch stops it', () => {
    const g = fuelled();
    g.oil = G.sump * G.oilLow * 0.5;
    g.decomp = true;
    pull(g, 3);
    let ran = 0;
    run(g, 12, (x) => (ran += x.running ? DT : 0));
    expect(ran).toBeGreaterThan(G.oilTrip * 0.8);
    expect(ran).toBeLessThan(G.oilTrip + 1.5);
    expect(g.running).toBe(false);
  });

  it('burns fuel and counts its hours while it runs', () => {
    const g = fuelled();
    g.decomp = true;
    pull(g, 3);
    run(g, 60);
    expect(g.fuel).toBeLessThan(G.tank);
    expect(G.tank - g.fuel).toBeLessThan(0.05);
    expect(g.hours * 3600).toBeGreaterThan(55);
  });

  it('is pushed at a walk on firm ground, slowly on soft, not at all in a bog', () => {
    expect(pushPace(0, 1.5)).toBe(1);
    const soft = pushPace(0.25, 1.5);
    expect(soft).toBeGreaterThan(0.2);
    expect(soft).toBeLessThan(0.9);
    expect(pushPace(0.8, 1.5)).toBe(0);
  });

  it('holds its cord out while the handle is held still; let go, it winds back', () => {
    const g = fuelled();
    g.puller = 'p1';
    g.pull = 2;
    run(g, 0.2);
    const out = g.cord;
    expect(out).toBeGreaterThan(0.2);
    g.pull = 0;
    run(g, 0.5);
    expect(g.cord).toBeCloseTo(out, 5);
    g.puller = null;
    run(g, 1);
    expect(g.cord).toBe(0);
  });

  it('is worked through the world: diesel poured from a held jerry can, the lever, the cord; bought from the board', () => {
    const sim = new Simulation();
    sim.addPlayer('p1', 'Tester');
    const id = placeGen(sim.state, 5, 5, 0, 0);
    const can = Object.values(sim.state.items).find((it) => it.kind === 'jerry')!;
    Object.assign(can, { place: 'held', holder: 'p1', hand: 1 });
    const before = can.amount;
    const act = (control: string, value: number, ref = id) => sim.step([{ playerId: 'p1', targetId: '', control, value, ref }], 1 / 60);
    act('genPour', 3, `${id}|${can.id}`);
    expect(sim.state.gens![id].fuel).toBeCloseTo(3, 5);
    expect(can.amount).toBeCloseTo(before - 3, 5);
    for (let i = 0; i < 180; i++) act('genPour', 0);
    act('genDecomp', 1);
    expect(sim.state.gens![id].decomp).toBe(true);
    for (let i = 0; i < 30; i++) act('genPull', 3);
    act('genPull', -1);
    for (let i = 0; i < 360; i++) sim.step([], 1 / 60);
    expect(sim.state.gens![id].running).toBe(true);
    act('genStop', 1);
    for (let i = 0; i < 600; i++) sim.step([], 1 / 60);
    expect(sim.state.gens![id].running).toBe(false);
    // From the board: dry, its sump full, for its price.
    sim.state.rewards!.total = 5000;
    const bought = orderPart(sim.state, 'generator', 'set', false);
    expect(bought).toBeTruthy();
    sim.step([], 1 / 60);
    expect(sim.state.gens![bought!].fuel).toBe(0);
    expect(sim.state.gens![bought!].oil).toBe(G.sump);
    expect(sim.state.rewards!.total).toBe(5000 - G.price);
  });
});
