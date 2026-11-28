import { beatSoft, latticeOf, softBent } from './softBody';
import * as THREE from 'three';
import { CONFIG } from '../config';
import type { Vec3 } from '../core/math';
import type { EntityId } from '../core/ids';
import { partShape, shellPieces } from '../view/partsView';
import { insideBarn } from '../world/barnPlan';
import { REGION } from '../world/region';
import { isGone, ownLook, placeOf, placesOf, type PartPlace } from './parts';
import { designToWorld } from './vehicle';
import { charge } from './rewards';
import { drawPower, powerFor } from './generator';
import type { ItemState, LoosePart, PartLook, TruckState, WorkMap, WorldState } from './world';
import { len2, len3 } from '../core/math';
import { holeCut, rustAt, rustProne, thickCut } from './rustField';
import { DENTS, type Dent } from '../view/truck/wreckage';
import { paintIndex } from '../view/pixelPaint';

/**
 * RESTORATION (run 3, PLAN.md piece S1; CONFIG.restore, tests/restore.test.ts).
 *
 * A part's CONDITION is a few numbers (`conditionOf`): how rusty, how far rusted through, as
 * its age made it unless work has changed them (`PartLook.rust`, `holes`).
 *
 * Work on it is kept where it was done: its surface is cut into cells a few centimetres across
 * (in her design frame, `surfaceCells`, from the part as drawn), and each cell worked holds its
 * state (`WorkMap`): rusty as found, BARE metal, PRIMED, PAINTED. A tool held to the part works
 * the cells under it (`workAt`): the wire brush takes rust back to bare metal; primer goes on
 * bare metal, paint on primer (only in the barn, the yard's workshop: `inWorkshop`). Bare metal
 * left alone rusts again (`stepRestore`): it dulls to rust over `rerust` seconds and is then rusty
 * again. Painted over `done` of its surface, a part is RESTORED (`finish`): no rust, fresh paint,
 * its work done; whatever holes it had, it still has (those are welding: S2).
 *
 * The drawing reads the same cells (view/workMask.ts): bright where bare, grey where primed, fresh
 * where painted.
 */

const R = CONFIG.restore;

/**
 * Her SHELL (S4): the work target that is all of her painted metal that never comes off (her cab,
 * frame, scuttle: view/partsView.ts `shellPieces`), worked on her as a part is. Its look is HER
 * own look (`TruckState.looks.shell`, read by `ownLook` in sim/parts.ts), so a truck whose shell
 * is restored looks restored wherever she has no part of another look on her.
 */
export const SHELL = 'shell';

/**
 * How many times each work map has changed in a way that shows (a cell's state, or bare metal
 * brushed bright again), so the drawing redraws it only then, without looking through tens of
 * thousands of cells to find out (S4). Kept here, beside the map, not in it.
 */
const versions = new WeakMap<WorkMap, number>();
/** (One count for all maps, so two maps never share a version once either has changed.) */
let changes = 0;
export function workVersion(m: WorkMap | undefined): number {
  return m ? (versions.get(m) ?? 0) : -1;
}
/**
 * The cells changed, by map: the last `LOG` of them and how many there have been in all, so the
 * drawing redraws only those (view/workMask.ts), unless it has fallen further behind.
 */
const LOG = 2048;
const logs = new WeakMap<WorkMap, { n: number; keys: string[] }>();
export function workLog(m: WorkMap): { n: number; keys: string[] } | undefined {
  return logs.get(m);
}
/** A map has changed in a way that shows: these cells (none named: all of it). */
export function touchWork(m: WorkMap, keys?: Iterable<string>): void {
  versions.set(m, ++changes);
  let log = logs.get(m);
  if (!log) logs.set(m, (log = { n: 0, keys: [] }));
  if (!keys) {
    // (Unknown which: whoever draws it starts again.)
    log.n += LOG + 1;
    log.keys = [];
    return;
  }
  for (const k of keys) {
    log.n++;
    log.keys.push(k);
  }
  if (log.keys.length > LOG) log.keys = log.keys.slice(-LOG);
}

/** A cell's key from a point (her design frame). */
export function cellOf(x: number, y: number, z: number): string {
  return `${Math.floor(x / R.cell)},${Math.floor(y / R.cell)},${Math.floor(z / R.cell)}`;
}

/** Which places can be restored: sheet metal and the like (not glass, nor the catalogue's mechanical parts, nor a road wheel). */
export function restorable(p: PartPlace | undefined): p is PartPlace {
  // (A wheel too, change set 290: its steel disc rusts and is ground, primed and painted as a panel is.)
  return !!p && !p.eye && !/^screen|^lamp|^mirror|^load$|^hoops$/.test(p.id) && !['starter', 'radiator', 'plugs', 'distributor', 'coil', 'engine', 'carburettor'].includes(p.id);
}

const cells = new Map<string, { keys: Set<string>; box: THREE.Box3 } | null>();
/** How far rust has started in each cell (sim/rustField.ts `rustProne`): its most and its mean over the cell's samples, by cell. Change set 295. */
const prones = new Map<string, Map<number, [number, number, number]>>();
/** The paints the work is drawn on (view/pixelPaint.ts): her painted sheet and her frame's. */
const METAL = [paintIndex('army'), paintIndex('chassis')];
/**
 * The cells of a part's drawn surface (her design frame): every cell a point of its faces lies in,
 * sampled finer than the cells. Worked out once for each kind's place (and her shell, `SHELL`).
 */
