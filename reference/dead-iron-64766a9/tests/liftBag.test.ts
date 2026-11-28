import { SPECS } from '../src/sim/specs';
import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Intent } from '../src/core/intents';
import { bagPressure, bagSection } from '../src/sim/liftBag';
import { Simulation } from '../src/sim/simulation';
import { groundHeight } from '../src/sim/terrain';
import type { TruckState } from '../src/sim/world';

/**
 * The lifting bag (sim/liftBag.ts): laid flat under a truck on her side, its hose on a running
 * engine's tailpipe. On the proving ground's hard standing by the yard (x 15, z 46).
 */
const DT = 1 / 60;
const B = CONFIG.kit.bag;

/** `kind` on her right side at (15, 46), nose north (her belly faces west, her roof east); a healthy Ranger standing by to blow the bag up. */
function world(kind: string) {
  const sim = new Simulation(['healthy', 'healthy'], [kind, 'ranger']);
  sim.addPlayer('p1', 'Jack');
  const t = sim.state.trucks['truck-1'];
  const src = sim.state.trucks['truck-2'];
  const act = (control: string, value: number, extra: Partial<Intent> = {}): Intent => ({ playerId: 'p1', targetId: 'truck-2', control, value, ...extra });
  const run = (s: number, intents: Intent[] = []): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) sim.step(i === 0 ? intents : [], DT);
  };
  place(t, 15, 46, 0, Math.PI / 2, 0.4);
  place(src, 12.5, 51.5, 0);
  let id = Object.keys(sim.state.kit).find((k) => k.startsWith('bag-') && k.endsWith('@truck-1'));
  if (!id) {
    id = 'bag-1@truck-1';
    sim.state.kit[id] = { id, kind: 'bag', place: 'stowed', on: 'truck-1', holder: null, hand: 1, at: [0, 0], yaw: 0, health: 1, sink: 0, load: 0, full: false, last: -9, anchor: null, ends: [null, null] };
  }
  run(4);
  return { sim, t, src, act, run, id };
}

function place(t: TruckState, x: number, z: number, yaw: number, roll = 0, lift = 0): void {
  const cy = Math.cos(yaw / 2);
  const sy = Math.sin(yaw / 2);
  const cr = Math.cos(-roll / 2);
  const sr = Math.sin(-roll / 2);
  t.quat = [-sy * sr, sy * cr, cy * sr, cy * cr];
  t.pos = [x, groundHeight(x, z) + t.pos[1] - groundHeight(t.pos[0], t.pos[2]) + lift, z];
  t.vel = [0, 0, 0];
  t.angVel = [0, 0, 0];
}

const upright = (t: TruckState): number => 1 - 2 * (t.quat[0] * t.quat[0] + t.quat[2] * t.quat[2]);

/** The bag laid under her side `out` m toward her roof from her middle, its hose on the Ranger's stack, the Ranger started and her hand throttle set. */
function rigged(kind: string, out = 0, throttle = 0.6) {
  const w = world(kind);
  w.run(8);
  w.run(0.1, [w.act('kitTake', 1, { ref: w.id })]);
  // (Under her lower side, `out` m from her middle toward her roof: east.)
  w.run(0.1, [w.act('bagLay', 1, { ref: w.id, args: [w.t.pos[0] + out, w.t.pos[2] + 0.2, 0] })]);
  w.run(0.1, [w.act('bagHose', 1, { ref: `${w.id}|truck-2` })]);
  w.run(4, [w.act('board', 1), w.act('master', 1), w.act('starter', 1)]);
  w.run(0.1, [w.act('starter', 0), w.act('handThrottle', throttle)]);
  return w;
}

