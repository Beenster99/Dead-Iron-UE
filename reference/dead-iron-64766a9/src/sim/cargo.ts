import * as THREE from 'three';
import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import type { Vec3 } from '../core/math';
import { lieOf, partShape, piecesOf } from '../view/partsView';
import { GEN_KIND, GEN_SMALL, newGen } from './generator';
import { isGone, looseMass, placeOf, spareWheels } from './parts';
import { specOf } from './specs';
import type { LoosePart, TruckState, WorldState } from './world';
import { len2 } from '../core/math';

/**
 * CARRYING (run 2, P8; CONFIG.parts.cargo, tests/cargo.test.ts). A part put on a truck's load
 * floor (her bed, a deck: `spec.loadFloor`) takes the room its shape takes, lying as it lies
 * (view/partsView.ts `lieOf`: its thinnest way up), and goes only where it fits: inside her
 * floor and clear of what is there already. A spare wheel or a whole engine fills much of a
 * small truck's bed; a part bigger than her floor every way round does not go in it at all.
 * Its weight rides where it lies (`weighCargo`): she sits down at the back with a load there.
 *
 * STACKING (owner, 23 Nov 2026: "fill the bed... at least two wheels plus a couple of wings"):
 * once there is no clear floor for it, a part goes on top of what is there (a wheel on a wheel,
 * a wing on a wheel), up to `cargo.high` m above her floor. It rests on the highest thing under
 * it (`LoosePart.lift`); take one out from under and what was on it comes down (`settle`, each
 * tick in `weighCargo`). Her own load and her lockers are never stacked on (a locker's lid opens).
 */

/** A rectangle on her floor (her design frame, metres): x across, z along. */
export interface Room {
  x0: number;
  x1: number;
  z0: number;
  z1: number;
}

const boxes = new Map<string, THREE.Box3>();
/** A part's box as it lies (its grip at the origin), made once for each kind's place. */
function lyingBox(kind: string, place: string): THREE.Box3 | null {
  const k = `${kind}|${place}`;
  if (boxes.has(k)) return boxes.get(k)!;
  const g = partShape(kind, place);
  const box = g ? g.boundingBox!.clone().applyMatrix4(new THREE.Matrix4().makeRotationFromQuaternion(lieOf(g).quat)) : null;
  if (box) boxes.set(k, box);
  return box;
}

/** How tall a part stands as it lies on a floor (m): a part with a lifting eye stands upright on its foot, the rest lie their thinnest way up. */
const heights = new Map<string, number>();
export function heightOf(kind: string, place: string): number {
  const k = `${kind}|${place}`;
  let h = heights.get(k);
  if (h !== undefined) return h;
  const g = partShape(kind, place);
  if (!g) h = 0;
  else if (placeOf(kind, place)?.eye) h = g.boundingBox!.max.y - g.boundingBox!.min.y;
  else {
    const b = lyingBox(kind, place)!;
    h = b.max.y - b.min.y;
  }
  heights.set(k, h);
  return h;
}

/** The room a part takes lying on a floor with its grip at (x, z), turned `yaw` (her design frame). */
export function footprint(kind: string, place: string, x: number, z: number, yaw: number): Room | null {
  const b = lyingBox(kind, place);
  if (!b) return null;
  const c = Math.cos(yaw);
  const s = Math.sin(yaw);
  let out: Room | null = null;
  for (const [px, pz] of [
    [b.min.x, b.min.z],
    [b.max.x, b.min.z],
    [b.min.x, b.max.z],
    [b.max.x, b.max.z],
  ]) {
    // (Turned about y by `yaw`, as the drawing turns it.)
    const rx = x + px * c + pz * s;
    const rz = z - px * s + pz * c;
    out = out ? { x0: Math.min(out.x0, rx), x1: Math.max(out.x1, rx), z0: Math.min(out.z0, rz), z1: Math.max(out.z1, rz) } : { x0: rx, x1: rx, z0: rz, z1: rz };
  }
  return out;
}

/** The parts on a truck's floor (but `except`). */
export function cargoOn(s: WorldState, truck: EntityId, except?: string): LoosePart[] {
  return Object.values(s.parts ?? {}).filter((o) => o.where === 'carried' && o.on === truck && o.id !== except);
}