export function surfaceCells(kind: string, place: string): { keys: Set<string>; box: THREE.Box3 } | null {
  const k = `${kind}|${place}`;
  if (cells.has(k)) return cells.get(k)!;
  let pieces: THREE.BufferGeometry[] = [];
  let grip: Vec3 = [0, 0, 0];
  // (A wheel's cells are its painted steel only: not its tyre, studs or hub, which no tool works. Change set 290.)
  let metalOnly = false;
  if (place === SHELL) pieces = shellPieces(kind);
  else {
    const p = placeOf(kind, place);
    const g = restorable(p) ? partShape(kind, place) : null;
    if (p && g) {
      pieces = [g];
      grip = p.grip;
      metalOnly = p.wheel !== undefined;
    }
  }
  if (!pieces.length) {
    cells.set(k, null);
    return null;
  }
  // (Cells packed as numbers while sampling, made strings at the end: her shell is tens of thousands.)
  const packed = new Set<number>();
  // (Where rust starts at each sample, from the drawing's `rustBox`, as the paint shader reads it.)
  const prone = new Map<number, [number, number, number]>();
  prones.set(k, prone);
  const inv = 1 / R.cell;
  const a = new THREE.Vector3();
  const b = new THREE.Vector3();
  const c = new THREE.Vector3();
  const q = new THREE.Vector3();
  const off = new THREE.Vector3(...grip);
  const step = R.cell / 2;
  for (const g of pieces) {
    const pos = g.getAttribute('position');
    const idx = g.getIndex();
    const n = idx ? idx.count : pos.count;
    const at = (i: number, v: THREE.Vector3) => v.fromBufferAttribute(pos, idx ? idx.getX(i) : i).add(off);
    const paint = g.getAttribute('paint');
    const rb = g.getAttribute('rustBox');
    const vi = (i: number): number => (idx ? idx.getX(i) : i);
    for (let t = 0; t < n; t += 3) {
      if (metalOnly && !(paint && METAL.includes(Math.round(paint.getX(idx ? idx.getX(t) : t))))) continue;
      at(t, a);
      at(t + 1, b);
      at(t + 2, c);
      const m = Math.max(1, Math.ceil(Math.max(a.distanceTo(b), a.distanceTo(c), b.distanceTo(c)) / step));
      for (let i = 0; i <= m; i++)
        for (let j = 0; j <= m - i; j++) {
          q.copy(a)
            .multiplyScalar(1 - (i + j) / m)
            .addScaledVector(b, i / m)
            .addScaledVector(c, j / m);
          const cellN = (Math.floor(q.x * inv) + 1024) * 4194304 + (Math.floor(q.y * inv) + 1024) * 2048 + (Math.floor(q.z * inv) + 1024);
          packed.add(cellN);
          const wa = 1 - (i + j) / m;
          const wb = i / m;
          const wc = j / m;
          const box = (c: number): number => (rb ? rb.getComponent(vi(t), c) * wa + rb.getComponent(vi(t + 1), c) * wb + rb.getComponent(vi(t + 2), c) * wc : 0);
          const pr = rustProne(box(0), box(1), box(2), box(3), q.y);
          const was = prone.get(cellN);
          if (was) {
            was[0] = Math.max(was[0], pr);
            was[1] += pr;
            was[2]++;
          } else prone.set(cellN, [pr, pr, 1]);
        }
    }
  }
  if (!packed.size) {
    cells.set(k, null);
    return null;
  }
  const keys = new Set<string>();
  for (const n of packed) keys.add(`${Math.floor(n / 4194304) - 1024},${(Math.floor(n / 2048) % 2048) - 1024},${(n % 2048) - 1024}`);
  const box = new THREE.Box3();
  for (const key of keys) {
    const [i, j, l] = key.split(',').map(Number);
    box.expandByPoint(new THREE.Vector3(i, j, l));
  }
  const out = { keys, box };
  cells.set(k, out);
  return out;
}

/** A part's condition now: rust and holes (0..1), from its look (as its age made it, unless work has changed them). */
export function conditionOf(look: PartLook, wreck = true): { rust: number; holes: number } {
  const D = CONFIG.decay;
  return {
    rust: look.rust ?? look.age,
    holes: look.holes ?? (wreck ? Math.max(0, (look.age - D.holesFrom) / (1 - D.holesFrom)) : 0),
  };
}

/** Whether a point (world) is in the yard's workshop: inside the barn, or, on a place with no barn, by the bench. */
export function inWorkshop(x: number, z: number): boolean {
  const b = REGION.barn;
  if (b) return insideBarn(b, x, z);
  return len2(x - REGION.bench.x, z - REGION.bench.z) < 8;
}

/** What is being worked: a place on a truck, or a loose part. */
export type WorkTarget = { truck: TruckState; place: string } | { part: LoosePart };

function isShell(w: WorkTarget): boolean {
  return 'truck' in w && w.place === SHELL;
}
function kindOf(w: WorkTarget): string {
  return 'truck' in w ? w.truck.spec : w.part.kind;
}
function placeOfTarget(w: WorkTarget): string {
  return 'truck' in w ? w.place : w.part.place;
}
function mapOf(w: WorkTarget, make: boolean): WorkMap | undefined {
  if ('truck' in w) {
    if (!make) return w.truck.work?.[w.place];
    return ((w.truck.work ??= {})[w.place] ??= {});
  }
  if (!make) return w.part.work;
  return (w.part.work ??= {});
}

/** The look a target has: its own, or (a part on a truck with none of its own) hers, which it is then given (so it is drawn on its own). */
function lookOf(w: WorkTarget, make: boolean): PartLook | undefined {
  if ('truck' in w) {
    const own = w.truck.looks?.[w.place];
    if (own || !make) return own;
    const look = { ...ownLook(w.truck) };
    (w.truck.looks ??= {})[w.place] = look;
    return look;
  }
  if (!w.part.look && make) w.part.look = { age: 0, livery: 0 };
  return w.part.look;
}

