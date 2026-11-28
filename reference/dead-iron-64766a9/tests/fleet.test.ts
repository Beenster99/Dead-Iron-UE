import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Intent } from '../src/core/intents';
import { cannotSell, sellValue, truckPrice } from '../src/sim/shop';
import { SPECS } from '../src/sim/specs';
import { mendTruck, Simulation, wellFormed } from '../src/sim/simulation';
import * as THREE from 'three';
import { freeSlotIn, holdsOf, lockerOf, roomOn, stowBox, stowPose, stowSlot, storeFloor } from '../src/view/itemsView';
import type { ItemKind, ItemState } from '../src/sim/world';

/**
 * The owner's fixes of 19 Nov 2026: a truck sent away from the board; the repair gear on any
 * truck; the laser pointer's tags; and a joined player's malformed number never let in.
 */
const DT = 1 / 60;

function game(money = 100000) {
  const sim = new Simulation([]);
  sim.addPlayer('p1', 'Tester');
  sim.addPlayer('p2', 'Other');
  sim.state.rewards!.total = money;
  const go = (control: string, extra: Partial<Intent> = {}, who = 'p1') => sim.step([{ playerId: who, targetId: '', control, value: 1, ...extra } as Intent], DT);
  const mine = () => Object.values(sim.state.trucks).filter((t) => /^truck-\d+$/.test(t.id));
  return { sim, go, mine };
}

describe('sending a truck away', () => {
  it('a truck in the barn goes, paid back half her price and her kit in full; her kit and things go with her', () => {
    const g = game();
    g.go('buy', { ref: 'ranger', args: [0, 1, 1] }); // rough, with her kit
    const [t] = g.mine();
    const before = g.sim.state.rewards!.total;
    const value = sellValue(g.sim.state, t.id);
    expect(value).toBeGreaterThan(Math.round(truckPrice('ranger', 'rough', false) * CONFIG.shop.sell.back));
    expect(cannotSell(g.sim.state, t.id)).toBeNull();
    g.go('sell', { ref: t.id });
    expect(g.sim.state.trucks[t.id]).toBeUndefined();
    expect(g.sim.state.rewards!.total).toBe(before + value);
    expect(Object.values(g.sim.state.kit).some((k) => k.on === t.id)).toBe(false);
    expect(Object.values(g.sim.state.items).some((it) => it.stow === t.id)).toBe(false);
    // Another can be bought into her place.
    g.go('buy', { ref: 'scout', args: [0, 0, 0] });
    expect(g.mine()).toHaveLength(1);
  });

  it('not one out on the estate, with someone aboard, or a wreck of the estate\'s', () => {
    const g = game();
    g.go('buy', { ref: 'ranger', args: [0, 0, 0] });
    const [t] = g.mine();
    g.go('board', { targetId: t.id });
    expect(cannotSell(g.sim.state, t.id)).toMatch(/aboard/);
    g.go('leave', { targetId: t.id });
    t.pos = [t.pos[0] + 300, t.pos[1], t.pos[2]];
    expect(cannotSell(g.sim.state, t.id)).toMatch(/barn/);
    g.go('sell', { ref: t.id });
    expect(g.sim.state.trucks[t.id]).toBeDefined();
    const wreck = Object.keys(g.sim.state.trucks).find((id) => !/^truck-\d+$/.test(id));
    if (wreck) expect(cannotSell(g.sim.state, wreck)).not.toBeNull();
  });
});

