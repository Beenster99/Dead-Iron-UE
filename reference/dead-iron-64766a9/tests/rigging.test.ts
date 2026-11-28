import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Intent } from '../src/core/intents';
import { stepKit } from '../src/sim/kit';
import { Simulation } from '../src/sim/simulation';
import { anchorById, anchorPoint, groundHeight } from '../src/sim/terrain';
import { towPointWorld } from '../src/sim/vehicle';
import type { KitPiece, TruckState } from '../src/sim/world';

/**
 * The tree strap with its snatch block, and the kinetic rope (sim/kit.ts, sim/winch.ts,
 * sim/rope.ts). On the proving ground: post-7 stands at (6, 46) on firm ground; lane D
 * (x = 90) is hard standing.
 */
const DT = 1 / 60;
const POST = 'post-7';
const post = anchorPoint(anchorById(POST)!);

function world(kinds: string[] = ['ranger']) {
  const sim = new Simulation(kinds.map(() => 'healthy' as const), kinds);
  sim.addPlayer('p1', 'Rigger');
  const a = sim.state.trucks['truck-1'];
  const b = sim.state.trucks['truck-2'] as TruckState | undefined;
  const act = (control: string, value = 1, extra: Partial<Intent> = {}): Intent => ({ playerId: 'p1', targetId: 'truck-1', control, value, ...extra });
  const run = (s: number, intents: Intent[] = [], each?: () => void): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) {
      sim.step(i === 0 ? intents : [], DT);
      each?.();
    }
  };
  const piece = (kind: string): KitPiece => Object.values(sim.state.kit).find((k) => k.kind === kind && k.on === 'truck-1')!;
  const start = (): void => {
    run(4, [act('master'), act('starter')]);
    run(DT, [act('starter', 0), act('handThrottle', 0.75)]);
  };
  /** The strap round the post, the cable through its block, and the hook on `ref` (a tow hook). */
  const rig = (ref: string): void => {
    const strap = piece('strap');
    run(DT, [act('kitTake', 1, { ref: strap.id })]);
    run(DT, [act('kitRig', 1, { ref: `${strap.id}|${POST}` })]);
    run(DT, [act('hookTake')]);
    run(DT, [act('hookAt', 1, { args: post })]);
    run(DT, [act('reeve', 1, { ref: strap.id })]);
    const p = towPointWorld(sim.state.trucks, ref)!.at;
    run(DT, [act('hookAt', 1, { args: p })]);
    run(DT, [act('hookAttach', 1, { ref })]);
  };
  const direct = (ref: string, at: readonly number[]): void => {
    run(DT, [act('hookTake')]);
    run(DT, [act('hookAt', 1, { args: [...at] })]);
    run(DT, [act('hookAttach', 1, { ref })]);
  };
  return { sim, a, b: b!, act, run, piece, start, rig, direct };
}

function place(t: TruckState, x: number, z: number, yaw: number): void {
  t.quat = [0, Math.sin(yaw / 2), 0, Math.cos(yaw / 2)];
  t.pos = [x, groundHeight(x, z) + t.pos[1] - groundHeight(t.pos[0], t.pos[2]), z];
  t.vel = [0, 0, 0];
  t.angVel = [0, 0, 0];
}