describe('the lifting bag', () => {
  it('pushes hardest flat and less as it rounds: the squashed tube', () => {
    const low = bagSection(0.1);
    const high = bagSection(0.6);
    expect(low.flat).toBeGreaterThan(high.flat * 3);
    // Full round, no flat at all.
    expect(bagSection(B.diameter).flat).toBeCloseTo(0, 5);
    // Gas for a full round bag at the air's pressure: no pressure; squashed, it rises.
    const round = B.length * bagSection(B.diameter).area;
    expect(bagPressure(round, B.diameter)).toBeCloseTo(0, 3);
    expect(bagPressure(round, 0.4)).toBeGreaterThan(10000);
  });

  it('is laid and its hose goes on a running engine’s tailpipe', () => {
    const w = rigged('scout');
    const k = w.sim.state.kit[w.id];
    expect(k.place).toBe('rigged');
    expect(k.ends[0]).toBe('truck-2/exhaust');
    expect(w.src.engine.running).toBe(true);
  });

  it('rights a Scout lying on her side, blown up by an engine’s exhaust', () => {
    const w = rigged('scout');
        expect(Math.abs(upright(w.t))).toBeLessThan(0.35);
    let most = 0;
    for (let i = 0; i < 60 && upright(w.t) < 0.95; i++) {
      w.run(1);
      most = Math.max(most, w.sim.state.kit[w.id].load);
    }
    w.run(4);
    expect(upright(w.t)).toBeGreaterThan(0.95);
    expect(w.t.wheels.filter((x) => x.contact).length).toBe(4);
    expect(most).toBeGreaterThan(1000);
  });

  it('a Scout alone rights herself on her own exhaust: hose on her own tailpipe, started on her side, left running', () => {
    const w = world('scout');
    w.run(8);
    const own = (control: string, value: number, extra: Partial<Intent> = {}): Intent => ({ ...w.act(control, value, extra), targetId: 'truck-1' });
    w.run(0.1, [own('kitTake', 1, { ref: w.id })]);
    w.run(0.1, [own('bagLay', 1, { ref: w.id, args: [w.t.pos[0] + 0.2, w.t.pos[2] + 0.2, 0] })]);
    w.run(0.1, [own('bagHose', 1, { ref: `${w.id}|truck-1` })]);
    expect(w.sim.state.kit[w.id].ends[0]).toBe('truck-1/exhaust');
    // In through her door (uppermost), master on, stop knob in, the starter until she fires.
    w.run(0.1, [own('board', 1)]);
    w.run(0.1, [own('master', 1)]);
    w.run(0.1, [own('stop', 0)]);
    w.run(0.1, [own('starter', 1)]);
    for (let i = 0; i < 8 && !w.t.engine.running; i++) w.run(1);
    w.run(0.1, [own('starter', 0), own('handThrottle', 0.6)]);
    expect(w.t.engine.running).toBe(true);
    // Out again, and she fills her own bag.
    w.run(0.1, [own('leave', 1)]);
    expect(w.t.driver).toBeNull();
    for (let i = 0; i < 40 && upright(w.t) < 0.95; i++) w.run(1);
    w.run(3);
    expect(upright(w.t)).toBeGreaterThan(0.95);
    expect(w.t.wheels.filter((x) => x.contact).length).toBe(4);
  });

  it('lifts her as fast as the exhaust fills it, not in a jump', () => {
    const w = rigged('scout', 0.8);
    let last = upright(w.t);
    let jump = 0;
    let lifted = false;
    for (let i = 0; i < 40 && upright(w.t) < 0.6; i++) {
      w.run(0.5);
      jump = Math.max(jump, upright(w.t) - last);
      last = upright(w.t);
      lifted ||= w.sim.state.kit[w.id].load > 1000;
    }
    expect(lifted).toBe(true);
    // (A tenth of the way up at most in any half second, while the bag carries her.)
    expect(jump).toBeLessThan(0.25);
  });

  it('with no engine running it does not fill; with the hose off it lets her down', () => {
    const w = world('scout');
    w.run(0.1, [w.act('kitTake', 1, { ref: w.id })]);
    w.run(0.1, [w.act('bagLay', 1, { ref: w.id, args: [15.6, 46.2, 0] })]);
    w.run(0.1, [w.act('bagHose', 1, { ref: `${w.id}|truck-2` })]);
    w.run(10);
    expect(w.sim.state.kit[w.id].gas ?? 0).toBe(0);
    expect(Math.abs(upright(w.t))).toBeLessThan(0.35);
    // Started, it fills; the hose taken off, its gas goes.
    w.run(4, [w.act('board', 1), w.act('master', 1), w.act('starter', 1)]);
    w.run(4, [w.act('starter', 0), w.act('handThrottle', 0.3)]);
    const filled = w.sim.state.kit[w.id].gas ?? 0;
    expect(filled).toBeGreaterThan(0.05);
    w.run(0.1, [w.act('kitTake', 0, { ref: w.id, args: [1] })]);
    expect(w.sim.state.kit[w.id].place).toBe('held');
    w.run(0.1, [w.act('kitLay', 0, { ref: w.id, args: [15.6, 46.2, 0] })]);
    w.run(15);
    expect(w.sim.state.kit[w.id].gas ?? 0).toBeLessThan(filled * 0.1);
  });

  it('will not hose onto a tailpipe beyond its hose', () => {
    const w = world('scout');
    w.run(0.1, [w.act('kitTake', 1, { ref: w.id })]);
    w.run(0.1, [w.act('bagLay', 1, { ref: w.id, args: [30, 46.2, 0] })]);
    w.run(0.1, [w.act('bagHose', 1, { ref: `${w.id}|truck-2` })]);
    expect(w.sim.state.kit[w.id].place).toBe('held');
  });

  it('a Ranger on her side is lifted but not turned over: too heavy for its round height', () => {
    const w = rigged('ranger', 0.9, 0.9);
    let most = -1;
    for (let i = 0; i < 40; i++) {
      w.run(1);
      most = Math.max(most, upright(w.t));
    }
    expect(w.sim.state.kit[w.id].load).toBeGreaterThan(0);
    expect(upright(w.t)).toBeLessThan(0.6);
  });
});

describe('where a lifting bag is carried', () => {
  it('every kind that carries kit has a place for one, on her (change set 223: only the Scout had)', () => {
    for (const [kind, spec] of Object.entries(SPECS)) {
      // (Not the workshop crane: she carries nothing.)
      if (spec.crane?.hand) continue;
      const at = (spec.kitStow as unknown as { bag?: number[] }).bag;
      expect(at, kind).toBeTruthy();
      expect(at!.every(Number.isFinite), kind).toBe(true);
    }
  });
});