describe('the repair gear on any truck', () => {
  it('each kind takes the whole set, each in a place of its own: inside her lockers first, then her floor; nothing through a wall, a lid or another (change set 270)', () => {
    const set: ItemKind[] = ['booster', 'batteries', 'jerry', 'water', 'engineOil', 'jerry', 'water'];
    // (Not the workshop crane: she carries nothing. Change set 222.)
    for (const kind of Object.keys(SPECS).filter((k) => !SPECS[k].crane?.hand)) {
      expect(storeFloor(kind), kind).not.toBeNull();
      const items: Record<string, ItemState> = {};
      set.forEach((k, n) => (items[`${k}#${n}`] = { id: `${k}#${n}`, kind: k, place: 'stowed', holder: null, hand: 1, amount: 1, on: null, stow: 'truck-1' }));
      const state = { items, trucks: { 'truck-1': { spec: kind } } };
      const boxes = Object.values(items).map((it) => {
        const slot = stowSlot(state, it);
        expect(slot, `${kind}: room for the ${it.kind}`).toBeGreaterThanOrEqual(0);
        return { it, box: placedBox(kind, it.kind, slot) };
      });
      for (const { it, box } of boxes) {
        const p = stowPose(kind, it.kind, stowSlot(state, it))!;
        const hold = holdsOf(kind).find((h) => h.locker === p.locker)!;
        expect(inside(box, hold), `${kind}: the ${it.kind} inside its hold`).toBe(true);
      }
      for (let a = 0; a < boxes.length; a++) for (let b = a + 1; b < boxes.length; b++) expect(apart(boxes[a].box, boxes[b].box), `${kind}: ${boxes[a].it.id} and ${boxes[b].it.id}`).toBe(true);
    }
    // The Ranger's chest holds the small things of her loadout; a jerry can, too tall to stand in it, lies down.
    const lid = (kind: ItemKind) => lockerOf('ranger', roomOn({ items: {} }, 'truck-9', 'ranger', kind));
    expect(lid('booster')).toBe(0);
    expect(lid('batteries')).toBe(0);
    expect(lid('jerry'), 'a jerry can lies down in it').toBe(0);
  });

  it('every thing that can be stowed, alone on each kind, goes where it fits, or nowhere: never through her (change set 270)', () => {
    const KINDS: ItemKind[] = ['booster', 'batteries', 'jerry', 'water', 'engineOil', 'spray', 'patchKit', 'link', 'kitStarter', 'kitCarb', 'kitDistributor', 'kitRadiator', 'kitEngine', 'jack', 'drainPan', 'oilFilter', 'welder', 'grinder', 'charger', 'lamp', 'jetsuit'];
    for (const kind of Object.keys(SPECS).filter((k) => !SPECS[k].crane?.hand)) {
      for (const k of KINDS) {
        const slot = roomOn({ items: {} }, 'truck-9', kind, k);
        if (slot < 0) continue;
        const p = stowPose(kind, k, slot)!;
        const hold = holdsOf(kind).find((h) => h.locker === p.locker)!;
        expect(inside(placedBox(kind, k, slot), hold), `${kind}: the ${k}`).toBe(true);
      }
      // (A big truck takes every one of them somewhere.)
      if (['ranger', 'carrier', 'colossus', 'sixty'].includes(kind)) for (const k of KINDS) expect(roomOn({ items: {} }, 'truck-9', kind, k), `${kind}: the ${k}`).toBeGreaterThanOrEqual(0);
    }
  });

  it('a locker opens and shuts; a supply put into a place in it keeps that place', () => {
    const g = game();
    g.go('buy', { ref: 'drover', args: [0, 0, 0] });
    const [t] = g.mine();
    g.go('locker3', { targetId: t.id });
    expect(t.lockers?.[3]).toBe(true);
    g.go('itemNew', { ref: 'engineOil' });
    const can = Object.values(g.sim.state.items).find((it) => it.place === 'held')!;
    const slot = freeSlotIn(g.sim.state, t.id, t.spec, 3, 'engineOil');
    expect(lockerOf(t.spec, slot)).toBe(3);
    g.go('itemStow', { ref: can.id, targetId: t.id, args: [slot] });
    expect(can.place).toBe('stowed');
    expect(stowSlot(g.sim.state, can)).toBe(slot);
    g.sim.step([{ playerId: 'p1', targetId: t.id, control: 'locker3', value: 0 }], DT);
    expect(t.lockers?.[3]).toBe(false);
  });

  it('a thing put on her takes the next place clear of the others, on her own truck only', () => {
    const items: Record<string, ItemState> = {};
    const mk = (id: string, stow: string): ItemState => ({ id, kind: 'booster', place: 'stowed', holder: null, hand: 1, amount: 1, on: null, stow }) as ItemState;
    items.a = mk('a', 'truck-1');
    items.b = mk('b', 'truck-1');
    items.c = mk('c', 'truck-2');
    const state = { items };
    const [a, b, c] = [stowSlot(state, items.a), stowSlot(state, items.b), stowSlot(state, items.c)];
    expect(a).toBe(c);
    expect(b).not.toBe(a);
    expect(apart(placedBox('ranger', 'booster', a), placedBox('ranger', 'booster', b))).toBe(true);
  });
});

describe('room in the lockers', () => {
  it('a Ranger bought with her kit still has room in her chest for more water and batteries; every locker kind holds several', () => {
    const g = game();
    g.go('buy', { ref: 'ranger', args: [0, 0, 1] });
    const [t] = g.mine();
    expect(freeSlotIn(g.sim.state, t.id, t.spec, 0, 'water')).toBeGreaterThanOrEqual(0);
    for (const kind of ['water', 'batteries'] as const) {
      g.go('itemNew', { ref: kind });
      const it = Object.values(g.sim.state.items).find((o) => o.place === 'held')!;
      const slot = freeSlotIn(g.sim.state, t.id, t.spec, 0, kind);
      g.go('itemStow', { ref: it.id, targetId: t.id, args: [slot] });
      expect(it.place, kind).toBe('stowed');
      expect(lockerOf(t.spec, stowSlot(g.sim.state, it)), kind).toBe(0);
    }
    // (Every locker kind holds several cans of engine oil.)
    for (const [kind, most] of [['ranger', 10], ['drover', 12], ['surveyor', 8], ['carrier', 6]] as const) {
      const items: Record<string, ItemState> = {};
      for (let n = 0; n < most; n++) items[`o${n}`] = { id: `o${n}`, kind: 'engineOil', place: 'stowed', holder: null, hand: 1, amount: 1, on: null, stow: 'truck-1' };
      const state = { items, trucks: { 'truck-1': { spec: kind } } };
      for (const it of Object.values(items)) expect(lockerOf(kind, stowSlot(state, it)), `${kind}: ${it.id}`).toBeGreaterThanOrEqual(0);
    }
  });
});

