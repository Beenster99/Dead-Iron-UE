import * as THREE from 'three';
import { CONFIG } from '../config';
import { REGION } from '../world/region';
import { len2 } from '../core/math';

/**
 * Two pictures the ground's shader reads (view/terrainView.ts), both made here in code:
 *
 *  - the DETAIL picture: one small square that repeats over the whole hill, at two sizes (a
 *    few metres, for the tufts of grass and the stones in the gravel; some tens of metres, for
 *    patches of heather and bracken). Red: tufts; green: stones; blue: patches; alpha: a second
 *    set of patches. Its smaller copies (mipmaps) are its average, so far off it fades of itself
 *    to the plain colour, with no shimmer.
 *
 *  - the WAY picture: for every point of the ground grid near a track or a side trail, how far
 *    it is from that way's middle line, to one side or the other (a signed distance: red, 128
 *    on the line, a step of 1 for every `trackLines.step` m), and which sort of way (green: 255
 *    a side trail, 120 a built track). A signed distance is a straight slope across the way, so
 *    drawn between the grid's points it stays exact, and the shader can draw two wheel marks a
 *    few centimetres sharp from a grid 2.5 m apart. (Null where the place has no ways listed.)
 */

/** A smooth random pattern over a square of `size` pixels that repeats seamlessly: value noise, `cells` lattice squares a side. */
function tiling(size: number, cells: number, rnd: () => number): Float32Array {
  const lattice = new Float32Array(cells * cells).map(() => rnd());
  const out = new Float32Array(size * size);
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const fx = (x / size) * cells;
      const fy = (y / size) * cells;
      const x0 = Math.floor(fx);
      const y0 = Math.floor(fy);
      const u = fx - x0;
      const v = fy - y0;
      const su = u * u * (3 - 2 * u);
      const sv = v * v * (3 - 2 * v);
      const at = (i: number, j: number): number => lattice[(((j % cells) + cells) % cells) * cells + (((i % cells) + cells) % cells)];
      out[y * size + x] = (at(x0, y0) * (1 - su) + at(x0 + 1, y0) * su) * (1 - sv) + (at(x0, y0 + 1) * (1 - su) + at(x0 + 1, y0 + 1) * su) * sv;
    }
  }
  return out;
}

export function detailTexture(): THREE.DataTexture {
  const N = 256;
  let a = 0x9e3779b9;
  const rnd = (): number => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
  // Tufts: three sizes of noise together, sharpened so there are clumps and gaps.
  const t1 = tiling(N, 64, rnd);
  const t2 = tiling(N, 32, rnd);
  const t3 = tiling(N, 8, rnd);
  // Patches: big soft blobs (two sets).
  const p1 = tiling(N, 4, rnd);
  const p1b = tiling(N, 8, rnd);
  const p2 = tiling(N, 3, rnd);
  const p2b = tiling(N, 12, rnd);
  // Stones: a scatter of round pebbles of a few sizes, wrapped at the edges.
  const stones = new Float32Array(N * N).fill(0.35);
  for (let k = 0; k < 520; k++) {
    const cx = rnd() * N;
    const cy = rnd() * N;
    const r = 1.2 + rnd() * rnd() * 5;
    const shade = 0.55 + rnd() * 0.45;
    for (let dy = -Math.ceil(r); dy <= Math.ceil(r); dy++) {
      for (let dx = -Math.ceil(r); dx <= Math.ceil(r); dx++) {
        const d = len2(dx, dy) / r;
        if (d > 1) continue;
        const x = (Math.floor(cx + dx) + N) % N;
        const y = (Math.floor(cy + dy) + N) % N;
        // (Rounded: lit on top, a dark rim where it meets the ground.)
        stones[y * N + x] = d > 0.8 ? Math.min(stones[y * N + x], 0.24) : Math.max(stones[y * N + x], shade * (1 - 0.4 * d));
      }
    }
  }
  const data = new Uint8Array(N * N * 4);
  for (let i = 0; i < N * N; i++) {
    const tuft = Math.min(1, Math.max(0, (t1[i] * 0.5 + t2[i] * 0.35 + t3[i] * 0.15 - 0.5) * 2.2 + 0.5));
    data[i * 4] = Math.round(tuft * 255);
    data[i * 4 + 1] = Math.round(stones[i] * 255);
    data[i * 4 + 2] = Math.round(Math.min(1, Math.max(0, (p1[i] * 0.75 + p1b[i] * 0.25 - 0.5) * 1.8 + 0.5)) * 255);
    data[i * 4 + 3] = Math.round(Math.min(1, Math.max(0, (p2[i] * 0.7 + p2b[i] * 0.3 - 0.5) * 1.8 + 0.5)) * 255);
  }
  const tex = new THREE.DataTexture(data, N, N, THREE.RGBAFormat, THREE.UnsignedByteType);
  tex.wrapS = tex.wrapT = THREE.RepeatWrapping;
  tex.magFilter = THREE.LinearFilter;
  tex.minFilter = THREE.LinearMipmapLinearFilter;
  tex.generateMipmaps = true;
  tex.needsUpdate = true;
  return tex;
}

