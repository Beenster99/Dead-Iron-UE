import * as THREE from 'three';
import { CONFIG } from '../config';
import { dentFlatness, holeCells, surfaceCells, workLog, workVersion } from '../sim/restore';
import type { PartLook, WorkMap } from '../sim/world';
import type { Dent } from './truck/wreckage';
import type { PaintControls } from './pixelPaint';

/**
 * RESTORATION WORK, DRAWN (run 3; sim/restore.ts): a part's work cells as a small 3D picture
 * over its surface's box, one byte a texel: its state (0 rusty as found, 1 bare, 2 primed,
 * 3 painted, 4 welded patch, 5 open hole, 6 filler, 7 a hole ground clean round its edge) times 32, plus how dull bare metal has gone
 * (0..31, toward rusting again). The paint
 * shader (view/pixelPaint.ts) reads it by the cell each drawn point is in.
 *
 * On the light tier a texel is `CONFIG.restore.maskStep` cells across (2): the work is drawn in
 * coarser squares; the rules (the cells themselves) are the same everywhere.
 */
const textures = new WeakMap<PaintControls, THREE.Data3DTexture>();

/**
 * Each of a part's cells' texel in its picture, worked out once for each kind's place and
 * texel size: so the picture is redrawn without reading the cells' keys again (her shell has
 * tens of thousands of them; S4).
 */
const texels = new Map<string, Map<string, number>>();
function texelsOf(kind: string, place: string, step: number, surf: { keys: Set<string>; box: THREE.Box3 }): Map<string, number> {
  const k = `${kind}|${place}|${step}`;
  let out = texels.get(k);
  if (out) return out;
  out = new Map();
  const min = surf.box.min;
  const dx = Math.floor((surf.box.max.x - min.x) / step) + 1;
  const dy = Math.floor((surf.box.max.y - min.y) / step) + 1;
  for (const key of surf.keys) {
    const [i, j, l] = key.split(',').map(Number);
    out.set(key, Math.floor((i - min.x) / step) + dx * (Math.floor((j - min.y) / step) + dy * Math.floor((l - min.z) / step)));
  }
  texels.set(k, out);
  return out;
}

/** A cell's value laid over what its texel holds: the furthest on of them; a patch over a hole always. 0 rusty as found. */
function cellOver(d: number, c: WorkMap[string] | undefined, now: number): number {
  if (!c || c[0] < 1) return d;
  const dull = c[0] === 1 || c[0] === 7 ? Math.min(1, Math.max(0, (now - c[1]) / CONFIG.restore.rerust)) : 0;
  // (A painted cell's low bits are its colour, change set 271; bare metal's, how dull it has gone.)
  const v = c[0] * 32 + (c[0] === 3 ? Math.min(31, c[4] ?? 0) : Math.round(dull * 31));
  return v > d || d === 5 * 32 ? v : d;
}
/** A texel worked out again from its cells. */
function texelValue(keys: string[], map: WorkMap, open: Set<string>, now: number): number {
  let d = 0;
  for (const k of keys) if (open.has(k) && !map[k]) d = 5 * 32;
  for (const k of keys) d = cellOver(d, map[k], now);
  return d;
}
/** Which cells each texel holds (the reverse of `texelsOf`). */
const memberSets = new Map<string, Map<number, string[]>>();
function membersOf(kind: string, place: string, step: number, surf: { keys: Set<string>; box: THREE.Box3 }, at: Map<string, number>): Map<number, string[]> {
  const k = `${kind}|${place}|${step}`;
  let out = memberSets.get(k);
  if (out) return out;
  out = new Map();
  for (const key of surf.keys) {
    const i = at.get(key)!;
    if (!out.has(i)) out.set(i, []);
    out.get(i)!.push(key);
  }
  memberSets.set(k, out);
  return out;
}
/** What each paint's picture was last drawn from: to redraw only what has changed since. */
const drawn = new WeakMap<PaintControls, { map: WorkMap; seen: number; key: string; tex: THREE.Data3DTexture }>();