/** The place of a truck whose surface is at `p` (her design frame): the one whose cells hold that point, or one next to it. */
export function placeAt(t: TruckState, p: Vec3): string | null {
  const [i, j, k] = cellOf(p[0], p[1], p[2]).split(',').map(Number);
  for (const pl of placesOf(t.spec)) {
    // (Not a wheel: it turns, so a point on it is found by its own drawn wheel, App.surfaceAt. Change set 290.)
    if (!restorable(pl) || pl.wheel !== undefined || isGone(t, pl.id)) continue;
    const c = surfaceCells(t.spec, pl.id);
    if (!c) continue;
    for (let di = -1; di <= 1; di++) for (let dj = -1; dj <= 1; dj++) for (let dk = -1; dk <= 1; dk++) if (c.keys.has(`${i + di},${j + dj},${k + dk}`)) return pl.id;
  }
  // (None of her parts there: her shell, if it is metal of hers.)
  const sh = surfaceCells(t.spec, SHELL);
  if (sh) for (let di = -1; di <= 1; di++) for (let dj = -1; dj <= 1; dj++) for (let dk = -1; dk <= 1; dk++) if (sh.keys.has(`${i + di},${j + dj},${k + dk}`)) return SHELL;
  return null;
}

/** The things held to a part's surface to work it (run 3). */
export const RESTORE_TOOLS: readonly string[] = ['brush', 'primer', 'paint', 'grinder', 'welder', 'patchKit', 'hammer'];
type ToolKind = 'brush' | 'primer' | 'paint' | 'grinder' | 'welder' | 'patchKit' | 'hammer';

/** The tool `player` holds that works a surface, if any. */
export function toolOf(s: WorldState, player: EntityId): ItemState | null {
  return Object.values(s.items).find((it) => it.place === 'held' && it.holder === player && RESTORE_TOOLS.includes(it.kind)) ?? null;
}

/**
 * The rust field (sim/rustField.ts) over each of a part's cells: its lowest at the cell's middle
 * and corners (so a cell any of which is rusted through counts as a hole: the drawing then cuts
 * the hole's own ragged edge inside it), and at its middle. Worked out once for each kind's place.
 */
const lows = new Map<string, Map<string, [number, number]>>();
function cellLows(kind: string, place: string): Map<string, [number, number]> {
  const k = `${kind}|${place}`;
  let out = lows.get(k);
  if (out) return out;
  out = new Map();
  const surf = surfaceCells(kind, place);
  const pr = prones.get(k);
  const c = R.cell;
  if (surf)
    for (const key of surf.keys) {
      const [i, j, l] = key.split(',').map(Number);
      // (Where rust starts in the cell: its most for the lowest, so a hole the drawing opens anywhere in it counts; its mean for the middle.)
      const p = pr?.get((i + 1024) * 4194304 + (j + 1024) * 2048 + (l + 1024));
      const most = p ? p[0] : 0;
      const mean = p ? p[1] / p[2] : 0;
      const mid = rustAt((i + 0.5) * c, (j + 0.5) * c, (l + 0.5) * c, mean);
      let low = mid;
      for (let a = 0; a < 8; a++) low = Math.min(low, rustAt((i + (a & 1)) * c, (j + ((a >> 1) & 1)) * c, (l + ((a >> 2) & 1)) * c, most));
      out.set(key, [low, mid]);
    }
  lows.set(k, out);
  return out;
}
const holeSets = new Map<string, Set<string>>();
/**
 * Where a part is rusted through (S2; change set 271, ragged): its cells where the rust field is
 * under the cut its rust-through sets (`holeShare` of its surface at the most). Worked out the
 * same on every machine, so the drawing and the rules agree.
 */
export function holeCells(kind: string, place: string, holes: number): Set<string> {
  const key = `${kind}|${place}|${holes.toFixed(2)}`;
  let out = holeSets.get(key);
  if (out) return out;
  out = new Set();
  const cut = holeCut(holes);
  // (The drawing breaks the edge up by up to half of `ragged` more: a cell it may open counts.)
  if (cut > 0) for (const [k, [low]] of cellLows(kind, place)) if (low < cut + R.field.ragged * 0.5) out.add(k);
  holeSets.set(key, out);
  return out;
}
const thickSets = new Map<string, Set<string>>();
/** Where a part's rust is thick scale (change set 271: the grinder's work, the brush's scratch): its cells whose middle is under the thick cut. */
export function thickCells(kind: string, place: string, rust: number, holes: number): Set<string> {
  const key = `${kind}|${place}|${rust.toFixed(2)}|${holes.toFixed(2)}`;
  let out = thickSets.get(key);
  if (out) return out;
  out = new Set();
  const cut = thickCut(rust, holes);
  if (cut > 0) for (const [k, [, mid]] of cellLows(kind, place)) if (mid < cut) out.add(k);
  thickSets.set(key, out);
  return out;
}

/** A target's look as it stands (its own, or hers), and whether it is a wreck's (rusted through, dented). */
function lookNow(w: WorkTarget): { look: PartLook; wreck: boolean } {
  const own = lookOf(w, false);
  if ('truck' in w) return { look: own ?? ownLook(w.truck), wreck: !!w.truck.decay || !!own };
  return { look: own ?? { age: 0, livery: 0 }, wreck: !!own };
}
/** How far a target is rusted through now (0..1). */
export function holesOf(w: WorkTarget): number {
  // (A wheel is thick pressed steel: it pits, it never rusts through. Change set 290.)
  if (placeOf(kindOf(w), placeOfTarget(w))?.wheel !== undefined) return 0;
  const { look, wreck } = lookNow(w);
  return conditionOf(look, wreck).holes;
}
/** How rusty a target is now (0..1). */
export function rustOf(w: WorkTarget): number {
  const { look, wreck } = lookNow(w);
  return conditionOf(look, wreck).rust;
}
/** Whether the point `p` (her design frame) of a target is still thick rust as found (the brush will barely touch it). */
export function thickAt(w: WorkTarget, p: Vec3): boolean {
  const key = cellOf(p[0], p[1], p[2]);
  if (mapOf(w, false)?.[key]) return false;
  return thickCells(kindOf(w), placeOfTarget(w), rustOf(w), holesOf(w)).has(key);
}

