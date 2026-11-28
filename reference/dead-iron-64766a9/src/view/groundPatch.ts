import * as THREE from 'three';
import { CONFIG } from '../config';
import type { DigMap } from '../sim/dig';
import { surveyHeight as groundHeight, surfaceAt } from '../sim/terrain';
import { smoothSlope } from './groundSmooth';
import { len3 } from '../core/math';

/**
 * THE GROUND PATCH: ruts as real shapes, round where you are.
 *
 * The surveyed ground is drawn on a 2.5 m grid: far too coarse to show a rut a third of a
 * metre wide, which is why ruts were only ever a picture on it. This is a square of ground
 * `span` m across on a fine grid (`cell` m), centred near your eyes, whose every point is the
 * survey's height LESS what the dig map (sim/dig.ts) says wheels have pressed out of it. Rut
 * walls catch the light, wheels sit in ruts rather than through a flat surface, and the
 * ridge between is there to see.
 *
 * How it sits in the ground without a seam:
 *   - its grid lines fall on the survey's (the cell divides 2.5 m, the patch moves in steps
 *     of `snap` m, a multiple of 2.5 m) and its cells are split on the same diagonal, so with
 *     nothing dug it is exactly the surveyed surface, triangle for triangle;
 *   - the surveyed ground's own points inside the patch are dropped out of the way by the
 *     ground's shader (view/terrainView.ts, `patchBox`), so the patch's hollows aren't filled in;
 *   - toward its edge the dug depth is faded to nothing over `fade` m, so its rim meets the
 *     surveyed ground exactly. Beyond it ruts are the picture, as before.
 *
 * It costs span/cell squared x 2 triangles in one draw call, always (64 x 64 x 2 = 8,192
 * at 20 m, the light tier's since change set 250; 18,432 at the old 30 m).
 *
 * KEEPING IT CHEAP WHILE YOU MOVE (change set 230; owner, 23 Nov 2026: the world juddered
 * whenever a truck turned hard). Turning, the tyres scrub and tear the turf, a dozen new marks a
 * frame; each made the patch work out its points round it again, and their light from the smooth
 * ground's slope (view/groundSmooth.ts, a curve through sixteen survey heights a point), point by
 * point even where marks overlapped: 5 ms a frame on a PC, three or four times that on the Quest,
 * whose whole frame is 14 ms. And each time the patch stepped to keep up with you it did all of
 * its 9,409 points at once: 36 to 60 ms in one frame. Dropped frames show in the headset as the
 * world juddering, most while the truck turns (the headset smooths your own head's turning, not
 * hers). Now:
 *   - what never changes at a point is kept: the survey's height and the smooth slope there;
 *   - the points the new marks touch are worked out once a frame, whatever the overlap, and the
 *     light only where heights changed, from the kept numbers (a few array reads a point);
 *   - when it steps, the points it already has are kept, and the new ground and the dug points
 *     near its rim are worked out a little each frame (`budget` ms) in a second copy; the old
 *     patch is drawn until the new one is ready, then they are swapped.
 */
const P = CONFIG.dig.patch;

/** A number from 0 to 1 for a lattice point: the same every time. */
function lattice(i: number, j: number): number {
  let h = (Math.imul(i, 374761393) + Math.imul(j, 668265263)) | 0;
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
}

/** A smooth pattern over the ground, -1 to 1, in lumps about one unit across. */
function lumps(u: number, v: number): number {
  const i = Math.floor(u);
  const j = Math.floor(v);
  const fu = u - i;
  const fv = v - j;
  const su = fu * fu * (3 - 2 * fu);
  const sv = fv * fv * (3 - 2 * fv);
  return ((lattice(i, j) * (1 - su) + lattice(i + 1, j) * su) * (1 - sv) + (lattice(i, j + 1) * (1 - su) + lattice(i + 1, j + 1) * su) * sv) * 2 - 1;
}

