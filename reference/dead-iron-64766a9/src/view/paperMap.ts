import * as THREE from 'three';
import { CONFIG } from '../config';
import { REGION } from '../world/region';
import { len2 } from '../core/math';
import type { Rumour } from '../sim/rumours';
import type { TruckState } from '../sim/world';

/**
 * THE PAPER MAP: the place drawn once, as a printed sheet, from the same numbers the ground
 * is made of (world/region.ts). One picture, worn by a sheet pinned up in the shed and one
 * tucked into the dash's rail in the cab.
 *
 * The sheet itself is printed once. A small red arrow on it marks where you are and which
 * way you face (the owner asked for it: `markOnMap`). What is printed:
 *   - the shape of the land: tinted by height, shaded as if lit from the north-west, with a
 *     contour every `contour` m (every fifth one heavier);
 *   - the sea; the plantation (green); wet ground, the softer the bluer;
 *   - tracks (black) and roads (red), from the ground's own surface map;
 *   - the yard and the gates, a grid of kilometre squares, a scale and north (up).
 */
const M = CONFIG.map;
let shared: THREE.CanvasTexture | null = null;
/** The printed sheet's canvas, and a copy of it with the radio's tips pencilled on (the sheets' own: the map table draws its own from the plain one). */
let printed: HTMLCanvasElement | null = null;
let marked: { canvas: HTMLCanvasElement; texture: THREE.CanvasTexture } | null = null;