/**
 * What a tool meets at `p` (her design frame) of a target (for its sound and what it throws off:
 * change set 271): rust as found, thick scale, bare metal, a coat of primer or paint (or a part
 * that has its paint yet), a patch, an open hole; and how far beaten out it is there (0..1).
 */
export function workSpot(w: WorkTarget, p: Vec3): { surface: 'rust' | 'thick' | 'bare' | 'coat' | 'patch' | 'hole'; flat: number } {
  const key = cellOf(p[0], p[1], p[2]);
  const c = mapOf(w, false)?.[key];
  const flat = c?.[3] ?? 0;
  if (c && c[0] > 0) return { surface: c[0] === 1 ? 'bare' : c[0] === 2 || c[0] === 3 ? 'coat' : c[0] === 5 || c[0] === 7 ? 'hole' : 'patch', flat };
  if (holeCells(kindOf(w), placeOfTarget(w), holesOf(w)).has(key)) return { surface: 'hole', flat };
  if (thickCells(kindOf(w), placeOfTarget(w), rustOf(w), holesOf(w)).has(key)) return { surface: 'thick', flat };
  return { surface: rustOf(w) < 0.3 ? 'coat' : 'rust', flat };
}

/** The cell of a part's surface nearest `p` (her design frame) within `reach` m, if any: [i, j, k]. */
function nearestCell(surf: Set<string>, p: Vec3, reach: number): [number, number, number] | null {
  const c = R.cell;
  const [ci, cj, ck] = [Math.floor(p[0] / c), Math.floor(p[1] / c), Math.floor(p[2] / c)];
  const r = Math.ceil(reach / c);
  let best: [number, number, number] | null = null;
  let bestD = reach * reach;
  for (let di = -r; di <= r; di++)
    for (let dj = -r; dj <= r; dj++)
      for (let dk = -r; dk <= r; dk++) {
        const i = ci + di;
        const j = cj + dj;
        const k = ck + dk;
        const dx = (i + 0.5) * c - p[0];
        const dy = (j + 0.5) * c - p[1];
        const dz = (k + 0.5) * c - p[2];
        const d = dx * dx + dy * dy + dz * dz;
        if (d < bestD && surf.has(`${i},${j},${k}`)) [best, bestD] = [[i, j, k], d];
      }
  return best;
}

/** Whether `p` (her design frame) is at a hole still rusty round its edge (not yet ground clean: change set 290). */
export function rustyHoleAt(w: WorkTarget, p: Vec3): boolean {
  const key = cellOf(p[0], p[1], p[2]);
  const c = mapOf(w, false)?.[key];
  if (c) return c[0] === 5;
  return holeCells(kindOf(w), placeOfTarget(w), holesOf(w)).has(key);
}

/** What a tool does to a cell in each state (S1 and S2): the state it makes, or null for nothing. */
function makes(T: ToolKind, state: number, s: WorldState, since: number, colour = 0, can = 0): number | null {
  switch (T) {
    // The wire brush and the grinder strip rust and paint back to bare (and freshen bare metal going dull); not a hole, nor a patch.
    case 'brush':
    case 'grinder':
      // (The grinder, and only it, takes the rust back round a hole to clean metal: a CLEAN HOLE, 7, ready to weld. Change set 290.)
      if (T === 'grinder' && (state === 5 || (state === 7 && s.time - since > R.rerust * 0.05))) return 7;
      return state === 0 || state === 2 || state === 3 || (state === 1 && s.time - since > R.rerust * 0.05) ? 1 : null;
    // Primer on bare metal or a patch; paint on primer.
    case 'primer':
      return state === 1 || state === 4 || state === 6 ? 2 : null;
    // (Paint goes on primer, or over paint of another colour: change set 271.)
    case 'paint':
      return state === 2 || (state === 3 && colour !== can) ? 3 : null;
    // The welder lays a patch over a hole; the quick patch fills one. Only once it is ground clean:
    // neither takes on rust (owner, 28 Nov 2026: beat it, grind off all the rust, then weld the clean hole).
    case 'welder':
      return state === 7 ? 4 : null;
    case 'patchKit':
      return state === 7 ? 6 : null;
    default:
      return null;
  }
}
/** Which tools are the workshop's (the barn's, or by the bench), which use up their can, and which cost pounds a second. */
// (Change set 275: the hand tools, the brush, the hammer, the primer and the paint, are the backpack's and
// work anywhere; only the power tools are the workshop's (the welder anywhere on a generator's power).
// The backpack's cans never run dry: what they spray is charged as it goes, as the grinder's discs are.)
// (Change set 283: the grinder is cordless, so it works anywhere on its battery.)
const WORKSHOP: readonly ToolKind[] = ['welder'];
const CANS: readonly ToolKind[] = ['patchKit'];

/** Why a tool will not do anything to a target (for the hands' line), or null if it may. */
export function refusal(w: WorkTarget, tool: ItemState, where: Vec3, s?: WorldState): string | null {
  const T = tool.kind as ToolKind;
  // (Her snorkel is black plastic, owner's word: it never rusts, and is never worked on.)
  if (placeOfTarget(w) === 'snorkel') return 'plastic';
  // (GE2: the welder out of the workshop works on a generator's power: plugged into one that is running, its breaker in.)
  if (T === 'welder' && !inWorkshop(where[0], where[2])) {
    if (!s || powerFor(s, tool) < CONFIG.generator.weld.minVolts) return tool.plug ? 'volts' : 'power';
  } else if (WORKSHOP.includes(T) && !inWorkshop(where[0], where[2])) return 'workshop';
  // (The cordless grinder out of the workshop: on its battery, and not while on a generator's charger.)
  if (T === 'grinder' && !inWorkshop(where[0], where[2])) {
    if (tool.plug) return 'charging';
    if (tool.amount <= 0) return 'flat';
  }
  if (CANS.includes(T) && tool.amount <= 0) return 'empty';
  const holes = holesOf(w);
  // (Her shell is always saved: it cannot be replaced, so new steel is let in where it has gone. S4.)
  if ((T === 'welder' || T === 'patchKit') && holes > R.saveable && !isShell(w)) return 'gone';
  if (T === 'patchKit' && holes > R.smallHoles) return 'big';
  // (A soft-bodied truck's bends, sim/softBody.ts, are hammer work too.)
  if (T === 'hammer' && !lookNow(w).look.dents && !('truck' in w && softBent(w.truck))) return 'straight';
  return null;
}