export class GroundPatch {
  readonly mesh: THREE.Mesh;
  /** Its middle (world x, z) and half its width, for the ground's shader: (x, z, half). Half is 0 while it is off. */
  readonly box = new THREE.Vector3(0, 0, 0);
  private readonly n = Math.round(P.span / P.cell);
  private readonly side = this.n + 1;
  /** What is drawn, and a second copy the next place is made in while you move (`shift`). */
  private now: Sheet;
  private next: Sheet;
  private readonly attribute: THREE.BufferAttribute;
  /** Each point's own normal (the patch is shaded smoothly: on a grid this fine, flat facets made saw-teeth of any rut cut across it). */
  private readonly normalAttribute: THREE.BufferAttribute;
  private placed = false;
  /** The next place being made: its middle, and the points still to work out there (indices), worked off a few each frame. */
  private moving: { x: number; z: number; todo: Int32Array; done: number; count: number } | null = null;
  /** Points whose height has changed this frame (marks), to work out once and light. */
  private readonly dirty: Uint8Array;
  private readonly dirtyList: number[] = [];

  constructor(material: THREE.Material) {
    const n = this.n;
    const side = this.side;
    this.now = sheet(side);
    this.next = sheet(side);
    this.dirty = new Uint8Array(side * side);
    this.attribute = new THREE.BufferAttribute(this.now.positions, 3);
    this.attribute.setUsage(THREE.DynamicDrawUsage);
    this.normalAttribute = new THREE.BufferAttribute(this.now.normals, 3);
    this.normalAttribute.setUsage(THREE.DynamicDrawUsage);
    // Two triangles a cell, split from (+x, -z) to (-x, +z) like the surveyed ground's.
    const index = new Uint32Array(n * n * 6);
    let k = 0;
    for (let row = 0; row < n; row++) {
      for (let col = 0; col < n; col++) {
        const p = row * side + col;
        index.set([p, p + side, p + 1, p + 1, p + side, p + side + 1], k);
        k += 6;
      }
    }
    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', this.attribute);
    geo.setAttribute('normal', this.normalAttribute);
    geo.setIndex(new THREE.BufferAttribute(index, 1));
    this.mesh = new THREE.Mesh(geo, material);
    this.mesh.name = 'ground patch';
    this.mesh.frustumCulled = false;
    this.mesh.visible = false;
  }

  /**
   * UNEVEN GROUND (plan stage G5; CONFIG.terrain.rough): a little unevenness of the patch's own,
   * in lumps (tussocks; in snow, drifts lying across the wind), on open ground only, faded to
   * nothing at the patch's rim (`cx`, `cz`: its middle). Drawn only: the wheels feel the survey.
   */
  private rough(x: number, z: number, cx: number, cz: number): number {
    const R = CONFIG.terrain.rough;
    if (!this.roughOn || surfaceAt(x, z) !== 0) return 0;
    const half = P.span / 2;
    const rim = half - Math.max(Math.abs(x - cx), Math.abs(z - cz));
    // (Along the wind and across it: long lumps lie across it.)
    const a = this.windX * x + this.windZ * z;
    const b = -this.windZ * x + this.windX * z;
    const at = lumps(a / R.lump, b / (R.lump * R.stretch)) * 0.7 + lumps(a / (R.lump * 0.45) + 7.3, b / (R.lump * R.stretch * 0.45) + 2.1) * 0.3;
    return at * R.height * 0.5 * Math.min(1, Math.max(0, rim / P.fade));
  }
  private readonly roughOn = CONFIG.terrain.rough.on && !(typeof location !== 'undefined' && new URLSearchParams(location.search).get('rough') === 'off');
  private readonly windX = Math.sin((CONFIG.terrain.surfaceDetail.wind.from * Math.PI) / 180);
  private readonly windZ = -Math.cos((CONFIG.terrain.surfaceDetail.wind.from * Math.PI) / 180);

  /** One point's height: the survey's (`flat`), down in a rut and up on the mud beside it, the change faded out toward the rim of a patch whose middle is (`cx`, `cz`). */
  private height(dig: DigMap, x: number, z: number, flat: number, lump: number, cx: number, cz: number): number {
    let g = flat + lump;
    // (The depth is taken as the mean over the point's own cell, not at the point alone: the
    // map is twice as fine as this grid, and a rut cut across the grid's lines would
    // otherwise come out with saw-toothed walls.)
    const h = P.cell / 2;
    const up = (2 * dig.heightAt(x, z) + dig.heightAt(x - h, z) + dig.heightAt(x + h, z) + dig.heightAt(x, z - h) + dig.heightAt(x, z + h)) / 6;
    if (up === 0) return g;
    // (Where wheels have pressed the ground the lumps are pressed flat with it.)
    g = flat + lump * Math.max(0, 1 - Math.abs(up) / 0.03);
    const half = P.span / 2;
    const rim = half - Math.max(Math.abs(x - cx), Math.abs(z - cz));
    return g + up * Math.min(1, Math.max(0, rim / P.fade));
  }