export function mapTexture(): THREE.CanvasTexture {
  if (shared) return shared;
  const R = REGION;
  const px = M.pixels;
  const margin = Math.round(px * 0.045);
  const size = px + 2 * margin;
  const canvas = document.createElement('canvas');
  canvas.width = canvas.height = size;
  const g = canvas.getContext('2d')!;
  g.fillStyle = '#e9e2cd';
  g.fillRect(0, 0, size, size);

  // The field fills the sheet's printed square: `scale` metres to a pixel along its longer side.
  const scale = Math.max(R.sizeX, R.sizeZ) / px;
  const offX = margin + (px - R.sizeX / scale) / 2;
  const offZ = margin + (px - R.sizeZ / scale) / 2;
  const w = Math.round(R.sizeX / scale);
  const h = Math.round(R.sizeZ / scale);
  const toPx = (x: number, z: number): [number, number] => [offX + (x + R.sizeX / 2) / scale, offZ + (z + R.sizeZ / 2) / scale];

  // Where the plantation stands: each tree shades the pixels round it.
  const wood = new Float32Array(w * h);
  const reach = Math.max(1, Math.round(8 / scale));
  for (const [tx, tz] of R.trees) {
    const cx = Math.round((tx + R.sizeX / 2) / scale);
    const cz = Math.round((tz + R.sizeZ / 2) / scale);
    for (let j = Math.max(0, cz - reach); j <= Math.min(h - 1, cz + reach); j++) {
      for (let i = Math.max(0, cx - reach); i <= Math.min(w - 1, cx + reach); i++) wood[j * w + i] = 1;
    }
  }

  const heightAt = (i: number, j: number): number => {
    const c = Math.min(R.nx - 1, Math.max(0, Math.round((i * scale) / R.cell)));
    const r = Math.min(R.nz - 1, Math.max(0, Math.round((j * scale) / R.cell)));
    return R.heights[r * R.nx + c];
  };
  let top = 0;
  let topAt: [number, number] = [0, 0];
  const img = g.createImageData(w, h);
  const sea = R.seaLevel ?? -Infinity;
  for (let j = 0; j < h; j++) {
    for (let i = 0; i < w; i++) {
      const e = heightAt(i, j);
      if (e > top) [top, topAt] = [e, [i, j]];
      const k = (j * w + i) * 4;
      if (e < sea) {
        img.data.set([176, 204, 214, 255], k);
        continue;
      }
      // Height tint: pale green low down, through buff, to a warm brown on the tops.
      const t = Math.min(1, e / Math.max(60, M.tintTop));
      let r = 214 + 22 * t - 30 * t * t;
      let gg = 222 - 30 * t - 30 * t * t;
      let b = 180 - 60 * t;
      if (wood[j * w + i]) [r, gg, b] = [r * 0.72, gg * 0.86, b * 0.7];
      // Wet ground: bluer the softer (from the ground's own softness map).
      const c = Math.min(R.softNx - 1, Math.round((i * scale) / R.softCell));
      const rr = Math.min(R.softNz - 1, Math.round((j * scale) / R.softCell));
      const s = rr * R.softNx + c;
      const soft = R.softness[s] / 255;
      const surface = R.surface[s];
      const wet = Math.min(1, Math.max(0, (soft - M.wetFrom) / (0.9 - M.wetFrom)));
      if (surface !== 1 && surface !== 2) [r, gg, b] = [r + (120 - r) * wet * 0.7, gg + (160 - gg) * wet * 0.7, b + (190 - b) * wet * 0.7];
      // Hill shading: the slope toward the north-west is lit.
      const span = Math.max(1, Math.round(6 / scale));
      const light = ((heightAt(i + span, j) - heightAt(i - span, j)) + (heightAt(i, j + span) - heightAt(i, j - span))) / (2 * span * scale);
      const shade = Math.min(1.18, Math.max(0.62, 1 + light * 0.9));
      [r, gg, b] = [r * shade, gg * shade, b * shade];
      // Contours.
      const lev = Math.floor(e / M.contour);
      if (lev !== Math.floor(heightAt(i + 1, j) / M.contour) || lev !== Math.floor(heightAt(i, j + 1) / M.contour)) {
        const heavy = Math.max(lev, Math.floor(heightAt(i + 1, j) / M.contour), Math.floor(heightAt(i, j + 1) / M.contour)) % 5 === 0;
        const a = heavy ? 0.55 : 0.28;
        [r, gg, b] = [r + (140 - r) * a, gg + (96 - gg) * a, b + (60 - b) * a];
      }
      // Tracks and roads.
      if (surface === 1 || surface === 3) [r, gg, b] = [40, 36, 30];
      if (surface === 2) [r, gg, b] = [176, 52, 40];
      img.data.set([r, gg, b, 255], k);
    }
  }
  // (Through a second canvas, so the lines can be thickened a little when it is laid on.)
  const land = document.createElement('canvas');
  land.width = w;
  land.height = h;
  land.getContext('2d')!.putImageData(img, 0, 0);
  g.drawImage(land, Math.round(offX), Math.round(offZ));

  // The grid: kilometre squares, numbered along the edges.
  const ink = '#2a2f3a';
  g.strokeStyle = 'rgba(42,47,58,0.35)';
  g.lineWidth = Math.max(1, px / 1024);
  g.fillStyle = ink;
  g.font = `${Math.round(px * 0.018)}px sans-serif`;
  g.textAlign = 'center';
  g.textBaseline = 'middle';
  const step = R.sizeX > 1500 ? 1000 : 100;
  for (let x = -R.sizeX / 2, n = 0; x <= R.sizeX / 2 + 1; x += step, n++) {
    const [a, b0] = toPx(x, -R.sizeZ / 2);
    const [, b1] = toPx(x, R.sizeZ / 2);
    g.beginPath();
    g.moveTo(a, b0);
    g.lineTo(a, b1);
    g.stroke();
    g.fillText(String(n), a, b1 + margin * 0.42);
  }
  for (let z = R.sizeZ / 2, n = 0; z >= -R.sizeZ / 2 - 1; z -= step, n++) {
    const [a0, b] = toPx(-R.sizeX / 2, z);
    const [a1] = toPx(R.sizeX / 2, z);
    g.beginPath();
    g.moveTo(a0, b);
    g.lineTo(a1, b);
    g.stroke();
    g.fillText(String(n), a0 - margin * 0.45, b);
  }
  g.strokeStyle = ink;
  g.lineWidth = Math.max(2, px / 400);
  g.strokeRect(offX, offZ, w, h);

  // Named places: the yard, the gates, the top, the sea.
  const label = (text: string, x: number, y: number, o: { size?: number; italic?: boolean; colour?: string; align?: CanvasTextAlign } = {}): void => {
    g.font = `${o.italic ? 'italic ' : ''}${Math.round(px * (o.size ?? 0.02))}px sans-serif`;
    g.textAlign = o.align ?? 'left';
    g.lineWidth = px / 180;
    g.strokeStyle = 'rgba(233,226,205,0.85)';
    g.strokeText(text, x, y);
    g.fillStyle = o.colour ?? ink;
    g.fillText(text, x, y);
  };
  const dot = (x: number, y: number, r: number, colour: string): void => {
    g.fillStyle = colour;
    g.beginPath();
    g.arc(x, y, r, 0, Math.PI * 2);
    g.fill();
    g.strokeStyle = '#fff';
    g.lineWidth = px / 700;
    g.stroke();
  };
  if (R.shed) {
    const [a, b] = toPx(R.shed.x, R.shed.z);
    g.fillStyle = '#b3261e';
    g.fillRect(a - px * 0.006, b - px * 0.006, px * 0.012, px * 0.012);
    label('The yard', a + px * 0.012, b - px * 0.012, { colour: '#8a1c16' });
  }
  for (const gate of R.gates) {
    if (!gate.label) continue;
    const [a, b] = toPx(gate.x, gate.z);
    dot(a, b, px * 0.005, '#b3261e');
    if (!R.shed || len2(gate.x - R.shed.x, gate.z - R.shed.z) > 120) label(gate.label, a + px * 0.01, b + px * 0.016, { size: 0.017, colour: '#8a1c16' });
  }
  // Water: the burns as blue lines, the tarns as blue pools. Buildings: small black squares.
  g.strokeStyle = '#4f8fb0';
  g.lineJoin = 'round';
  for (const st of R.streams) {
    g.lineWidth = Math.max(1.2, (st.width * 2.2) / scale);
    g.beginPath();
    st.pts.forEach(([x, z], i) => {
      const [a, b] = toPx(x, z);
      if (i) g.lineTo(a, b);
      else g.moveTo(a, b);
    });
    g.stroke();
  }
  for (const t of R.tarns) {
    const [a, b] = toPx(t.x, t.z);
    g.fillStyle = '#7fb2cc';
    g.beginPath();
    g.arc(a, b, Math.max(2, t.r / scale), 0, Math.PI * 2);
    g.fill();
  }
  // Side trails: dashed, as old ways are on a real map; a shortcut's name written beside it.
  g.strokeStyle = 'rgba(40,36,30,0.9)';
  g.lineWidth = Math.max(1.2, px / 900);
  g.setLineDash([px / 170, px / 260]);
  // (With the old roads and the old fords: W3, W5.)
  for (const t of [...(R.trails ?? []), ...(R.oldRoads ?? []).map((pts) => ({ pts })), ...(R.oldFords ?? []).map((pts) => ({ pts }))]) {
    g.beginPath();
    t.pts.forEach(([x, z], i) => {
      if (i % 4 && i !== t.pts.length - 1) return;
      const [a, b] = toPx(x, z);
      if (i) g.lineTo(a, b);
      else g.moveTo(a, b);
    });
    g.stroke();
  }
  g.setLineDash([]);
  g.fillStyle = '#1c1c1c';
  for (const bd of R.buildings) {
    const [a, b] = toPx(bd.x, bd.z);
    const half = Math.max(1.6, px * 0.0028);
    g.fillRect(a - half, b - half, half * 2, half * 2);
  }
  // The estate's named places: the landforms in capitals of a sort, what is on the track in small italics.
  for (const pl of R.places) {
    const [a, b] = toPx(pl.x, pl.z);
    const big = /^The /.test(pl.name);
    label(pl.name, a, b + (big ? 0 : px * 0.014), { italic: !big, size: big ? 0.019 : 0.013, align: 'center', colour: big ? '#3a2f22' : '#7a3a1c' });
  }
  for (const t of R.trails ?? []) {
    if (!t.name) continue;
    const [x, z] = t.pts[Math.floor(t.pts.length / 2)];
    const [a, b] = toPx(x, z);
    label(t.name, a + px * 0.008, b - px * 0.006, { italic: true, size: 0.013, colour: '#3a2f22' });
  }
  // The other truck: a pencilled ring where she was last seen, roughly.
  if (R.lost) {
    const [a, b] = toPx(R.lost.seen.x, R.lost.seen.z);
    g.strokeStyle = 'rgba(60,60,70,0.85)';
    g.lineWidth = px / 380;
    g.setLineDash([px / 110, px / 160]);
    g.beginPath();
    g.arc(a, b, R.lost.seen.r / scale, 0, Math.PI * 2);
    g.stroke();
    g.setLineDash([]);
    label(R.lost.find === 'byre' ? 'one in an old byre' : R.lost.find === 'bushes' ? 'one lost in the bushes' : 'one dead on the hill', a, b - R.lost.seen.r / scale - px * 0.012, { italic: true, size: 0.016, align: 'center', colour: '#3c3c46' });
  }
  // The other jobs: a ring each, and what was said of her.
  for (const j of R.jobs) {
    const [a, b] = toPx(j.seen.x, j.seen.z);
    g.strokeStyle = 'rgba(60,60,70,0.85)';
    g.lineWidth = px / 380;
    g.setLineDash([px / 110, px / 160]);
    g.beginPath();
    g.arc(a, b, j.seen.r / scale, 0, Math.PI * 2);
    g.stroke();
    g.setLineDash([]);
    // (Written toward the middle of the sheet from a ring near its edge, so it is all on the paper.)
    const edge = j.seen.x / (R.sizeX / 2);
    label(j.note, a + (edge > 0.6 ? 1 : edge < -0.6 ? -1 : 0) * (j.seen.r / scale), b - j.seen.r / scale - px * 0.012, { italic: true, size: 0.016, align: edge > 0.6 ? 'right' : edge < -0.6 ? 'left' : 'center', colour: '#3c3c46' });
  }
  if (top > 40) {
    const [a, b] = [offX + topAt[0], offZ + topAt[1]];
    dot(a, b, px * 0.003, ink);
    label(`${Math.round(top)} m`, a + px * 0.008, b, { size: 0.016 });
  }
  if (R.seaLevel !== null) label(R.id === 'saddell' ? 'Kilbrannan Sound' : 'The sea', offX + w - px * 0.02, offZ + h - px * 0.03, { italic: true, colour: '#3d6577', align: 'right', size: 0.022 });

  // The title, the scale and north.
  g.textBaseline = 'middle';
  label(R.name, offX, margin * 0.5, { size: 0.024 });
  const bar = (R.sizeX > 1500 ? 500 : 50) / scale;
  const bx = offX + w - bar - px * 0.07;
  const by = margin * 0.5;
  g.strokeStyle = ink;
  g.lineWidth = px / 300;
  g.beginPath();
  g.moveTo(bx, by - px * 0.006);
  g.lineTo(bx, by + px * 0.006);
  g.lineTo(bx + bar, by + px * 0.006);
  g.lineTo(bx + bar, by - px * 0.006);
  g.stroke();
  label(R.sizeX > 1500 ? '500 m' : '50 m', bx - px * 0.012, by, { size: 0.017, align: 'right' });
  // (North is up the sheet.)
  const nx = offX + w - px * 0.025;
  g.fillStyle = ink;
  g.beginPath();
  g.moveTo(nx, by - px * 0.017);
  g.lineTo(nx - px * 0.008, by + px * 0.012);
  g.lineTo(nx + px * 0.008, by + px * 0.012);
  g.fill();
  label('N', nx + px * 0.012, by, { size: 0.02 });
  g.textAlign = 'left';
  label(`Squares of ${step === 1000 ? 'one kilometre' : '100 m'}. Contours every ${M.contour} m. Black: forest tracks. Dashed: old ways. Red: roads. Green: plantation. Blue: wet ground.`, offX, size - margin * 0.08 - px * 0.006, { size: 0.0135 });

  printed = canvas;
  shared = new THREE.CanvasTexture(canvas);
  shared.colorSpace = THREE.SRGBColorSpace;
  shared.anisotropy = 8;
  return shared;
}

