import { CONFIG } from '../config';
import { groundHeight, softnessAt, surfaceAt } from '../sim/terrain';
import { REGION } from '../world/region';

/**
 * THE MAP DRAWN AGAIN, CLOSER (the map table's zoom: CONFIG.mapTable.zoom).
 *
 * The printed paper map (view/paperMap.ts) is one picture of the whole place, a few metres to a
 * pixel: zoomed in, it only blurs. So when the table's map is looked at closely, the part in view
 * is printed again in the same style (height tint, hill shading, wet ground, the plantation,
 * contours, tracks and roads), but from the ground the wheels drive on (`groundHeight`, which
 * holds the real survey's fine squares where there are any) at the zoom's own scale, with closer
 * contours the closer it is. It is printed a few rows each frame (`budget` ms), a rough pass
 * first, so the frame stays steady; the last finished picture stays under the new one meanwhile.
 */
const D = () => CONFIG.mapTable.zoom;

/** A world rectangle: west, north, east, south edges (x, z, m). */
export type WorldRect = [number, number, number, number];

interface Print {
  rect: WorldRect;
  canvas: HTMLCanvasElement;
  /** Rows printed so far, of `canvas.height`. */
  done: number;
}

/** Where the plantation stands, on a coarse grid (built once). */
let woods: { cell: number; nx: number; nz: number; on: Uint8Array } | null = null;
function wooded(x: number, z: number): number {
  const R = REGION;
  if (!woods) {
    const cell = 4;
    const nx = Math.ceil(R.sizeX / cell) + 1;
    const nz = Math.ceil(R.sizeZ / cell) + 1;
    const on = new Uint8Array(nx * nz);
    const reach = 2;
    for (const [tx, tz] of R.trees) {
      const c = Math.round((tx + R.sizeX / 2) / cell);
      const r = Math.round((tz + R.sizeZ / 2) / cell);
      for (let j = Math.max(0, r - reach); j <= Math.min(nz - 1, r + reach); j++)
        for (let i = Math.max(0, c - reach); i <= Math.min(nx - 1, c + reach); i++) on[j * nx + i] = 1;
    }
    woods = { cell, nx, nz, on };
  }
  // (Between the grid's points, so the wood's edge is smooth however close.)
  const W = woods;
  return blend((c, r) => (c >= 0 && r >= 0 && c < W.nx && r < W.nz ? W.on[r * W.nx + c] : 0), (x + R.sizeX / 2) / W.cell, (z + R.sizeZ / 2) / W.cell);
}

/** A grid's 0/1 values blended between its points (`at(column, row)`), then sharpened to an edge a little soft. */
function blend(at: (c: number, r: number) => number, fc: number, fr: number): number {
  const c = Math.floor(fc);
  const r = Math.floor(fr);
  const u = fc - c;
  const v = fr - r;
  const k = (at(c, r) * (1 - u) + at(c + 1, r) * u) * (1 - v) + (at(c, r + 1) * (1 - u) + at(c + 1, r + 1) * u) * v;
  return Math.min(1, Math.max(0, (k - 0.5) * 4 + 0.5));
}

/** How much a point is on a made way (0..1): `kinds` the surfaces that count (view/paperMap.ts: 1 gravel, 3 bare earth; 2 tarmac). */
function onWay(x: number, z: number, kinds: number): number {
  const R = REGION;
  return blend(
    (c, r) => {
      if (c < 0 || r < 0 || c >= R.softNx || r >= R.softNz) return 0;
      return (kinds >> R.surface[r * R.softNx + c]) & 1;
    },
    (x + R.sizeX / 2) / R.softCell,
    (z + R.sizeZ / 2) / R.softCell,
  );
}

/** The contour interval for a scale (m a pixel): the closer, the closer the contours. */
export function contourFor(perPixel: number): number {
  for (const [most, every] of D().contours) if (perPixel <= most) return every;
  return CONFIG.map.contour;
}

export class MapDetail {
  /** The newest finished print, and the one being printed. */
  private last: Print | null = null;
  private now: Print | null = null;
  /** The rough pass of `now`, printed first. */
  private rough: Print | null = null;
  private rows: Float64Array[] = [];

  /** Ask for the rectangle `rect` at `pixels` across (its height in proportion). Starts again only if it changed. */
  want(rect: WorldRect, pixels: number): void {
    const n = this.now ?? this.last;
    if (n && n.rect.every((v, k) => Math.abs(v - rect[k]) < 1e-6) && n.canvas.width === pixels) return;
    if (this.now && this.now.done >= this.now.canvas.height) this.last = this.now;
    const make = (px: number): Print => {
      const c = document.createElement('canvas');
      c.width = px;
      c.height = Math.max(1, Math.round((px * (rect[3] - rect[1])) / (rect[2] - rect[0])));
      return { rect: [...rect] as WorldRect, canvas: c, done: 0 };
    };
    this.now = make(pixels);
    this.rough = make(Math.max(16, Math.round(pixels / D().rough)));
    this.rows = [];
  }

  /** Forget it all (the zoom is back to the whole sheet). */
  clear(): void {
    this.last = this.now = this.rough = null;
    this.rows = [];
  }

  /** Print for at most `budget` ms. */
  step(budget = D().budget): void {
    const t0 = performance.now();
    for (const p of [this.rough, this.now]) {
      if (!p) continue;
      while (p.done < p.canvas.height) {
        this.printRow(p);
        if (performance.now() - t0 > budget) return;
      }
      if (p === this.rough) this.rows = [];
    }
    if (this.now && this.now.done >= this.now.canvas.height) {
      this.last = this.now;
      this.now = this.rough = null;
    }
  }

