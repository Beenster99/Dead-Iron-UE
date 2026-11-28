import * as THREE from 'three';
import { CONFIG } from '../config';
import { CEL } from './celStyle';
import { smoothAtGrid } from './groundSmooth';
import { CELL, FIELD_X, FIELD_Z, FINE_SIDE, GRID_NX, GRID_NZ, fineTile as fineHeights, gridHeight, surveyHeight } from '../sim/terrain';
import { REGION } from '../world/region';
import { coverMap } from '../sim/weather';

/** The tree cover the wetness is blended by (sim/weather.ts), as a small picture for the ground's shader. */
function coverTexture(): THREE.DataTexture {
  const { grid, nx, nz } = coverMap();
  const data = new Uint8Array(nx * nz * 4);
  for (let i = 0; i < nx * nz; i++) data[i * 4] = Math.round(grid[i] * 255);
  const t = new THREE.DataTexture(data, nx, nz, THREE.RGBAFormat, THREE.UnsignedByteType);
  t.magFilter = THREE.LinearFilter;
  t.minFilter = THREE.LinearFilter;
  t.needsUpdate = true;
  return t;
}
import type { DigMap } from '../sim/dig';
import { GroundPatch } from './groundPatch';
import { detailTexture, wayTexture } from './groundDetail';
import { markShade, type RutMap } from './ruts';
import { len2, len3 } from '../core/math';

/**
 * The drawn ground: the region's height grid, on the same triangles the wheels and feet use
 * (sim/terrain.ts) where you are, and on fewer and bigger ones further off.
 *
 * The grid is cut into square TILES, each its own mesh, so tiles out of view are not drawn.
 * Each tile can be drawn at several levels of detail: every grid point, every 2nd, every 4th
 * and so on (`CONFIG.terrain.detail`), chosen each frame by how far the tile is from your
 * eyes. Where a fine tile meets a coarse one their edges don't quite match, so every tile
 * has a SKIRT: a strip hanging straight down from its edge that fills any crack.
 * Beyond the surveyed field an APRON carries the edge's heights outward into the haze, and
 * where the place has a shore the sea is a flat sheet at its level.
 *
 * Colour comes from one shader:
 *   - a little mottling (so the hill isn't one flat green);
 *   - the GROUND MAP, a picture of the whole field: the softness (soft ground goes to wet
 *     earth, then to black peat), the surface (gravel, tarmac) and where the plantation
 *     stands (its floor is darker, and far off, where the trees themselves are not drawn,
 *     it is the dark green of the forest seen from a distance);
 *   - the RUT MAP (view/ruts.ts), which follows the truck: wheel tracks darken the ground
 *     and their edges are shaded as if pressed in.
 */
interface Tile {
  mesh: THREE.Mesh;
  /** Its geometry at each level of detail it has, finest first. */
  levels: THREE.BufferGeometry[];
  centre: THREE.Vector3;
  radius: number;
  /** (PC tier, CONFIG.terrain.fine) A finer drawing of it, half the survey's spacing, made the first time it is wanted. */
  fine?: () => THREE.BufferGeometry;
  /** How near the eye it is drawn so (m): the PC's finer drawing's `fine.within`, or a fine square's own `finePatch.within`. */
  fineWithin?: number;
  /** Its square (with its skirt's depth), for how far it is from your eyes (`CONFIG.terrain.square`). */
  box: THREE.Box3;
}
/** A block drawn as one piece uses the levels of detail from this one on (the coarse ones): `CONFIG.terrain.farFrom`. */
const FAR_FROM = CONFIG.terrain.farFrom;
/** The ground's place in the order things are drawn (change set 284): after the barn pit's lid (`PIT_LID_ORDER`), after all else that is solid. */
export const GROUND_ORDER = 2;
export const PIT_LID_ORDER = 1;
/**
 * How far a tile or block is from the eye, for its level of detail: to the nearest point of its
 * own box (`CONFIG.terrain.square`), or, the old way, to its bounding sphere's surface (which
 * reaches past the corners, so it says nearer than it is).
 */
function distanceTo(t: Tile, eye: THREE.Vector3): number {
  if (!CONFIG.terrain.square) return t.centre.distanceTo(eye) - t.radius;
  const b = t.box;
  const dx = Math.max(0, b.min.x - eye.x, eye.x - b.max.x);
  const dy = Math.max(0, b.min.y - eye.y, eye.y - b.max.y);
  const dz = Math.max(0, b.min.z - eye.z, eye.z - b.max.z);
  return len3(dx, dy, dz);
}
/** Smooth ground (CONFIG.terrain.smooth); `?facets=on` draws it faceted as before. */
const SM = CONFIG.terrain.smooth;
/** Finer near ground (CONFIG.terrain.fine, the PC tier's); `?fine=off` to compare. It needs the smooth ground's facings. */
/** (Not on a place whose own grid is already finer than a metre: the trial ground's, world/trialGround.ts, needs no finer drawing.) */
const FINE_ON = (): boolean => CONFIG.terrain.fine.on && CELL >= 1 && !(typeof location !== 'undefined' && new URLSearchParams(location.search).get('fine') === 'off');
const SMOOTH = SM.on && !(typeof location !== 'undefined' && new URLSearchParams(location.search).get('facets') === 'on');
const FINE = SMOOTH && FINE_ON();

export class TerrainView {
  readonly group = new THREE.Group();
  private readonly tiles: Tile[] = [];
  /** BLOCKS of tiles (`CONFIG.terrain.blockTiles` a side): far off, a block is drawn as one piece in place of its tiles. */
  private readonly blocks: { far: Tile; tiles: Tile[] }[] = [];
  /** The ground's wetness now, open and under the trees (sim/weather.ts): the shader draws it. */
  setWet(open: number, forest: number): void {
    this.uniforms.groundWet.value.set(open, forest);
  }

  /** How many tiles are drawn at each level this frame (for the engineer's readout). */
  readonly drawn: number[] = [];

  /** Each frame: each tile's level of detail from its distance; what is wholly beyond the haze is not drawn. */
  /** (`seeTo`: how far the haze lets you see now, m: less in fog, so less is drawn.) */
  update(eye: THREE.Vector3, dig: DigMap, seeTo: number = CONFIG.terrain.haze): void {
    this.patch.update(eye, dig);
    // (The wind's gusts over the grass go by the clock: a few hours' worth before it starts again, so the numbers stay small.)
    this.uniforms.groundTime.value = (performance.now() / 1000) % 7200;
    const D = CONFIG.terrain.detail;
    this.drawn.length = 0;
    for (let i = 0; i < D.length; i++) this.drawn.push(0);
    const show = (t: Tile, on: boolean, from: number): void => {
      t.mesh.visible = on;
      if (!on) return;
      const d = distanceTo(t, eye);
      let level = D.length - 1;
      for (let i = from; i < D.length; i++) {
        if (d < D[i].within) {
          level = i;
          break;
        }
      }
      const geo = t.fine && d < (t.fineWithin ?? CONFIG.terrain.fine.within) ? t.fine() : (t.levels[Math.min(level, D.length - 1) - from] ?? t.levels[t.levels.length - 1]);
      // (A coarser level's own facings, made the first time it is drawn.)
      if (geo.userData.normals && !geo.attributes.normal) geo.setAttribute('normal', geo.userData.normals());
      t.mesh.geometry = geo;
      this.drawn[level]++;
    };
    for (const b of this.blocks) {
      const d = distanceTo(b.far, eye);
      const whole = d >= D[FAR_FROM - 1].within;
      show(b.far, whole && d < seeTo, FAR_FROM);
      for (const t of b.tiles) show(t, !whole, 0);
    }
  }
  private readonly apron: THREE.Mesh;
  /** Ruts as real shapes round the eye (view/groundPatch.ts). */
  private patch!: GroundPatch;
  private readonly uniforms: { rutMap: { value: THREE.Texture }; rutCentre: { value: THREE.Vector2 }; groundMap: { value: THREE.Texture }; detailMap: { value: THREE.Texture }; wayMap: { value: THREE.Texture | null }; groundTime: { value: number }; coverMap: { value: THREE.Texture }; groundWet: { value: THREE.Vector2 } };

  /** The ground's wheel-mark map (view/groundDetail.ts wayTexture), for the PC's grass (view/grassField.ts). */
  get ways(): THREE.DataTexture | null {
    return this.uniforms.wayMap.value as THREE.DataTexture | null;
  }