/** Where a place (world x, z) falls on a sheet `size` m square: across and up from its middle (m). The printing's own layout, as in `mapTexture`. */
function onSheet(x: number, z: number, size: number): [number, number] {
  const px = M.pixels;
  const margin = Math.round(px * 0.045);
  const whole = px + 2 * margin;
  const scale = Math.max(REGION.sizeX, REGION.sizeZ) / px;
  const i = margin + (px - REGION.sizeX / scale) / 2 + (x + REGION.sizeX / 2) / scale;
  const j = margin + (px - REGION.sizeZ / scale) / 2 + (z + REGION.sizeZ / 2) / scale;
  return [(i / whole - 0.5) * size, (0.5 - j / whole) * size];
}

/** A place (world x, z) as a pixel of the printed sheet. */
function sheetPx(x: number, z: number): [number, number] {
  const px = M.pixels;
  const margin = Math.round(px * 0.045);
  const scale = Math.max(REGION.sizeX, REGION.sizeZ) / px;
  return [margin + (px - REGION.sizeX / scale) / 2 + (x + REGION.sizeX / 2) / scale, margin + (px - REGION.sizeZ / scale) / 2 + (z + REGION.sizeZ / 2) / scale];
}

/** The sheets' texture: the printed map with the radio's tips pencilled on it (`markRumours`). */
function markedTexture(): THREE.CanvasTexture {
  if (marked) return marked.texture;
  mapTexture();
  const canvas = document.createElement('canvas');
  canvas.width = printed!.width;
  canvas.height = printed!.height;
  canvas.getContext('2d')!.drawImage(printed!, 0, 0);
  const texture = new THREE.CanvasTexture(canvas);
  texture.colorSpace = THREE.SRGBColorSpace;
  texture.anisotropy = 8;
  marked = { canvas, texture };
  return texture;
}