/**
 * A tool held to a part at `p` (her design frame) for `dt` seconds: the cells within its reach
 * on the part's surface move toward what the tool makes them. `where`: the point in the world (for
 * the workshop's rule). Returns how many cells it touched (0: it does nothing there).
 */
export function workAt(s: WorldState, w: WorkTarget, tool: ItemState, p: Vec3, dt: number, where: Vec3): number {
  const kind = kindOf(w);
  const place = placeOfTarget(w);
  const surf = surfaceCells(kind, place);
  if (!surf || !(dt > 0) || !p.every(Number.isFinite)) return 0;
  const T = tool.kind as ToolKind;
  if (!RESTORE_TOOLS.includes(T) || refusal(w, tool, where, s)) return 0;
  // (GE2: a welder on a generator's power draws on it, and lays its patch slower on weak volts.)
  const field = T === 'welder' && !inWorkshop(where[0], where[2]);
  if (field) {
    drawPower(s, tool, CONFIG.generator.weld.watts);
    dt *= Math.min(1, (powerFor(s, tool) / CONFIG.generator.volts) ** 2);
  }
  const S = R[T === 'patchKit' ? 'patch' : T];
  const r = Math.ceil(S.radius / R.cell);
  let [ci, cj, ck] = cellOf(p[0], p[1], p[2]).split(',').map(Number);
  // (The hammer meets her where she is pressed in, off her surface as made: it works the cells nearest. Change set 271.)
  if (T === 'hammer') {
    const near = nearestCell(surf.keys, p, R.hammer.reach);
    if (near) [ci, cj, ck] = near;
  }
  const holes = holeCells(kind, place, holesOf(w));
  // (Thick scale: the brush barely scratches it, the grinder takes it off. Change set 271.)
  const thick = T === 'brush' ? thickCells(kind, place, rustOf(w), holesOf(w)) : null;
  const can = T === 'paint' ? (tool.colour ?? 0) : 0;
  let touched = 0;
  const shows: string[] = [];
  let map: WorkMap | undefined;
  // The hammer on a soft-bodied truck (sim/softBody.ts): her shell's bends there beaten back, in her state.
  const bending = T === 'hammer' && 'truck' in w ? beatSoft(w.truck, p, dt) : 0;
  touched += bending;
  for (let di = -r; di <= r; di++)
    for (let dj = -r; dj <= r; dj++)
      for (let dk = -r; dk <= r; dk++) {
        if ((di * di + dj * dj + dk * dk) * R.cell * R.cell > S.radius * S.radius) continue;
        const key = `${ci + di},${cj + dj},${ck + dk}`;
        if (!surf.keys.has(key)) continue;
        const cell = mapOf(w, false)?.[key];
        // (A hole's cell is open, 5, until something is laid over it.)
        const state = cell ? cell[0] : holes.has(key) ? 5 : 0;
        const flat = cell?.[3] ?? 0;
        if (T === 'hammer') {
          // The hammer and dolly: a dent beaten out where it is used; primer or paint there cracks off.
          // (On a soft-bodied truck's bends, primer or paint cracks off too while they are beaten.)
          if (state === 5 || state === 7 || (flat >= 1 && !(bending && (state === 2 || state === 3)))) continue;
          touched++;
          map ??= mapOf(w, true)!;
          const f = Math.min(1, flat + dt / S.time);
          map[key] = f >= 1 && (state === 2 || state === 3) ? [1, s.time, 0, 1] : cell?.[4] ? [state, cell[1], cell[2], f, cell[4]] : [state, cell?.[1] ?? 0, cell?.[2] ?? 0, f];
          if (map[key][0] !== state) shows.push(key);
          continue;
        }
        const to = makes(T, state, s, cell?.[1] ?? 0, cell?.[4] ?? 0, can);
        if (to === null) continue;
        touched++;
        map ??= mapOf(w, true)!;
        const rate = thick && state === 0 && thick.has(key) ? R.thick.brush : 1;
        const progress = (cell?.[2] ?? 0) + (dt / S.time) * rate;
        // (A cell keeps its paint's colour while it is worked toward the next; painted, it takes the can's.)
        if (progress < 1) map[key] = cell?.[4] ? [state, cell[1], progress, flat, cell[4]] : [state, cell?.[1] ?? 0, progress, flat];
        else map[key] = to === 3 && can ? [to, s.time, 0, flat, can] : [to, s.time, 0, flat];
        if (progress >= 1) shows.push(key);
      }
  if (map && shows.length) touchWork(map, shows);
  if (touched) {
    if (CANS.includes(T)) tool.amount = Math.max(0, tool.amount - dt);
    // (The cordless grinder's battery runs down out of the workshop: change set 283.)
    if (T === 'grinder' && !inWorkshop(where[0], where[2])) tool.amount = Math.max(0, tool.amount - dt / CONFIG.restore.grinderBattery.runFor);
    // Discs and rods: what they cost, charged as it mounts.
    const cost = T === 'grinder' || T === 'welder' || T === 'primer' || T === 'paint' ? R[T].cost : 0;
    if (cost) {
      const spend = (s.spend ??= {});
      spend[T] = (spend[T] ?? 0) + cost * dt;
      if (spend[T] >= R.chargeEvery) {
        const pounds = Math.floor(spend[T]);
        spend[T] -= pounds;
        charge(s, T === 'grinder' ? 'Grinding discs' : T === 'welder' ? 'Welding rods and patch steel' : T === 'primer' ? 'Primer' : 'Paint', pounds);
      }
    }
    // (A part on a truck worked on is drawn on its own from now: its own look.)
    lookOf(w, true);
    finish(w);
  }
  return touched;
}

