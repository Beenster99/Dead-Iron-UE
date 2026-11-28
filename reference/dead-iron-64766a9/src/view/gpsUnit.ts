import * as THREE from 'three';
import { CONFIG } from '../config';
import { len2 } from '../core/math';
import type { WorldState } from '../sim/world';
import { tableRumours } from '../sim/mapTable';
import { TABLE_ID } from '../sim/planBoard';
import { REGION } from '../world/region';

/**
 * THE GPS ON THE DASH (change set 288; CONFIG.gps).
 *
 * The owner: "the map in the vehicle can be like an old school navigation GPS device". In the
 * paper map's place on each cab's dash stands a small unit of the 1990s: a grey-green liquid
 * crystal screen of big square pixels, a few shades of one colour, with the map turning under a
 * fixed arrow (the way she points is always up), zooming out as she goes faster, the way she has
 * come left behind her as a dotted trail, the routes drawn on the barn's map table laid on it as
 * dashed lines to follow, the rumours as rings, and along its top her speed, heading and height.
 *
 * The map is one picture of the whole place in the screen's few shades (`chart`), printed once,
 * a few rows a frame, from the place itself (height for the contours, its tracks and roads, the
 * sea, the plantation as a stipple, the burns); each refresh (`hz` a second, so it is cheap and
 * steps as such a screen did) lays it turned and scaled under the arrow and draws the rest over.
 */
const G = () => CONFIG.gps;

/** The screen's shades, lightest first (as `CONFIG.gps.shades`). */
const shade = (k: number): string => `#${G().shades[k].toString(16).padStart(6, '0')}`;

export class GpsUnit {
  readonly group = new THREE.Group();
  private readonly screen: HTMLCanvasElement;
  private readonly g: CanvasRenderingContext2D;
  private readonly texture: THREE.CanvasTexture;
  /** The whole place in the screen's shades, and how many of its rows are printed. */
  private chart: HTMLCanvasElement | null = null;
  private chartRows = 0;
  private since = 99;
  /** The way she has come: world x, z pairs, a point each `trail.every` m. */
  private trail: number[] = [];
  private trailOf = '';
  private last: [number, number, number] | null = null;
  private speed = 0;
  private range: number;

  constructor() {
    const C = G();
    this.screen = document.createElement('canvas');
    this.screen.width = C.pixels[0];
    this.screen.height = C.pixels[1];
    this.g = this.screen.getContext('2d')!;
    this.texture = new THREE.CanvasTexture(this.screen);
    // (Big square pixels, as a real one's.)
    this.texture.magFilter = THREE.NearestFilter;
    this.texture.minFilter = THREE.LinearFilter;
    this.texture.generateMipmaps = false;
    this.texture.colorSpace = THREE.SRGBColorSpace;
    this.range = C.range[0];
    const [w, h] = C.size;
    // The case: one box, dark grey plastic, a deeper chin for the buttons' strip; and its screen.
    const body = new THREE.Mesh(new THREE.BoxGeometry(w + 0.03, h + 0.045, 0.035), new THREE.MeshLambertMaterial({ color: 0x2c2e2b }));
    body.position.set(0, -0.0075, -0.019);
    const glass = new THREE.Mesh(new THREE.PlaneGeometry(w, h), new THREE.MeshBasicMaterial({ map: this.texture }));
    glass.position.z = 0.0005;
    glass.name = 'gpsScreen';
    this.group.name = 'gps';
    this.group.add(body, glass);
    this.group.userData.unit = this;
    this.blank('ACQUIRING SATELLITES');
  }