describe('the tree strap and snatch block', () => {
  it('the strap goes round a post; the cable goes through its block; the hook comes back to her own tow hook', () => {
    const w = world();
    place(w.a, 6, 62, 0);
    w.run(1);
    // Without a block her own tow hook is refused.
    w.run(DT, [w.act('hookTake')]);
    w.run(DT, [w.act('hookAttach', 1, { ref: 'truck-1/front' })]);
    expect(w.a.winch.hook).toBe('held');
    w.run(DT, [w.act('hookDrop')]);
    w.rig('truck-1/front');
    const strap = w.piece('strap');
    expect(strap.place).toBe('rigged');
    expect(strap.anchor).toBe(POST);
    expect(w.a.winch.via?.strap).toBe(strap.id);
    expect(w.a.winch.hook).toBe('anchored');
    // The cable out is the whole run: to the block and back.
    expect(w.a.winch.cable).toBeGreaterThan(2 * 11);
    // The strap stays where it is while the cable is through it.
    w.run(DT, [w.act('kitTake', 1, { ref: strap.id })]);
    expect(strap.place).toBe('rigged');
    // Hook put down: the cable is out of the block, and the strap comes away.
    w.run(DT, [w.act('hookTake')]);
    w.run(DT, [w.act('hookDrop')]);
    expect(w.a.winch.via).toBeNull();
    w.run(DT, [w.act('kitTake', 1, { ref: strap.id })]);
    expect(strap.place).toBe('held');
  });

  it('a double line pulls her at half the speed, with twice the line pull on the block', () => {
    const speed = (double: boolean): { v: number; w: ReturnType<typeof world> } => {
      const w = world();
      place(w.a, 6, 66, 0);
      w.run(1, [w.act('handbrake', 0)]);
      if (double) w.rig('truck-1/front');
      else w.direct(POST, post);
      w.start();
      w.run(6, [w.act('winch', 1)]);
      const z0 = w.a.pos[2];
      w.run(4);
      return { v: (z0 - w.a.pos[2]) / 4, w };
    };
    const single = speed(false);
    const double = speed(true);
    expect(single.v).toBeGreaterThan(0.1);
    expect(double.v / single.v).toBeGreaterThan(0.4);
    expect(double.v / single.v).toBeLessThan(0.6);
    // On her brakes she is dragged, wheels locked: the block carries the two lines' pull, twice the cable's.
    const w = double.w;
    let load = 0;
    let tension = 0;
    w.run(4, [w.act('handbrake', 1), w.act('brake', 1), w.act('gear', 1)], () => {
      load = Math.max(load, w.a.winch.via?.load ?? 0);
      tension = Math.max(tension, w.a.winch.tension);
    });
    expect(tension).toBeGreaterThan(10000);
    expect(load / tension).toBeGreaterThan(1.9);
    expect(load / tension).toBeLessThan(2.1);
  });

  it('near its rating the strap wears, and over it the strap parts', () => {
    const S = CONFIG.kit.strap;
    // What the block carries, set by hand for a tick at a time: nine tenths of the rating, then over it.
    const w = world();
    place(w.a, 6, 66, 0);
    w.run(1);
    w.rig('truck-1/front');
    const strap = w.piece('strap');
    for (let i = 0; i < 120; i++) {
      w.a.winch.via!.load = S.rating * 0.9;
      stepKit(w.sim.state, DT, () => undefined);
    }
    expect(strap.health).toBeLessThan(0.95);
    expect(strap.health).toBeGreaterThan(0.8);
    expect(strap.place).toBe('rigged');
    // (Worn, it takes less: the same load is nearer its limit now.)
    let cracked = false;
    w.a.winch.via!.load = S.rating * 1.01;
    stepKit(w.sim.state, DT, () => (cracked = true));
    expect(cracked).toBe(true);
    expect(w.a.winch.via).toBeNull();
    expect(w.a.winch.hook).toBe('anchored'); // the hook is still on her; the cable now runs straight, and slack
    expect(strap.health).toBe(0);
    expect(strap.place).toBe('laid');
    // And a parted strap will not go round a post again.
    w.run(DT, [w.act('hookTake')]);
    w.run(DT, [w.act('hookDrop')]);
    w.run(DT, [w.act('kitTake', 1, { ref: strap.id })]);
    w.run(DT, [w.act('kitRig', 1, { ref: `${strap.id}|${POST}` })]);
    expect(strap.place).toBe('held');
  });

  it('in the game: a strap too light for the job parts as the winch takes up', () => {
    const K = CONFIG.kit.strap as { rating: number };
    const rated = K.rating;
    try {
      // (One rated below what it takes to drag her on locked wheels.)
      K.rating = 25000;
      const w = world();
      place(w.a, 6, 66, 0);
      w.run(1);
      w.rig('truck-1/front');
      w.start();
      let cracked = false;
      w.run(20, [w.act('winch', 1), w.act('brake', 1), w.act('gear', 1)], () => (cracked ||= w.sim.state.events.some((e) => e.kind === 'crack')));
      expect(cracked).toBe(true);
      expect(w.a.winch.via).toBeNull();
      expect(w.piece('strap').place).toBe('laid');
    } finally {
      K.rating = rated;
    }
  });

  it('pulls round a corner: another truck is drawn toward the block, not toward the winch', () => {
    const w = world(['ranger', 'ranger']);
    place(w.a, 6, 64, 0); // south of the post, facing it
    place(w.b, 22, 46, Math.PI / 2); // east of the post, facing it
    w.run(1, [{ playerId: 'p1', targetId: 'truck-2', control: 'handbrake', value: 0 }]);
    w.rig('truck-2/front');
    expect(w.a.winch.anchor).toBe('truck-2/front');
    w.start();
    const [bx, bz, az] = [w.b.pos[0], w.b.pos[2], w.a.pos[2]];
    w.run(25, [w.act('winch', 1)]);
    expect(bx - w.b.pos[0]).toBeGreaterThan(2); // west, toward the post
    expect(Math.abs(w.b.pos[2] - bz)).toBeLessThan(1); // not south, toward the winching truck
    expect(Math.abs(w.a.pos[2] - az)).toBeLessThan(0.6); // who stood on her handbrake
  });
});