  /** A point of a sheet made from nothing: where it is, the survey and the smooth slope there (kept), its lump and its height. */
  private make(s: Sheet, k: number, dig: DigMap, cx: number, cz: number): void {
    const side = this.side;
    const row = Math.floor(k / side);
    const col = k - row * side;
    const x = cx - P.span / 2 + col * P.cell;
    const z = cz - P.span / 2 + row * P.cell;
    const flat = groundHeight(x, z);
    smoothSlope(x, z, SLOPE);
    const lump = this.rough(x, z, cx, cz);
    s.positions[k * 3] = x;
    s.positions[k * 3 + 1] = dig.size === 0 ? flat + lump : this.height(dig, x, z, flat, lump, cx, cz);
    s.positions[k * 3 + 2] = z;
    s.flat[k] = flat;
    s.slope[k * 2] = SLOPE[0];
    s.slope[k * 2 + 1] = SLOPE[1];
    s.lit[k] = lump * (CONFIG.terrain.rough.light - 1);
  }

  /** A point's height again (a mark near it, or the rim moved), from what is kept. */
  private redo(s: Sheet, k: number, dig: DigMap, cx: number, cz: number): void {
    const x = s.positions[k * 3];
    const z = s.positions[k * 3 + 2];
    const lump = this.rough(x, z, cx, cz);
    s.positions[k * 3 + 1] = this.height(dig, x, z, s.flat[k], lump, cx, cz);
    s.lit[k] = lump * (CONFIG.terrain.rough.light - 1);
  }

  /**
   * A point's normal: the smooth ground's slope there (kept), plus the slope of what lies on it
   * (the ruts, the mud beside them and the lumps), from its neighbours' heights above the survey.
   * (Lit by the smooth ground's slope, view/groundSmooth.ts: taken from the survey's own
   * triangles, the patch's light changed in 2.5 m facets, which the cel look's light bands showed
   * as a row of jagged white triangles across a slope.)
   */
  private shadePoint(s: Sheet, row: number, col: number): void {
    const side = this.side;
    const P_ = s.positions;
    // (Its height above the survey, with its lumps taken taller for the light: CONFIG.terrain.rough.light.)
    const y = (r: number, c: number): number => {
      const k = Math.min(side - 1, Math.max(0, r)) * side + Math.min(side - 1, Math.max(0, c));
      return P_[k * 3 + 1] - s.flat[k] + s.lit[k];
    };
    const k = row * side + col;
    const dx = s.slope[k * 2] + (y(row, col + 1) - y(row, col - 1)) / ((col === 0 || col === side - 1 ? 1 : 2) * P.cell);
    const dz = s.slope[k * 2 + 1] + (y(row + 1, col) - y(row - 1, col)) / ((row === 0 || row === side - 1 ? 1 : 2) * P.cell);
    const l = len3(dx, 1, dz);
    s.normals[k * 3] = -dx / l;
    s.normals[k * 3 + 1] = 1 / l;
    s.normals[k * 3 + 2] = -dz / l;
  }

  /** Every point from nothing, at once (the first time, a jump, or the ground wiped: a new game). */
  private fill(dig: DigMap, cx: number, cz: number): void {
    const s = this.now;
    const side = this.side;
    for (let k = 0; k < side * side; k++) this.make(s, k, dig, cx, cz);
    for (let row = 0; row < side; row++) for (let col = 0; col < side; col++) this.shadePoint(s, row, col);
    this.attribute.needsUpdate = true;
    this.normalAttribute.needsUpdate = true;
  }

