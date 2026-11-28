import { describe, expect, it } from 'vitest';
import { footprint } from '../src/sim/cargo';
import * as THREE from 'three';
import { CONFIG } from '../src/config';
import { specOf, POWERED } from '../src/sim/specs';
import { allOut, boltTime, goneAtStart, goneMass, inTheWay, placeOf, placesOf, PLACES, type PartPlace } from '../src/sim/parts';
import type { TruckState } from '../src/sim/world';

/** A part's bolts all out, as the spanner or the screwdriver would leave them (the tools' own test is below). */
const loosen = (t: TruckState, place: string): void => {
  t.unbolted[place] = allOut(placeOf(t.spec, place)!);
};
import { dealDecay } from '../src/sim/decay';
import { newTruck } from '../src/sim/vehicle';
import { Simulation } from '../src/sim/simulation';
import { drawingOf, piecesOf } from '../src/view/partsView';

type G = THREE.BufferGeometry;

/** Each kind's drawing as the truck's view puts it together, with her hinged parts. */
const drawing = drawingOf;

function box(gs: G[]): THREE.Box3 {
  const b = new THREE.Box3();
  for (const g of gs) {
    g.computeBoundingBox();
    b.union(g.boundingBox!);
  }
  return b;
}

/** Where a place is drawn (its right-side drawing mirrored for a left one, as the view does). */
function drawnBox(kind: string, p: PartPlace): THREE.Box3 {
  const d = drawing(kind);
  // (A road wheel is drawn by her running gear, at its place: piecesOf gives it there.)
  if (p.drawn === 'wheel') return box(piecesOf(kind, p));
  const pick = p.drawn === 'body' ? d.body.filter((g) => g.userData.panel === p.id) : p.drawn === 'door' ? d.door : p.drawn === 'bonnet' ? d.bonnet : d.lid;
  const b = box(pick);
  if ((p.drawn === 'door' || p.drawn === 'bonnet') && p.side === 0) return new THREE.Box3(new THREE.Vector3(-b.max.x, b.min.y, b.min.z), new THREE.Vector3(-b.min.x, b.max.y, b.max.z));
  return b;
}

/** What is gone from her body (not her add-ons: no truck comes with a snorkel). */
// (What she has gone of her body: not her add-on, nor what no truck comes with, `CONFIG.parts.leftOff`.)
const body = (t: { gone: string[] }) => t.gone.filter((g) => g !== 'snorkel' && !CONFIG.parts.leftOff.includes(g));