/** The room her own load takes on her floor (a part of hers, `load`: the Ranger's crate and sacks), piece by piece, if she has one. */
const loads = new Map<string, Room[]>();
function ownLoad(kind: string): Room[] {
  let out = loads.get(kind);
  if (out) return out;
  const p = placeOf(kind, 'load');
  out = p
    ? piecesOf(kind, p).map((g) => {
        g.computeBoundingBox();
        const b = g.boundingBox!;
        return { x0: b.min.x, x1: b.max.x, z0: b.min.z, z1: b.max.z };
      })
    : [];
  loads.set(kind, out);
  return out;
}

const overlaps = (a: Room, b: Room, gap: number) => a.x0 < b.x1 + gap && b.x0 < a.x1 + gap && a.z0 < b.z1 + gap && b.z0 < a.z1 + gap;

/**
 * Where a part may go on a truck's floor, asked for at (x, z) turned `yaw`: there if it fits,
 * else the nearest place that does (turned a quarter if it fits only that way), then slid forward
 * as far as it goes and over to the nearer side; with no clear floor left, stacked on what is there (`stackFor`); null if there is no room for it on her (too big for her floor, or full).
 */
export function roomFor(s: WorldState, part: LoosePart, truck: EntityId, x: number, z: number, yaw: number, slide = true): { x: number; z: number; yaw: number; lift: number } | null {
  const t = s.trucks[truck];
  const F = t ? specOf(t).loadFloor : null;
  if (!t || !F || !Number.isFinite(x + z + yaw)) return null;
  const C = CONFIG.parts.cargo;
  // (The parts on her floor, each with its top: what another may be stacked on.)
  const stack = cargoOn(s, truck, part.id)
    .map((o) => {
      const r = footprint(o.kind, o.place, o.at[0], o.at[1], o.yaw);
      return r ? { ...r, lift: o.lift ?? 0, top: (o.lift ?? 0) + heightOf(o.kind, o.place), fam: nestOf(o) } : null;
    })
    .filter((r): r is Pile => !!r);
  const others: Room[] = [...stack];
  // (What is never stacked on: her own load and her lockers.)
  const fixed: Room[] = [];
  // (And her own load, where she has one on her floor: the Ranger's crate.)
  if (!isGone(t, 'load')) fixed.push(...ownLoad(t.spec));
  // (And her lockers standing on her floor, not under it: the Ranger's tool chest at the headboard.)
  for (const L of specOf(t).lockers ?? []) {
    // (Not one whose body is off her: change set 300.)
    if (L.place && isGone(t, L.place)) continue;
    const [x0, x1, y0, , z0, z1] = L.box;
    if (y0 > F.y - 0.1 && y0 < F.y + 0.5) fixed.push({ x0, x1, z0, z1 });
  }
  others.push(...fixed);
  // A shell goes into one of its family already there first (a wing in a wing), leaving her floor for the rest.
  const fam = nestOf(part);
  if (fam && stack.some((o) => o.fam === fam)) {
    const nested = stackFor(part, F, stack, fixed, x, z, yaw, true);
    if (nested) return nested;
  }
  let best = null as { x: number; z: number; yaw: number; d: number } | null;
  for (const turn of [0, Math.PI / 2]) {
    const y = yaw + turn;
    const here = footprint(part.kind, part.place, 0, 0, y);
    if (!here) return null;
    // (Where its grip may be for it to lie wholly on her floor, a little over the edge allowed.)
    const lo = [-F.x - here.x0 - C.overhang, F.z[0] - here.z0 - C.overhang];
    // (Over her tail further: a long thing rides sticking out over the tailgate.)
    const hi = [F.x - here.x1 + C.overhang, F.z[1] - here.z1 + C.tail];
    if (lo[0] > hi[0] || lo[1] > hi[1]) continue;
    // From where it was asked for, outward in rings, the nearest spot clear of the rest.
    const cx = Math.max(lo[0], Math.min(hi[0], x));
    const cz = Math.max(lo[1], Math.min(hi[1], z));
    const reach = Math.max(hi[0] - lo[0], hi[1] - lo[1]);
    for (let r = 0; r <= reach + C.step; r += C.step) {
      const n = Math.max(1, Math.ceil((2 * Math.PI * r) / C.step));
      for (let k = 0; k < n; k++) {
        const px = Math.max(lo[0], Math.min(hi[0], cx + r * Math.cos((2 * Math.PI * k) / n)));
        const pz = Math.max(lo[1], Math.min(hi[1], cz + r * Math.sin((2 * Math.PI * k) / n)));
        const d = len2(px - x, pz - z) + (turn ? C.turnCost : 0);
        if (best && d >= best.d) continue;
        const room = footprint(part.kind, part.place, px, pz, y)!;
        if (others.some((o) => overlaps(room, o, C.gap))) continue;
        best = { x: px, z: pz, yaw: y, d };
      }
      // (Found in this ring: no nearer one further out.)
      if (best && best.d <= r) break;
    }
  }
  if (!best) return stackFor(part, F, stack, fixed, x, z, yaw);
  // (Not slid: where it was asked, if it fits there. Her spare wheel at the back of her bed.)
  if (!slide) return { x: best.x, z: best.z, yaw: best.yaw, lift: 0 };
  // Then slid forward, up to the front of her floor or against what is there (as a load in a bed
  // ends up against the cab's end), so the floor fills from the front and leaves room behind.
  const here = footprint(part.kind, part.place, 0, 0, best.yaw)!;
  const front = F.z[0] - here.z0 - C.overhang;
  let gz = best.z;
  while (gz - C.step / 2 >= front) {
    const room = footprint(part.kind, part.place, best.x, gz - C.step / 2, best.yaw)!;
    if (others.some((o) => overlaps(room, o, C.gap))) break;
    gz -= C.step / 2;
  }
  // And over to the side it was nearer (the left from the middle), against her side or what is
  // there: a part in the middle of her bed would leave room each side for nothing (change set 214).
  const side = x > 0 ? 1 : -1;
  const edge = side > 0 ? F.x - here.x1 + C.overhang : -F.x - here.x0 - C.overhang;
  let gx = best.x;
  while ((edge - gx) * side >= C.step / 2) {
    const room = footprint(part.kind, part.place, gx + (side * C.step) / 2, gz, best.yaw)!;
    if (others.some((o) => overlaps(room, o, C.gap))) break;
    gx += (side * C.step) / 2;
  }
  return { x: gx, z: gz, yaw: best.yaw, lift: 0 };
}