/**
 * THE RADIO'S TIPS ON THE SHEETS (change set 275; sim/rumours.ts): each heard tip pencilled as
 * the wedge it gives from the barn (or a ring), with its short line; a wreck found, a cross where
 * she lies. Redrawn only when what is heard or found changes (App.hearRadio).
 */
export function markRumours(list: Rumour[], trucks: Record<string, TruckState>): void {
  markedTexture();
  const { canvas, texture } = marked!;
  const g = canvas.getContext('2d')!;
  g.drawImage(printed!, 0, 0);
  const px = M.pixels;
  const scale = Math.max(REGION.sizeX, REGION.sizeZ) / px;
  g.lineWidth = px / 300;
  g.font = `italic bold ${Math.round(px * 0.019)}px Georgia, serif`;
  g.textAlign = 'center';
  g.textBaseline = 'middle';
  for (const r of list) {
    const t = trucks[r.truck];
    if (r.found && t) {
      // Found: a cross where she lies.
      const [a, b] = sheetPx(t.pos[0], t.pos[2]);
      const k = px * 0.009;
      g.strokeStyle = 'rgba(150,30,20,0.95)';
      g.lineWidth = px / 300;
      g.beginPath();
      g.moveTo(a - k, b - k);
      g.lineTo(a + k, b + k);
      g.moveTo(a + k, b - k);
      g.lineTo(a - k, b + k);
      g.stroke();
      g.fillStyle = 'rgba(120,25,18,0.95)';
      g.fillText(r.title.replace(/:.*/, ''), a, b - px * 0.02);
      g.lineWidth = px / 300;
      continue;
    }
    g.strokeStyle = 'rgba(40,40,60,0.95)';
    g.fillStyle = 'rgba(60,60,110,0.16)';
    g.setLineDash([px / 120, px / 170]);
    g.beginPath();
    let mid: [number, number];
    if (r.sector) {
      // (A bearing from north, clockwise, is the canvas's angle from +x less a quarter turn: north is up the sheet.)
      const [ca, cb] = sheetPx(r.sector.from[0], r.sector.from[1]);
      const [lo, hi] = r.sector.bearing.map((d) => ((d - 90) * Math.PI) / 180);
      const [near, far] = r.sector.dist.map((d) => d / scale);
      g.arc(ca, cb, far, lo, hi);
      g.arc(ca, cb, near, hi, lo, true);
      g.closePath();
      const m = (lo + hi) / 2;
      mid = [ca + Math.cos(m) * (far + px * 0.018), cb + Math.sin(m) * (far + px * 0.018)];
    } else {
      const [a, b] = sheetPx(r.x, r.z);
      g.arc(a, b, r.r / scale, 0, Math.PI * 2);
      mid = [a, b - r.r / scale - px * 0.014];
    }
    g.fill();
    g.stroke();
    g.setLineDash([]);
    g.fillStyle = 'rgba(40,40,55,0.95)';
    // (Kept wholly on the paper, however near its edge the wedge reaches.)
    const half = g.measureText(r.title).width / 2 + px * 0.01;
    g.fillText(r.title, Math.max(half, Math.min(canvas.width - half, mid[0])), Math.max(px * 0.03, Math.min(canvas.height - px * 0.03, mid[1])));
  }
  texture.needsUpdate = true;
}