describe('the parts register', () => {
  it('names the places on every kind of vehicle', () => {
    for (const kind of POWERED) {
      const places = placesOf(kind);
      expect(places.length, kind).toBeGreaterThan(5);
      expect(new Set(places.map((p) => p.id)).size, `${kind}: each place once`).toBe(places.length);
      for (const p of places) {
        expect(p.mass, `${kind} ${p.id}`).toBeGreaterThan(0);
        expect(p.fixing === 'hand' ? p.bolts.length === 0 : p.bolts.length >= 2, `${kind} ${p.id}: its fixings`).toBe(true);
      }
    }
    // The owner's first list (15 Nov 2026): doors, a bonnet, wings, lamps, mirrors, bumper, windscreen, and the bed's.
    const ids = new Set(placesOf('ranger').map((p) => p.id));
    for (const id of ['doorL', 'doorR', 'bonnetL', 'bonnetR', 'bonnetTop', 'wingL', 'wingR', 'lampL', 'lampR', 'mirrorL', 'mirrorR', 'bumper', 'screenL', 'screenR', 'tailgate', 'bedSideL', 'bedSideR', 'hoops']) expect(ids.has(id), id).toBe(true);
    for (const kind of ['scout', 'wayfarer']) expect(placesOf(kind).some((p) => p.drawn === 'lid'), `${kind}'s bonnet`).toBe(true);
  });

  it('finds every place in her drawing, with its fixings and grip on the part', () => {
    for (const kind of Object.keys(PLACES)) {
      for (const p of placesOf(kind)) {
        const b = drawnBox(kind, p);
        expect(b.isEmpty(), `${kind} ${p.id}: drawn`).toBe(false);
        const near = b.clone().expandByScalar(0.08);
        for (const at of p.bolts) expect(near.containsPoint(new THREE.Vector3(...at)), `${kind} ${p.id}: bolt at ${at}`).toBe(true);
        expect(b.clone().expandByScalar(0.15).containsPoint(new THREE.Vector3(...p.grip)), `${kind} ${p.id}: grip`).toBe(true);
      }
    }
  });

  it('sits every bolt on the part as drawn, not floating off it', () => {
    // (Owner, 18 Nov 2026: "some of them are floating". A bolt's head is on the part's own
    // surface, within a centimetre and a bit; a door's are on her hinges.)
    const tri = new THREE.Triangle();
    const q = new THREE.Vector3();
    for (const kind of Object.keys(PLACES)) {
      for (const p of placesOf(kind)) {
        if (!p.bolts.length) continue;
        const gs = piecesOf(kind, p).map((g) => (g.index ? g.toNonIndexed() : g));
        for (const at of p.bolts) {
          const v = new THREE.Vector3(...at);
          let best = Infinity;
          for (const g of gs) {
            const pos = g.attributes.position;
            for (let i = 0; i < pos.count; i += 3) {
              tri.a.fromBufferAttribute(pos, i);
              tri.b.fromBufferAttribute(pos, i + 1);
              tri.c.fromBufferAttribute(pos, i + 2);
              tri.closestPointToPoint(v, q);
              best = Math.min(best, q.distanceTo(v));
            }
          }
          expect(best, `${kind} ${p.id}: bolt at ${at} is ${(best * 100).toFixed(1)} cm off her`).toBeLessThan(0.015);
        }
      }
    }
  });

  it('registers every part her drawing names', () => {
    // (Not parts that come off: the Ranger's rear end under another kind's body, the Surveyor's mast.)
    const fixed = new Set(['rearEnd', 'jib']);
    for (const kind of Object.keys(PLACES)) {
      const ids = new Set(placesOf(kind).map((p) => p.id));
      for (const g of drawing(kind).body) {
        const n = g.userData.panel as string | undefined;
        if (n && !fixed.has(n)) expect(ids.has(n), `${kind}: ${n} drawn but not registered`).toBe(true);
      }
    }
  });

  it("deals a wreck's empty places from her decay record", () => {
    let extras = 0;
    for (let seed = 1; seed < 400; seed += 7) {
      const d = dealDecay(seed, [0.6, 1]);
      for (const kind of Object.keys(PLACES)) {
        const gone = goneAtStart(kind, d);
        expect(gone, 'the same each time').toEqual(goneAtStart(kind, d));
        for (const p of placesOf(kind)) {
          const was =
            p.drawn === 'door' ? d.missing.doors[p.side!]
            : p.drawn === 'bonnet' ? d.missing.panels[p.side!]
            : p.drawn === 'lid' ? d.missing.panels[0]
            : d.missing.parts.includes(p.id) || !!p.addon || CONFIG.parts.leftOff.includes(p.id);
          // What her record says has gone, has; anything more is one of the parts named since (`CONFIG.decay.more`).
          if (was) expect(gone, `${kind} ${p.id}`).toContain(p.id);
          else if (gone.includes(p.id)) {
            expect(CONFIG.decay.more.map((m) => m.id), `${kind} ${p.id}`).toContain(p.id);
            extras++;
          }
        }
      }
    }
    expect(extras, 'mirrors and bumpers go too').toBeGreaterThan(0);
    // A truck that is nobody's wreck has everything, but her add-ons (her snorkel), which the shop
    // sells, and what was only for show (her old load and canopy hoops: CONFIG.parts.leftOff).
    expect(goneAtStart('ranger', undefined)).toEqual(['hoops', 'load', 'snorkel']);
  });

  it('makes a truck with her empty places, and a gone door cannot be shut', () => {
    const d = { ...dealDecay(5, [0.9, 1]), missing: { doors: [true, false] as [boolean, boolean], panels: [false, true] as [boolean, boolean], parts: ['wingL', 'lampR'] } };
    const t = newTruck('truck-1', 0, 0, 0, 'abandoned', 0, d);
    for (const id of ['doorL', 'bonnetR', 'wingL', 'lampR']) expect(t.gone).toContain(id);
    expect(t.gone).not.toContain('doorR');
    expect(t.doors[0], 'a door that has gone is as good as open').toBe(true);
    const sim = new Simulation('healthy');
    const own = Object.values(sim.state.trucks)[0];
    own.gone = ['doorL'];
    own.doors = [true, false];
    sim.step([{ playerId: 'p', targetId: own.id, control: 'doorLeft', value: 0 }], 1 / 60);
    expect(own.doors[0]).toBe(true);
    sim.step([{ playerId: 'p', targetId: own.id, control: 'doorRight', value: 1 }], 1 / 60);
    expect(own.doors[1]).toBe(true);
  });

  it('leaves the start trucks of a new game whole when they are not worn', () => {
    const sim = new Simulation('healthy');
    for (const t of Object.values(sim.state.trucks)) if (!t.decay) expect(body(t)).toEqual([]);
  });
});