describe("the Ranger's tailgate", () => {
  it('lets down and goes up again; not once it is off her', () => {
    const g = game();
    g.go('buy', { ref: 'ranger', args: [0, 0, 0] });
    const [t] = g.mine();
    g.go('gate', { targetId: t.id });
    expect(t.gate).toBe(true);
    g.sim.step([{ playerId: 'p1', targetId: t.id, control: 'gate', value: 0 }], DT);
    expect(t.gate).toBe(false);
    t.gone = [...(t.gone ?? []), 'tailgate'];
    g.go('gate', { targetId: t.id });
    expect(t.gate).toBe(false);
  });
});

describe('a truck with a number in her that is not a number', () => {
  it('is mended: back where she was, standing, every bad number zeroed', () => {
    const sim = new Simulation(['healthy'], ['ranger']);
    const t = sim.state.trucks['truck-1'];
    const was = { pos: [...t.pos] as [number, number, number], quat: [...t.quat] as [number, number, number, number] };
    t.pos[0] = Number.NaN;
    t.vel[2] = Number.POSITIVE_INFINITY;
    t.wheels[1].slip = Number.NaN;
    expect(mendTruck(t, was)).toBe(true);
    expect(t.pos).toEqual(was.pos);
    expect(t.vel).toEqual([0, 0, 0]);
    expect(t.wheels[1].slip).toBe(0);
    expect(mendTruck(t, was)).toBe(false);
  });
});

describe('the laser pointer', () => {
  it('tags a place for everyone; three each at most; tagging your own again takes it away; they fade', () => {
    const g = game();
    const at = (x: number) => ({ args: [x, 0, 0] });
    for (const x of [0, 10, 20, 30]) g.go('tag', at(x));
    expect(g.sim.state.tags!.filter((t) => t.by === 'p1').map((t) => t.at[0])).toEqual([10, 20, 30]);
    g.go('tag', at(5), 'p2');
    expect(g.sim.state.tags).toHaveLength(4);
    g.go('tag', at(20.5));
    expect(g.sim.state.tags!.map((t) => t.at[0])).toEqual([10, 30, 5]);
    for (let i = 0, n = Math.round((CONFIG.tags.life + 1) / DT); i < n; i++) g.sim.step([], DT);
    expect(g.sim.state.tags).toHaveLength(0);
  });
});

describe('a malformed number from a player', () => {
  it('is never let in (the crash when the other player worked the foot pump)', () => {
    expect(wellFormed({ playerId: 'p', targetId: 't', control: 'steer', value: Number.NaN })).toBe(false);
    expect(wellFormed({ playerId: 'p', targetId: 't', control: 'inflate', value: 0.1, args: [Number.POSITIVE_INFINITY] })).toBe(false);
    expect(wellFormed({ playerId: 'p', targetId: 't', control: 'inflate', value: 0.1, args: [0] })).toBe(true);
    const sim = new Simulation(['healthy'], ['ranger']);
    sim.addPlayer('p1', 'Tester');
    const t = Object.values(sim.state.trucks).find((x) => x.id === 'truck-1')!;
    sim.step([{ playerId: 'p1', targetId: 'truck-1', control: 'steer', value: Number.NaN }], DT);
    for (let i = 0; i < 60; i++) sim.step([], DT);
    expect(t.pos.every(Number.isFinite)).toBe(true);
  });
});

/** A thing's drawn box where it stands at a place on her (design frame). */
function placedBox(spec: string, kind: ItemKind, slot: number): THREE.Box3 {
  const p = stowPose(spec, kind, slot)!;
  const o = (p.yaw ? 1 : 0) + (p.lie ? 2 : 0);
  return stowBox(kind, o).clone().translate(new THREE.Vector3(...p.at));
}
const inside = (b: THREE.Box3, h: { x0: number; x1: number; y0: number; y1: number; z0: number; z1: number }) => b.min.x >= h.x0 - 1e-6 && b.max.x <= h.x1 + 1e-6 && b.min.y >= h.y0 - 1e-6 && b.max.y <= h.y1 + 0.006 && b.min.z >= h.z0 - 1e-6 && b.max.z <= h.z1 + 1e-6;
/** Two boxes clear of each other across the floor (x, z). */
const apart = (a: THREE.Box3, b: THREE.Box3) => a.max.x <= b.min.x + 1e-6 || b.max.x <= a.min.x + 1e-6 || a.max.z <= b.min.z + 1e-6 || b.max.z <= a.min.z + 1e-6 || a.max.y <= b.min.y || b.max.y <= a.min.y;
