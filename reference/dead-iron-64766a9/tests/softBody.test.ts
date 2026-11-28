import { describe, expect, it } from 'vitest';
import { latticeOf, softAwake, softField, softLive } from '../src/sim/softBody';
import { comDesign, newTruck } from '../src/sim/vehicle';
import { SPECS } from '../src/sim/specs';
import { groundHeight } from '../src/sim/terrain';
import type { Quat } from '../src/core/math';
import type { TruckState } from '../src/sim/world';
import { worldAt } from './helpers';
import * as THREE from 'three';
import { ClientSession } from '../src/net/clientSession';
import { HostSession } from '../src/net/hostSession';
import { LoopbackHost } from '../src/net/transport';
import { Simulation } from '../src/sim/simulation';
import { pressSoft } from '../src/view/truck/wreckage';
import { stubCanvas } from './geometryAudit';
import { refusal, SHELL, workAt } from '../src/sim/restore';
import { REGION } from '../src/world/region';
import type { ItemState } from '../src/sim/world';

/** A Scout at (x, z) on the proving ground, upright, turned `roll` about her length and dropped with her lowest point `h` m up. */
function scoutAt(x: number, z: number, roll = 0, h = 0) {
  const w = worldAt(x, z);
  const t = newTruck('truck-1', x, z, 0, 'healthy', 0, undefined, 'scout');
  if (roll) {
    const com = comDesign(SPECS.scout);
    t.quat = [0, 0, Math.sin(roll / 2), Math.cos(roll / 2)] as Quat;
    // (Her roof's height above her centre of mass upside down, her side's half-width on her side: on the ground and `h` over it.)
    const top = roll > 2 ? 1.95 - com[1] : 0.84;
    t.pos = [x, groundHeight(x, z) + h + top, z];
    t.vel = [0, 0, 0];
    t.angVel = [0, 0, 0];
  }
  w.sim.state.trucks['truck-1'] = t;
  // (Held where she is for a moment first: nothing bends in a shell's first `settle` s.)
  const at = [...t.pos] as typeof t.pos;
  const q = [...t.quat] as typeof t.quat;
  w.run(SPECS.scout.soft!.settle + 0.1, (s) => {
    s.pos = [...at];
    s.quat = [...q];
    s.vel = [0, 0, 0];
    s.angVel = [0, 0, 0];
  });
  return w;
}

/** How far her shell is bent for good (each node's home moved, m): the most, and how many more than `of`. */
function set(t: TruckState, of = 0.01): { most: number; moved: number; at: number[] } {
  const L = softLive(t);
  const lat = latticeOf('scout')!;
  if (!L) return { most: 0, moved: 0, at: [] };
  let most = 0;
  let moved = 0;
  let at: number[] = [];
  for (let i = 0; i < lat.n; i++) {
    const l = Math.hypot(L.home[3 * i] - lat.orig[3 * i], L.home[3 * i + 1] - lat.orig[3 * i + 1], L.home[3 * i + 2] - lat.orig[3 * i + 2]);
    if (l > of) moved++;
    if (l > most) {
      most = l;
      at = [lat.orig[3 * i], lat.orig[3 * i + 1], lat.orig[3 * i + 2]];
    }
  }
  return { most, moved, at };
}

/** Her bent shape as every player sees it: the most any node moved (m), and how many moved more than `of` m. */
function bent(t: TruckState, of = 0.01): { most: number; moved: number; at: number[] } {
  const d = softField('scout', t.soft);
  if (!d) return { most: 0, moved: 0, at: [] };
  const lat = latticeOf('scout')!;
  let most = 0;
  let moved = 0;
  let at: number[] = [];
  for (let i = 0; i < lat.n; i++) {
    const l = Math.hypot(d[3 * i], d[3 * i + 1], d[3 * i + 2]);
    if (l > of) moved++;
    if (l > most) {
      most = l;
      at = [lat.orig[3 * i], lat.orig[3 * i + 1], lat.orig[3 * i + 2]];
    }
  }
  return { most, moved, at };
}