describe('parts off by hand (step R2)', () => {
  const DT = 1 / 60;
  const send = (sim: Simulation, control: string, targetId: string, ref: string, value = 1, args?: number[]) => sim.step([{ playerId: 'p', targetId, control, value, ref, ...(args ? { args } : {}) }], DT);

  it('takes a part off by hand, lays it down, and fits it to another truck of the same make', () => {
    const sim = new Simulation(['healthy', 'healthy']);
    const [a, b] = ['truck-1', 'truck-2'].map((id) => sim.state.trucks[id]);
    loosen(a, 'mirrorR');
    send(sim, 'partOff', a.id, 'mirrorR');
    expect(a.gone).toContain('mirrorR');
    const id = Object.keys(sim.state.parts)[0];
    expect(sim.state.parts[id]).toMatchObject({ place: 'mirrorR', kind: 'ranger', where: 'held', holder: 'p', hand: 1 });
    // On the ground, and up again.
    const lay: [number, number] = [a.pos[0] + 3, a.pos[2]];
    send(sim, 'partLay', a.id, id, 1, [...lay, 0.5]);
    expect(sim.state.parts[id]).toMatchObject({ where: 'lying', holder: null, at: lay });
    send(sim, 'partTake', a.id, id, 0);
    expect(sim.state.parts[id]).toMatchObject({ where: 'held', hand: 0 });
    // Not onto a truck that still has her own mirror there.
    send(sim, 'partFit', b.id, id);
    expect(sim.state.parts[id]).toBeDefined();
    // Her own off (the other hand: the first part stays in the left), and the first on in its place.
    loosen(b, 'mirrorR');
    sim.step([{ playerId: 'q', targetId: b.id, control: 'partOff', value: 1, ref: 'mirrorR' }], DT);
    expect(b.gone).toContain('mirrorR');
    send(sim, 'partFit', b.id, id);
    expect(b.gone).not.toContain('mirrorR');
    expect(sim.state.parts[id]).toBeUndefined();
  });

  it('takes off only what is loose (the hoops and the load always are), and not through the tarpaulin', () => {
    const sim = new Simulation('healthy');
    const t = sim.state.trucks['truck-1'];
    for (const place of ['wingR', 'doorL', 'bumper', 'bonnetTop']) send(sim, 'partOff', t.id, place);
    expect(body(t)).toEqual([]);
    expect(Object.keys(sim.state.parts)).toEqual([]);
    t.parts.tarp = true;
    send(sim, 'partOff', t.id, 'hoops');
    expect(body(t)).toEqual([]);
  });

  it('fits a part only where it is drawn the same', () => {
    const sim = new Simulation(['healthy', 'healthy', 'healthy'], ['ranger', 'surveyor', 'scout']);
    const [ranger, surveyor, scout] = ['truck-1', 'truck-2', 'truck-3'].map((id) => sim.state.trucks[id]);
    surveyor.gone = ['mirrorL'];
    scout.gone = ['mirrorL'];
    loosen(ranger, 'mirrorL');
    send(sim, 'partOff', ranger.id, 'mirrorL');
    const id = Object.keys(sim.state.parts)[0];
    // (A Scout's mirror is her own; the Surveyor stands on the Ranger's cab, so hers is the same.)
    send(sim, 'partFit', scout.id, id);
    expect(scout.gone).toContain('mirrorL');
    send(sim, 'partFit', surveyor.id, id);
    expect(surveyor.gone).toEqual([]);
  });

  it('leaves what a player held where they stood when they go, and the truck lighter by what came off', () => {
    const sim = new Simulation(['healthy', 'healthy']);
    sim.addPlayer('p', 'P');
    const [a, b] = ['truck-1', 'truck-2'].map((id) => sim.state.trucks[id]);
    // (Her load put back in her bed first: she comes without it, CONFIG.parts.leftOff.)
    a.gone = a.gone.filter((g) => g !== 'load');
    b.gone = b.gone.filter((g) => g !== 'load');
    const laden = goneMass(a);
    send(sim, 'partOff', a.id, 'load');
    expect(goneMass(a) - laden).toBe(placeOf('ranger', 'load')!.mass);
    sim.removePlayer('p');
    expect(Object.values(sim.state.parts)[0]).toMatchObject({ where: 'lying', holder: null });
    // Standing on her springs, she rides higher for the load gone.
    for (let i = 0; i < 240; i++) sim.step([], DT);
    // (60 kg on 7 tonnes: about a millimetre.)
    expect(a.pos[1] - b.pos[1]).toBeGreaterThan(0.0005);
  });
});

