import { describe, expect, it } from 'vitest';
import { latticeOf, softActive, softAwake, softLive } from '../src/sim/softBody';
import { comDesign, newTruck } from '../src/sim/vehicle';
import { SPECS } from '../src/sim/specs';
import { groundHeight } from '../src/sim/terrain';
import type { Quat } from '../src/core/math';
import type { TruckState } from '../src/sim/world';
import { worldAt } from './helpers';
import { stubCanvas } from './geometryAudit';

/**
 * EVERY KIND'S SOFT BODY (change set 177): the checks the Scout's shell passed (tests/softBody.test.ts)
 * on every kind that has one. Her shell's settings are the Scout's scaled to her nodes' mass
 * (`tunedOf`), so each must lie still on her side and her roof, spring back from a small drop and
 * crumple from a big one.
 */
const KINDS = Object.keys(SPECS).filter((k) => SPECS[k].soft);

/** Her shell's widest half-width and highest top (design frame). */
function box(kind: string): { half: number; top: number } {
  const lat = latticeOf(kind)!;
  let half = 0;
  let top = 0;
  for (let i = 0; i < lat.n; i++) {
    half = Math.max(half, Math.abs(lat.orig[3 * i]));
    top = Math.max(top, lat.orig[3 * i + 1]);
  }
  // (Her tyres' outer faces may stand out further than her body.)
  const S = SPECS[kind];
  const tyres = Math.max(S.axles.front.halfTrack, S.axles.rear.halfTrack) + S.wheel.width / 2;
  return { half: Math.max(half, tyres), top };
}

/** One of this kind at (90, 100), on her side (roll π/2) or her roof (π), held `settle` s, then let fall from `h` m. */
function laid(kind: string, roll: number, h: number) {
  const w = worldAt(90, 100);
  const t = newTruck('truck-1', 90, 100, 0, 'healthy', 0, undefined, kind);
  const com = comDesign(SPECS[kind]);
  const b = box(kind);
  t.quat = [0, 0, Math.sin(roll / 2), Math.cos(roll / 2)] as Quat;
  t.pos = [90, groundHeight(90, 100) + h + (roll > 2 ? b.top - com[1] : b.half), 100];
  w.sim.state.trucks['truck-1'] = t;
  const at = [...t.pos] as typeof t.pos;
  const q = [...t.quat] as Quat;
  w.run(SPECS[kind].soft!.settle + 0.1, (s) => {
    s.pos = [...at];
    s.quat = [...q];
    s.vel = [0, 0, 0];
    s.angVel = [0, 0, 0];
  });
  return w;
}

/** How far her shell is bent for good (m), the most. */
function bentFor(t: TruckState): number {
  const L = softLive(t);
  const lat = latticeOf(t.spec)!;
  if (!L) return 0;
  let most = 0;
  for (let i = 0; i < lat.n; i++) most = Math.max(most, Math.hypot(L.home[3 * i] - lat.orig[3 * i], L.home[3 * i + 1] - lat.orig[3 * i + 1], L.home[3 * i + 2] - lat.orig[3 * i + 2]));
  return most;
}