describe('the kinetic rope', () => {
  /** A facing north on the hard standing, B behind her in line, the rope from A's rear hook to B's front, `slack` m of it loose. */
  function roped(slack: number) {
    const w = world(['ranger', 'ranger']);
    place(w.a, 90, 60, 0);
    // (Rear hook 3.77 m behind A's centre of mass, front hook 3.05 m ahead of B's.)
    place(w.b, 90, 60 + 3.77 + (CONFIG.kit.rope.length - slack) + 3.05, 0);
    w.run(1, [w.act('handbrake', 0), { playerId: 'p1', targetId: 'truck-2', control: 'handbrake', value: 0 }]);
    const rope = w.piece('rope');
    w.run(DT, [w.act('kitTake', 1, { ref: rope.id })]);
    w.run(DT, [w.act('ropeEnd', 1, { ref: `${rope.id}|truck-1/rear` })]);
    expect(rope.place).toBe('held');
    w.run(DT, [w.act('ropeEnd', 1, { ref: `${rope.id}|truck-2/front` })]);
    return { w, rope };
  }

  it('goes from one truck to another, and slack it pulls on neither', () => {
    const { w, rope } = roped(1);
    expect(rope.place).toBe('rigged');
    expect(rope.ends).toEqual(['truck-1/rear', 'truck-2/front']);
    w.run(1);
    expect(w.a.snatch).toBeNull();
    expect(w.b.snatch).toBeNull();
    // Both ends on one truck: refused. Too far apart: refused.
    const far = world(['ranger', 'ranger']);
    place(far.a, 90, 60, 0);
    place(far.b, 90, 90, 0);
    const r = far.piece('rope');
    far.run(DT, [far.act('kitTake', 1, { ref: r.id })]);
    far.run(DT, [far.act('ropeEnd', 1, { ref: `${r.id}|truck-1/rear` })]);
    far.run(DT, [far.act('ropeEnd', 1, { ref: `${r.id}|truck-1/front` })]);
    far.run(DT, [far.act('ropeEnd', 1, { ref: `${r.id}|truck-2/front` })]);
    expect(r.place).toBe('held');
  });

  it('a run-up is given to the other truck as a pull: both feel the same force, and she is set moving', () => {
    const { w, rope } = roped(0.5);
    w.a.vel = [0, 0, -3]; // 3 m/s away, out of gear
    let most = 0;
    let equal = true;
    w.run(4, [], () => {
      if (!w.a.snatch || !w.b.snatch) return;
      most = Math.max(most, Math.hypot(...w.a.snatch.f));
      equal &&= Math.abs(w.a.snatch.f[2] + w.b.snatch.f[2]) < 1;
    });
    expect(most).toBeGreaterThan(15000);
    expect(most).toBeLessThan(60000);
    expect(equal).toBe(true);
    expect(-w.b.vel[2]).toBeGreaterThan(0.5); // she is rolling after her
    expect(rope.health).toBeGreaterThan(0.9);
    expect(rope.place).toBe('rigged');
  });

  it('too much speed snaps it', () => {
    const { w, rope } = roped(0.5);
    // The stuck one held fast on all her brakes; the other comes to the end of the rope at 32 km/h.
    w.b.handbrake = true;
    w.b.brake = 1;
    w.a.vel = [0, 0, -9];
    let cracked = false;
    w.run(4, [], () => (cracked ||= w.sim.state.events.some((e) => e.kind === 'crack')));
    expect(cracked).toBe(true);
    expect(rope.health).toBe(0);
    expect(rope.place).toBe('laid');
    expect(w.b.snatch).toBeNull();
  });

  it('taken by one end it comes off that truck and stays on the other', () => {
    const { w, rope } = roped(1);
    w.run(DT, [w.act('kitTake', 1, { ref: rope.id, args: [1] })]);
    expect(rope.place).toBe('held');
    expect(rope.ends).toEqual(['truck-1/rear', null]);
    w.run(DT, [w.act('kitStow', 1, { ref: rope.id })]);
    expect(rope.place).toBe('stowed');
    expect(rope.ends).toEqual([null, null]);
  });
});