/**
 * No clear floor for it: on top of what is there, the nearest spot to where it was asked for
 * where it rests no higher than `cargo.high` all told (lower preferred), mostly over what holds it
 * up (squarely on it preferred, so a pile does not lean out over the floor beside it), and clear of her own load and lockers. Null if it goes nowhere.
 */
function stackFor(part: LoosePart, F: { x: number; z: number[] }, stack: Pile[], fixed: Room[], x: number, z: number, yaw: number, nestOnly = false): { x: number; z: number; yaw: number; lift: number } | null {
  const C = CONFIG.parts.cargo;
  const h = heightOf(part.kind, part.place);
  let best = null as { x: number; z: number; yaw: number; lift: number; d: number } | null;
  for (const turn of [0, Math.PI / 2]) {
    const y = yaw + turn;
    const here = footprint(part.kind, part.place, 0, 0, y);
    if (!here) return null;
    const lo = [-F.x - here.x0 - C.overhang, F.z[0] - here.z0 - C.overhang];
    const hi = [F.x - here.x1 + C.overhang, F.z[1] - here.z1 + C.tail];
    if (lo[0] > hi[0] || lo[1] > hi[1]) continue;
    // (The places on a grid over her floor; and, for a shell, lined up on each of its family already
    // there, corner to corner: the grid can miss the one spot it nests in, against a tool chest.)
    const spots: [number, number][] = [];
    for (let px = lo[0]; px <= hi[0] + 1e-6; px += C.step) for (let pz = lo[1]; pz <= hi[1] + 1e-6; pz += C.step) spots.push([px, pz]);
    const fam = nestOf(part);
    if (fam)
      for (const o of stack)
        if (o.fam !== fam) continue;
        else
          for (const [px, pz] of [
            [o.x0 - here.x0, o.z0 - here.z0],
            [o.x1 - here.x1, o.z1 - here.z1],
          ])
            if (px >= lo[0] - 1e-6 && px <= hi[0] + 1e-6 && pz >= lo[1] - 1e-6 && pz <= hi[1] + 1e-6) spots.push([px, pz]);
    for (const [px, pz] of spots) {
        const room = footprint(part.kind, part.place, px, pz, y)!;
        if (fixed.some((o) => overlaps(room, o, C.gap))) continue;
        const under = stack.filter((o) => overlaps(room, o, -C.edge));
        if (!under.length) continue;
        // (Nothing rests on a curved shell, a wing or a door, but one of its own family nested in it.)
        if (under.some((o) => o.fam && o.fam !== fam)) continue;
        const lift = restOn(part, h, under);
        // (Not slid in under something already resting higher: all it overlaps is under it.)
        if (under.some((o) => o.lift > lift + 1e-3)) continue;
        // (Only nested: sunk into its own family, not sat on top of something else.)
        if (nestOnly && lift >= Math.max(...under.map((o) => o.top)) - 1e-6) continue;
        if (lift + h > C.high) continue;
        // (Mostly held up: half its footprint or more over what it rests on.)
        const area = (room.x1 - room.x0) * (room.z1 - room.z0);
        const held = under
          .filter((o) => o.top > lift - C.even)
          .reduce((a, o) => a + Math.max(0, Math.min(room.x1, o.x1) - Math.max(room.x0, o.x0)) * Math.max(0, Math.min(room.z1, o.z1) - Math.max(room.z0, o.z0)), 0);
        if (held < C.held * area) continue;
        // (Nested, it lies squarely in its own family, not across it and something else.)
        const inFam = nestOnly ? under.filter((o) => o.fam === fam).reduce((a, o) => a + Math.max(0, Math.min(room.x1, o.x1) - Math.max(room.x0, o.x0)) * Math.max(0, Math.min(room.z1, o.z1) - Math.max(room.z0, o.z0)), 0) : area;
        const d = len2(px - x, pz - z) + (turn ? C.turnCost : 0) + lift * C.liftCost + (1 - held / area) * C.squareCost + (1 - inFam / area) * 2 * C.squareCost;
        if (!best || d < best.d) best = { x: px, z: pz, yaw: y, lift, d };
      }
  }
  return best && { x: best.x, z: best.z, yaw: best.yaw, lift: best.lift };
}