describe('parts and the kit', () => {
  it("keeps a bed side on while the kit hangs on it, and the start trucks' bed sides on", () => {
    const sim = new Simulation('healthy', [], 12345);
    const t = sim.state.trucks['truck-1'];
    expect(t.gone.some((g) => g.startsWith('bedSide'))).toBe(false);
    loosen(t, 'bedSideL');
    sim.step([{ playerId: 'p', targetId: t.id, control: 'partOff', value: 1, ref: 'bedSideL' }], 1 / 60);
    expect(t.gone).not.toContain('bedSideL');
    // The planks off her (they hang on her left side), and the side comes off.
    for (const k of Object.values(sim.state.kit)) if (k.on === t.id && k.kind === 'plank') Object.assign(k, { place: 'laid', at: [0, 0] });
    sim.step([{ playerId: 'p', targetId: t.id, control: 'partOff', value: 1, ref: 'bedSideL' }], 1 / 60);
    expect(t.gone).toContain('bedSideL');
  });
});

describe('bolts and screws (step R3)', () => {
  const DT = 1 / 60;
  const go = (sim: Simulation, control: string, targetId: string, ref: string, value = 1, args?: number[]) => sim.step([{ playerId: 'p', targetId, control, value, ref, ...(args ? { args } : {}) }], DT);

  it('turns screws out only with the screwdriver in hand, and then the part comes off', () => {
    const sim = new Simulation('healthy');
    const t = sim.state.trucks['truck-1'];
    go(sim, 'partOff', t.id, 'mirrorR');
    expect(body(t), 'its screws are in').toEqual([]);
    go(sim, 'bolt', t.id, 'mirrorR', 0, [1]);
    expect(t.unbolted, 'no tool in hand').toEqual({});
    go(sim, 'itemTake', t.id, 'spanner', 1);
    go(sim, 'bolt', t.id, 'mirrorR', 0, [1]);
    expect(t.unbolted, 'the spanner is not for screws').toEqual({});
    go(sim, 'itemTake', t.id, 'screwdriver', 1);
    go(sim, 'bolt', t.id, 'mirrorR', 0, [1]);
    expect(t.unbolted.mirrorR).toBe(1);
    go(sim, 'partOff', t.id, 'mirrorR');
    expect(body(t), 'one screw still in').toEqual([]);
    go(sim, 'bolt', t.id, 'mirrorR', 1, [1]);
    go(sim, 'partOff', t.id, 'mirrorR');
    expect(body(t)).toEqual(['mirrorR']);
    expect(t.unbolted.mirrorR).toBeUndefined();
  });

  it('puts a part back on loose, and its bolts back in one by one', () => {
    const sim = new Simulation('healthy');
    const t = sim.state.trucks['truck-1'];
    go(sim, 'itemTake', t.id, 'spanner', 1);
    for (const i of [0, 1, 2, 3]) go(sim, 'bolt', t.id, 'doorL', i, [1]);
    go(sim, 'partOff', t.id, 'doorL', 0);
    expect(body(t)).toEqual(['doorL']);
    expect(t.doors[0], 'a door gone is as good as open').toBe(true);
    const id = Object.keys(sim.state.parts)[0];
    go(sim, 'partFit', t.id, id);
    expect(body(t)).toEqual([]);
    expect(t.unbolted.doorL, 'on, but loose').toBe(15);
    go(sim, 'bolt', t.id, 'doorL', 0, [0]);
    expect(t.unbolted.doorL).toBe(14);
    for (const i of [1, 2]) go(sim, 'bolt', t.id, 'doorL', i, [0]);
    expect(t.unbolted.doorL).toBe(8);
    go(sim, 'bolt', t.id, 'doorL', 3, [0]);
    expect(t.unbolted.doorL).toBeUndefined();
    // (Nothing to turn on a place with no part on it.)
    t.gone.push('wingL');
    go(sim, 'bolt', t.id, 'wingL', 0, [1]);
    expect(t.unbolted.wingL).toBeUndefined();
  });

  it("gives every bolted part 2 to 4 fixings (a road wheel 4 or 5 nuts), and a rusty wreck's take longer", () => {
    for (const kind of Object.keys(PLACES)) for (const p of placesOf(kind)) if (p.fixing !== 'hand') expect(p.bolts.length, `${kind} ${p.id}`).toBeGreaterThanOrEqual(2);
    for (const kind of Object.keys(PLACES)) for (const p of placesOf(kind)) expect(p.bolts.length, `${kind} ${p.id}`).toBeLessThanOrEqual(p.drawn === 'wheel' ? 5 : 4);
    const sim = new Simulation('healthy');
    const own = sim.state.trucks['truck-1'];
    expect(boltTime(own)).toBeCloseTo(CONFIG.parts.boltTime[0]);
    const old = newTruck('w', 0, 0, 0, 'abandoned', 0, dealDecay(3, [1, 1]));
    expect(boltTime(old)).toBeCloseTo(CONFIG.parts.boltTime[1]);
  });
});