/**
 * The cells of her shell that lie on (or within a cell of) the metal of a part of hers (change set
 * 299): a blow there lands on the part (`placeAt` gives the part first), so the hammer never reaches
 * the shell's cell behind it. Her dents are not counted on them: before, a dent across a bed side
 * kept her shell's hidden cells pressed in for ever, and the shell never came flat however it was
 * beaten. (Every part of her kind's, gone or not: worked out once a kind.)
 */
const behindParts = new Map<string, Set<string>>();
function shellBehindParts(kind: string): Set<string> {
  let out = behindParts.get(kind);
  if (out) return out;
  out = new Set();
  const sh = surfaceCells(kind, SHELL);
  if (sh) {
    const parts = new Set<string>();
    for (const pl of placesOf(kind)) if (restorable(pl)) for (const k of surfaceCells(kind, pl.id)?.keys ?? []) parts.add(k);
    for (const key of sh.keys) {
      const [i, j, k] = key.split(',').map(Number);
      search: for (let di = -1; di <= 1; di++)
        for (let dj = -1; dj <= 1; dj++)
          for (let dk = -1; dk <= 1; dk++)
            if (parts.has(`${i + di},${j + dj},${k + dk}`)) {
              out.add(key);
              break search;
            }
    }
  }
  behindParts.set(kind, out);
  return out;
}

/** The cells of a part's surface a dent is in (within its radius, on its face), each with its weight (the middle most). */
const dentSets = new Map<string, { keys: string[]; w: number[]; sum: number }>();
function dentCellsOf(kind: string, place: string, d: Pick<Dent, 'at' | 'into' | 'r'>): { keys: string[]; w: number[]; sum: number } {
  const id = `${kind}|${place}|${d.at.x.toFixed(3)},${d.at.y.toFixed(3)},${d.at.z.toFixed(3)}|${d.r.toFixed(3)}`;
  let out = dentSets.get(id);
  if (out) return out;
  out = { keys: [], w: [], sum: 0 };
  const surf = surfaceCells(kind, place);
  const hidden = place === SHELL ? shellBehindParts(kind) : null;
  if (surf) {
    const c = R.cell;
    const r = Math.ceil(d.r / c);
    const [ci, cj, ck] = [Math.floor(d.at.x / c), Math.floor(d.at.y / c), Math.floor(d.at.z / c)];
    for (let i = -r; i <= r; i++)
      for (let j = -r; j <= r; j++)
        for (let k = -r; k <= r; k++) {
          const key = `${ci + i},${cj + j},${ck + k}`;
          if (!surf.keys.has(key) || hidden?.has(key)) continue;
          const dx = (ci + i + 0.5) * c - d.at.x;
          const dy = (cj + j + 0.5) * c - d.at.y;
          const dz = (ck + k + 0.5) * c - d.at.z;
          const q = (dx * dx + dy * dy + dz * dz) / (d.r * d.r);
          if (q >= 1 || Math.abs(dx * d.into.x + dy * d.into.y + dz * d.into.z) > R.hammer.slab) continue;
          out.keys.push(key);
          out.w.push(1 - q);
          out.sum += 1 - q;
        }
  }
  dentSets.set(id, out);
  return out;
}
/**
 * How far one dent has been beaten out on a part (0 as found .. 1 flat; change set 271): by the
 * cells of its panel within it, the middle counted most, flat once `dentFull` of them are. -1:
 * the dent is not on this part.
 */
export function dentFlatness(kind: string, place: string, map: WorkMap | undefined, d: Pick<Dent, 'at' | 'into' | 'r'>): number {
  const cs = dentCellsOf(kind, place, d);
  if (!cs.sum) return -1;
  if (!map) return 0;
  let f = 0;
  for (let n = 0; n < cs.keys.length; n++) f += cs.w[n] * (map[cs.keys[n]]?.[3] ?? 0);
  return Math.min(1, f / cs.sum / R.hammer.dentFull);
}

/**
 * How deep its dents are now against as found (0..1): its deepest dent's share left, where its
 * dents have been dealt (her view's, `DENTS`); else (the tests) less as more of it is beaten out
 * (`flatDone` of it: none).
 */
export function dentOf(w: WorkTarget): number {
  const { look } = lookNow(w);
  if (!look.dents) return 0;
  const dealt = DENTS.get(look.dents) ?? ('truck' in w ? DENTS.get(w.truck.id) : undefined);
  if (dealt?.length) {
    const map = mapOf(w, false);
    let left = -1;
    for (const d of dealt) {
      const f = dentFlatness(kindOf(w), placeOfTarget(w), map, d);
      if (f >= 0) left = Math.max(left, 1 - f);
    }
    if (left >= 0) return (look.dent ?? 1) * left;
  }
  const map = mapOf(w, false) ?? {};
  const surf = surfaceCells(kindOf(w), placeOfTarget(w));
  let flat = 0;
  for (const c of Object.values(map)) flat += c[3] ?? 0;
  return Math.max(0, (look.dent ?? 1) * (1 - flat / Math.max(1, (surf?.keys.size ?? 1) * R.flatDone)));
}

/**
 * WHERE TO HIT (change set 299; owner, 28 Nov 2026: "I'm not really getting good feedback where to
 * hit in order to straighten the panel"). A dot on the metal as it was made (her design frame; a
 * loose part's too, as it sat on her), facing out of her (`n`), with how much is still to come out
 * there (`left`, 0..1) and how big it is drawn (`size`, m).
 */