/** A part on her floor as something to stack on: where, its top (m above her floor), and the family it nests with (or null). */
type Pile = Room & { lift: number; top: number; fam: string | null };

/** The family a curved shell nests with (a left wing in a right one): its kind and its place's name less a side's L or R, for the places named in `cargo.nests`; null for the rest (a wheel does not nest). */
function nestOf(o: { kind: string; place: string }): string | null {
  const name = o.place.replace(/[LR]$/, '');
  return CONFIG.parts.cargo.nests.includes(name) ? `${o.kind}|${name}` : null;
}

/** Where a part `h` tall rests on what is under it (m above her floor): on the highest top; on a shell it nests in (all of the highest under it its own family), sunk into it all but `nest` of its height. */
function restOn(o: { kind: string; place: string }, h: number, under: Pile[]): number {
  if (!under.length) return 0;
  const top = Math.max(...under.map((u) => u.top));
  const fam = nestOf(o);
  const highest = under.filter((u) => u.top > top - CONFIG.parts.cargo.even);
  if (fam && highest.every((u) => u.fam === fam)) return Math.max(0, top - h * (1 - CONFIG.parts.cargo.nest));
  return top;
}

/** What is on her floor rests on what is under it: lowest first, each down to the top of what it is over (a part taken from under another lets it down). */
function settle(parts: LoosePart[]): void {
  const C = CONFIG.parts.cargo;
  const done: Pile[] = [];
  for (const o of [...parts].sort((a, b) => (a.lift ?? 0) - (b.lift ?? 0) || (a.id < b.id ? -1 : 1))) {
    const r = footprint(o.kind, o.place, o.at[0], o.at[1], o.yaw);
    if (!r) continue;
    const h = heightOf(o.kind, o.place);
    const lift = restOn(o, h, done.filter((d) => overlaps(r, d, -C.edge)));
    if (Math.abs(lift - (o.lift ?? 0)) > 1e-4) o.lift = lift;
    done.push({ ...r, lift, top: lift + h, fam: nestOf(o) });
  }
}

