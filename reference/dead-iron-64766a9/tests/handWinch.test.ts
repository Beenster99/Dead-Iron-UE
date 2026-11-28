import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Intent } from '../src/core/intents';
import { Simulation } from '../src/sim/simulation';
import { groundHeight } from '../src/sim/terrain';
import type { TruckState } from '../src/sim/world';

/**
 * The hand winch (sim/handWinch.ts): slung round a post, its hook on a truck's tow point, its
 * lever swung. On the proving ground's hard standing by the yard's post (`post-7`, x 6, z 46).
 */
const DT = 1 / 60;
const W = CONFIG.kit.puller;

function world(kind: string): { sim: Simulation; t: TruckState; run: (s: number, intents?: Intent[]) => void; act: (control: string, value: number, extra?: Partial<Intent>) => Intent; id: string } {
  const sim = new Simulation(['healthy'], [kind]);
  sim.addPlayer('p1', 'Hauler');
  const t = sim.state.trucks['truck-1'];
  // (A Ranger carries none: one off the shelves, for her.)
  let id = Object.keys(sim.state.kit).find((k) => k.startsWith('puller-'));
  if (!id) {
    id = 'puller-1@truck-1';
    sim.state.kit[id] = { id, kind: 'puller', place: 'stowed', on: 'truck-1', holder: null, hand: 1, at: [0, 0], yaw: 0, health: 1, sink: 0, load: 0, full: false, last: -9, anchor: null, ends: [null, null] };
  }
  const act = (control: string, value: number, extra: Partial<Intent> = {}): Intent => ({ playerId: 'p1', targetId: 'truck-1', control, value, ...extra });
  const run = (s: number, intents: Intent[] = []): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) sim.step(i === 0 ? intents : [], DT);
  };
  return { sim, t, run, act, id };
}

/** Puts a truck at (x, z) with a heading (rad about +y, 0 north) and a roll (rad about her own length; +90 degrees lays her on her right side). */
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

/** How upright she is: 1 on her wheels, 0 on her side, -1 on her roof. */
const upright = (t: TruckState): number => 1 - 2 * (t.quat[0] * t.quat[0] + t.quat[2] * t.quat[2]);

/** On her right side, nose north, her belly facing the post 9 m west of her; the winch slung round it and hooked on her uppermost rail. */
function rigged(kind: string, point = 'left'): ReturnType<typeof world> {
  const w = world(kind);
  place(w.t, 15, 46, 0, Math.PI / 2, 0.4);
  w.run(4);
  w.run(0.1, [w.act('kitTake', 1, { ref: w.id })]);
  w.run(0.1, [w.act('pullerSling', 1, { ref: `${w.id}|post-7` })]);
  w.run(0.1, [w.act('pullerHook', 1, { ref: `${w.id}|truck-1/${point}` })]);
  return w;
}

/** `n` swings of the lever (`dir` 1 in, -1 out), one every `gap` s; the most the wire pulled meanwhile. */
function swing(w: ReturnType<typeof world>, n: number, dir = 1, gap = 0.4): number {
  let most = 0;
  for (let i = 0; i < n; i++) {
    w.run(gap, [w.act('haul', dir, { ref: w.id })]);
    most = Math.max(most, w.sim.state.kit[w.id].load);
  }
  return most;
}