export interface DentMark {
  /** The work target it is on: the place on her (`SHELL` for her shell's metal and a soft body's bends), or a loose part's. */
  place: string;
  at: Vec3;
  n: Vec3;
  left: number;
  size: number;
}

/**
 * Every spot of a target's dents still wanting the hammer, added to `out` (at most `most`): each
 * cell of a dent's panel, weighted as `dentFlatness` weighs it (its middle most), less as it is
 * beaten flat; a dent already counted flat is not marked at all. The same cells and weights the
 * model beats out, so a dot gone is work done.
 */
export function dentMarks(w: WorkTarget, out: DentMark[], most: number, near?: { p: Vec3; r: number }): void {
  const M = R.hammer.marks;
  const { look } = lookNow(w);
  if (!look.dents) return;
  const dealt = DENTS.get(look.dents) ?? ('truck' in w ? DENTS.get(w.truck.id) : undefined);
  if (!dealt?.length) return;
  const base = look.dent ?? 1;
  if (!(base > 0)) return;
  const kind = kindOf(w);
  const place = placeOfTarget(w);
  const map = mapOf(w, false);
  // (A cell in two dents shows the more of them: by its key.)
  const seen = new Map<string, number>();
  for (const d of dealt) {
    // (Only the dents near where you are, `near`: her frame, so the dots near you are never crowded out by her far side's.)
    if (near && len3(d.at.x - near.p[0], d.at.y - near.p[1], d.at.z - near.p[2]) > near.r + d.r) continue;
    const f = dentFlatness(kind, place, map, d);
    if (f < 0 || f >= 1) continue;
    const cs = dentCellsOf(kind, place, d);
    for (let k = 0; k < cs.keys.length; k++) {
      const key = cs.keys[k];
      const left = base * cs.w[k] * (1 - (map?.[key]?.[3] ?? 0));
      if (left <= M.min) continue;
      const had = seen.get(key);
      if (had !== undefined) {
        if (out[had].left < left) out[had].left = left;
        continue;
      }
      if (out.length >= most) return;
      const [i, j, l] = key.split(',').map(Number);
      seen.set(key, out.length);
      out.push({ place, at: [(i + 0.5) * R.cell, (j + 0.5) * R.cell, (l + 0.5) * R.cell], n: [-d.into.x, -d.into.y, -d.into.z], left: Math.min(1, left), size: M.size });
    }
  }
}

/**
 * Everything on a truck still wanting the hammer (`dentMarks` on her shell and every part on her),
 * and a soft-bodied kind's bends: each node of her shell bent more than `softMin` m, where it lies
 * now (what the hammer meets: sim/softBody.ts `beatSoft`).
 */
export function truckDentMarks(t: TruckState, out: DentMark[], most: number, near?: { p: Vec3; r: number }): void {
  const M = R.hammer.marks;
  dentMarks({ truck: t, place: SHELL }, out, most, near);
  for (const pl of placesOf(t.spec)) if (!isGone(t, pl.id)) dentMarks({ truck: t, place: pl.id }, out, most, near);
  const lat = softBent(t) ? latticeOf(t.spec) : null;
  if (!lat || !t.soft) return;
  for (let k = 0; k + 3 < t.soft.length && out.length < most; k += 4) {
    const i = t.soft[k];
    if (i < 0 || i >= lat.n) continue;
    const dx = t.soft[k + 1] / 1000;
    const dy = t.soft[k + 2] / 1000;
    const dz = t.soft[k + 3] / 1000;
    const l = len3(dx, dy, dz);
    if (l <= M.softMin) continue;
    if (near && len3(lat.orig[3 * i] + dx - near.p[0], lat.orig[3 * i + 1] + dy - near.p[1], lat.orig[3 * i + 2] + dz - near.p[2]) > near.r) continue;
    out.push({ place: SHELL, at: [lat.orig[3 * i] + dx, lat.orig[3 * i + 1] + dy, lat.orig[3 * i + 2] + dz], n: [lat.normal[3 * i], lat.normal[3 * i + 1], lat.normal[3 * i + 2]], left: Math.min(1, l / M.softFull), size: M.softSize });
  }
}

/**
 * How much is still to come out where the hammer meets `p` (her design frame) on `place` (any, if
 * not given): the most of the marks within `hit` m of it along her surface (0: straight there). Into her it reaches as far as
 * the hammer does (`reach`), since she is pressed in there, off her surface as made.
 */
export function dentLeftNear(marks: readonly DentMark[], p: Vec3, place?: string): number {
  const h2 = R.hammer.marks.hit * R.hammer.marks.hit;
  const deep = R.hammer.reach;
  let most = 0;
  for (const m of marks) {
    if (place !== undefined && m.place !== place) continue;
    const dx = m.at[0] - p[0];
    const dy = m.at[1] - p[1];
    const dz = m.at[2] - p[2];
    const off = dx * m.n[0] + dy * m.n[1] + dz * m.n[2];
    if (Math.abs(off) < deep && dx * dx + dy * dy + dz * dz - off * off < h2 && m.left > most) most = m.left;
  }
  return most;
}

/**
 * Painted over enough of it, and none of it open where it was rusted through: restored. Fresh
 * paint, no rust, no holes; its dents as far as they were beaten out; its work done.
 */