  constructor(ruts: RutMap) {
    const tile = CONFIG.terrain.tileCells;
    const D = CONFIG.terrain.detail;
    // One list of triangles for each level of detail, shared by every full tile (they all have
    // the same layout of points): the ground at every `every`-th point, then the skirt.
    // A tile's points: (n x nz) on the ground, then one more ring of them hanging below its edge.
    const edgeRing = (n: number, nz: number): number[] => {
      const ring: number[] = [];
      for (let c = 0; c < n; c++) ring.push(c);
      for (let r = 1; r < nz; r++) ring.push(r * n + n - 1);
      for (let c = n - 2; c >= 0; c--) ring.push((nz - 1) * n + c);
      for (let r = nz - 2; r >= 1; r--) ring.push(r * n);
      return ring;
    };
    const triangles = (n: number, nz: number, every: number): THREE.BufferAttribute | null => {
      if ((n - 1) % every || (nz - 1) % every) return null;
      const out: number[] = [];
      // Two triangles a cell, split on the diagonal from (+x, -z) to (-x, +z), as the simulation reads them.
      for (let row = 0; row < nz - 1; row += every) {
        for (let col = 0; col < n - 1; col += every) {
          const p = row * n + col;
          out.push(p, p + every * n, p + every, p + every, p + every * n, p + every * n + every);
        }
      }
      // The skirt: between each pair of edge points used at this level, down to their hanging copies.
      const ring = edgeRing(n, nz);
      const hang = n * nz;
      for (let i = 0; i < ring.length; i += every) {
        const j = (i + every) % ring.length;
        // (Wound to face out of the tile. A crack between a finer and a coarser tile can only be
        // seen from the finer one's side, under the coarser one's edge, and the coarser one's skirt
        // faces that way, so one side is enough: `CONFIG.terrain.skirtSides`, 2 for both as before.)
        out.push(ring[i], ring[j], hang + i, ring[j], hang + j, hang + i);
        if (CONFIG.terrain.skirtSides > 1) out.push(ring[j], ring[i], hang + i, hang + j, ring[j], hang + i);
      }
      return new THREE.BufferAttribute(n * nz + ring.length > 65535 ? new Uint32Array(out) : new Uint16Array(out), 1);
    };
    const fineIndex = new Map<string, THREE.BufferAttribute>();
    // (The smooth curve through the survey's heights: view/groundSmooth.ts.)
    const smooth = smoothAtGrid;
    /** A near tile drawn at half the survey's spacing (see `fine` in `piece`), with its skirt and its facings. */
    const fineTile = (c0: number, r0: number, n: number, nz: number): THREE.BufferGeometry => {
      const N = (n - 1) * 2 + 1;
      const NZ = (nz - 1) * 2 + 1;
      const ring = edgeRing(N, NZ);
      const positions = new Float32Array((N * NZ + ring.length) * 3);
      const normals = new Int8Array((N * NZ + ring.length) * 3);
      for (let row = 0; row < NZ; row++) {
        for (let col = 0; col < N; col++) {
          const fc = c0 + col / 2;
          const fr = r0 + row / 2;
          const i = row * N + col;
          positions.set([-FIELD_X / 2 + fc * CELL, smooth(fc, fr), -FIELD_Z / 2 + fr * CELL], i * 3);
          // (Its facing from the curve a half-step either side.)
          const dx = (smooth(fc + 0.5, fr) - smooth(fc - 0.5, fr)) / CELL;
          const dz = (smooth(fc, fr + 0.5) - smooth(fc, fr - 0.5)) / CELL;
          const l = len3(dx, 1, dz);
          normals.set([Math.round((-dx / l) * 127), Math.round((1 / l) * 127), Math.round((-dz / l) * 127)], i * 3);
        }
      }
      ring.forEach((p, i) => {
        positions.set([positions[p * 3], positions[p * 3 + 1] - CONFIG.terrain.skirt, positions[p * 3 + 2]], (N * NZ + i) * 3);
        normals.copyWithin((N * NZ + i) * 3, p * 3, p * 3 + 3);
      });
      const geo = new THREE.BufferGeometry();
      geo.setAttribute('position', new THREE.BufferAttribute(positions, 3));
      geo.setAttribute('normal', new THREE.BufferAttribute(normals, 3, true));
      const key = `${N},${NZ}`;
      if (!fineIndex.has(key)) fineIndex.set(key, triangles(N, NZ, 1)!);
      geo.setIndex(fineIndex.get(key)!);
      geo.computeBoundingSphere();
      return geo;
    };
    /**
     * A square of FINE GROUND (Region.fine; the compact estate) drawn on its own fine points, with
     * its skirt: the very triangles the wheels run on there (sim/terrain.ts). Its facings from the
     * ground a fine step either side, read across its edges, so squares meet without a seam.
     */
    const patchTile = (c0: number, r0: number, heights: Float32Array): THREE.BufferGeometry => {
      const N = FINE_SIDE;
      const step = REGION.fine!.cell;
      const ring = edgeRing(N, N);
      const positions = new Float32Array((N * N + ring.length) * 3);
      const normals = new Int8Array((N * N + ring.length) * 3);
      const x0 = -FIELD_X / 2 + c0 * CELL;
      const z0 = -FIELD_Z / 2 + r0 * CELL;
      for (let row = 0; row < N; row++) {
        for (let col = 0; col < N; col++) {
          const i = row * N + col;
          const x = x0 + col * step;
          const z = z0 + row * step;
          positions.set([x, heights[i], z], i * 3);
          const inside = col > 0 && col < N - 1 && row > 0 && row < N - 1;
          const dx = inside ? (heights[i + 1] - heights[i - 1]) / (2 * step) : (surveyHeight(x + step, z) - surveyHeight(x - step, z)) / (2 * step);
          const dz = inside ? (heights[i + N] - heights[i - N]) / (2 * step) : (surveyHeight(x, z + step) - surveyHeight(x, z - step)) / (2 * step);
          const l = len3(dx, 1, dz);
          normals.set([Math.round((-dx / l) * 127), Math.round((1 / l) * 127), Math.round((-dz / l) * 127)], i * 3);
        }
      }
      ring.forEach((p, i) => {
        positions.set([positions[p * 3], positions[p * 3 + 1] - CONFIG.terrain.skirt, positions[p * 3 + 2]], (N * N + i) * 3);
        normals.copyWithin((N * N + i) * 3, p * 3, p * 3 + 3);
      });
      const geo = new THREE.BufferGeometry();
      geo.setAttribute('position', new THREE.BufferAttribute(positions, 3));
      geo.setAttribute('normal', new THREE.BufferAttribute(normals, 3, true));
      const key = `${N},${N}`;
      if (!fineIndex.has(key)) fineIndex.set(key, triangles(N, N, 1)!);
      geo.setIndex(fineIndex.get(key)!);
      geo.computeBoundingSphere();
      return geo;
    };
    const shared = new Map<string, (THREE.BufferAttribute | null)[]>();
    /** A piece of the grid from (c0, r0), `cells` a side at most, with the levels of detail `from` on. */
    const piece = (c0: number, r0: number, cells: number, from: number): Tile => {
      const n = Math.min(cells, GRID_NX - 1 - c0) + 1;
      const nz = Math.min(cells, GRID_NZ - 1 - r0) + 1;
      const ring = edgeRing(n, nz);
      const positions = new Float32Array((n * nz + ring.length) * 3);
      for (let row = 0; row < nz; row++) {
        for (let col = 0; col < n; col++) {
          positions.set([-FIELD_X / 2 + (c0 + col) * CELL, gridHeight(c0 + col, r0 + row), -FIELD_Z / 2 + (r0 + row) * CELL], (row * n + col) * 3);
        }
      }
      ring.forEach((p, i) => positions.set([positions[p * 3], positions[p * 3 + 1] - CONFIG.terrain.skirt, positions[p * 3 + 2]], (n * nz + i) * 3));
      const position = new THREE.BufferAttribute(positions, 3);
      // SMOOTH GROUND (CONFIG.terrain.smooth): each point's facing from the heights `span` points
      // either side of it in the whole grid (so tiles meet without a seam), packed a byte a part.
      // The skirt's points face as the edge point they hang from.
      const normalsFor = (k: number): THREE.BufferAttribute => {
        const attr = new THREE.BufferAttribute(new Int8Array((n * nz + ring.length) * 3), 3, true);
        const out = attr.array as Int8Array;
        for (let row = 0; row < nz; row++) {
          for (let col = 0; col < n; col++) {
            const c = c0 + col;
            const r = r0 + row;
            const cl = Math.max(0, c - k), cr = Math.min(GRID_NX - 1, c + k);
            const rl = Math.max(0, r - k), rr = Math.min(GRID_NZ - 1, r + k);
            const dx = (gridHeight(cr, r) - gridHeight(cl, r)) / ((cr - cl) * CELL);
            const dz = (gridHeight(c, rr) - gridHeight(c, rl)) / ((rr - rl) * CELL);
            const l = len3(dx, 1, dz);
            out.set([Math.round((-dx / l) * 127), Math.round((1 / l) * 127), Math.round((-dz / l) * 127)], (row * n + col) * 3);
          }
        }
        ring.forEach((p, i) => out.copyWithin((n * nz + i) * 3, p * 3, p * 3 + 3));
        return attr;
      };
      // (With the finer ground drawn near you, these tiles are only seen beyond it, on coarser
      // triangles: their facings are then taken over a wider span, `fine.span`, so each triangle's
      // light does not follow detail it is too coarse to draw. Likewise each coarser level of
      // detail gets facings taken over its own triangles' size, `smooth.levelSpan` of its step,
      // made the first time it is drawn: taken from neighbours finer than its triangles, a crease
      // lit a fan of triangles round one point, the cel look's light band showing it as jagged
      // white shapes.)
      const baseK = from ? Math.max(1, Math.round(D[from].every * SM.farSpan)) : FINE ? CONFIG.terrain.fine.span : SM.span;
      const normal = SMOOTH ? normalsFor(baseK) : null;
      // FINER GROUND (CONFIG.terrain.fine, the PC tier's): for the near tiles only, a drawing on a grid
      // of half the survey's spacing, the points between the survey's own on a smooth curve through
      // its heights (Catmull-Rom, both ways): banks, cuttings and hummocks without 2.5 m corners. The
      // wheels still run on the survey's triangles; measured, the two differ by under 1.5 cm in nine
      // places out of ten (a few cm at the sharpest crest). Made the first time the tile comes near.
      let fineGeo: THREE.BufferGeometry | null = null;
      // (A square of fine ground, Region.fine, is drawn on its own points when near, on every tier.)
      const patch = from === 0 && REGION.fine && cells === REGION.fine.tile && c0 % cells === 0 && r0 % cells === 0 ? fineHeights(c0, r0) : null;
      const fine = patch ? (): THREE.BufferGeometry => (fineGeo ??= patchTile(c0, r0, patch)) : from === 0 && FINE ? (): THREE.BufferGeometry => (fineGeo ??= fineTile(c0, r0, n, nz)) : undefined;
      const key = `${n},${nz},${from}`;
      if (!shared.has(key)) shared.set(key, D.slice(from).map((d) => triangles(n, nz, d.every)));
      const first = new THREE.BufferGeometry();
      first.setAttribute('position', position);
      first.computeBoundingSphere();
      first.computeBoundingBox();
      const sphere = first.boundingSphere!;
      const levels: THREE.BufferGeometry[] = [];
      shared.get(key)!.forEach((index, li) => {
        if (!index) return;
        const geo = levels.length ? new THREE.BufferGeometry() : first;
        geo.setAttribute('position', position);
        const k = Math.max(baseK, Math.round(D[from + li].every * (from ? SM.farSpan : SM.levelSpan)));
        if (normal && (k === baseK || !levels.length)) geo.setAttribute('normal', normal);
        else if (normal) geo.userData.normals = () => normalsFor(k);
        geo.setIndex(index);
        geo.boundingSphere = sphere;
        levels.push(geo);
      });
      // (A piece whose size suits none of these levels, at a small field's ragged edge, is drawn point for point.)
      if (!levels.length) {
        if (normal) first.setAttribute('normal', normal);
        first.setIndex(triangles(n, nz, 1));
        levels.push(first);
      }
      const mesh = new THREE.Mesh(levels[levels.length - 1], undefined);
      mesh.name = 'ground';
      return { mesh, levels, centre: sphere.center, radius: sphere.radius, fine, fineWithin: patch ? CONFIG.terrain.finePatch.within : undefined, box: first.boundingBox!.clone() };
    };
    const block = tile * CONFIG.terrain.blockTiles;
    for (let R0 = 0; R0 < GRID_NZ - 1; R0 += block) {
      for (let C0 = 0; C0 < GRID_NX - 1; C0 += block) {
        const tiles: Tile[] = [];
        for (let r0 = R0; r0 < Math.min(R0 + block, GRID_NZ - 1); r0 += tile) {
          for (let c0 = C0; c0 < Math.min(C0 + block, GRID_NX - 1); c0 += tile) tiles.push(piece(c0, r0, tile, 0));
        }
        this.blocks.push({ far: piece(C0, R0, block, FAR_FROM), tiles });
        this.tiles.push(...tiles, this.blocks[this.blocks.length - 1].far);
      }
    }

    // The apron: from each point of the field's edge straight outward, at the edge's own height.
    // HILLS BEYOND (CONFIG.air.hills, the PC tier's; plan stage PC6): instead, rings of points
    // going out from the edge, the ground rising from `start` m beyond it into low hills (a few
    // sizes of smooth noise, from this estate's own heights so each has its own), so the country
    // goes on instead of running out onto a level shelf. Drawing only: nobody walks there, and the
    // first `start` m stay at the edge's height, as the wheels would find them. Not by the sea.
    const HL = CONFIG.air.hills;
    const hills = HL.on && REGION.seaLevel === null && !(typeof location !== 'undefined' && new URLSearchParams(location.search).get('hills') === 'off');
    {
      const step = D[D.length - 1].every;
      const out = CONFIG.terrain.apron;
      const rows = hills ? HL.rows : [0, out];
      const pts: number[] = [];
      const idx: number[] = [];
      const edge: [number, number][] = [];
      for (let c = 0; c < GRID_NX - 1; c += step) edge.push([c, 0]);
      for (let r = 0; r < GRID_NZ - 1; r += step) edge.push([GRID_NX - 1, r]);
      for (let c = GRID_NX - 1; c > 0; c -= step) edge.push([c, GRID_NZ - 1]);
      for (let r = GRID_NZ - 1; r > 0; r -= step) edge.push([0, r]);
      // (Smooth noise: random heights on a square grid, blended; the grid shifted by this estate's own heights.)
      const shift = (REGION.heights[Math.floor(REGION.heights.length / 3)] * 7.31 + REGION.heights.length * 0.013) % 977;
      const rand = (i: number, j: number): number => {
        const v = Math.sin(i * 127.1 + j * 311.7 + shift) * 43758.5453;
        return v - Math.floor(v);
      };
      const noise = (x: number, z: number, size: number): number => {
        const fx = x / size + shift;
        const fz = z / size - shift;
        const i = Math.floor(fx);
        const j = Math.floor(fz);
        const u = (fx - i) * (fx - i) * (3 - 2 * (fx - i));
        const v = (fz - j) * (fz - j) * (3 - 2 * (fz - j));
        return (rand(i, j) * (1 - u) + rand(i + 1, j) * u) * (1 - v) + (rand(i, j + 1) * (1 - u) + rand(i + 1, j + 1) * u) * v;
      };
      const rise = (x: number, z: number, d: number): number => {
        if (!hills || d <= HL.start) return 0;
        const ramp = Math.min(1, (d - HL.start) / HL.grow);
        const n = noise(x, z, HL.size) * 0.6 + noise(x, z, HL.size * 0.45) * 0.28 + noise(x, z, HL.size * 0.18) * 0.12;
        return ramp * ramp * (3 - 2 * ramp) * HL.height * (0.2 + 1.1 * n * n);
      };
      const E = edge.length;
      rows.forEach((d, k) => {
        edge.forEach(([c, r], i) => {
          const x = -FIELD_X / 2 + c * CELL;
          const z = -FIELD_Z / 2 + r * CELL;
          // (Outward: along the side's own direction, and diagonally at the corners.)
          const ox = c === 0 ? -d : c === GRID_NX - 1 ? d : 0;
          const oz = r === 0 ? -d : r === GRID_NZ - 1 ? d : 0;
          pts.push(x + ox, gridHeight(c, r) + rise(x + ox, z + oz, d), z + oz);
          if (k > 0) {
            const a = (k - 1) * E;
            const b = k * E;
            const j = (i + 1) % E;
            // (Wound to face up: the first apron faced down, so from above it was never drawn and the sky showed through.)
            idx.push(a + i, a + j, b + i, a + j, b + j, b + i);
          }
        });
      });
      const geo = new THREE.BufferGeometry();
      geo.setAttribute('position', new THREE.BufferAttribute(new Float32Array(pts), 3));
      geo.setIndex(idx);
      // (Level ground facing straight up; the hills by their own shape.)
      if (hills) geo.computeVertexNormals();
      else geo.setAttribute('normal', new THREE.BufferAttribute(new Float32Array(pts.length).map((_, i) => (i % 3 === 1 ? 1 : 0)), 3));
      this.apron = new THREE.Mesh(geo, undefined);
      this.apron.name = 'ground';
      this.apron.frustumCulled = false;
    }

    // The ground map: red = softness, green = surface (0 grass, half gravel, full tarmac),
    // blue = under the plantation (each tree darkens the points round its foot), alpha = a
    // track's bare earth (where a track is soft it is churned mud; the open hill, as soft, is still green).
    const sn = REGION.softNx;
    const snz = REGION.softNz;
    const map = new Uint8Array(sn * snz * 4);
    for (let i = 0; i < sn * snz; i++) {
      map[i * 4] = REGION.softness[i];
      map[i * 4 + 1] = REGION.surface[i] === 2 ? 255 : REGION.surface[i] === 1 ? 128 : 0;
      map[i * 4 + 3] = REGION.bareSoft || REGION.surface[i] === 3 ? 255 : 0;
    }
    // CRISP GROUND (CONFIG.terrain.crisp, plan stage G1): green becomes how far it is to the edge
    // of the made surface (gravel, tarmac, a track's earth), 128 on the edge, a step for every
    // `step` m, more inside; alpha which kind of made surface is nearest (0 a track's earth, 128
    // gravel, 255 tarmac), carried out past the edge so it does not fade at it.
    // (`?crisp=off` in the address draws the ground the old way, to compare on the headset.)
    const crisp = CONFIG.terrain.crisp.on && !REGION.bareSoft && !(typeof location !== 'undefined' && new URLSearchParams(location.search).get('crisp') === 'off');
    if (crisp) {
      const made = (i: number): boolean => REGION.surface[i] !== 0;
      // Distance, in grid squares, to the nearest square of the other sort: two sweeps over the grid (a chamfer transform).
      const sweep = (inside: boolean): { d: Float32Array; from: Int32Array } => {
        const d = new Float32Array(sn * snz).fill(1e6);
        const from = new Int32Array(sn * snz).fill(-1);
        for (let i = 0; i < sn * snz; i++) {
          if (made(i) !== inside) {
            d[i] = 0;
            from[i] = i;
          }
        }
        const relax = (i: number, j: number, w: number): void => {
          if (d[j] + w < d[i]) {
            d[i] = d[j] + w;
            from[i] = from[j];
          }
        };
        for (let r = 0; r < snz; r++) {
          for (let c = 0; c < sn; c++) {
            const i = r * sn + c;
            if (c > 0) relax(i, i - 1, 1);
            if (r > 0) relax(i, i - sn, 1);
            if (c > 0 && r > 0) relax(i, i - sn - 1, 1.4142);
            if (c < sn - 1 && r > 0) relax(i, i - sn + 1, 1.4142);
          }
        }
        for (let r = snz - 1; r >= 0; r--) {
          for (let c = sn - 1; c >= 0; c--) {
            const i = r * sn + c;
            if (c < sn - 1) relax(i, i + 1, 1);
            if (r < snz - 1) relax(i, i + sn, 1);
            if (c < sn - 1 && r < snz - 1) relax(i, i + sn + 1, 1.4142);
            if (c > 0 && r < snz - 1) relax(i, i + sn - 1, 1.4142);
          }
        }
        return { d, from };
      };
      const toGrass = sweep(true);
      const toMade = sweep(false);
      const kind = (i: number): number => (REGION.surface[i] === 2 ? 255 : REGION.surface[i] === 1 ? 128 : 0);
      const perCell = REGION.softCell / CONFIG.terrain.crisp.step;
      for (let i = 0; i < sn * snz; i++) {
        // (The edge runs half a square out from the last made square's middle.)
        const sd = made(i) ? toGrass.d[i] - 0.5 : -(toMade.d[i] - 0.5);
        map[i * 4 + 1] = Math.max(0, Math.min(255, Math.round(128 + sd * perCell)));
        const near = made(i) ? i : toMade.from[i];
        map[i * 4 + 3] = near >= 0 ? kind(near) : 128;
      }
    }
    const reach = Math.max(1, Math.round(7 / REGION.softCell));
    for (const [x, z] of REGION.trees) {
      const c0 = Math.round((x + FIELD_X / 2) / REGION.softCell);
      const r0 = Math.round((z + FIELD_Z / 2) / REGION.softCell);
      for (let r = Math.max(0, r0 - reach); r <= Math.min(snz - 1, r0 + reach); r++) {
        for (let c = Math.max(0, c0 - reach); c <= Math.min(sn - 1, c0 + reach); c++) {
          const shade = 255 * Math.max(0, 1 - len2(c - c0, r - r0) / (reach + 0.5));
          const i = (r * sn + c) * 4 + 2;
          map[i] = Math.min(255, map[i] + shade);
        }
      }
    }
    const groundMap = new THREE.DataTexture(map, sn, snz, THREE.RGBAFormat, THREE.UnsignedByteType);
    groundMap.magFilter = THREE.LinearFilter;
    groundMap.minFilter = THREE.LinearFilter;
    groundMap.needsUpdate = true;

    const ways = wayTexture();
    this.uniforms = { rutMap: { value: ruts.texture }, rutCentre: { value: ruts.centre }, groundMap: { value: groundMap }, detailMap: { value: detailTexture() }, wayMap: { value: ways }, groundTime: { value: 0 }, coverMap: { value: coverTexture() }, groundWet: { value: new THREE.Vector2(CONFIG.weather.ground.normal, CONFIG.weather.ground.normal) } };
    const SD = CONFIG.terrain.surfaceDetail;
    const TL = CONFIG.terrain.trackLines;
    const K = CONFIG.terrain.crisp;
    const CT = { ...CONFIG.terrain.contact, on: CONFIG.terrain.contact.on && !(typeof location !== 'undefined' && new URLSearchParams(location.search).get('contact') === 'off') };
    // (Stage G2: flat marks underfoot, in the cel look. Stage G3: snow's own ground, where the country is snow.)
    const MK = CONFIG.terrain.marks;
    // (`?marks=off` in the address leaves both out, to compare on the headset.)
    const more = !(typeof location !== 'undefined' && new URLSearchParams(location.search).get('marks') === 'off');
    const marks = crisp && CEL && MK.on && SD.on && more;
    // (RELIEF: the ground's shape painted on it. `?relief=off` leaves it out, to compare.)
    const RL = CONFIG.terrain.relief;
    const relief = RL.on && !(typeof location !== 'undefined' && new URLSearchParams(location.search).get('relief') === 'off');
    // Its picture: the survey's own slope at every point of its grid (rise over run east in red,
    // south in green; 0.5 is level, the whole range `RL.steepest` either way), and in blue how
    // fast that slope closes in (a hollow) or opens out (a crest). The shading is
    // worked out from this and not from the facing of whatever piece of ground is being drawn:
    // the fine patch round the eye and each level of detail have facings of their own, and the
    // shading changed where one met another (the owner: "quite a strong pop-in" just ahead of the truck).
    let reliefMap: THREE.DataTexture | null = null;
    if (relief) {
      const data = new Uint8Array(GRID_NX * GRID_NZ * 4);
      const pack = (v: number, most: number): number => Math.max(0, Math.min(255, Math.round(127.5 + (v / most) * 127.5)));
      const east = (c: number, r: number): number => (gridHeight(c + 1, r) - gridHeight(c - 1, r)) / (2 * CELL);
      const south = (c: number, r: number): number => (gridHeight(c, r + 1) - gridHeight(c, r - 1)) / (2 * CELL);
      for (let r = 0; r < GRID_NZ; r++) {
        for (let c = 0; c < GRID_NX; c++) {
          const i = (r * GRID_NX + c) * 4;
          data[i] = pack(east(c, r), RL.steepest);
          data[i + 1] = pack(south(c, r), RL.steepest);
          // (Blue: how fast the slope closes in, per metre: below the middle a hollow, above it a crest. A fifth of the slope's range.)
          data[i + 2] = pack(-((east(c + 1, r) - east(c - 1, r)) + (south(c, r + 1) - south(c, r - 1))) / (2 * CELL), RL.steepest / 5);
          data[i + 3] = 255;
        }
      }
      reliefMap = new THREE.DataTexture(data, GRID_NX, GRID_NZ, THREE.RGBAFormat, THREE.UnsignedByteType);
      reliefMap.magFilter = THREE.LinearFilter;
      reliefMap.minFilter = THREE.LinearFilter;
      reliefMap.needsUpdate = true;
    }
    const SN = CONFIG.terrain.snow;
    const snow = crisp && CEL && SN.on && SD.on && more;
    const col = (hex: number): string => {
      const c = new THREE.Color(hex);
      return `vec3(${c.r.toFixed(4)}, ${c.g.toFixed(4)}, ${c.b.toFixed(4)})`;
    };
    // (The close detail is left off in the cel-shaded trial, whose ground is flat colour.)
    const detail = SD.on && !CEL;
    const windTo = ((SD.wind.from + 180) * Math.PI) / 180;
    const f = (v: number): string => v.toFixed(5);
    const C = CONFIG.terrain.colours;
    // ROCK BEDS (CONFIG.terrain.smooth.strata): the rock in beds, a darker band every `height` m
    // up the face, tilted and wavering with the patches' picture so they are not drawn with a
    // ruler; in the cel look with clean edges. (Multiplies the rock's colour where STRATA is put below; faded out far off, where the beds
    // would be finer than a pixel and shimmer.)
    const ST = SM.strata;
    const STRATA = SMOOTH && ST.dark > 0
      ? ` * (1.0 - ${f(CEL ? ST.dark : ST.dark * 0.6)} * (1.0 - smoothstep(${f(ST.fadeTo * 0.5)}, ${f(ST.fadeTo)}, away)) * ${CEL ? 'step(0.62, ' : 'smoothstep(0.45, 0.8, '}fract((vGroundAt.y + vGroundXZ.x * ${f(ST.tilt)} + (patches.b - 0.5) * ${f(ST.height * 0.8)} + (patches.a - 0.5) * ${f(ST.height * 0.6)}) / ${f(ST.height)})))`
      : '';
    // ROCK FACES (CONFIG.terrain.rockFaces, the PC tier's; plan stage PC5): crags and cracks on
    // bare rock, from the detail picture read from all three sides and blended by which way the
    // face looks (so a cliff is not smeared from above): lighter and darker facets, and thin dark
    // cracks along where the picture crosses its middle (fading out by `crackTo` m); in the cel
    // look in flat tones with clean edges. `CRAG` works it out once the rock is known; it
    // multiplies the rock's colour where it is put below.
    const RF = CONFIG.terrain.rockFaces;
    const ROCKFACES = RF.on && !(typeof location !== 'undefined' && new URLSearchParams(location.search).get('rock') === 'off');
    const CRAG = ROCKFACES
      ? `
  float crag = 1.0;
  if (rock > 0.01) {
    vec3 an = abs(across);
    an /= max(an.x + an.y + an.z, 1e-5);
    float rn = texture2D(detailMap, vGroundAt.zy / ${f(RF.scale)}).a * an.x + texture2D(detailMap, vGroundAt.xy / ${f(RF.scale)} + vec2(0.37, 0.11)).a * an.z + texture2D(detailMap, vGroundAt.xz / ${f(RF.scale)} + vec2(0.71, 0.53)).a * an.y;
    float rf = texture2D(detailMap, vGroundAt.zy / ${f(RF.fine)}).b * an.x + texture2D(detailMap, vGroundAt.xy / ${f(RF.fine)} + vec2(0.19, 0.83)).b * an.z + texture2D(detailMap, vGroundAt.xz / ${f(RF.fine)} + vec2(0.61, 0.29)).b * an.y;
    float near = 1.0 - smoothstep(${f(RF.crackTo * 0.5)}, ${f(RF.crackTo)}, away);
    // (The finer reading fades out with distance, where it would be finer than a pixel and speckle.)
    float cr = rn * 0.72 + mix(0.5, rf, near * (1.0 - smoothstep(0.03, 0.08, fwidth(rf)))) * 0.28;
    float crW = fwidth(cr) + 0.004;
${CEL ? `    crag = 1.0 + ${f(RF.light)} * smoothstep(0.6 - crW, 0.6 + crW, cr) - ${f(RF.dark)} * (1.0 - smoothstep(0.38 - crW, 0.38 + crW, cr));` : `    crag = 1.0 + ${f(RF.light)} * smoothstep(0.5, 0.72, cr) - ${f(RF.dark)} * (1.0 - smoothstep(0.28, 0.5, cr));`}
    crag *= 1.0 - ${f(RF.crack)} * near * (1.0 - smoothstep(crW * 0.7, crW * 1.8 + 0.004, abs(cr - 0.5)));
  }`
      : '';
    const R = CONFIG.ruts;
    // (The shade a torn-turf depth makes in the rut picture, view/ruts.ts, and the soil's colour.)
    const tornFrom = (markShade(R.torn[0]) + 0.02).toFixed(3);
    const tornTo = markShade(R.torn[1]).toFixed(3);
    const ec = new THREE.Color(R.earth);
    const earthRgb = `vec3(${ec.r.toFixed(3)}, ${ec.g.toFixed(3)}, ${ec.b.toFixed(3)})`;
    // Two materials from the one shader: the surveyed ground's, whose points under the ground
    // patch are dropped out of its way (`patchBox`: the patch's middle and half-width), and
    // the patch's own (`drop` 0), which stays where it is put.
    const patchBox = { value: new THREE.Vector3() };
    const make = (drop: number, flat: boolean): THREE.MeshLambertMaterial => {
    const mat = new THREE.MeshLambertMaterial({ color: 0xffffff, flatShading: flat && !SMOOTH });
    mat.onBeforeCompile = (shader) => {
      Object.assign(shader.uniforms, this.uniforms, {
        patchBox,
        patchDrop: { value: drop },
        softColour: { value: new THREE.Color(C.soft) },
        bogColour: { value: new THREE.Color(C.bog) },
        gravelColour: { value: new THREE.Color(C.gravel) },
        reliefMap: { value: reliefMap },
        concreteColour: { value: new THREE.Color(C.concrete) },
        grassColour: { value: new THREE.Color(C.grass) },
        dryColour: { value: new THREE.Color(C.grassDry) },
        moorColour: { value: new THREE.Color(C.moor) },
        litterColour: { value: new THREE.Color(C.forestFloor) },
        forestColour: { value: new THREE.Color(C.forestFar) },
        puddleColour: { value: new THREE.Color(C.puddle) },
        rockColour: { value: new THREE.Color(C.rock) },
        heatherColour: { value: new THREE.Color(C.heather) },
        brackenColour: { value: new THREE.Color(C.bracken) },
      });
      shader.vertexShader = shader.vertexShader
        .replace('#include <common>', '#include <common>\nvarying vec2 vGroundXZ;\nvarying vec3 vGroundAt;\nvarying vec3 vGroundN;\nuniform vec3 patchBox;\nuniform float patchDrop;')
        .replace(
          '#include <begin_vertex>',
          `#include <begin_vertex>
vGroundXZ = position.xz;
vGroundAt = position;
vGroundN = normal;
// (Only the points strictly inside: those on the patch's rim stay, so the ground still meets it there.)
if (patchDrop > 0.0 && patchBox.z > 0.0 && abs(position.x - patchBox.x) < patchBox.z - 0.05 && abs(position.z - patchBox.y) < patchBox.z - 0.05) transformed.y -= patchDrop;`,
        );
      shader.fragmentShader = shader.fragmentShader
        .replace(
          '#include <common>',
          `#include <common>
varying vec2 vGroundXZ;
varying vec3 vGroundAt;
varying vec3 vGroundN;
uniform vec3 rockColour;
uniform sampler2D groundMap;
uniform sampler2D rutMap;
uniform vec2 rutCentre;
uniform vec3 softColour;
uniform vec3 bogColour;
uniform vec3 gravelColour;
uniform vec3 concreteColour;
uniform vec3 grassColour;
uniform vec3 dryColour;
uniform vec3 moorColour;
uniform vec3 litterColour;
uniform vec3 forestColour;
uniform vec3 puddleColour;
uniform vec3 heatherColour;
uniform vec3 brackenColour;
uniform sampler2D detailMap;
uniform float groundTime;
uniform sampler2D coverMap;
uniform vec2 groundWet;
${ways ? 'uniform sampler2D wayMap;' : ''}
${relief ? 'uniform sampler2D reliefMap;' : ''}
// The tufts' and stones' height (m) here, for the light on them (normal_fragment_maps, below).
float groundBump = 0.0;
// A cheap speckle, so gravel and mud aren't flat tints.
float speckle(vec2 p) { return ${CEL ? '0.5' : 'fract(sin(dot(floor(p), vec2(127.1, 311.7))) * 43758.5453)'}; }`,
        )
        .replace(
          '#include <normal_fragment_maps>',
          detail && SD.bump > 0
            ? `#include <normal_fragment_maps>
{
  // The tufts and stones catch the light as if they stood up from the ground: the surface's
  // facing tipped by how fast their height changes across the screen (three.js's own way of
  // doing a bump map, with the height worked out above instead of read from a picture).
  float fade = ${f(SD.bump)} * (1.0 - smoothstep(${f(SD.bumpTo * 0.5)}, ${f(SD.bumpTo)}, length(vViewPosition)));
  if (fade > 0.001) {
    vec3 sx = dFdx(-vViewPosition);
    vec3 sy = dFdy(-vViewPosition);
    vec2 dh = vec2(dFdx(groundBump), dFdy(groundBump)) * fade;
    vec3 r1 = cross(sy, normal);
    vec3 r2 = cross(normal, sx);
    float det = dot(sx, r1);
    normal = normalize(abs(det) * normal - sign(det) * (dh.x * r1 + dh.y * r2));
  }
}`
            : '#include <normal_fragment_maps>',
        )
        .replace(
          '#include <color_fragment>',
          `#include <color_fragment>
{
  // The field's own map: softness and surface.
  vec4 g = texture2D(groundMap, (vGroundXZ + vec2(${(FIELD_X / 2).toFixed(2)}, ${(FIELD_Z / 2).toFixed(2)})) / vec2(${(FIELD_X + REGION.softCell).toFixed(2)}, ${(FIELD_Z + REGION.softCell).toFixed(2)}) + vec2(${(0.5 / sn).toFixed(6)}, ${(0.5 / snz).toFixed(6)}));
  // (Beyond the estate's edge, on the ground carried out past it, the map's last row would be
  // smeared outward for kilometres: a track or trail meeting the edge drawn on out across the hills.
  // There the ground is plain hill, faded in over its first 30 m.)
  float inEstate = 1.0 - smoothstep(0.0, 30.0, max(abs(vGroundXZ.x) - ${(FIELD_X / 2).toFixed(2)}, abs(vGroundXZ.y) - ${(FIELD_Z / 2).toFixed(2)}));
  g = mix(vec4(0.3, 0.0, 0.0, 0.0), g, inEstate);
  float away = length(vViewPosition);
  // WET GROUND (run 3, W1; sim/weather.ts wetSoftness, the same rule as the wheels'): the
  // wetness here from open ground's and the forest floor's by the tree cover, then the
  // softness as the weather has left it.
  float wetHere = mix(groundWet.x, groundWet.y, texture2D(coverMap, (vGroundXZ + vec2(${(FIELD_X / 2).toFixed(2)}, ${(FIELD_Z / 2).toFixed(2)})) / vec2(${(coverMap().nx * coverMap().cell).toFixed(2)}, ${(coverMap().nz * coverMap().cell).toFixed(2)})).r);
  float wetE = wetHere - ${f(CONFIG.weather.ground.normal)};
  g.r = wetE >= 0.0 ? g.r + (1.0 - g.r) * ${f(CONFIG.weather.soften.rise / (1 - CONFIG.weather.ground.normal))} * wetE * ${f(1 - CONFIG.weather.soften.softFirst)} + (1.0 - g.r) * ${f(CONFIG.weather.soften.rise / (1 - CONFIG.weather.ground.normal))} * wetE * ${f(CONFIG.weather.soften.softFirst)} * g.r : g.r * max(0.0, 1.0 + ${f(CONFIG.weather.soften.firm)} * wetE);
  float soaked = max(0.0, wetE) / ${f(1 - CONFIG.weather.ground.normal)};
  float parched = max(0.0, -wetE) / ${f(CONFIG.weather.ground.normal)};
${crisp ? `  // CRISP GROUND (plan stage G1): the made surface's edge from its distance (green), a clean
  // line a pixel wide at any range, wobbled so it is not ruler-straight; which kind it is from alpha.
  float edgeAt = (g.g * 255.0 - 128.0) * ${f(K.step)} + ${f(K.wobble)} * (sin(vGroundXZ.x * 2.9 + vGroundXZ.y * 1.7) * 0.6 + sin(vGroundXZ.y * 5.3 - vGroundXZ.x * 2.1) * 0.4);
  float edgeSoft = fwidth(edgeAt) + 0.012;
  float made = smoothstep(-edgeSoft, edgeSoft, edgeAt);
  float earthWay = made * (1.0 - smoothstep(0.2, 0.3, g.a));
  float hardness = made - earthWay;
  float tarmac = smoothstep(0.55, 0.95, g.a);` : `  float hardness = smoothstep(0.2, 0.45, g.g);
  float earthWay = g.a;
  float tarmac = smoothstep(0.55, 0.95, g.g);`}
  // The hill's own colour: grass, mottled in patches a few metres across and in big drifts of
  // rough moor grass; the softer it is the more of the rushes' brown-green.
  float m = 0.5 + 0.5 * sin(vGroundXZ.x * 0.31 + vGroundXZ.y * 0.17) * cos(vGroundXZ.y * 0.23 - vGroundXZ.x * 0.11);
  float drift = 0.5 + 0.5 * sin(vGroundXZ.x * 0.021 + 1.3) * cos(vGroundXZ.y * 0.017 - vGroundXZ.x * 0.008);
  float moor = clamp(drift * 0.7 + (g.r - 0.45) * 2.0, 0.0, 1.0);
${crisp && CEL ? `  // (Cel-shaded and crisp: the moor grass in three flat tones with clean borders.)
  float moorSoft = fwidth(moor) + 0.01;
  moor = 0.5 * smoothstep(0.33 - moorSoft, 0.33 + moorSoft, moor) + 0.5 * smoothstep(0.66 - moorSoft, 0.66 + moorSoft, moor);` : ''}
  vec3 hill = mix(mix(grassColour, dryColour, m * 0.6), moorColour, moor);
  hill *= 0.94 + 0.06 * sin(vGroundXZ.x * 1.3) * sin(vGroundXZ.y * 1.7);
  // Its slope (steepness: 0 level, 1 a wall): ${SMOOTH ? "from the ground's smooth facing here (CONFIG.terrain.smooth), so it runs evenly across the triangles" : "from the triangle's own tilt"}.
  vec3 across = ${SMOOTH ? 'normalize(vGroundN)' : 'cross(dFdx(vGroundAt), dFdy(vGroundAt))'};
  float steep = 1.0 - abs(across.y) / max(length(across), 1e-6);
${detail ? `  // CLOSE DETAIL (view/groundDetail.ts): tufts a few centimetres to a third of a metre across,
  // and patches tens of metres across: heather on the drier ground, bracken on the slopes.
  vec4 tufts = texture2D(detailMap, vGroundXZ / ${f(SD.tuft)});
  // (The patches read turned a little, so the picture's square grid never lines up with the map's.)
  vec4 patches = texture2D(detailMap, mat2(0.8, 0.6, -0.6, 0.8) * vGroundXZ / ${f(SD.patch)} + vec2(0.37, 0.61));
  float dry = 1.0 - smoothstep(0.3, 0.5, g.r);
  // (Their edges broken up by the tufts' own patchiness, so no two patches have the same outline.)
  float heather = smoothstep(${f(1 - SD.heather)}, ${f(1.35 - SD.heather)}, patches.b * 0.5 + drift * 0.4 + tufts.b * 0.1) * dry * (1.0 - g.b);
  float bracken = smoothstep(${f(1 - SD.bracken)}, ${f(1.35 - SD.bracken)}, patches.a * 0.6 + (1.0 - drift) * 0.3 + tufts.a * 0.1) * smoothstep(0.015, 0.06, steep) * (1.0 - smoothstep(0.2, 0.3, steep)) * (1.0 - g.b);
  hill = mix(hill, heatherColour * (0.85 + 0.3 * tufts.r), heather * 0.6);
  hill = mix(hill, brackenColour * (0.85 + 0.3 * tufts.r), bracken * 0.6);
  hill *= 1.0 - ${f(SD.tuftDepth)} + ${f(2 * SD.tuftDepth)} * tufts.r;
  groundBump = (tufts.r - 0.5) * 0.035;
  // The wind: lighter bands of sheen going over the grass in gusts.
  float gust = sin((dot(vGroundXZ, vec2(${f(Math.sin(windTo))}, ${f(-Math.cos(windTo))})) - groundTime * ${f(SD.wind.speed)}) * ${f((2 * Math.PI) / SD.wind.across)} + patches.b * 3.0);
  hill *= 1.0 + ${f(SD.wind.sheen)} * pow(max(0.0, gust), 3.0) * (1.0 - heather) * (1.0 - g.b);` : SD.on ? `  // (Cel-shaded: the heather and bracken as flat patches with crisp edges; no tufts, no wind.)
${marks || snow ? `  // MARKS UNDERFOOT (stage G2): the tufts read once and cut into flat dabs, a darker fleck and a
  // paler one, with clean edges; they fade out with distance (and the picture's own smaller
  // copies average them away, so nothing shimmers).
  vec4 dm = texture2D(detailMap, vGroundXZ / ${f(SD.tuft)});
  float nearBy = 1.0 - smoothstep(${f(MK.fadeFrom)}, ${f(MK.fadeTo)}, away);
  float dabSoft = fwidth(dm.r) * 1.5 + 0.02;
  float fleck = smoothstep(${f(MK.fleck)} - dabSoft, ${f(MK.fleck)} + dabSoft, dm.r) * nearBy;
  float pale = (1.0 - smoothstep(${f(MK.pale)} - dabSoft, ${f(MK.pale)} + dabSoft, dm.r)) * nearBy;
  vec4 tufts = vec4(0.5 + 0.5 * fleck - 0.5 * pale, dm.g, 0.5, 0.5);` : '  vec4 tufts = vec4(0.5);\n  float fleck = 0.0; float pale = 0.0; float nearBy = 0.0;'}
  vec4 patches = texture2D(detailMap, mat2(0.8, 0.6, -0.6, 0.8) * vGroundXZ / ${f(SD.patch)} + vec2(0.37, 0.61));
  float dry = 1.0 - step(0.42, g.r);
  float heather = step(${f(1.17 - SD.heather)}, patches.b * 0.5 + drift * 0.4 + 0.05) * dry * (1.0 - step(0.3, g.b));
  float bracken = step(${f(1.17 - SD.bracken)}, patches.a * 0.6 + (1.0 - drift) * 0.3 + 0.05) * step(0.03, steep) * (1.0 - step(0.25, steep)) * (1.0 - step(0.3, g.b));
  hill = mix(hill, mix(hill, heatherColour, 0.7), heather);
  hill = mix(hill, mix(hill, brackenColour, 0.7), bracken);` : '  vec4 tufts = vec4(0.5); vec4 patches = vec4(0.5);'}
  // Under the trees: needle litter near you; far off, the dark of the plantation itself.
${crisp ? `  // (Crisp: the shade under the trees in two flat tones with clean, slightly ragged edges, not a smear.)
  float shadeAt = g.b + 0.06 * sin(vGroundXZ.x * 3.7 + vGroundXZ.y * 2.3) * sin(vGroundXZ.y * 4.1 - vGroundXZ.x * 1.3);
  float shadeSoft = fwidth(shadeAt) + 0.01;
  float shade = 0.6 * smoothstep(${f(K.shade)} - shadeSoft, ${f(K.shade)} + shadeSoft, shadeAt) + 0.4 * smoothstep(${f(K.shadeDeep)} - shadeSoft, ${f(K.shadeDeep)} + shadeSoft, shadeAt);
  hill = mix(hill, litterColour, shade * 0.75);
${CT.on ? `  // (Stage G6: darker at a tree's foot, where its shade is deepest, so it sits on the ground.)
  hill *= 1.0 - ${f(CT.footDark)} * smoothstep(${f(CT.foot)} - shadeSoft, ${f(CT.foot)} + shadeSoft, shadeAt);` : ''}` : '  hill = mix(hill, litterColour, g.b * 0.75);'}
  hill = mix(hill, forestColour, ${crisp ? 'shade' : 'g.b'} * smoothstep(${(CONFIG.terrain.treeRange * 0.55).toFixed(1)}, ${(CONFIG.terrain.treeRange * 0.95).toFixed(1)}, away));
  // Bare rock where the ground is steep${SMOOTH ? `: its edge pushed up and down the slope by the patches' picture (CONFIG.terrain.smooth.wobble), so it is ragged${CEL ? ', and in the cel look one clean line between snow or grass and rock' : ''}` : ''}.
${SMOOTH ? `  float rockAt = steep + ${f(SM.wobble)} * ((patches.a - 0.5) * 1.4 + (tufts.g - 0.5) * 0.6);
${CEL ? `  float rockSoft = fwidth(rockAt) + 0.01;
  float rock = smoothstep(${f((C.rockFrom + C.rockFull) / 2)} - rockSoft, ${f((C.rockFrom + C.rockFull) / 2)} + rockSoft, rockAt);` : `  float rock = smoothstep(${C.rockFrom.toFixed(3)}, ${C.rockFull.toFixed(3)}, rockAt);`}` : `  float rock = smoothstep(${C.rockFrom.toFixed(3)}, ${C.rockFull.toFixed(3)}, steep);`}${CRAG}
${detail ? `  // Rock and gravel: stones, read at their own size.
  vec4 pebbles = texture2D(detailMap, vGroundXZ / ${f(SD.stones)} + vec2(0.13, 0.71));
  hill = mix(hill, rockColour * (0.72 + 0.5 * pebbles.g) * (0.88 + 0.24 * patches.b)${STRATA}${ROCKFACES ? ' * crag' : ''}, rock);
  groundBump = mix(groundBump, (pebbles.g - 0.4) * 0.06, max(rock, hardness));` : `${marks && !snow ? `  // (Flat dabs over the grass and the litter under the trees.)
  hill *= 1.0 - ${f(MK.dark)} * fleck + ${f(MK.light)} * pale;` : ''}
${snow ? `  // SNOW (stage G3). Big drifts in a second flat tone; wind ripples lying across the wind, broken
  // up by the tufts' picture; the slopes facing away from the wind in the blue-grey of snow out
  // of the light; and dead grass tips through the thin snow under the trees and on steep ground.
  vec3 snowShade = ${col(SN.shade)};
  float open = 1.0 - shade;
  float driftAt = patches.b * 0.6 + patches.a * 0.4;
  float driftSoft = fwidth(driftAt) + 0.01;
  hill = mix(hill, snowShade, ${f(SN.drift)} * smoothstep(0.5 - driftSoft, 0.5 + driftSoft, driftAt) * open);
  float ripAt = sin(dot(vGroundXZ, vec2(${f(Math.sin(windTo))}, ${f(-Math.cos(windTo))})) * ${f((2 * Math.PI) / SN.ripple)} + (dm.b - 0.5) * 5.0 + patches.a * 9.0) * 0.5 + 0.5 + (dm.r - 0.5) * 0.5;
  float ripSoft = fwidth(ripAt) + 0.03;
  hill = mix(hill, snowShade, ${f(SN.rippleTone)} * smoothstep(0.62 - ripSoft, 0.62 + ripSoft, ripAt) * nearBy * open * (1.0 - smoothstep(0.08, 0.2, steep)));
  vec3 lie = normalize(across * sign(across.y + 1e-6));
  float leeAt = dot(lie.xz, vec2(${f(Math.sin(windTo))}, ${f(-Math.cos(windTo))}));
  // (Its edge wobbled by the patches' picture, so it is a ragged line, not one that follows the ground's triangles.)
  hill = mix(hill, snowShade, ${f(SN.lee)} * smoothstep(0.05, 0.09, leeAt));
  float thin = max(shade, smoothstep(0.1, 0.2, steep));
  hill = mix(hill, ${col(SN.tips)}, fleck * thin * ${f(SN.tipsOn)});` : ''}
  hill = mix(hill, rockColour * (0.9 + 0.2 * speckle(vGroundXZ * 2.0))${STRATA}${ROCKFACES ? ' * crag' : ''}, rock);
  vec4 pebbles = vec4(${marks || snow ? `0.5 + 0.5 * (smoothstep(0.6 - dabSoft, 0.6 + dabSoft, dm.g) - (1.0 - smoothstep(0.34 - dabSoft, 0.34 + dabSoft, dm.g))) * nearBy` : 'speckle(vGroundXZ * 9.0)'});`}
  diffuseColor.rgb = hill;
  float grain = ${detail || marks || snow ? 'pebbles.g' : 'speckle(vGroundXZ * 9.0)'};
  vec3 hard = mix(gravelColour, concreteColour, tarmac) * (${detail ? '0.88 + 0.24 * grain' : marks || snow ? `${f(1 - MK.pebble / 2)} + ${f(MK.pebble)} * grain` : '0.94 + 0.12 * grain'});
${snow ? `  // (Snow over the made ground: its gravel shows only in ragged patches, and in the wheel marks below.)
  float coverAt = patches.b * 0.45 + dm.b * 0.35 + dm.r * 0.2;
  float coverSoft = fwidth(coverAt) + 0.012;
  float bare = smoothstep(${f(SN.cover)} * 0.72 - coverSoft, ${f(SN.cover)} * 0.72 + coverSoft, coverAt);
  diffuseColor.rgb = mix(diffuseColor.rgb, hard, hardness * bare);` : '  diffuseColor.rgb = mix(diffuseColor.rgb, hard, hardness);'}
  vec3 mud = mix(softColour, bogColour, smoothstep(0.5, 0.95, g.r)) * (${detail ? '0.84 + 0.32 * tufts.r' : '0.92 + 0.16 * grain'});
  float muddy = mix(smoothstep(${C.hillMudFrom.toFixed(2)}, ${C.hillMudFull.toFixed(2)}, g.r), smoothstep(${C.mudFrom.toFixed(2)}, ${C.mudFull.toFixed(2)}, g.r), earthWay) * (1.0 - hardness);
${crisp && CEL ? `  // (Cel-shaded and crisp: wet ground in three flat tones.)
  float mudSoft = fwidth(muddy) + 0.01;
  muddy = 0.5 * smoothstep(0.3 - mudSoft, 0.3 + mudSoft, muddy) + 0.5 * smoothstep(0.7 - mudSoft, 0.7 + mudSoft, muddy);` : ''}
  diffuseColor.rgb = mix(diffuseColor.rgb, mud, muddy);
  // (Soaked ground is darker; bone-dry grass paler.)
  diffuseColor.rgb *= 1.0 - ${f(CONFIG.weather.view.wetDark)} * soaked;
  diffuseColor.rgb = mix(diffuseColor.rgb, dryColour, ${f(CONFIG.weather.view.dryPale)} * parched * (1.0 - muddy) * (1.0 - hardness));
${ways ? `  // WHEEL MARKS (view/groundDetail.ts): along a side trail two marks of bare earth with grass
  // between them and worn grass either side; along a built track two smoother, darker lines in
  // its gravel or earth, and grass on the crown between them. Drawn near you only.
  if (away < ${f(TL.fadeTo)}) {
    vec4 w = texture2D(wayMap, (vGroundXZ + vec2(${(FIELD_X / 2).toFixed(2)}, ${(FIELD_Z / 2).toFixed(2)})) / vec2(${(FIELD_X + REGION.cell).toFixed(2)}, ${(FIELD_Z + REGION.cell).toFixed(2)}) + vec2(${(0.5 / REGION.nx).toFixed(6)}, ${(0.5 / REGION.nz).toFixed(6)}));
    float side = (w.r * 255.0 - 128.0) * ${f(TL.step)};
    float sharp = fwidth(side) + 0.02;
    float d = abs(side);
    float marks = 1.0 - smoothstep(${f(TL.mark / 2)} - sharp, ${f(TL.mark / 2)} + sharp, abs(d - ${f(TL.gauge / 2)}) + (tufts.g - 0.45) * 0.12);
    float near = 1.0 - smoothstep(${f(TL.fadeTo * 0.6)}, ${f(TL.fadeTo)}, away);
    // (Far off, where a pixel is wider than a wheel mark, the marks and the grass between them
    // are drawn as what they look like together: a worn strip.)
    float far = smoothstep(0.06, 0.25, sharp);
    float trail = smoothstep(0.8, 0.95, w.g) * near * inEstate;
    float track = smoothstep(0.35, 0.45, w.g) * (1.0 - smoothstep(0.55, 0.7, w.g)) * near * inEstate;
    // (A trail's marks are earth, muddier the softer the ground; between them the grass grows longer and greener.)
    vec3 earth = mix(softColour * 1.12, bogColour, smoothstep(0.45, 0.9, g.r)) * (0.85 + 0.3 * tufts.r);
${snow ? `    // (In snow a wheel mark is packed snow, darker and bluer, with what is under it showing a little; and the snow thrown up beside it a brighter line.)
    earth = mix(${col(SN.packed)}, mix(earth, gravelColour, hardness), 0.3);
    float ridge = (1.0 - smoothstep(0.0, 0.06, abs(abs(d - ${f(TL.gauge / 2)}) - ${f(TL.mark / 2 + 0.07)}))) * (1.0 - far);` : ''}
    float crown = 1.0 - smoothstep(0.25, 0.45, d);
    float worn = (1.0 - smoothstep(${f(TL.fringe - 0.6)}, ${f(TL.fringe)}, d)) * (1.0 - marks);
    vec3 here = diffuseColor.rgb;
    here = mix(here, dryColour * (0.9 + 0.2 * tufts.r), worn * 0.35 * (1.0 - muddy));
    here = mix(here, grassColour * (0.95 + 0.25 * tufts.r), crown * 0.5 * (1.0 - muddy));
    here = mix(here, earth, marks * 0.85);
    here = mix(here, mix(diffuseColor.rgb, mix(earth, dryColour, 0.45), (1.0 - smoothstep(${f(TL.gauge / 2 + 0.2)}, ${f(TL.gauge / 2 + 0.7)}, d)) * 0.75), far);
${snow ? `    here += ${f(SN.ridge)} * ridge;` : ''}
    diffuseColor.rgb = mix(diffuseColor.rgb, here, trail * (1.0 - rock * 0.6));
    // (A track: its wheel lines darker and smoother, and a strip of grass on the crown where it is gravel or firm earth.)
    vec3 trackHere = ${snow ? `mix(diffuseColor.rgb, earth, marks * 0.9 * (1.0 - far)) + ${f(SN.ridge)} * ridge;
    trackHere = mix(trackHere, mix(diffuseColor.rgb, earth, 0.45), (1.0 - smoothstep(${f(TL.gauge / 2 + 0.2)}, ${f(TL.gauge / 2 + 0.7)}, d)) * far)` : 'diffuseColor.rgb * (1.0 - 0.22 * marks * (1.0 - far))'};
    trackHere = mix(trackHere, mix(grassColour, moorColour, 0.4) * (0.85 + 0.3 * tufts.r), crown * 0.55 * (1.0 - muddy) * (1.0 - tarmac * hardness));
    diffuseColor.rgb = mix(diffuseColor.rgb, trackHere, track);
    groundBump *= 1.0 - (marks * 0.7) * max(trail, track);
  }` : ''}
${relief ? `  // RELIEF (CONFIG.terrain.relief; the owner, 25 Nov 2026: a bumpy gravel road is one flat
  // colour, so its bumps cannot be seen, least of all in the headset, where depth needs
  // something to see). The ground's own shape painted onto it, from the facing it already
  // has (read from one small picture of the survey's slope, the same for every piece of ground drawn):
  //   facing   ground that rises away from you is lighter and ground that falls away darker,
  //            as if lit from behind your head: a hole's far wall is light and its near wall dark;
  //   hollow   where the facing closes in (a hollow) it is darker, where it opens out (a
  //            crest, a hump) lighter, whichever way you look at it.
  // Full on the made ground (gravel, tarmac, a track's earth), a share of it on the hill; near you only.
  float reliefOn = mix(${f(RL.hill)}, 1.0, max(hardness, earthWay)) * (1.0 - smoothstep(${f(RL.fadeFrom)}, ${f(RL.fadeTo)}, away));
  if (reliefOn > 0.004) {
    // (The survey's slope here, from its picture: the same whatever piece of ground is drawn.)
    vec4 shape = texture2D(reliefMap, (vGroundXZ + vec2(${(FIELD_X / 2).toFixed(2)}, ${(FIELD_Z / 2).toFixed(2)})) / vec2(${(FIELD_X + REGION.cell).toFixed(2)}, ${(FIELD_Z + REGION.cell).toFixed(2)}) + vec2(${(0.5 / REGION.nx).toFixed(6)}, ${(0.5 / REGION.nz).toFixed(6)}));
    vec2 lookAlong = vGroundAt.xz - cameraPosition.xz;
    float facing = dot((shape.rg - 0.5) * ${f(2 * RL.steepest)}, lookAlong / max(length(lookAlong), 0.5));
    float hollow = (shape.b - 0.5) * ${f((2 * RL.steepest) / 5)};
    diffuseColor.rgb *= 1.0 + reliefOn * clamp(${f(RL.face)} * facing + ${f(RL.hollow)} * hollow, -${f(RL.most)}, ${f(RL.most)});
  }` : ''}
  // The ruts round the truck, faded out at the edge of their window. Away from the truck there
  // are none, and the five looks into the rut picture are skipped (most of the screen).
  vec2 off = abs(vGroundXZ - rutCentre);
  float fade = 1.0 - smoothstep(${(R.span * 0.42).toFixed(1)}, ${(R.span * 0.48).toFixed(1)}, max(off.x, off.y));
  if (fade > 0.002) {
    vec2 ruv = vGroundXZ / ${R.span.toFixed(1)};
    float t = ${(1 / R.size).toFixed(6)};
    float rut = texture2D(rutMap, ruv).r * fade;
    float rx = (texture2D(rutMap, ruv + vec2(t, 0.0)).r - texture2D(rutMap, ruv - vec2(t, 0.0)).r) * fade;
    float rz = (texture2D(rutMap, ruv + vec2(0.0, t)).r - texture2D(rutMap, ruv - vec2(0.0, t)).r) * fade;
    // Darker (wet, in shadow) in the rut; on the flat surveyed ground its far wall is painted
    // as catching the light and its near wall as in shade.
    // Torn turf: bare earth where the mark is deep (view/ruts.ts: from \`torn\` depth's shade on), then darker in the rut.
    diffuseColor.rgb = mix(diffuseColor.rgb, ${earthRgb}, smoothstep(${tornFrom}, ${tornTo}, rut) * 0.75);
    diffuseColor.rgb *= 1.0 - ${R.darkest.toFixed(2)} * rut;
    ${flat ? 'diffuseColor.rgb *= clamp(1.0 + 0.9 * (rx * 0.55 - rz * 0.3), 0.55, 1.5);' : '// (On the shaped patch the rut walls are really there and really lit: no painted shading of them.)'}
    // Water standing in a bog's deep ruts: the grey of the sky, flat, where the rut is deepest.
    float puddle = smoothstep(${CONFIG.dig.waterFrom.toFixed(2)}, ${CONFIG.dig.waterFull.toFixed(2)}, rut) * smoothstep(${CONFIG.dig.churnFrom.toFixed(2)}, ${CONFIG.dig.churnFull.toFixed(2)}, g.r);
    diffuseColor.rgb = mix(diffuseColor.rgb, puddleColour, puddle * 0.9);
  }
}`,
        );
    };
    return mat;
    };
    const mat = make(CONFIG.dig.patch.drop, true);
    // (The patch has its own normals and is shaded smoothly: view/groundPatch.ts.)
    this.patch = new GroundPatch(make(0, false));
    patchBox.value = this.patch.box;
    // (The ground is drawn after everything else that is solid, change set 284: the barn's pit lays
    // an unseen lid over its mouth before the ground is drawn, so the ground is not drawn across the
    // hole, while what is down in the pit is drawn before it: view/sceneryView.ts `pitLid`.)
    this.patch.mesh.renderOrder = GROUND_ORDER;
    this.group.add(this.patch.mesh);
    for (const t of this.tiles) {
      t.mesh.material = mat;
      t.mesh.renderOrder = GROUND_ORDER;
      this.group.add(t.mesh);
    }
    this.apron.material = mat;
    this.apron.renderOrder = GROUND_ORDER;
    this.group.add(this.apron);
    // The sea: a flat sheet at its level, out past the haze. (The survey has no ground under
    // open water; the field's floor there is its lowest point, just below this.)
    if (REGION.seaLevel !== null) {
      const far = FIELD_X / 2 + CONFIG.terrain.apron;
      const sea = new THREE.Mesh(new THREE.PlaneGeometry(far * 2, far * 2).rotateX(-Math.PI / 2), new THREE.MeshLambertMaterial({ color: C.sea }));
      sea.position.y = REGION.seaLevel;
      sea.name = 'sea';
      sea.renderOrder = GROUND_ORDER;
      this.group.add(sea);
    }
  }
}