  /**
   * Begins the next place: the points it shares with this one copied over (they are the same
   * ground), and what is left to work out listed: the new ground, and the dug points within
   * `fade` of either rim (their dug depth is faded toward the rim, which has moved).
   */
  private shift(dig: DigMap, cx: number, cz: number): void {
    const side = this.side;
    const a = this.now;
    const b = this.next;
    const dc = Math.round((cx - this.box.x) / P.cell);
    const dr = Math.round((cz - this.box.y) / P.cell);
    const todo = new Int32Array(side * side);
    let count = 0;
    const fadeCells = Math.ceil(P.fade / P.cell) + 1;
    // (Dug ground near the rims, old or new: only where the map has anything, 2.5 m blocks at a time.)
    const blk = 8;
    const dugBlock = new Uint8Array(Math.ceil(side / blk) * Math.ceil(side / blk));
    const nb = Math.ceil(side / blk);
    for (let br = 0; br < nb; br++)
      for (let bc = 0; bc < nb; bc++) {
        const x0 = cx - P.span / 2 + bc * blk * P.cell - 0.5;
        const z0 = cz - P.span / 2 + br * blk * P.cell - 0.5;
        dugBlock[br * nb + bc] = dig.anyIn(x0, z0, x0 + blk * P.cell + 1, z0 + blk * P.cell + 1) ? 1 : 0;
      }
    for (let row = 0; row < side; row++) {
      const or = row + dr;
      for (let col = 0; col < side; col++) {
        const k = row * side + col;
        const oc = col + dc;
        if (or < 0 || or >= side || oc < 0 || oc >= side) {
          todo[count++] = k;
          continue;
        }
        const o = or * side + oc;
        b.positions[k * 3] = a.positions[o * 3];
        b.positions[k * 3 + 1] = a.positions[o * 3 + 1];
        b.positions[k * 3 + 2] = a.positions[o * 3 + 2];
        b.flat[k] = a.flat[o];
        b.slope[k * 2] = a.slope[o * 2];
        b.slope[k * 2 + 1] = a.slope[o * 2 + 1];
        b.lit[k] = a.lit[o];
        b.normals[k * 3] = a.normals[o * 3];
        b.normals[k * 3 + 1] = a.normals[o * 3 + 1];
        b.normals[k * 3 + 2] = a.normals[o * 3 + 2];
        const nearRim = Math.min(row, col, side - 1 - row, side - 1 - col, or, oc, side - 1 - or, side - 1 - oc) < fadeCells;
        if (nearRim && (dugBlock[Math.floor(row / blk) * nb + Math.floor(col / blk)] || this.roughOn)) todo[count++] = -1 - k;
      }
    }
    this.moving = { x: cx, z: cz, todo, done: 0, count };
  }

  /** Works off the next place's list for up to `budget` ms; when it is all done, lights it and swaps it in. */
  private work(dig: DigMap): void {
    const m = this.moving!;
    const s = this.next;
    const until = now() + P.budget;
    while (m.done < m.count) {
      const k = m.todo[m.done++];
      if (k >= 0) this.make(s, k, dig, m.x, m.z);
      else this.redo(s, -1 - k, dig, m.x, m.z);
      if ((m.done & 31) === 0 && now() > until) return;
    }
    // All worked out: the light where anything was (new) worked out, and its neighbours.
    const side = this.side;
    const lit = new Uint8Array(side * side);
    for (let i = 0; i < m.count; i++) {
      const k = m.todo[i] >= 0 ? m.todo[i] : -1 - m.todo[i];
      const row = Math.floor(k / side);
      const col = k - row * side;
      for (let r = Math.max(0, row - 1); r <= Math.min(side - 1, row + 1); r++)
        for (let c = Math.max(0, col - 1); c <= Math.min(side - 1, col + 1); c++) lit[r * side + c] = 1;
    }
    for (let k = 0; k < side * side; k++) if (lit[k]) this.shadePoint(s, Math.floor(k / side), k % side);
    // Swapped in: it is drawn from here.
    [this.now, this.next] = [this.next, this.now];
    this.attribute.array = this.now.positions;
    this.normalAttribute.array = this.now.normals;
    this.attribute.needsUpdate = true;
    this.normalAttribute.needsUpdate = true;
    this.box.set(m.x, m.z, P.span / 2);
    this.moving = null;
  }

  /**
   * Each frame, before the dig map's `touched` list is cleared: keeps the patch round the
   * eye, and lowers the points wheels have pressed since last frame.
   */
  update(eye: THREE.Vector3, dig: DigMap): void {
    if (!P.on) return;
    const cx = Math.round(eye.x / P.snap) * P.snap;
    const cz = Math.round(eye.z / P.snap) * P.snap;
    const far = Math.max(Math.abs(cx - this.box.x), Math.abs(cz - this.box.y)) >= P.span / 2;
    if (!this.placed || dig.wiped || far) {
      // (The first time, a new game's wiped ground, or a jump too far to share anything: all at once.)
      this.placed = true;
      this.moving = null;
      this.box.set(cx, cz, P.span / 2);
      this.mesh.visible = true;
      this.fill(dig, cx, cz);
      return;
    }
    // Moving on: the next place is made a little each frame, the old one drawn meanwhile.
    if (this.moving && (this.moving.x !== cx || this.moving.z !== cz)) this.moving = null;
    if (!this.moving && (cx !== this.box.x || cz !== this.box.y)) this.shift(dig, cx, cz);
    // New marks: on what is drawn now, and listed again for the next place if one is being made.
    if (dig.touched.length) this.marks(dig);
    if (this.moving) this.work(dig);
  }