/** Shows a part's work on its paint (`frame`: the drawn part's own space into her design frame, as it sits shut), or clears it. */
export function showWork(p: PaintControls, kind: string, place: string, map: WorkMap | undefined, now: number, frame: THREE.Matrix4, holes = 0): void {
  let any = false;
  for (const _ in map ?? {}) {
    any = true;
    break;
  }
  const surf = map && any ? surfaceCells(kind, place) : null;
  // (Its place in her design frame, worked on or not: the rust field's holes are drawn there. Change set 271.)
  p.workFrame.value.copy(frame);
  if (!surf || !map) {
    p.workOn.value = 0;
    return;
  }
  const R = CONFIG.restore;
  const step = Math.max(1, Math.round(R.maskStep));
  const min = surf.box.min;
  const dims = new THREE.Vector3(Math.floor((surf.box.max.x - min.x) / step) + 1, Math.floor((surf.box.max.y - min.y) / step) + 1, Math.floor((surf.box.max.z - min.z) / step) + 1);
  let tex = textures.get(p);
  if (!tex || tex.image.width !== dims.x || tex.image.height !== dims.y || tex.image.depth !== dims.z) {
    tex?.dispose();
    tex = new THREE.Data3DTexture(new Uint8Array(dims.x * dims.y * dims.z), dims.x, dims.y, dims.z);
    tex.format = THREE.RedFormat;
    tex.minFilter = tex.magFilter = THREE.NearestFilter;
    tex.unpackAlignment = 1;
    textures.set(p, tex);
  }
  const data = tex.image.data as Uint8Array;
  const at = texelsOf(kind, place, step, surf);
  const open = holeCells(kind, place, holes);
  // Only the cells changed since it was last drawn, when that is known (sim/restore.ts `workLog`):
  // her shell has tens of thousands, and while she is worked they change every frame (S4).
  const key = `${holes.toFixed(2)}|${Math.floor(now / 5)}|${step}`;
  const log = workLog(map);
  const was = drawn.get(p);
  const behind = log && was && was.map === map && was.key === key && was.tex === tex ? log.n - was.seen : Infinity;
  if (log && behind <= log.keys.length) {
    const members = membersOf(kind, place, step, surf, at);
    const dirty = new Set<number>();
    for (let n = log.keys.length - behind; n < log.keys.length; n++) {
      const i = at.get(log.keys[n]);
      if (i !== undefined) dirty.add(i);
    }
    for (const i of dirty) data[i] = texelValue(members.get(i) ?? [], map, open, now);
  } else {
    data.fill(0);
    // (Where she is rusted through: open, unless something has been laid over it. Run 3, S2.)
    for (const key of open) {
      if (map[key]) continue;
      const i = at.get(key);
      if (i !== undefined) data[i] = 5 * 32;
    }
    for (const key in map) {
      const i = at.get(key);
      if (i !== undefined) data[i] = cellOver(data[i], map[key], now);
    }
  }
  drawn.set(p, { map, seen: log?.n ?? 0, key, tex });
  tex.needsUpdate = true;
  p.work.value = tex;
  p.workOn.value = 1;
  p.workMin.value.copy(min);
  p.workDims.value.copy(dims);
  p.workStep.value = step;
  p.workCell.value = R.cell;
  p.workFrame.value.copy(frame);
}

/**
 * A fingerprint of a part's work, to redraw it only when it has changed in a way that shows
 * (`workVersion`, counted where the cells change: sim/restore.ts, net/workSync.ts), or every few
 * seconds, as bare metal dulls: no looking through the cells (her shell has tens of thousands).
 */
export function workSign(map: WorkMap | undefined, now: number, holes = 0): string {
  if (!map) return '';
  return `${workVersion(map)}|${Math.floor(now / 5)}|${holes.toFixed(2)}`;
}

/**
 * How deep each of a part's dents still is (run 3, S2): as deep as its look says (`dent`, 1 as
 * found), less where the hammer and dolly have been: by the share of the part's cells within the
 * dent's reach that are beaten out. Null when there is nothing to scale.
 */
export function dentScale(kind: string, place: string, map: WorkMap | undefined, look: PartLook | undefined): ((d: Dent) => number) | null {
  const base = look?.dent ?? 1;
  if (!map && base >= 1) return null;
  return (d: Dent): number => {
    // (Change set 271: by the cells of the dent's own panel, its middle most, flat once most are beaten: sim/restore.ts.)
    const f = map ? dentFlatness(kind, place, map, d) : -1;
    return f >= 0 ? base * (1 - f) : base;
  };
}

/** The beaten-out share of a part's work, for knowing when to press its dents again. */
export function flatSign(map: WorkMap | undefined): number {
  let f = 0;
  for (const c of Object.values(map ?? {})) f += c[3] ?? 0;
  return Math.round(f * 4);
}