describe('spares and carrying parts (step R4)', () => {
  const DT = 1 / 60;
  const go = (sim: Simulation, control: string, targetId: string, ref: string, value = 1, args?: number[]) => sim.step([{ playerId: 'p', targetId, control, value, ref, ...(args ? { args } : {}) }], DT);
  const mine = (sim: Simulation) => Object.values(sim.state.parts).find((o) => o.holder === 'p')!;

  it('makes a worn start truck whole again from the parts yard, every part new and bolted on', () => {
    // (A seed whose start truck has lost several parts.)
    let sim = new Simulation('healthy', [], 1);
    for (let seed = 2; sim.state.trucks['truck-1'].gone.length < 3 && seed < 200; seed++) sim = new Simulation('healthy', [], seed);
    const t = sim.state.trucks['truck-1'];
    // (Her old load and hoops no truck comes with: the yard has none. CONFIG.parts.leftOff.)
    const lost = body(t);
    expect(lost.length).toBeGreaterThanOrEqual(3);
    for (const place of lost) {
      go(sim, 'partNew', t.id, `${t.spec}|${place}`);
      const o = mine(sim);
      expect(o).toMatchObject({ place, from: 'rack', where: 'held' });
      go(sim, 'partFit', t.id, o.id);
      expect(t.gone).not.toContain(place);
      const p = placeOf(t.spec, place)!;
      if (p.fixing === 'hand') continue;
      // Its bolts in, with the tool for them.
      go(sim, 'itemTake', t.id, p.fixing === 'bolts' ? 'spanner' : 'screwdriver');
      p.bolts.forEach((_, i) => go(sim, 'bolt', t.id, place, i, [0]));
    }
    expect(body(t)).toEqual([]);
    expect(t.unbolted).toEqual({});
    // (Only the spare wheel she carries on her bed: I3.)
    expect(Object.keys(sim.state.parts).filter((k) => !k.startsWith('wheel@spare'))).toEqual([]);
  });

  it('never runs out, has no loads for sale, and takes back only its own', () => {
    const sim = new Simulation(['healthy', 'healthy']);
    const t = sim.state.trucks['truck-1'];
    go(sim, 'partNew', t.id, 'ranger|load');
    go(sim, 'partNew', t.id, 'ranger|nothing');
    expect(Object.keys(sim.state.parts)).toEqual([]);
    go(sim, 'partNew', t.id, 'scout|mirrorL', 0);
    go(sim, 'partNew', t.id, 'scout|mirrorL', 1);
    expect(Object.values(sim.state.parts).filter((o) => o.where === 'held')).toHaveLength(2);
    const id = mine(sim).id;
    go(sim, 'partReturn', t.id, id);
    expect(sim.state.parts[id]).toBeUndefined();
    // A part off a truck is not the yard's to take back.
    t.unbolted.mirrorR = 3;
    go(sim, 'partOff', t.id, 'mirrorR', 0);
    const off = Object.values(sim.state.parts).find((o) => o.from === t.id)!;
    go(sim, 'partReturn', t.id, off.id);
    expect(sim.state.parts[off.id]).toBeDefined();
  });

  it('carries parts on a load floor, by its weight, and gives them back', () => {
    const sim = new Simulation(['healthy', 'healthy', 'healthy'], ['ranger', 'ranger', 'surveyor']);
    const [a, b, c] = ['truck-1', 'truck-2', 'truck-3'].map((id) => sim.state.trucks[id]);
    for (let i = 0; i < 240; i++) sim.step([], DT);
    go(sim, 'partNew', a.id, 'ranger|doorL');
    const id = mine(sim).id;
    // Nowhere to carry it on the Surveyor's shut box body.
    go(sim, 'partStow', c.id, id, 1, [0, 1, 0]);
    expect(sim.state.parts[id].where).toBe('held');
    // In the Ranger's bed (put down beyond its edge: it is kept on the floor, all of it: sim/cargo.ts; her own load out of it first, to make room).
    // (The other Ranger, to compare her with, likewise.)
    a.gone.push('load');
    b.gone.push('load');
    go(sim, 'partStow', a.id, id, 1, [5, 2, 0.3]);
    expect(sim.state.parts[id]).toMatchObject({ where: 'carried', on: a.id });
    const o = sim.state.parts[id];
    const room = footprint(o.kind, o.place, o.at[0], o.at[1], o.yaw)!;
    expect(room.x1).toBeLessThanOrEqual(specOf(a).loadFloor!.x + CONFIG.parts.cargo.overhang + 1e-6);
    expect(o.at[0]).toBeGreaterThan(0);
    for (let i = 0; i < 240; i++) sim.step([], DT);
    expect(a.cargo).toBe(placeOf('ranger', 'doorL')!.mass);
    expect(b.pos[1] - a.pos[1], 'she sits lower for it').toBeGreaterThan(0.0003);
    go(sim, 'partTake', a.id, id, 0);
    expect(sim.state.parts[id]).toMatchObject({ where: 'held', on: null });
    sim.step([], DT);
    expect(a.cargo).toBe(0);
  });
});