function finish(w: WorkTarget): boolean {
  const map = mapOf(w, false);
  const surf = surfaceCells(kindOf(w), placeOfTarget(w));
  if (!map || !surf) return false;
  let painted = 0;
  for (const c of Object.values(map)) if (c[0] === 3) painted++;
  // (Her shell: over most of it, since some of it is out of reach, behind and under her. S4.)
  if (painted < (isShell(w) ? R.shellDone : R.done) * surf.keys.size) return false;
  for (const k of holeCells(kindOf(w), placeOfTarget(w), holesOf(w))) if (!map[k] || map[k][0] === 5 || map[k][0] === 7) return false;
  // (What is left of her dents, if it is only a little, is gone in the finishing: flat. Change set 271.)
  const left = dentOf(w);
  const dent = left <= R.hammer.dentLeft ? 0 : Math.round(left * 10) / 10;
  // The colour most of it was painted in (change set 271): its colour from now on.
  const counts = new Map<number, number>();
  for (const c of Object.values(map)) if (c[0] === 3) counts.set(c[4] ?? 0, (counts.get(c[4] ?? 0) ?? 0) + 1);
  const colour = [...counts].sort((a, b) => b[1] - a[1])[0]?.[0] ?? 0;
  const look = lookOf(w, true)!;
  // (Her shell is her own look: every part on her that took hers keeps it as it was, before hers is new. S4.)
  if ('truck' in w && w.place === SHELL) {
    const t = w.truck;
    const was = { ...look };
    const looks = (t.looks ??= {});
    for (const pl of placesOf(t.spec)) if (!isGone(t, pl.id) && !looks[pl.id]) looks[pl.id] = { ...was };
  }
  Object.assign(look, { age: 0, rust: 0, holes: 0, dent });
  const hex = CONFIG.restore.colours[colour]?.colour;
  if (hex !== undefined) look.paint = `${kindOf(w)}:#${hex.toString(16).padStart(6, '0')}`;
  if ('truck' in w) {
    delete w.truck.work![w.place];
    foldLooks(w.truck);
  } else delete w.part.work;
  return true;
}

/** A look as a string the same whatever order its fields were set in. */
function lookKey(l: PartLook): string {
  return JSON.stringify(Object.keys(l).sort().map((k) => [k, (l as unknown as Record<string, unknown>)[k]]));
}
/**
 * Her parts whose look is now hers again (restored as she is: S4) go back to being drawn with
 * her, in one shape with her body (and in her far shape), instead of each apart.
 */
export function foldLooks(t: TruckState): void {
  const shell = t.looks?.shell;
  if (!shell || !t.looks) return;
  const hers = lookKey(shell);
  for (const [place, l] of Object.entries(t.looks)) if (place !== SHELL && !t.work?.[place] && lookKey(l) === hers) delete t.looks[place];
}

/** How much of a part's surface is in each state (shares, 0..1), and its open holes (cells): for the tests and the readout. */
export function workShares(w: WorkTarget): { bare: number; primed: number; painted: number; patched: number; open: number; groups: number; rusty: number } {
  const map = mapOf(w, false) ?? {};
  const surf = surfaceCells(kindOf(w), placeOfTarget(w));
  const n = Math.max(1, surf?.keys.size ?? 1);
  const out = { bare: 0, primed: 0, painted: 0, patched: 0, open: 0 };
  for (const c of Object.values(map)) {
    if (c[0] === 1) out.bare++;
    else if (c[0] === 2) out.primed++;
    else if (c[0] === 3) out.painted++;
    else if (c[0] === 4 || c[0] === 6) out.patched++;
  }
  const open: string[] = [];
  let rusty = 0;
  for (const k of holeCells(kindOf(w), placeOfTarget(w), holesOf(w)))
    if (!map[k] || map[k][0] === 5 || map[k][0] === 7) {
      open.push(k);
      // (Not yet ground clean round its edge: change set 290.)
      if (map[k]?.[0] !== 7) rusty++;
    }
  out.open = open.length;
  // (Counted again only when its work or its holes change: asked every frame while you look at it.)
  const gk = `${kindOf(w)}|${placeOfTarget(w)}|${holesOf(w).toFixed(2)}|${workVersion(mapOf(w, false))}|${open.length}`;
  let groups = groupCache.get(gk);
  if (groups === undefined) {
    if (groupCache.size > 64) groupCache.clear();
    groupCache.set(gk, (groups = groupsOf(open)));
  }
  return { bare: out.bare / n, primed: out.primed / n, painted: out.painted / n, patched: out.patched / n, open: out.open, groups, rusty };
}
const groupCache = new Map<string, number>();

/** How many separate holes some open cells make (touching cells, corners too, are one hole). */
function groupsOf(cells: string[]): number {
  const left = new Set(cells);
  let n = 0;
  for (const start of cells) {
    if (!left.delete(start)) continue;
    n++;
    const todo = [start];
    while (todo.length) {
      const [i, j, k] = todo.pop()!.split(',').map(Number);
      for (let a = -1; a <= 1; a++)
        for (let b = -1; b <= 1; b++)
          for (let c = -1; c <= 1; c++) {
            const key = `${i + a},${j + b},${k + c}`;
            if (left.delete(key)) todo.push(key);
          }
    }
  }
  return n;
}

/** Every second or so: bare metal left too long has rusted again. */
export function stepRestore(s: WorldState): void {
  const rust = (map: WorkMap | undefined): void => {
    if (!map) return;
    // (Where a dent was beaten out it stays out: only the cell's surface rusts.)
    const changed: string[] = [];
    for (const [k, c] of Object.entries(map))
      if ((c[0] === 1 || c[0] === 7) && s.time - c[1] > R.rerust) {
        // (A clean hole's edge left too long rusts again: a rusty hole, to grind again. Change set 290.)
        if (c[0] === 7) map[k] = [5, 0, 0, c[3] ?? 0];
        else if (c[3]) map[k] = [0, 0, 0, c[3]];
        else delete map[k];
        changed.push(k);
      }
    if (changed.length) touchWork(map, changed);
  };
  for (const t of Object.values(s.trucks)) for (const m of Object.values(t.work ?? {})) rust(m);
  for (const o of Object.values(s.parts)) rust(o.work);
}

/** Where a target's design-frame point is in the world (for the workshop's rule): on her, or (a loose part) the hands' own world point. */
export function worldOf(w: WorkTarget, p: Vec3): Vec3 {
  return 'truck' in w ? designToWorld(w.truck, p) : p;
}