describe('the hand winch', () => {
  it('rigs: slung round a post, its hook on a tow point, the wire hand-tight', () => {
    const w = rigged('scout');
    const k = w.sim.state.kit[w.id];
    expect(k.place).toBe('rigged');
    expect(k.anchor).toBe('post-7');
    expect(k.ends[0]).toBe('truck-1/left');
    expect(k.cable).toBeGreaterThan(7);
    expect(k.cable).toBeLessThan(W.cable);
    // Hand-tight: no pull yet to speak of.
    expect(k.load).toBeLessThan(2000);
  });

  it('rights a Scout lying on her side, a swing of the lever at a time', () => {
    const w = rigged('scout');
    expect(Math.abs(upright(w.t))).toBeLessThan(0.3);
    const most = swing(w, 140);
    w.run(4);
    expect(upright(w.t)).toBeGreaterThan(0.95);
    expect(w.t.wheels.filter((x) => x.contact).length).toBe(4);
    // A person on the lever never made it pull much past its rating.
    expect(most).toBeLessThan(W.rated * 1.4);
  });

  it('hooks on a Ranger too, but will not right her: its shear pin breaks, and she stays on her side', () => {
    const w = rigged('ranger');
    expect(w.sim.state.kit[w.id].place).toBe('rigged');
    const x0 = w.t.pos[0];
    const most = swing(w, 140);
    // (Nor drag her along the ground: she holds by her friction, but for what tipping a little moves her.)
    expect(x0 - w.t.pos[0]).toBeLessThan(2);
    w.run(2);
    expect(Math.abs(upright(w.t))).toBeLessThan(0.35);
    // The pin went at its rating: the winch lies broken, off its tree.
    const k = w.sim.state.kit[w.id];
    expect(k.health).toBe(0);
    expect(k.place).toBe('laid');
    expect(most).toBeGreaterThan(W.rated * 0.8);
    expect(most).toBeLessThan(W.shear * 1.4);
    expect(w.t.haul ?? []).toHaveLength(0);
  });

  it('on a big truck standing on her wheels, a light pull moves her (a nudge on the brakes off), within its pin', () => {
    const w = world('drover');
    place(w.t, 15, 46, -Math.PI / 2);
    w.run(2, [w.act('handbrake', 0)]);
    const x0 = w.t.pos[0];
    w.run(0.1, [w.act('kitTake', 1, { ref: w.id })]);
    w.run(0.1, [w.act('pullerSling', 1, { ref: `${w.id}|post-7` })]);
    w.run(0.1, [w.act('pullerHook', 1, { ref: `${w.id}|truck-1/front` })]);
    expect(w.sim.state.kit[w.id].place).toBe('rigged');
    swing(w, 60);
    expect(w.sim.state.kit[w.id].health).toBeGreaterThan(0);
    expect(x0 - w.t.pos[0]).toBeGreaterThan(1);
  });

  it('lets out from the other lever, and the hook taken off leaves no pull on her', () => {
    const w = rigged('ranger');
    // (Swung until the wire pulls, short of its pin.)
    for (let i = 0; i < 120 && w.sim.state.kit[w.id].load < 6000; i++) swing(w, 1);
    expect(w.t.haul?.length).toBe(1);
    swing(w, 40, -1);
    expect(w.sim.state.kit[w.id].load).toBeLessThan(200);
    w.run(0.1, [w.act('kitTake', 1, { ref: w.id })]);
    const k = w.sim.state.kit[w.id];
    expect(k.place).toBe('held');
    expect(k.anchor).toBe('post-7'); // still slung round it
    w.run(0.1);
    expect(w.t.haul ?? []).toHaveLength(0);
    // Let go away from a tow point: it comes off the post and lies there.
    w.run(0.1, [w.act('kitLay', 1, { ref: w.id, args: [10, 46, 0] })]);
    expect(w.sim.state.kit[w.id].anchor).toBeNull();
  });

  it('will not hook on beyond its wire, nor sling round a post already taken', () => {
    const w = world('scout');
    place(w.t, 6 + W.cable + 6, 46, 0);
    w.run(1);
    w.run(0.1, [w.act('kitTake', 1, { ref: w.id })]);
    w.run(0.1, [w.act('pullerSling', 1, { ref: `${w.id}|post-7` })]);
    w.run(0.1, [w.act('pullerHook', 1, { ref: `${w.id}|truck-1/front` })]);
    expect(w.sim.state.kit[w.id].place).toBe('held');
    const other = { ...w.sim.state.kit[w.id], id: 'puller-2@truck-1', holder: 'p1', hand: 0, anchor: null };
    w.sim.state.kit[other.id] = other;
    w.run(0.1, [w.act('pullerSling', 1, { ref: `${other.id}|post-7` })]);
    expect(w.sim.state.kit[other.id].anchor).toBeNull();
  });
});