/** Moves a sheet's "you are here" arrow to (x, z), pointing the way `heading` faces (rad about +y; 0 is north). */
export function markOnMap(sheet: THREE.Group, x: number, z: number, heading: number): void {
  const mark = sheet.userData.mark as THREE.Mesh;
  const half = Math.max(REGION.sizeX, REGION.sizeZ) / 2;
  const [u, v] = onSheet(Math.max(-half, Math.min(half, x)), Math.max(-half, Math.min(half, z)), sheet.userData.size as number);
  mark.position.set(u, v, 0.002);
  mark.rotation.z = heading;
}

/** A sheet of the map `size` m square, on a thin board (it faces +z, its middle at the origin). */
export function mapSheet(size: number): THREE.Group {
  const group = new THREE.Group();
  group.name = 'map';
  const board = new THREE.Mesh(new THREE.BoxGeometry(size + 0.03, size + 0.03, 0.012), new THREE.MeshLambertMaterial({ color: 0x5a4a36 }));
  board.position.z = -0.007;
  const sheet = new THREE.Mesh(new THREE.PlaneGeometry(size, size), new THREE.MeshBasicMaterial({ map: markedTexture() }));
  // "You are here": a red arrowhead (it points up the sheet, north, until turned), ringed in white.
  const s = size * M.mark;
  const arrow = new THREE.Shape([new THREE.Vector2(0, s), new THREE.Vector2(-s * 0.62, -s * 0.75), new THREE.Vector2(0, -s * 0.35), new THREE.Vector2(s * 0.62, -s * 0.75)]);
  const mark = new THREE.Mesh(new THREE.ShapeGeometry(arrow), new THREE.MeshBasicMaterial({ color: 0xd0261c }));
  const edge = new THREE.Mesh(new THREE.ShapeGeometry(arrow).scale(1.45, 1.35, 1), new THREE.MeshBasicMaterial({ color: 0xffffff }));
  edge.position.z = -0.0006;
  mark.add(edge);
  group.userData.mark = mark;
  group.userData.size = size;
  group.add(board, sheet, mark);
  return group;
}