/** The way picture (see above), on the ground's own grid; null if the place lists no ways. */
export function wayTexture(): THREE.DataTexture | null {
  const ways = REGION.ways ?? [];
  // (And the old fords and old roads, W3 and W5: drawn as trails.)
  const trails = [...(REGION.trails ?? []), ...(REGION.oldRoads ?? []).map((pts) => ({ pts })), ...(REGION.oldFords ?? []).map((pts) => ({ pts }))];
  if (!ways.length && !trails.length) return null;
  const W = CONFIG.terrain.trackLines;
  const n = REGION.nx;
  const nz = REGION.nz;
  const cell = REGION.cell;
  const hx = REGION.sizeX / 2;
  const hz = REGION.sizeZ / 2;
  const best = new Float32Array(n * nz).fill(Infinity);
  const data = new Uint8Array(n * nz * 2);
  for (let i = 0; i < n * nz; i++) data[i * 2] = 128;
  const lay = (pts: [number, number][], sort: number): void => {
    const span = Math.ceil(W.reach / cell);
    for (let k = 0; k < pts.length; k++) {
      const a = pts[Math.max(0, k - 1)];
      const b = pts[Math.min(pts.length - 1, k + 1)];
      const l = len2(b[0] - a[0], b[1] - a[1]) || 1;
      // (Across the way, to its right as it goes.)
      const nx = (b[1] - a[1]) / l;
      const nzz = -(b[0] - a[0]) / l;
      const [px, pz] = pts[k];
      const c0 = Math.round((px + hx) / cell);
      const r0 = Math.round((pz + hz) / cell);
      for (let r = Math.max(0, r0 - span); r <= Math.min(nz - 1, r0 + span); r++) {
        for (let c = Math.max(0, c0 - span); c <= Math.min(n - 1, c0 + span); c++) {
          const dx = -hx + c * cell - px;
          const dz = -hz + r * cell - pz;
          const q = len2(dx, dz);
          const i = r * n + c;
          // (A built track's line wins over a trail's where they meet: its own surface is drawn there.)
          const own = q - (sort === 120 ? 1.5 : 0);
          if (q > W.reach || own >= best[i]) continue;
          best[i] = own;
          const side = dx * nx + dz * nzz;
          data[i * 2] = Math.round(Math.min(255, Math.max(0, 128 + side / W.step)));
          data[i * 2 + 1] = sort;
        }
      }
    }
  };
  for (const w of ways) lay(w, 120);
  for (const t of trails) lay(t.pts, 255);
  const tex = new THREE.DataTexture(data, n, nz, THREE.RGFormat, THREE.UnsignedByteType);
  // (Its rows are an odd number of bytes long: read them packed.)
  tex.unpackAlignment = 1;
  tex.magFilter = THREE.LinearFilter;
  tex.minFilter = THREE.LinearFilter;
  tex.needsUpdate = true;
  return tex;
}
