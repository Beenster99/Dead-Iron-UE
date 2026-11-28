import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { allOut, canTakeOff, fitsOn, footPostStands, lockerOn, stowedIn, inTheWay, isGone, mountsGone, mountsMissing, placeOf, placesOf, type PartPlace } from '../src/sim/parts';
import { slotOf } from '../src/sim/catalogue';
import { Simulation } from '../src/sim/simulation';
import { specOf } from '../src/sim/specs';
import { towPoints } from '../src/sim/vehicle';
import { shellPieces } from '../src/view/partsView';
import type { TruckState } from '../src/sim/world';

/**
 * STRIPPED TO HER FRAME (change set 269; owner, 27 Nov 2026: "strip it down to the chassis
 * beams, the axles, the wheels, a steering wheel and an engine. All body panels essentially
 * should be removable and restorable"). Every body panel of hers comes off by the game's own
 * rules (bolts out, what is in its way off first, in some order), and goes back on in the order
 * they allow; her roof's rails go with her roof.
 */
const DT = 1 / 60;

/** The kinds stripped so far, and the places that must come off each (her body: not her slots, wheels, add-ons, or what no truck comes with). */
const KINDS = ['ranger', 'surveyor', 'carrier', 'scout', 'wayfarer', 'drover', 'colossus'];
const bodyPlaces = (kind: string): PartPlace[] => placesOf(kind).filter((p) => !slotOf(kind, p.id) && p.wheel === undefined && !p.addon && !CONFIG.parts.leftOff.includes(p.id));

/** Takes off everything that can come off, a pass at a time, until a pass takes nothing. */
function stripAll(sim: Simulation, t: TruckState): void {
  // (Her bonnet open for what is under it; a cab that tips kept down, for what is on it.)
  t.bonnet = specOf(t).cabTilt ? [false, false] : [true, true];
  // (Her recovery kit off her bed sides first: sim/parts.ts kitOnIt.)
  for (const [id, k] of Object.entries(sim.state.kit)) if (k.on === t.id) delete sim.state.kit[id];
  // (And her things out of her lockers, for a locker body: sim/parts.ts stowedIn.)
  for (const [id, it] of Object.entries(sim.state.items)) if (it.place === 'stowed' && it.stow === t.id) delete sim.state.items[id];
  for (let pass = 0; pass < 20; pass++) {
    let took = 0;
    for (const p of bodyPlaces(t.spec)) {
      if (isGone(t, p.id)) continue;
      t.unbolted[p.id] = allOut(p);
      if (!canTakeOff(t, p.id, sim.state)) continue;
      sim.step([{ playerId: 'p', targetId: t.id, control: 'partOff', value: 0, ref: p.id }], DT);
      if (isGone(t, p.id)) took++;
      // (Laid down at once: a hand holds one part.)
      const held = Object.values(sim.state.parts).find((o) => o.holder === 'p');
      if (held) Object.assign(held, { where: 'lying', holder: null });
    }
    if (!took) break;
  }
}