/** Each tick: every truck's cargo, the weight of the parts on her floor (kg), and where it rides (her design frame). */
export function weighCargo(s: WorldState): void {
  for (const t of Object.values(s.trucks)) {
    t.cargo = 0;
    delete t.cargoAt;
  }
  const sum = new Map<string, Vec3>();
  // (What is stacked comes down onto what is under it now.)
  const by = new Map<string, LoosePart[]>();
  for (const o of Object.values(s.parts ?? {})) if (o.where === 'carried' && o.on) by.set(o.on, [...(by.get(o.on) ?? []), o]);
  for (const list of by.values()) settle(list);
  for (const o of Object.values(s.parts ?? {})) {
    const t = o.where === 'carried' && o.on ? s.trucks[o.on] : null;
    if (!t) continue;
    const m = looseMass(o);
    const F = specOf(t).loadFloor;
    t.cargo = (t.cargo ?? 0) + m;
    const at = sum.get(t.id) ?? [0, 0, 0];
    // (Its weight a little above her floor, where it lies.)
    sum.set(t.id, [at[0] + m * o.at[0], at[1] + m * ((F?.y ?? 1) + (o.lift ?? 0) + 0.2), at[2] + m * o.at[1]]);
  }
  for (const [id, at] of sum) {
    const t = s.trucks[id];
    if (t.cargo) t.cargoAt = [at[0] / t.cargo, at[1] / t.cargo, at[2] / t.cargo];
  }
}

/**
 * Each truck's spare wheel (sim/parts.ts `spareWheels`), laid on her floor where it fits, clear of her
 * tool chest and lockers (as a wheel put in her bed by hand is: `roomFor`); dropped if there is no room.
 */
export function stowSpares(s: WorldState, trucks: readonly TruckState[]): void {
  spareWheels(s, trucks);
  smallGens(s, trucks);
  for (const t of trucks) {
    // (Her small generator too, change set 283: at the back of her floor where it fits, its panel to her tail, so its button is reached from there.)
    const gen = s.parts[smallGenId(t.id)];
    if (gen && gen.where === 'carried' && gen.on === t.id) {
      const room = roomFor(s, gen, t.id, gen.at[0], gen.at[1], gen.yaw, false);
      if (room) Object.assign(gen, { at: [room.x, room.z], yaw: room.yaw }, room.lift ? { lift: room.lift } : {});
      else {
        delete s.parts[gen.id];
        delete s.gens?.[gen.id];
      }
    }
    const o = s.parts[`wheel@spare#${t.id}`];
    if (!o || o.where !== 'carried') continue;
    // (At the back of her bed, not slid forward against her tool chest: the floor behind the chest is left for what is put in.)
    const at = roomFor(s, o, t.id, o.at[0], o.at[1], o.yaw, false);
    if (at) Object.assign(o, { at: [at.x, at.z], yaw: at.yaw }, at.lift ? { lift: at.lift } : {});
    else delete s.parts[o.id];
  }
}

/** The id of the small generator a truck goes out with. */
export function smallGenId(truck: string): string {
  return `${GEN_SMALL}@gen#${truck}`;
}

/**
 * THE SMALL GENERATOR each truck whose kind carries one goes out with (`CONFIG.kit.loadout.<kind>.smallGen`:
 * the Scout; change set 283): a loose part on her load floor as cargo, with `small.comesWith` litres in its tank.
 */
function smallGens(s: WorldState, trucks: readonly TruckState[]): void {
  for (const t of trucks) {
    if (!CONFIG.kit.loadout[t.spec]?.smallGen) continue;
    const id = smallGenId(t.id);
    const F = specOf(t).loadFloor;
    if (s.parts[id] || !F) continue;
    s.parts[id] = { id, kind: GEN_KIND, place: GEN_SMALL, from: 'shop', where: 'carried', on: t.id, holder: null, hand: 1, at: [0, F.z[1] - 0.3], yaw: -Math.PI / 2, look: { age: 0.2, livery: 0 } };
    s.gens ??= {};
    s.gens[id] = newGen(CONFIG.generator.small.comesWith, true);
  }
}