describe('every kind with a soft body', () => {
  it('every kind but the tank and the workshop crane has one', () => {
    // (The Kelso engine crane is steel tube and box on small wheels: nothing to crumple. Change set 222.)
    expect(KINDS.sort()).toEqual(Object.keys(SPECS).filter((k) => k !== 'thane' && k !== 'kelso').sort());
  });

  for (const kind of KINDS) {
    it(`${kind}: on her side and on her roof she lies still on her shell, and is not bent by lying there`, () => {
      for (const roll of [Math.PI / 2, Math.PI]) {
        const w = laid(kind, roll, 0.02);
        // (A top-heavy one may roll off her roof onto her side, as she would: then she comes to rest there.)
        let fastest = 0;
        let late = 0;
        let k = 0;
        w.run(8, (t) => {
          expect(t.pos.every(Number.isFinite)).toBe(true);
          const v = Math.max(Math.hypot(...t.vel), Math.hypot(...t.angVel));
          fastest = Math.max(fastest, v);
          if (++k > 6.5 * 60) late = Math.max(late, v);
        });
        const t = w.truck();
        expect(late, `${kind} ${roll} still`).toBeLessThan(0.2);
        expect(fastest, `${kind} ${roll} thrown`).toBeLessThan(4);
        expect(Math.hypot(t.pos[0] - 90, t.pos[2] - 100), `${kind} ${roll} moved`).toBeLessThan(3);
        // (Not bent by lying there: unless she fell, off a tall cab's roof onto her back, which is a fall.)
        if (fastest < 1) expect(bentFor(t), `${kind} ${roll} bent`).toBeLessThan(0.02);
      }
    });

    it(`${kind}: dropped on her roof, 30 cm springs back and 2.5 m crumples her`, () => {
      const small = laid(kind, Math.PI, 0.3);
      small.run(4);
      expect(bentFor(small.truck()), `${kind} small`).toBeLessThan(0.015);
      const big = laid(kind, Math.PI, 2.5);
      let fastest = 0;
      big.run(4, (t) => (fastest = Math.max(fastest, Math.hypot(...t.angVel))));
      // (A heavy one's shell is stronger for her weight's sake, and a tall cab lands her and lets her fall back: less, but some.)
      expect(bentFor(big.truck()), `${kind} big`).toBeGreaterThan(0.006);
      expect(fastest, `${kind} big spin`).toBeLessThan(6);
    });
  }

  it('her shell is stepped only with someone near her: far off she lies on her rigid points, still, and comes back to her shell without a jolt', () => {
    const w = laid('ranger', Math.PI / 2, 0.02);
    const pose = (x: number, z: number) => ({ position: [x, 0, z] as [number, number, number], head: [x, 1.7, z, 0, 0, 0, 1] as [number, number, number, number, number, number, number], left: null, right: null });
    // The one player 200 m off: her shell frozen.
    w.sim.state.players.p1.pose = pose(290, 100);
    let stepped = 0;
    let fastest = 0;
    w.run(6, (t) => {
      stepped = Math.max(stepped, softAwake(t));
      fastest = Math.max(fastest, Math.hypot(...t.vel));
    });
    const t = w.truck();
    expect(softActive(t)).toBe(false);
    expect(stepped).toBe(0);
    // (Her shell frozen, she settles the few centimetres onto her rigid points, 80 m and more from
    // anyone: then lies still where she was.)
    expect(fastest).toBeLessThan(2);
    expect(Math.hypot(...t.vel)).toBeLessThan(0.05);
    expect(Math.hypot(t.pos[0] - 90, t.pos[2] - 100)).toBeLessThan(0.5);
    // Walked up to her and given a shove (asleep as she lay, nobody at her, she is not stepped till
    // something moves her): her shell stepped again, and she settles back on it without being thrown.
    w.sim.state.players.p1.pose = pose(95, 100);
    w.truck().vel = [0.3, 0, 0];
    fastest = 0;
    let woke = 0;
    w.run(4, (u) => {
      woke = Math.max(woke, softAwake(u));
      fastest = Math.max(fastest, Math.hypot(...u.vel), Math.hypot(...u.angVel));
    });
    expect(softActive(w.truck())).toBe(true);
    expect(woke).toBeGreaterThan(0);
    expect(fastest).toBeLessThan(1);
    expect(bentFor(w.truck())).toBeLessThan(0.02);
  });

  for (const kind of KINDS)
    it(`${kind}: her bends are drawn a little each frame onto her body, cut fine only where they curve`, async () => {
      const w = laid(kind, Math.PI, 3);
      w.run(3);
      const shape = w.truck().soft;
      expect(shape?.length ?? 0, `${kind} bent`).toBeGreaterThan(0);
      stubCanvas();
      const { TruckView } = await import('../src/view/truckView');
      // eslint-disable-next-line @typescript-eslint/no-explicit-any
      const view: any = new TruckView(kind);
      const t = newTruck('truck-1', 0, 0, 0, 'healthy', 0, undefined, kind);
      view.update(t, t.wheels.map((u) => u.length), 1);
      const before = view.body.geometry.getAttribute('position').count;
      t.soft = shape;
      view.knocksAt = -1e9;
      view.showKnocks(t);
      let frames = 0;
      let longest = 0;
      do {
        const t0 = performance.now();
        view.runSoftJob();
        if (frames > 2) longest = Math.max(longest, performance.now() - t0);
        frames++;
      } while (view.softJob && frames < 20000);
      expect(view.softJob, kind).toBeNull();
      const after = view.body.geometry.getAttribute('position').count;
      expect(after, kind).toBeGreaterThanOrEqual(before);
      expect(after, kind).toBeLessThan(before * 3);
      // (No frame's share much over its budget, here: the Quest will take a few times as long.)
      expect(longest, kind).toBeLessThan(40);
    });
});