describe("a part's own look (renovation step R5's start)", () => {
  const DT = 1 / 60;
  const go = (sim: Simulation, control: string, targetId: string, ref: string, value = 1, args?: number[]) => sim.step([{ playerId: 'p', targetId, control, value, ref, ...(args ? { args } : {}) }], DT);

  it('keeps a new door new on an old truck, and an old one old on another', () => {
    const sim = new Simulation(['healthy', 'healthy'], [], 77);
    const [a, b] = ['truck-1', 'truck-2'].map((id) => sim.state.trucks[id]);
    a.gone = a.gone.filter((g) => g !== 'doorL');
    b.gone = b.gone.filter((g) => g !== 'doorL');
    // Her old door off: it keeps her look.
    a.unbolted.doorL = 15;
    go(sim, 'partOff', a.id, 'doorL', 0);
    const old = Object.values(sim.state.parts).find((o) => o.place === 'doorL')!;
    expect(old.look, 'her rust, her paint and her dents').toEqual({ age: a.decay!.age, livery: a.decay!.livery, dents: a.id });
    // A new one from the yard, on her: new.
    go(sim, 'partNew', a.id, 'ranger|doorL', 1);
    const fresh = Object.values(sim.state.parts).find((o) => o.from === 'rack')!;
    go(sim, 'partFit', a.id, fresh.id);
    expect(a.looks?.doorL).toEqual({ age: 0, livery: 0 });
    // Her old door onto the other truck: it looks as it did on her, and off again it still does.
    b.unbolted.doorL = 15;
    sim.step([{ playerId: 'q', targetId: b.id, control: 'partOff', value: 1, ref: 'doorL' }], DT);
    go(sim, 'partFit', b.id, old.id);
    expect(b.looks?.doorL).toEqual(old.look);
    b.unbolted.doorL = 15;
    go(sim, 'partOff', b.id, 'doorL', 0);
    expect(Object.values(sim.state.parts).find((o) => o.holder === 'p' && o.place === 'doorL')!.look).toEqual(old.look);
    expect(b.looks?.doorL).toBeUndefined();
  });
});

