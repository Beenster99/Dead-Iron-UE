import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { homeOnDeck } from '../src/sim/deck';
import { Simulation } from '../src/sim/simulation';
import { SPECS } from '../src/sim/specs';
import { designToWorld, newTruck } from '../src/sim/vehicle';

/**
 * A tank driven up the Cromarty Sixty's ramps under her own power (owner, 24 Nov 2026: "once I
 * get to the very front ... it kind of locked into place. And I wasn't able to turn the engine
 * off, and I wasn't able to get back in it to take it off again"). At the headboard the straps
 * take her (`carried`: she is not stepped as a vehicle). What the driver can still do:
 * her engine goes on (stop knob, master switch, throttle: sim/engine.ts `stepStrapped`), and
 * with her handbrake off, no straps on her and the ramps down, he can drive her off again.
 */
const DT = 1 / 60;

function loaded() {
  const sim = new Simulation(['healthy'], ['surveyor']);
  sim.addPlayer('p1', 'Driver');
  const tug = sim.state.trucks['truck-1'];
  Object.assign(tug, newTruck('truck-1', 90, 150, 0, 'healthy', 0, undefined, 'surveyor'));
  const TR = SPECS.sixty.trailer!;
  const hook = designToWorld(tug, SPECS.surveyor.towPoints.rear);
  sim.state.trucks.trailer = newTruck('trailer', 90, hook[2] + TR.bar - TR.pivot[2], 0, 'healthy', 0, undefined, 'sixty');
  const trailer = sim.state.trucks.trailer;
  const foot = designToWorld(trailer, [0, 0, SPECS.sixty.deck!.rail[0][0]]);
  sim.state.trucks.tank = newTruck('tank', 90, foot[2] + 14, 0, 'healthy', 0, undefined, 'thane');
  const tank = sim.state.trucks.tank;
  const act = (control: string, value = 1, target = 'tank'): Intent => ({ playerId: 'p1', targetId: target, control, value });
  const run = (s: number, intents: Intent[] = []): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) sim.step(i === 0 ? intents : [], DT);
  };
  // Driven up her own ramps from behind, in second gear, to the headboard.
  run(1, [act('handbrake', 0), act('ramps', 1, 'trailer')]);
  run(0.5, [act('board'), act('master'), act('starter')]);
  run(4);
  run(DT, [act('starter', 0)]);
  run(DT, [act('gear', 2), act('throttle', 1)]);
  for (let t = 0; t < 120 && !tank.carried; t += DT) run(DT);
  return { sim, tank, trailer, act, run };
}

describe('a tank strapped on the trailer by driving up to the headboard', () => {
  it('is carried home on the deck, still with her driver and her engine running', () => {
    const w = loaded();
    expect(w.tank.carried?.by).toBe('trailer');
    expect(homeOnDeck(w.trailer, w.tank)).toBe(true);
    expect(w.tank.driver).toBe('p1');
    expect(w.tank.engine.running).toBe(true);
  });

  it('her revs follow the throttle, and the stop knob stops her engine (it used to stay frozen at the revs she was strapped at)', () => {
    const w = loaded();
    w.run(3);
    const wide = w.tank.engine.rpm;
    expect(wide, 'full throttle with nothing to pull').toBeGreaterThan(1500);
    w.run(4, [w.act('throttle', 0)]);
    expect(w.tank.engine.rpm, 'throttle shut').toBeLessThan(wide * 0.6);
    expect(w.tank.engine.running).toBe(true);
    w.run(DT, [w.act('stop', 1)]);
    w.run(10);
    expect(w.tank.engine.running, 'stopped with the knob').toBe(false);
    expect(w.tank.engine.rpm).toBe(0);
    expect(w.tank.carried?.by, 'still strapped').toBe('trailer');
  });

  it('she can be started again with the starter after the stop knob', () => {
    const w = loaded();
    w.run(DT, [w.act('throttle', 0), w.act('stop', 1)]);
    w.run(10);
    expect(w.tank.engine.running).toBe(false);
    w.run(DT, [w.act('stop', 0), w.act('starter', 1)]);
    w.run(4);
    w.run(DT, [w.act('starter', 0)]);
    w.run(2);
    expect(w.tank.engine.running, 'started again on the deck').toBe(true);
  });

  it('she can be left and boarded again while strapped', () => {
    const w = loaded();
    w.run(DT, [w.act('throttle', 0), w.act('leave')]);
    expect(w.tank.driver).toBeNull();
    w.run(DT, [w.act('board')]);
    expect(w.tank.driver).toBe('p1');
  });

  it('stays put with her handbrake on, whatever the driver asks of her', () => {
    const w = loaded();
    w.run(DT, [w.act('throttle', 0), w.act('handbrake', 1)]);
    w.run(2, [w.act('gear', -1), w.act('throttle', 1)]);
    w.run(10);
    expect(w.tank.carried?.by).toBe('trailer');
  });

  it('stays put with the ramps up', () => {
    const w = loaded();
    w.run(DT, [w.act('throttle', 0), w.act('ramps', 0, 'trailer')]);
    w.run(2, [w.act('gear', -1), w.act('throttle', 1)]);
    w.run(10);
    expect(w.tank.carried?.by).toBe('trailer');
  });

  it('stays put when the driver asks for the gear that takes her INTO the headboard', () => {
    const w = loaded();
    w.run(5, [w.act('gear', 2), w.act('throttle', 1)]);
    expect(w.tank.carried?.by).toBe('trailer');
  });

  it('is driven off again, down the ramps on her own tracks: handbrake off, reverse, throttle', () => {
    const w = loaded();
    w.run(2, [w.act('throttle', 0), w.act('gear', 0)]);
    expect(w.tank.carried?.by, 'strapped until she is asked to go').toBe('trailer');
    w.run(DT, [w.act('gear', -1), w.act('throttle', 1)]);
    for (let t = 0; t < 90 && (w.tank.carried || w.tank.pos[2] - w.trailer.pos[2] < 12); t += 0.5) w.run(0.5);
    expect(w.tank.carried, 'let go').toBeNull();
    expect(w.tank.pos[2] - w.trailer.pos[2], 'past the ramps behind the trailer').toBeGreaterThan(11);
    // Down on the ground again, and not strapped again once she is off.
    w.run(5, [w.act('throttle', 0), w.act('brake', 1)]);
    expect(w.tank.carried).toBeNull();
    expect(w.tank.pos[1]).toBeLessThan(2);
    expect(w.tank.driver, 'still at her controls').toBe('p1');
  });
});