  /**
   * Each frame while she is in view: `x`, `z` where she is, `heading` her yaw (0 north, + to the
   * west, as the map sheets' arrow), `y` her height, `truck` her id (a new truck starts a new trail).
   */
  update(dt: number, s: WorldState, truck: string, x: number, y: number, z: number, heading: number): void {
    const C = G();
    this.printChart();
    if (truck !== this.trailOf) {
      this.trailOf = truck;
      this.trail = [];
      this.last = null;
    }
    // (A jump, as when you are put back at the yard, starts the trail and the speed again.)
    if (this.last && len2(x - this.last[0], z - this.last[2]) > C.jump) {
      this.trail = [];
      this.last = null;
      this.speed = 0;
    }
    const n = this.trail.length;
    if (n < 2 || len2(x - this.trail[n - 2], z - this.trail[n - 1]) >= C.trail.every) {
      this.trail.push(x, z);
      if (this.trail.length > C.trail.most * 2) this.trail.splice(0, 2);
    }
    this.since += dt;
    if (this.since < 1 / C.hz) return;
    // Speed from where she was at the last refresh (smoothed a little, as the receivers did).
    if (this.last) {
      const v = len2(x - this.last[0], z - this.last[1]) / Math.max(1e-3, this.since);
      this.speed += (v - this.speed) * 0.5;
    }
    this.last = [x, y, z];
    this.since = 0;
    // The range eases toward the one for her speed (m across the screen's width).
    const [near, far] = C.range;
    const want = near + (far - near) * Math.min(1, this.speed / C.rangeSpeed);
    this.range += (want - this.range) * 0.35;
    this.draw(s, x, y, z, heading);
  }

  private blank(text: string): void {
    const g = this.g;
    const { width: W, height: H } = this.screen;
    g.fillStyle = shade(0);
    g.fillRect(0, 0, W, H);
    g.fillStyle = shade(3);
    g.font = `bold ${Math.round(H / 14)}px monospace`;
    g.textAlign = 'center';
    g.textBaseline = 'middle';
    g.fillText(text, W / 2, H / 2);
    this.texture.needsUpdate = true;
  }

  /** Print some rows of the chart (the whole place, `chartCell` m a pixel, in the screen's shades). */
  private printChart(): void {
    const R = REGION;
    const C = G();
    const cell = C.chartCell;
    const w = Math.ceil(R.sizeX / cell);
    const h = Math.ceil(R.sizeZ / cell);
    if (!this.chart) {
      this.chart = document.createElement('canvas');
      this.chart.width = w;
      this.chart.height = h;
    }
    if (this.chartRows >= h) return;
    const g = this.chart.getContext('2d')!;
    const heightAt = (x: number, z: number): number => {
      const c = Math.min(R.nx - 1, Math.max(0, Math.round((x + R.sizeX / 2) / R.cell)));
      const r = Math.min(R.nz - 1, Math.max(0, Math.round((z + R.sizeZ / 2) / R.cell)));
      return R.heights[r * R.nx + c];
    };
    const surfaceOf = (x: number, z: number): number => {
      const c = Math.min(R.softNx - 1, Math.max(0, Math.round((x + R.sizeX / 2) / R.softCell)));
      const r = Math.min(R.softNz - 1, Math.max(0, Math.round((z + R.sizeZ / 2) / R.softCell)));
      return R.surface[r * R.softNx + c];
    };
    // Where the plantation stands (a coarse grid, once).
    if (!this.wood) {
      const on = new Uint8Array(w * h);
      for (const [tx, tz] of R.trees) {
        const c = Math.round((tx + R.sizeX / 2) / cell);
        const r = Math.round((tz + R.sizeZ / 2) / cell);
        for (let j = Math.max(0, r - 1); j <= Math.min(h - 1, r + 1); j++) for (let i = Math.max(0, c - 1); i <= Math.min(w - 1, c + 1); i++) on[j * w + i] = 1;
      }
      this.wood = on;
    }
    const sea = R.seaLevel ?? -Infinity;
    const cols = G().shades.map((c) => [(c >> 16) & 255, (c >> 8) & 255, c & 255]);
    const t0 = performance.now();
    while (this.chartRows < h && performance.now() - t0 < C.budget) {
      const j = this.chartRows++;
      const img = g.createImageData(w, 1);
      const z = -R.sizeZ / 2 + (j + 0.5) * cell;
      for (let i = 0; i < w; i++) {
        const x = -R.sizeX / 2 + (i + 0.5) * cell;
        const e = heightAt(x, z);
        let k = 0;
        if (e < sea) k = (i + j) % 3 === 0 ? 2 : 1;
        else {
          const lev = Math.floor(e / C.contour);
          if (lev !== Math.floor(heightAt(x + cell, z) / C.contour) || lev !== Math.floor(heightAt(x, z + cell) / C.contour)) k = 1;
          if (this.wood[j * w + i] && (i + j) % 2 === 0) k = Math.max(k, 1);
          const sf = surfaceOf(x, z);
          if (sf === 1 || sf === 3) k = 3;
          if (sf === 2) k = 3;
        }
        const c = cols[k];
        img.data[i * 4] = c[0];
        img.data[i * 4 + 1] = c[1];
        img.data[i * 4 + 2] = c[2];
        img.data[i * 4 + 3] = 255;
      }
      g.putImageData(img, 0, j);
    }
    // The burns, over the land once it is all printed.
    if (this.chartRows >= h) {
      g.strokeStyle = shade(2);
      g.lineWidth = Math.max(1, 3 / cell);
      for (const st of R.streams) {
        g.beginPath();
        st.pts.forEach(([x, z], k) => {
          const px = (x + R.sizeX / 2) / cell;
          const pz = (z + R.sizeZ / 2) / cell;
          if (k) g.lineTo(px, pz);
          else g.moveTo(px, pz);
        });
        g.stroke();
      }
    }
  }
  private wood: Uint8Array | null = null;