  /** The points the marks since last frame touch: each worked out once, then the light round them. */
  private marks(dig: DigMap): void {
    const side = this.side;
    const s = this.now;
    const x0 = this.box.x - P.span / 2;
    const z0 = this.box.y - P.span / 2;
    const reach = CONFIG.dig.tread + 2 * CONFIG.dig.cell + CONFIG.dig.bermWidth + P.cell / 2;
    const list = this.dirtyList;
    list.length = 0;
    for (let k = 0; k < dig.touched.length; k += 2) {
      const c0 = Math.max(0, Math.floor((dig.touched[k] - reach - x0) / P.cell));
      const c1 = Math.min(side - 1, Math.ceil((dig.touched[k] + reach - x0) / P.cell));
      const r0 = Math.max(0, Math.floor((dig.touched[k + 1] - reach - z0) / P.cell));
      const r1 = Math.min(side - 1, Math.ceil((dig.touched[k + 1] + reach - z0) / P.cell));
      for (let row = r0; row <= r1; row++)
        for (let col = c0; col <= c1; col++) {
          const i = row * side + col;
          if (this.dirty[i]) continue;
          this.dirty[i] = 1;
          list.push(i);
        }
    }
    if (!list.length) return;
    for (const i of list) this.redo(s, i, dig, this.box.x, this.box.y);
    // (The light of every changed point and its four neighbours, each once.)
    for (const i of list) this.dirty[i] = 2;
    const lightUp = (i: number): void => {
      if (this.dirty[i] === 3) return;
      this.dirty[i] = 3;
      this.shadePoint(s, Math.floor(i / side), i % side);
    };
    for (const i of list) {
      const row = Math.floor(i / side);
      const col = i - row * side;
      lightUp(i);
      if (col > 0) lightUp(i - 1);
      if (col < side - 1) lightUp(i + 1);
      if (row > 0) lightUp(i - side);
      if (row < side - 1) lightUp(i + side);
    }
    for (const i of list) {
      const row = Math.floor(i / side);
      const col = i - row * side;
      this.dirty[i] = 0;
      if (col > 0) this.dirty[i - 1] = 0;
      if (col < side - 1) this.dirty[i + 1] = 0;
      if (row > 0) this.dirty[i - side] = 0;
      if (row < side - 1) this.dirty[i + side] = 0;
    }
    this.attribute.needsUpdate = true;
    this.normalAttribute.needsUpdate = true;
    // (The next place, if one is being made, has its copy of these points from before: they are listed to be worked out again there.)
    const m = this.moving;
    if (m) {
      const dc = Math.round((m.x - this.box.x) / P.cell);
      const dr = Math.round((m.z - this.box.y) / P.cell);
      const extra: number[] = [];
      for (const i of list) {
        const row = Math.floor(i / side) - dr;
        const col = (i % side) - dc;
        if (row >= 0 && row < side && col >= 0 && col < side) extra.push(-1 - (row * side + col));
      }
      if (extra.length) {
        const todo = new Int32Array(m.count + extra.length);
        todo.set(m.todo.subarray(0, m.count));
        todo.set(extra, m.count);
        m.todo = todo;
        m.count += extra.length;
      }
    }
  }
}

/** One copy of the patch's points: where each is (and its height), its normal, and what is kept about it: the survey's height, the smooth slope, its lump's extra for the light. */
interface Sheet {
  positions: Float32Array;
  normals: Float32Array;
  flat: Float32Array;
  slope: Float32Array;
  lit: Float32Array;
}
function sheet(side: number): Sheet {
  return { positions: new Float32Array(side * side * 3), normals: new Float32Array(side * side * 3), flat: new Float32Array(side * side), slope: new Float32Array(side * side * 2), lit: new Float32Array(side * side) };
}
const SLOPE: [number, number] = [0, 0];
const now = (): number => (typeof performance !== 'undefined' ? performance.now() : Date.now());