describe('the soft-bodied Scout (sim/softBody.ts)', () => {
  it('her shell is a lattice of a few hundred to a couple of thousand nodes, joined to their neighbours, in patches', () => {
    const lat = latticeOf('scout')!;
    expect(lat).not.toBeNull();
    expect(lat.n).toBeGreaterThan(300);
    expect(lat.n).toBeLessThan(2000);
    expect(lat.beamA.length).toBeGreaterThan(lat.n * 2);
    expect(lat.patches.length).toBeGreaterThan(10);
    // (Every node on her outline: within her stations' box.)
    for (let i = 0; i < lat.n; i++) expect(Math.abs(lat.orig[3 * i])).toBeLessThanOrEqual(0.85);
    // Every kind but the tank has one (change set 177).
    expect(latticeOf('ranger')).not.toBeNull();
    expect(latticeOf('thane')).toBeNull();
  });

  it('standing and driving on her wheels her shell sleeps: nothing is stepped, nothing bent', () => {
    const w = scoutAt(90, 100);
    let most = 0;
    w.run(3, (t) => (most = Math.max(most, softAwake(t))));
    expect(most).toBe(0);
    expect(w.truck().soft ?? []).toHaveLength(0);
    expect(w.truck().knocks ?? []).toHaveLength(0);
  });

  it('on her side she lies on her shell, at rest, without sinking through to her chassis points', () => {
    const w = scoutAt(90, 100, Math.PI / 2, 0.02);
    w.run(4);
    const t = w.truck();
    // (Her side's outside is 0.84 m from her middle: her centre of mass stands about that high, less a little give.)
    const lift = t.pos[1] - groundHeight(90, 100);
    expect(lift).toBeGreaterThan(0.84 - 0.06);
    expect(set(t).most).toBeLessThan(0.005);
  });

  it('dropped on her roof from 30 cm her shell springs back', () => {
    const w = scoutAt(90, 100, Math.PI, 0.3);
    w.run(4);
    expect(set(w.truck()).most).toBeLessThan(0.01);
  });

  it('dropped on her roof from 2.5 m her roof is crushed, the way into her, and a crunch is heard', () => {
    const w = scoutAt(90, 100, Math.PI, 2.5);
    let crunch = 0;
    w.run(4, () => {
      for (const e of w.sim.state.events) if (e.kind === 'crunch') crunch = Math.max(crunch, e.mag);
    });
    const b = bent(w.truck());
    expect(b.most).toBeGreaterThan(0.02);
    expect(b.most).toBeLessThanOrEqual(SPECS.scout.soft!.room + 0.03);
    // (On her roof.)
    expect(b.at[1]).toBeGreaterThan(1.6);
    expect(crunch).toBeGreaterThan(0);
  });

  it('lying on her side for ten seconds she stays put: nothing in her shell feeds her energy', () => {
    const w = scoutAt(90, 100, Math.PI / 2, 0.02);
    let most = 0;
    w.run(10, (t) => {
      most = Math.max(most, Math.hypot(...t.vel), Math.hypot(...t.angVel));
      expect(t.pos.every(Number.isFinite)).toBe(true);
    });
    expect(most).toBeLessThan(1.2);
    const t = w.truck();
    expect(Math.hypot(t.pos[0] - 90, t.pos[2] - 100)).toBeLessThan(0.3);
  });

  it('dropped on her side from 2.5 m she is bent on that side and bounces no higher than she fell', () => {
    const w = scoutAt(90, 100, Math.PI / 2, 2.5);
    const ground = groundHeight(90, 100);
    let landed = false;
    let high = 0;
    w.run(4, (t) => {
      if (t.vel[1] > 0) landed = true;
      if (landed) high = Math.max(high, t.pos[1] - ground);
    });
    const b = set(w.truck());
    expect(b.most).toBeGreaterThan(0.01);
    // (Her left side: + roll lays her on her right? Either way, on one side, not her roof.)
    expect(Math.abs(b.at[0])).toBeGreaterThan(0.6);
    expect(high).toBeLessThan(0.84 + 1.2);
  });

  it('run into another truck at 8 m/s, her front is bent in where she hit', () => {
    const w = scoutAt(90, 100);
    w.sim.state.trucks['truck-2'] = newTruck('truck-2', 90, 92.5, Math.PI / 2, 'healthy');
    const t = w.truck();
    t.vel = [0, 0, -8];
    let crunch = 0;
    w.run(2, () => {
      for (const e of w.sim.state.events) if (e.kind === 'crunch') crunch++;
    });
    const b = set(w.truck());
    expect(b.most).toBeGreaterThan(0.02);
    // (At her front: her design frame's forward is -z.)
    expect(b.at[2]).toBeLessThan(-1.2);
    expect(crunch).toBeGreaterThan(0);
    // And she was stopped by it, not through it.
    expect(w.truck().pos[2]).toBeGreaterThan(92.5);
  });

  it('tumbled down the hill sideways she is crumpled, and nothing in her goes wild', () => {
    const w = worldAt(40, -15);
    const t = newTruck('truck-1', 40, -15, Math.PI / 2, 'healthy', 0, undefined, 'scout');
    w.sim.state.trucks['truck-1'] = t;
    w.run(1.2, (s) => {
      s.vel = [0, 0, 0];
      s.angVel = [0, 0, 0];
    });
    const s = w.truck();
    s.vel = [0, 0, 6];
    s.angVel = [0, 0, -4];
    let fastest = 0;
    w.run(6, (u) => {
      fastest = Math.max(fastest, Math.hypot(...u.vel));
      expect(u.pos.every(Number.isFinite)).toBe(true);
    });
    expect(set(w.truck()).moved).toBeGreaterThan(5);
    expect(fastest).toBeLessThan(15);
  });

  it('her shape is her state: a truck made again from it (a save, a joined player) has the same shape and bends no further', () => {
    const w = scoutAt(90, 100, Math.PI, 2.5);
    w.run(4);
    const was = w.truck().soft!;
    expect(was.length).toBeGreaterThan(0);
    const again = scoutAt(90, 100);
    again.truck().soft = [...was];
    again.run(1);
    expect(again.truck().soft).toEqual(was);
    const L = softLive(again.truck());
    const lat = latticeOf('scout')!;
    // (Asleep on her wheels, her shell is as it was handed her: not stepped, so no live nodes.)
    expect(L === null || L.home.every((h, k) => Math.abs(h - lat.orig[k] - (softField('scout', was)![k] ?? 0)) < 1e-3)).toBe(true);
  });

  it('her shape reaches a joined player, and a snapshot carries it only when it has changed', async () => {
    const sim = new Simulation(['healthy'], ['scout'], 0);
    sim.addPlayer('player-1', 'Host');
    const wire = new LoopbackHost();
    const host = new HostSession(sim, wire, '12345');
    const c = wire.client();
    const client = new ClientSession(c, 'Mate', 0, () => sim.state.time);
    const carried: boolean[] = [];
    const hear = c.onMessage;
    c.onMessage = (m) => {
      const msg = m as { t: string; soft?: unknown; world: { trucks: Record<string, { soft?: unknown }> } };
      if (msg.t === 'snapshot') carried.push(!!msg.soft || Object.values(msg.world.trucks).some((u) => u.soft));
      hear(m);
    };
    const tick = () => new Promise<void>((r) => setTimeout(r, 0));
    await tick();
    await tick();
    const t = Object.values(sim.state.trucks).find((u) => u.spec === 'scout')!;
    t.soft = [5, 0, -40, 0, 6, 0, -35, 0];
    for (let k = 0; k < 3; k++) {
      sim.step([], 1 / 60);
      host.tick(1);
      await tick();
    }
    expect(client.latest!.trucks[t.id].soft).toEqual([5, 0, -40, 0, 6, 0, -35, 0]);
    // (Sent with the first snapshot after it changed, then not again.)
    expect(carried.filter(Boolean)).toHaveLength(1);
  });

  it('her drawing follows her shell: points by a bent node move with it, points far off stay', () => {
    const lat = latticeOf('scout')!;
    // Her roof's middle node, pushed 6 cm down into her.
    let roof = 0;
    for (let i = 0; i < lat.n; i++) if (lat.orig[3 * i + 1] > lat.orig[3 * roof + 1] - 0.03 && Math.abs(lat.orig[3 * i]) + Math.abs(lat.orig[3 * i + 2] - 0.7) < Math.abs(lat.orig[3 * roof]) + Math.abs(lat.orig[3 * roof + 2] - 0.7)) roof = i;
    const [rx, ry, rz] = [lat.orig[3 * roof], lat.orig[3 * roof + 1], lat.orig[3 * roof + 2]];
    const g = new THREE.BufferGeometry();
    // (Two points: one on her roof over the node, one at her front bumper.)
    g.setAttribute('position', new THREE.BufferAttribute(new Float32Array([rx, ry, rz, 0, 0.6, -1.9, rx + 0.01, ry, rz]), 3));
    const out = pressSoft(g, 'scout', [roof, 0, -60, 0], null, false);
    const p = out.getAttribute('position');
    expect(p.getY(0)).toBeLessThan(ry - 0.01);
    expect(p.getY(0)).toBeGreaterThan(ry - 0.061);
    expect(p.getY(1)).toBeCloseTo(0.6, 6);
  });

  it('the hammer and dolly beat her bends out where they are used, in the workshop; the shape stays beaten', () => {
    const w = scoutAt(90, 100, Math.PI, 2.5);
    const ham: ItemState = { id: 'hammer', kind: 'hammer', place: 'held', holder: 'p1', hand: 1, amount: 1, on: null };
    const shop: [number, number, number] = [REGION.bench.x, 0, REGION.bench.z];
    const straight = scoutAt(90, 100);
    // (A straight Scout: the hammer has nothing to do on her.)
    expect(refusal({ truck: straight.truck(), place: SHELL }, ham, shop)).toBe('straight');
    w.run(4);
    const t = w.truck();
    const target = { truck: t, place: SHELL };
    expect(refusal(target, ham, shop)).toBeNull();
    const before = bent(t);
    expect(before.most).toBeGreaterThan(0.02);
    // Away from any bend it does nothing to her shape.
    const was = t.soft;
    workAt(w.sim.state, target, ham, [0, 0.3, 0], 1, shop);
    expect(t.soft).toBe(was);
    // One blow on her worst bend: that place less bent, a new shape in her state.
    const lat = latticeOf('scout')!;
    const d = softField('scout', t.soft)!;
    const worst = (q: number[]): [number, number, number] => [0, 1, 2].map((a) => q[a]) as [number, number, number];
    const at = (i: number): [number, number, number] => worst([lat.orig[3 * i] + d[3 * i], lat.orig[3 * i + 1] + d[3 * i + 1], lat.orig[3 * i + 2] + d[3 * i + 2]]);
    let i0 = 0;
    for (let i = 0; i < lat.n; i++) if (Math.hypot(d[3 * i], d[3 * i + 1], d[3 * i + 2]) > Math.hypot(d[3 * i0], d[3 * i0 + 1], d[3 * i0 + 2])) i0 = i;
    workAt(w.sim.state, target, ham, at(i0), 0.2, shop);
    expect(t.soft).not.toBe(was);
    expect(bent(t).most).toBeLessThanOrEqual(before.most);
    // Over every bent place in turn until she is straight.
    for (let pass = 0; pass < 40 && t.soft!.length; pass++) {
      const now = softField('scout', t.soft)!;
      for (let k = 0; k < t.soft!.length; k += 4) {
        const i = t.soft![k];
        workAt(w.sim.state, target, ham, [lat.orig[3 * i] + now[3 * i], lat.orig[3 * i + 1] + now[3 * i + 1], lat.orig[3 * i + 2] + now[3 * i + 2]], 0.25, shop);
      }
    }
    expect(t.soft ?? []).toHaveLength(0);
    // Stood back on her wheels and left: she stays straight (her live shell made again from her state).
    t.quat = [0, 0, 0, 1];
    t.pos = [90, groundHeight(90, 100) + 0.75, 100];
    t.vel = [0, 0, 0];
    t.angVel = [0, 0, 0];
    w.run(3);
    expect(bent(w.truck()).most).toBeLessThan(0.01);
    expect(set(w.truck()).most).toBeLessThan(0.01);
  });

  it('her bends are drawn a little each frame, and her body cut fine only where they curve (the stall getting out on the Quest)', async () => {
    // A hard tumble: on her roof, then on each side.
    const w = scoutAt(90, 100, Math.PI, 3);
    w.run(3);
    const s2 = Math.SQRT1_2;
    for (const q of [[0, 0, s2, s2], [0, 0, -s2, s2]] as Quat[]) {
      w.run(1.2, (u) => {
        u.pos = [90, groundHeight(90, 100) + 0.84 + 2.5, 100];
        u.quat = [...q] as Quat;
        u.vel = [0, 0, 0];
        u.angVel = [0, 0, 0];
      });
      w.run(3);
    }
    const shape = w.truck().soft!;
    expect(shape.length / 4).toBeGreaterThan(200);
    stubCanvas();
    const { TruckView } = await import('../src/view/truckView');
    // eslint-disable-next-line @typescript-eslint/no-explicit-any
    const view: any = new TruckView('scout');
    const t = newTruck('truck-1', 0, 0, 0, 'healthy', 0, undefined, 'scout');
    view.update(t, t.wheels.map((u) => u.length), 1);
    const before = view.body.geometry.getAttribute('position').count;
    t.soft = shape;
    view.knocksAt = -1e9;
    view.showKnocks(t);
    let frames = 0;
    do {
      view.runSoftJob();
      frames++;
    } while (view.softJob && frames < 10000);
    // (In pieces, not one frame; and done.)
    expect(frames).toBeGreaterThan(5);
    expect(view.softJob).toBeNull();
    const after = view.body.geometry.getAttribute('position').count;
    expect(after).toBeGreaterThan(before);
    expect(after).toBeLessThan(before * 3);
  });
});