  private draw(s: WorldState, x: number, y: number, z: number, heading: number): void {
    const C = G();
    const R = REGION;
    const g = this.g;
    const { width: W, height: H } = this.screen;
    const bar = Math.round(H * 0.13);
    // Where she is on the screen: across the middle, a third of the way up.
    const ax = W / 2;
    const ay = bar + (H - bar) * 0.66;
    const perM = W / this.range;
    g.imageSmoothingEnabled = false;
    g.fillStyle = shade(0);
    g.fillRect(0, 0, W, H);
    g.save();
    g.beginPath();
    g.rect(0, bar, W, H - bar);
    g.clip();
    // The map turned so her way is up (canvas rotate(+heading): her forward (-sin h, -cos h) goes up the screen).
    g.translate(ax, ay);
    g.rotate(heading);
    g.scale(perM, perM);
    g.translate(-x, -z);
    if (this.chart) {
      const cell = C.chartCell;
      const rows = Math.min(this.chartRows, this.chart.height);
      if (rows > 0) g.drawImage(this.chart, 0, 0, this.chart.width, rows, -R.sizeX / 2, -R.sizeZ / 2, this.chart.width * cell, rows * cell);
    }
    const line = (pts: number[], scale: number, colour: string, width: number, dash: number[]): void => {
      if (pts.length < 4) return;
      g.strokeStyle = colour;
      g.lineWidth = width / perM;
      g.setLineDash(dash.map((d) => d / perM));
      g.beginPath();
      for (let i = 0; i + 1 < pts.length; i += 2) {
        if (i) g.lineTo(pts[i] * scale, pts[i + 1] * scale);
        else g.moveTo(pts[i] * scale, pts[i + 1] * scale);
      }
      g.stroke();
    };
    // The routes drawn on the barn's map table: dashed, to follow.
    const table = s.plans?.[TABLE_ID];
    if (table) for (const l of table.lines) line(l.pts, 0.01, shade(3), 2, [4, 3]);
    // The rumours: rings (or the middle of a wedge's span), dotted until she is found.
    g.lineWidth = 1 / perM;
    for (const r of tableRumours(s)) {
      if (r.found) continue;
      let cx = r.x;
      let cz = r.z;
      let rad = r.r;
      if (r.sector) {
        const b = (((r.sector.bearing[0] + r.sector.bearing[1]) / 2) * Math.PI) / 180;
        const d = (r.sector.dist[0] + r.sector.dist[1]) / 2;
        cx = r.sector.from[0] + d * Math.sin(b);
        cz = r.sector.from[1] - d * Math.cos(b);
        rad = Math.max(60, (r.sector.dist[1] - r.sector.dist[0]) / 2);
      }
      g.strokeStyle = shade(3);
      g.setLineDash([2 / perM, 2 / perM]);
      g.beginPath();
      g.arc(cx, cz, rad, 0, Math.PI * 2);
      g.stroke();
    }
    // The way she has come: a dotted trail.
    line(this.trail, 1, shade(2), 2, [1, 3]);
    g.setLineDash([]);
    g.restore();
    // Her arrow, fixed, pointing up.
    const a = Math.max(8, Math.round(W / 18));
    g.fillStyle = shade(3);
    g.beginPath();
    g.moveTo(ax, ay - a);
    g.lineTo(ax + a * 0.7, ay + a * 0.7);
    g.lineTo(ax, ay + a * 0.25);
    g.lineTo(ax - a * 0.7, ay + a * 0.7);
    g.closePath();
    g.strokeStyle = shade(0);
    g.lineWidth = 2;
    g.stroke();
    g.fill();
    // North, on a ring at the corner: where north is now.
    const nr = Math.round(H * 0.075);
    const [nx, ny] = [W - nr - 4, bar + nr + 4];
    g.strokeStyle = shade(3);
    g.lineWidth = 1;
    g.beginPath();
    g.arc(nx, ny, nr, 0, Math.PI * 2);
    g.stroke();
    // (North is world -z: after the turn it lies at (sin h, -cos h) from the middle.)
    g.fillStyle = shade(3);
    g.font = `bold ${Math.round(nr * 1.1)}px monospace`;
    g.textAlign = 'center';
    g.textBaseline = 'middle';
    g.fillText('N', nx + Math.sin(heading) * nr * 0.55, ny - Math.cos(heading) * nr * 0.55);
    // The strip along the top: speed, heading, height.
    g.fillStyle = shade(3);
    g.fillRect(0, 0, W, bar);
    g.fillStyle = shade(0);
    g.font = `bold ${Math.round(bar * 0.68)}px monospace`;
    g.textBaseline = 'middle';
    const deg = Math.round((((-heading * 180) / Math.PI) % 360 + 360) % 360);
    const points = ['N', 'NE', 'E', 'SE', 'S', 'SW', 'W', 'NW'][Math.round(deg / 45) % 8];
    g.textAlign = 'left';
    g.fillText(`${Math.round(this.speed * 3.6)}KMH`, 4, bar / 2 + 1);
    g.textAlign = 'center';
    g.fillText(`${points} ${String(deg).padStart(3, '0')}`, W / 2, bar / 2 + 1);
    g.textAlign = 'right';
    g.fillText(`${Math.round(y)}M`, W - 4, bar / 2 + 1);
    // The scale, bottom left.
    const nice = [50, 100, 200, 250, 500, 1000, 2000].filter((m) => m * perM <= W * 0.3).pop() ?? 50;
    const len = nice * perM;
    g.fillStyle = shade(3);
    g.fillRect(6, H - 7, len, 2);
    g.fillRect(6, H - 11, 1, 6);
    g.fillRect(6 + len - 1, H - 11, 1, 6);
    g.font = `bold ${Math.round(H / 15)}px monospace`;
    g.textAlign = 'left';
    g.textBaseline = 'bottom';
    g.fillText(nice >= 1000 ? `${nice / 1000}KM` : `${nice}M`, 10 + len, H - 3);
    if (this.chartRows < (this.chart?.height ?? 1)) {
      g.textAlign = 'right';
      g.fillText('LOADING MAP', W - 6, H - 3);
    }
    this.texture.needsUpdate = true;
  }
}