describe('each part its own condition (step R5)', () => {
  it('keeps a rusted wing rusted, and dented as it was, on a clean truck', () => {
    const sim = new Simulation(['healthy', 'healthy'], [], 91);
    const [old, clean] = ['truck-1', 'truck-2'].map((id) => sim.state.trucks[id]);
    // (The second as new: no decay record.)
    delete clean.decay;
    old.gone = old.gone.filter((g) => g !== 'wingL');
    old.unbolted.wingL = 7;
    sim.step([{ playerId: 'p', targetId: old.id, control: 'partOff', value: 0, ref: 'wingL' }], 1 / 60);
    clean.unbolted.wingL = 7;
    sim.step([{ playerId: 'q', targetId: clean.id, control: 'partOff', value: 0, ref: 'wingL' }], 1 / 60);
    const wing = Object.values(sim.state.parts).find((o) => o.from === old.id)!;
    sim.step([{ playerId: 'p', targetId: clean.id, control: 'partFit', value: 1, ref: wing.id }], 1 / 60);
    expect(clean.looks?.wingL).toEqual({ age: old.decay!.age, livery: old.decay!.livery, dents: old.id });
    // Hers, taken off the clean truck: as new, no dents to carry.
    expect(Object.values(sim.state.parts).find((o) => o.from === clean.id)!.look).toEqual({ age: CONFIG.decay.own, livery: 0 });
  });
});

describe('what is in the way, and the radiator', () => {
  const DT = 1 / 60;
  const go = (sim: Simulation, control: string, targetId: string, ref: string, value = 1, args?: number[]) => sim.step([{ playerId: 'p', targetId, control, value, ref, ...(args ? { args } : {}) }], DT);

  it("takes the Ranger's radiator out only with the bonnet's top off, and her water goes with it", () => {
    const sim = new Simulation('healthy');
    const t = sim.state.trucks['truck-1'];
    const rad = placeOf('ranger', 'radiator')!;
    expect(inTheWay(t, rad).parts.map((p) => p.id)).toEqual(['bonnetTop']);
    go(sim, 'itemTake', t.id, 'spanner');
    // Under the bonnet's top its bolts cannot be got at.
    go(sim, 'bolt', t.id, 'radiator', 0, [1]);
    expect(t.unbolted.radiator).toBeUndefined();
    // The top off (its four bolts), then the radiator's four, and out it comes.
    for (const i of [0, 1, 2, 3]) go(sim, 'bolt', t.id, 'bonnetTop', i, [1]);
    go(sim, 'partOff', t.id, 'bonnetTop', 0);
    expect(inTheWay(t, rad).parts).toEqual([]);
    for (const i of [0, 1, 2, 3]) go(sim, 'bolt', t.id, 'radiator', i, [1]);
    expect(t.systems.coolant).toBeGreaterThan(0.5);
    sim.step([{ playerId: 'q', targetId: t.id, control: 'partOff', value: 0, ref: 'radiator' }], DT);
    expect(t.gone).toContain('radiator');
    expect(t.systems.coolant).toBe(0);
    // No cap to take off, and no water goes in, with no radiator.
    go(sim, 'radCap', t.id, '', 1);
    expect(t.parts.radCap).toBe(false);
    // A new one in, bolted, cap off, filled.
    sim.step([{ playerId: 'q', targetId: t.id, control: 'partFit', value: 1, ref: Object.values(sim.state.parts).find((o) => o.place === 'radiator')!.id }], DT);
    expect(t.gone).not.toContain('radiator');
    go(sim, 'radCap', t.id, '', 1);
    expect(t.parts.radCap).toBe(true);
    go(sim, 'itemTake', t.id, 'water');
    for (let i = 0; i < 600; i++) go(sim, 'pour', t.id, 'water', 0.05);
    expect(t.systems.coolant).toBeGreaterThan(0.5);
  });

  it("gets at the Drover's radiator only with her cab tipped, and a car's with her bonnet off", () => {
    const sim = new Simulation(['healthy', 'healthy'], ['drover', 'scout']);
    const [drover, scout] = ['truck-1', 'truck-2'].map((id) => sim.state.trucks[id]);
    expect(inTheWay(drover, placeOf('drover', 'radiator')!).shut).toBe(true);
    drover.bonnet = [true, true];
    expect(inTheWay(drover, placeOf('drover', 'radiator')!).shut).toBe(false);
    expect(inTheWay(scout, placeOf('scout', 'radiator')!).parts.map((p) => p.id)).toEqual(['lid']);
  });
});