  /** Lay what there is onto `g`, whose drawing maps world (x, z) to its pixels by `toPx`. */
  draw(g: CanvasRenderingContext2D, toPx: (x: number, z: number) => [number, number]): void {
    const lay = (p: Print | null, rows = p?.done ?? 0): void => {
      if (!p || rows <= 0) return;
      const [a, b] = toPx(p.rect[0], p.rect[1]);
      const [c, d] = toPx(p.rect[2], p.rect[3]);
      const share = Math.min(1, rows / p.canvas.height);
      g.drawImage(p.canvas, 0, 0, p.canvas.width, rows, a, b, c - a, (d - b) * share);
    };
    g.save();
    g.imageSmoothingEnabled = true;
    lay(this.last);
    if (this.rough && this.now && this.now.done < this.now.canvas.height) lay(this.rough);
    lay(this.now);
    g.restore();
  }

  /** Whether a print is still going on. */
  get busy(): boolean {
    return !!this.now && this.now.done < this.now.canvas.height;
  }

  private heights(p: Print, j: number): Float64Array {
    // (Each pixel's middle, with one more on each side for the shading and contours.)
    const w = p.canvas.width;
    const row = new Float64Array(w + 2);
    const [x0, z0, x1, z1] = p.rect;
    const mx = (x1 - x0) / w;
    const mz = (z1 - z0) / p.canvas.height;
    const z = z0 + (j + 0.5) * mz;
    for (let i = -1; i <= w; i++) row[i + 1] = groundHeight(x0 + (i + 0.5) * mx, z);
    return row;
  }

  private printRow(p: Print): void {
    const R = REGION;
    const M = CONFIG.map;
    const g = p.canvas.getContext('2d')!;
    const w = p.canvas.width;
    const j = p.done;
    const [x0, z0, x1, z1] = p.rect;
    const mx = (x1 - x0) / w;
    const mz = (z1 - z0) / p.canvas.height;
    // Rows j - 1, j, j + 1 of heights (kept as it goes down).
    if (this.rows.length === 0 || j === 0) this.rows = [this.heights(p, j - 1), this.heights(p, j)];
    this.rows.push(this.heights(p, j + 1));
    const [up, mid, down] = this.rows.slice(-3);
    if (this.rows.length > 3) this.rows.shift();
    const contour = contourFor(mx);
    const sea = R.seaLevel ?? -Infinity;
    const halfX = R.sizeX / 2;
    const halfZ = R.sizeZ / 2;
    const img = g.createImageData(w, 1);
    const z = z0 + (j + 0.5) * mz;
    for (let i = 0; i < w; i++) {
      const x = x0 + (i + 0.5) * mx;
      const k = i * 4;
      if (x < -halfX || x > halfX || z < -halfZ || z > halfZ) {
        img.data.set([233, 226, 205, 255], k);
        continue;
      }
      const e = mid[i + 1];
      if (e < sea) {
        img.data.set([176, 204, 214, 255], k);
        continue;
      }
      // Height tint, as the printed sheet's.
      const t = Math.min(1, e / Math.max(60, M.tintTop));
      let r = 214 + 22 * t - 30 * t * t;
      let gg = 222 - 30 * t - 30 * t * t;
      let b = 180 - 60 * t;
      const wood = wooded(x, z);
      if (wood > 0) [r, gg, b] = [r * (1 - 0.28 * wood), gg * (1 - 0.14 * wood), b * (1 - 0.3 * wood)];
      const surface = surfaceAt(x, z);
      const wet = Math.min(1, Math.max(0, (softnessAt(x, z) - M.wetFrom) / (0.9 - M.wetFrom)));
      if (surface !== 1 && surface !== 2) [r, gg, b] = [r + (120 - r) * wet * 0.7, gg + (160 - gg) * wet * 0.7, b + (190 - b) * wet * 0.7];
      // Hill shading, from this scale's own neighbours.
      const light = (mid[i + 2] - mid[i]) / (2 * mx) + (down[i + 1] - up[i + 1]) / (2 * mz);
      const shade = Math.min(1.18, Math.max(0.62, 1 + light * 0.9));
      [r, gg, b] = [r * shade, gg * shade, b * shade];
      // Contours, closer as it zooms in (every fifth heavier).
      const lev = Math.floor(e / contour);
      const lr = Math.floor(mid[i + 2] / contour);
      const ld = Math.floor(down[i + 1] / contour);
      if (lev !== lr || lev !== ld) {
        const heavy = Math.max(lev, lr, ld) % 5 === 0;
        const a = heavy ? 0.55 : 0.28;
        [r, gg, b] = [r + (140 - r) * a, gg + (96 - gg) * a, b + (60 - b) * a];
      }
      // Tracks and roads, with soft edges (the surface map is a few metres to a point).
      const track = onWay(x, z, 0b1010);
      const road = onWay(x, z, 0b100);
      if (track > 0) [r, gg, b] = [r + (40 - r) * track, gg + (36 - gg) * track, b + (30 - b) * track];
      if (road > 0) [r, gg, b] = [r + (176 - r) * road, gg + (52 - gg) * road, b + (40 - b) * road];
      img.data[k] = r;
      img.data[k + 1] = gg;
      img.data[k + 2] = b;
      img.data[k + 3] = 255;
    }
    g.putImageData(img, 0, j);
    p.done++;
  }
}
