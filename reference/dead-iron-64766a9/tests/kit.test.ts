import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { DigMap } from '../src/sim/dig';
import { groundHeight } from '../src/sim/terrain';
import { designToWorld } from '../src/sim/vehicle';
import type { KitPiece, TruckState } from '../src/sim/world';
import { keepLine, startEngine, worldAt } from './helpers';

/**
 * The recovery kit (sim/kit.ts): planks and the shovel, on the proving ground. Lane A's bog
 * is round (0, -100); lane D (x = 90) is hard standing.
 */
type W = ReturnType<typeof worldAt>;
const kit = (w: W, kind: string): KitPiece[] => Object.values(w.sim.state.kit).filter((k) => k.kind === kind);
const lay = (k: KitPiece, x: number, z: number, yaw = 0): void => void Object.assign(k, { place: 'laid', holder: null, at: [x, z], yaw, sink: 0 });
const wheelAt = (t: TruckState, i: number): [number, number] => {
  const A = CONFIG.truck.axles;
  const p = designToWorld(t, [(i % 2 ? 1 : -1) * A.front.halfTrack, 0, i < 2 ? A.front.z : A.rear.z]);
  return [p[0], p[2]];
};
/** Lay her four planks ahead of her four wheels (she faces north: ahead is -z), each a little under its tyre. */
const plankHerWheels = (w: W): void => {
  const P = CONFIG.kit.plank;
  kit(w, 'plank').forEach((k, i) => {
    const [x, z] = wheelAt(w.truck(), i);
    lay(k, x, z - P.length / 2 + P.tuck);
  });
};
/** Bedded down in the bog: four-wheel drive, low range, the differential locked, first gear, until she stops. */
function bogged(): W {
  const w = worldAt(0, -62);
  startEngine(w);
  for (const [c, v] of [['handbrake', 0], ['fourWD', 1], ['range', 0], ['diffLock', 1], ['gear', 1], ['throttle', 1]] as [string, number][]) w.set(c, v);
  w.run(120, keepLine(w, 0));
  return w;
}