describe('stripping a truck to her frame', () => {
  for (const kind of KINDS) {
    it(`takes every body panel off a ${kind} and puts them all back`, () => {
      const sim = new Simulation(['healthy'], [kind]);
      sim.addPlayer('p', 'Tester');
      const t = Object.values(sim.state.trucks).find((o) => o.spec === kind)!;
      expect(towPoints(t).some((p) => p.id.endsWith('/roofLeft')), 'her roof rail, roof on').toBe(placeOf(kind, 'roof') ? true : towPoints(t).some((p) => p.id.endsWith('/roofLeft')));
      stripAll(sim, t);
      const left = bodyPlaces(kind).filter((p) => !isGone(t, p.id));
      expect(left.map((p) => `${p.id} (in the way: ${inTheWay(t, p).parts.map((q) => q.id).join(', ')})`), 'all off').toEqual([]);
      // (What is left of her painted metal is her frame and the cab's works: some, but none of what came off.)
      expect(shellPieces(kind).length).toBeGreaterThan(0);
      if (placeOf(kind, 'roof')) expect(towPoints(t).some((p) => p.id.endsWith('/roofLeft')), 'her roof rail, gone with it').toBe(false);
      // Back on: each loose part, as far as what it hangs on allows, pass by pass.
      for (let pass = 0; pass < 20; pass++) {
        let fitted = 0;
        for (const o of Object.values(sim.state.parts)) {
          const p = placeOf(kind, o.place)!;
          if (mountsGone(t, p).length) continue;
          sim.step([{ playerId: 'p', targetId: t.id, control: 'partTake', value: 0, ref: o.id }], DT);
          sim.step([{ playerId: 'p', targetId: t.id, control: 'partFit', value: 0, ref: o.id }], DT);
          if (!isGone(t, o.place)) fitted++;
        }
        if (!fitted) break;
      }
      expect(bodyPlaces(kind).filter((p) => isGone(t, p.id)).map((p) => p.id), 'all back').toEqual([]);
    });
  }

  it('keeps a door off until her side is on, and her side on while her door is', () => {
    const sim = new Simulation(['healthy']);
    const t = sim.state.trucks['truck-1'];
    const side = placeOf('ranger', 'cabSideR')!;
    expect(inTheWay(t, side).parts.map((p) => p.id).sort()).toEqual(['doorR', 'mirrorR', 'roof']);
    t.gone.push('cabSideR', 'doorR');
    expect(mountsGone(t, placeOf('ranger', 'doorR')!).map((p) => p.id)).toEqual(['cabSideR']);
  });

  for (const kind of ['ranger', 'scout', 'wayfarer']) {
    it(`lets you walk in among a stripped ${kind}'s frame`, () => {
      const sim = new Simulation(['healthy'], [kind]);
      sim.addPlayer('p', 'Tester');
      const t = Object.values(sim.state.trucks).find((o) => o.spec === kind)!;
      const posts = specOf(t).body.footVR.map((_, i) => i);
      expect(posts.every((i) => footPostStands(t, i)), 'whole: all stand').toBe(true);
      stripAll(sim, t);
      // (Her cab's posts go; her bed's stand for its floor.)
      const cab = { ranger: [0], scout: [0, 1], wayfarer: [0, 1] }[kind]!;
      expect(posts.filter((i) => !footPostStands(t, i)), 'stripped: her cab open').toEqual(cab);
    });
  }

  it("keeps a Drover's locker body on while her things are in it, and takes its lockers and lamp with it", () => {
    const sim = new Simulation(['healthy'], ['drover']);
    sim.addPlayer('p', 'Tester');
    const t = Object.values(sim.state.trucks).find((o) => o.spec === 'drover')!;
    t.unbolted.lockersR = allOut(placeOf('drover', 'lockersR')!);
    // (Her own gear is in her lockers as she comes, and her kit hangs on their sides.)
    expect(stowedIn(sim.state, t, 'lockersR')).toBe(true);
    expect(canTakeOff(t, 'lockersR', sim.state)).toBe(false);
    for (const [id, k] of Object.entries(sim.state.kit)) if (k.on === t.id) delete sim.state.kit[id];
    for (const [id, it] of Object.entries(sim.state.items)) if (it.place === 'stowed' && it.stow === t.id) delete sim.state.items[id];
    expect(canTakeOff(t, 'lockersR', sim.state)).toBe(true);
    const k = specOf(t).lockers!.findIndex((L) => L.place === 'lockersR');
    sim.step([{ playerId: 'p', targetId: t.id, control: `locker${k}`, value: 1 }], DT);
    sim.step([{ playerId: 'p', targetId: t.id, control: 'workLights', value: 1 }], DT);
    expect(t.lockers?.[k]).toBe(true);
    sim.step([{ playerId: 'p', targetId: t.id, control: 'partOff', value: 0, ref: 'lockersR' }], DT);
    expect(isGone(t, 'lockersR')).toBe(true);
    // (Its lockers are gone with it, shut; her lamp on it with it, and the WORK switch does nothing.)
    expect(lockerOn(t, k)).toBe(false);
    expect(t.lockers?.[k]).toBe(false);
    expect(t.workLights).toBe(false);
    sim.step([{ playerId: 'p', targetId: t.id, control: `locker${k}`, value: 1 }], DT);
    sim.step([{ playerId: 'p', targetId: t.id, control: 'workLights', value: 1 }], DT);
    expect(t.lockers?.[k]).toBe(false);
    expect(t.workLights).toBe(false);
    // (The other side's lockers are still hers.)
    expect(lockerOn(t, specOf(t).lockers!.findIndex((L) => L.place === 'lockersL'))).toBe(true);
  });

  it('says what a door hangs on when it will not go back on', () => {
    const sim = new Simulation(['healthy']);
    sim.addPlayer('p', 'Tester');
    const t = sim.state.trucks['truck-1'];
    for (const id of ['doorR', 'mirrorR', 'roof', 'cabSideR']) {
      t.unbolted[id] = allOut(placeOf('ranger', id)!);
      sim.step([{ playerId: 'p', targetId: t.id, control: 'partOff', value: 0, ref: id }], DT);
      const held = Object.values(sim.state.parts).find((o) => o.holder === 'p');
      if (held) Object.assign(held, { where: 'lying', holder: null });
    }
    const door = Object.values(sim.state.parts).find((o) => o.place === 'doorR')!;
    const side = Object.values(sim.state.parts).find((o) => o.place === 'cabSideR')!;
    expect(fitsOn(door, t)).toBe(false);
    expect(mountsMissing(door, t)!.map((p) => p.id)).toEqual(['cabSideR']);
    expect(mountsMissing(side, t)).toEqual([]);
    expect(fitsOn(side, t)).toBe(true);
    // (A door does not go on a truck that has her own door on: not "missing mounts", just no.)
    const other = new Simulation(['healthy']).state.trucks['truck-1'];
    expect(mountsMissing(door, other)).toBeNull();
  });

  it("won't take a Drover's cab parts off with her cab tipped up", () => {
    const sim = new Simulation(['healthy'], ['drover']);
    const t = Object.values(sim.state.trucks).find((o) => o.spec === 'drover')!;
    const roof = placeOf('drover', 'roof')!;
    t.unbolted.roof = allOut(roof);
    for (const id of ['cabSideL', 'cabSideR', 'cabBack', 'screenFrame', 'mirrorL', 'mirrorR', 'screenL', 'screenR', 'doorL', 'doorR']) if (!isGone(t, id)) t.gone.push(id);
    t.bonnet = [false, false];
    expect(canTakeOff(t, 'roof', sim.state)).toBe(true);
    t.bonnet = [true, true];
    expect(canTakeOff(t, 'roof', sim.state)).toBe(false);
  });

  it("won't take a Scout's roof off with her planks on its bars", () => {
    const sim = new Simulation(['healthy'], ['scout']);
    const t = Object.values(sim.state.trucks).find((o) => o.spec === 'scout')!;
    for (const id of ['sideL', 'sideR', 'screenFrame']) t.gone.push(id);
    t.unbolted.roof = allOut(placeOf('scout', 'roof')!);
    const planks = Object.values(sim.state.kit).filter((k) => k.on === t.id && k.kind === 'plank');
    expect(planks.length).toBeGreaterThan(0);
    expect(canTakeOff(t, 'roof', sim.state)).toBe(false);
    for (const k of planks) delete sim.state.kit[k.id];
    expect(canTakeOff(t, 'roof', sim.state)).toBe(true);
  });

  it("won't take her roof off with a winch's hook on its rail", () => {
    const sim = new Simulation(['healthy', 'healthy']);
    const [a, b] = ['truck-1', 'truck-2'].map((id) => sim.state.trucks[id]);
    for (const id of ['cabSideL', 'cabSideR', 'cabBack', 'screenFrame', 'roof']) b.unbolted[id] = allOut(placeOf('ranger', id)!);
    expect(canTakeOff(b, 'roof', sim.state)).toBe(true);
    a.winch.anchor = `${b.id}/roofLeft`;
    expect(canTakeOff(b, 'roof', sim.state)).toBe(false);
  });
});