describe('the recovery kit', () => {
  it('each truck carries four planks and a shovel, stowed; a hand takes one, lays it, takes it up and puts it back', () => {
    const w = worldAt(90, 100);
    expect(kit(w, 'plank').length).toBe(4);
    expect(kit(w, 'shovel').length).toBe(1);
    const id = kit(w, 'plank')[0].id;
    const k = () => w.sim.state.kit[id];
    const act = (control: string, value: number, args?: number[]) => w.sim.step([{ playerId: 'p1', targetId: 'truck-1', control, value, ref: id, args }], 1 / 60);
    act('kitTake', 1);
    expect(k().place).toBe('held');
    expect(k().holder).toBe('p1');
    // Someone else cannot lay what you hold.
    w.sim.step([{ playerId: 'p2', targetId: 'truck-1', control: 'kitLay', value: 1, ref: id, args: [80, 100, 0] }], 1 / 60);
    expect(k().place).toBe('held');
    act('kitLay', 1, [84, 100, 0.5]);
    expect(k().place).toBe('laid');
    expect(k().at).toEqual([84, 100]);
    act('kitTake', 0);
    expect(k().hand).toBe(0);
    act('kitStow', 1);
    expect(k().place).toBe('stowed');
    expect(k().on).toBe('truck-1');
  });

  it('a wheel on a plank stands on its top, on firm wood', () => {
    const w = worldAt(0, -100);
    w.run(3);
    const sunk = w.truck().wheels[0].sink;
    expect(sunk).toBeGreaterThan(0.05); // standing in the bog she has settled in
    const high = w.truck().pos[1];
    for (let i = 0; i < 4; i++) lay(kit(w, 'plank')[i], ...wheelAt(w.truck(), i));
    w.run(3);
    const t = w.truck();
    expect(t.pos[1] - high).toBeGreaterThan(0.04); // lifted onto them
    expect(t.wheels.every((x) => x.soft < 0.05)).toBe(true);
    // And the planks have settled into the bog under her, a little: far less than her tyres did.
    const sink = kit(w, 'plank')[0].sink;
    expect(sink).toBeGreaterThan(0.005);
    expect(sink).toBeLessThan(sunk);
  });

  it('planks ahead of the wheels get a bogged truck moving, where without them she only digs', () => {
    const without = bogged();
    const z0 = without.truck().pos[2];
    without.run(12, keepLine(without, 0));
    expect(z0 - without.truck().pos[2]).toBeLessThan(0.4);

    const w = bogged();
    const z1 = w.truck().pos[2];
    plankHerWheels(w);
    w.run(12, keepLine(w, 0));
    expect(z1 - w.truck().pos[2]).toBeGreaterThan(1.5);
  });

  it('the shovel takes a spadeful out and throws it: a hole here, a heap there, one stroke at a time', () => {
    const w = worldAt(90, 100);
    const id = kit(w, 'shovel')[0].id;
    const act = (control: string, args?: number[]) => w.sim.step([{ playerId: 'p1', targetId: 'truck-1', control, value: 1, ref: id, args }], 1 / 60);
    const dig = w.sim.dig;
    act('shovel', [80, 100]);
    expect(dig.heightAt(80, 100)).toBe(0); // not in the hand
    act('kitTake');
    act('shovel', [80, 100]);
    expect(dig.heightAt(80, 100)).toBeLessThan(-0.06);
    expect(w.sim.state.kit[id].full).toBe(true);
    // At once again: nothing (a stroke takes its time).
    act('shovel', [83, 100]);
    expect(dig.heightAt(83, 100)).toBe(0);
    w.run(1);
    act('shovel', [83, 100]);
    expect(dig.heightAt(83, 100)).toBeGreaterThan(0.06);
    expect(w.sim.state.kit[id].full).toBe(false);
    // Thrown back into the hole, it fills it.
    w.run(1);
    act('shovel', [86, 100]);
    w.run(1);
    act('shovel', [80, 100]);
    expect(Math.abs(dig.heightAt(80, 100))).toBeLessThan(0.005);
    // Another player's copy of the ground comes out the same from what the host sends.
    const copy = new DigMap();
    for (let k = 0; k + 2 < dig.outbox.length; k += 3) copy.apply(dig.outbox[k], dig.outbox[k + 1], dig.outbox[k + 2]);
    for (const x of [80, 80.2, 83, 83.3, 86]) expect(copy.heightAt(x, 100)).toBe(dig.heightAt(x, 100));
  });

  /** A trench across lane D at z = 80, dug with the shovel's own strokes: about 0.45 m deep, 0.6 m wide. */
  function trench(w: W): void {
    for (let n = 0; n < 6; n++) for (let x = 86; x <= 94; x += 0.2) w.sim.dig.spade(x, 80, false);
  }
  const crawl = (w: W): void => {
    startEngine(w);
    for (const [c, v] of [['handbrake', 0], ['range', 0], ['gear', 1], ['handThrottle', 0.25]] as [string, number][]) w.set(c, v);
  };

  it('a pair of planks bridges a trench: the wheels cross on them and do not drop in', () => {
    const lowest = (planked: boolean): { low: number; w: W } => {
      const w = worldAt(90, 86);
      trench(w);
      expect(w.sim.dig.heightAt(90, 80)).toBeLessThan(-0.35);
      if (planked) kit(w, 'plank').forEach((k, i) => lay(k, 90 + (i % 2 ? 0.95 : -0.95), 80 + (i < 2 ? 0 : 0.0)));
      crawl(w);
      let low = Infinity;
      // (The front axle is 1.95 m ahead of her middle: it is over the trench as she passes z = 81.95.)
      w.run(14, (t) => {
        const y = designToWorld(t, [0, 0, CONFIG.truck.axles.front.z])[1] - groundHeight(90, 86);
        if (t.pos[2] < 83 && t.pos[2] > 80.5) low = Math.min(low, y);
        keepLine(w, 90)(t);
      });
      return { low, w };
    };
    const bare = lowest(false);
    const bridged = lowest(true);
    expect(bare.low).toBeLessThan(-0.12); // her nose dips as the front wheels drop in
    expect(bridged.low).toBeGreaterThan(-0.05);
    // At a crawl a Ranger's wheel is within what a plank takes across a gap: they are whole.
    expect(kit(bridged.w, 'plank').every((k) => k.health > 0.5)).toBe(true);
  });

  it('a plank across a gap tires with each crossing, and a tired one breaks; a broken plank holds nothing up', () => {
    const w = worldAt(90, 86);
    trench(w);
    kit(w, 'plank').forEach((k, i) => lay(k, 90 + (i % 2 ? 0.95 : -0.95), 80));
    // (Nearly done: the two under the left wheels have been crossed many times.)
    kit(w, 'plank').forEach((k, i) => (k.health = i % 2 ? 1 : 0.01));
    crawl(w);
    let cracked = false;
    let low = Infinity;
    w.run(16, (t) => {
      keepLine(w, 90)(t);
      cracked ||= w.sim.state.events.some((e) => e.kind === 'crack');
      if (t.pos[2] < 83 && t.pos[2] > 80.5) low = Math.min(low, designToWorld(t, [-0.95, 0, CONFIG.truck.axles.front.z])[1] - groundHeight(90, 86));
    });
    expect(cracked).toBe(true);
    expect(kit(w, 'plank').filter((k) => k.health <= 0).length).toBeGreaterThan(0);
    expect(kit(w, 'plank').filter((k) => k.health > 0.5).length).toBe(2); // the sound pair under her right wheels came through
    expect(low).toBeLessThan(-0.1); // her left front wheel went down into the trench
  });

  it('far too much on a plank breaks it at once: twice what it takes across a gap, in under half a second', () => {
    const w = worldAt(90, 100);
    const k = kit(w, 'plank')[0];
    lay(k, 80, 100);
    let ticks = 0;
    while (k.health > 0 && ticks < 600) {
      k.load = CONFIG.kit.plank.bridgeLoad * 2;
      k.full = true; // (the wheel that loaded it was over a gap)
      w.sim.step([], 1 / 60);
      ticks++;
    }
    expect(ticks).toBeLessThan(30);
    // On the ground the same load is nothing to it.
    const g = kit(w, 'plank')[1];
    lay(g, 84, 100);
    for (let n = 0; n < 120; n++) {
      g.load = CONFIG.kit.plank.bridgeLoad * 1.5;
      w.sim.step([], 1 / 60);
    }
    expect(g.health).toBe(1);
  });
});
