import * as THREE from 'three';
import { CONFIG } from '../../config';

/**
 * The instrument panel's dial faces, after the old British lorries': black faces, cream
 * figures and marks, a brass-edged name, and coloured bands so the dial can be read at a
 * glance from the driver's seat (the owner: "some kind of management game style indication of
 * how you're managing your engine"): green where she is happy, amber where to take care, red
 * where to back off at once. Above three of them a warning lamp (see sim/gauges.ts).
 *
 * All five faces and the lamps' jewel are painted once into one picture, and drawn as one
 * mesh (one draw call): each face is a square of it, each lamp a small square of the jewel,
 * and a point's colour says how brightly it is lit (the faces by the panel lamps when the
 * master switch is on, a warning lamp by whether it is on).
 *
 * A needle at a share f of its scale (0..1) points 2.1 - 4.2 f radians anticlockwise from
 * straight up: 120 degrees either side of the top (view/truckView.ts turns the needles so).
 */
export interface Dial {
  id: 'rev' | 'oil' | 'temp' | 'volts' | 'fuel';
  name: string;
  unit: string;
  /** The figures round the scale: [share along it, text]. */
  figures: [number, string][];
  /** How many small marks between the ends. */
  marks: number;
  /** The coloured bands: [from, to, colour], as shares of the scale. */
  bands: [number, number, string][];
}

const GREEN = '#3f9a4a';
const AMBER = '#d9a02b';
const RED = '#c8321f';
const BLUE = '#4a7fb0';

/** The dials, their scales as the needles are driven (truckView.ts `update`). */
export function dials(): Dial[] {
  const D = CONFIG.truck.dash;
  const rev = (rpm: number) => rpm / D.revMax;
  const temp = (c: number) => (c - 40) / 80;
  const volts = (v: number) => (v - 16) / 16;
  return [
    { id: 'rev', name: 'REVS', unit: 'x 100 per min', figures: [0, 5, 10, 15, 20, 25, 30].map((n) => [rev(n * 100), String(n)] as [number, string]), marks: 30, bands: [[rev(D.revGreen[0]), rev(D.revGreen[1]), GREEN], [rev(D.revAmber), rev(D.revRed), AMBER], [rev(D.revRed), 1, RED]] },
    { id: 'oil', name: 'OIL', unit: 'lb / sq in', figures: [[0, '0'], [1 / 3, '30'], [2 / 3, '60'], [1, '90']], marks: 9, bands: [[0, D.oilWarn / 6, RED], [2.2 / 6, 5 / 6, GREEN]] },
    { id: 'temp', name: 'WATER', unit: '', figures: [[0, 'C'], [0.5, 'N'], [1, 'H']], marks: 8, bands: [[0, temp(60), BLUE], [temp(70), temp(D.tempWarn), GREEN], [temp(D.tempWarn), temp(CONFIG.truck.cooling.boilAt), AMBER], [temp(CONFIG.truck.cooling.boilAt), 1, RED]] },
    { id: 'volts', name: 'VOLTS', unit: '', figures: [[0, '16'], [0.5, '24'], [1, '32']], marks: 8, bands: [[0, volts(22), RED], [volts(24), volts(29.5), GREEN]] },
    { id: 'fuel', name: 'FUEL', unit: '', figures: [[0, 'E'], [0.5, '\u00bd'], [1, 'F']], marks: 4, bands: [[0, 0.12, RED]] },
  ];
}

const TILE = 256;
const COLS = 3;
const ROWS = 2;

/** The picture: the five faces and the jewel, each in its own square. */
function atlas(): THREE.Texture | null {
  if (typeof document === 'undefined') return null;
  const cv = document.createElement('canvas');
  cv.width = TILE * COLS;
  cv.height = TILE * ROWS;
  const g = cv.getContext('2d');
  if (!g) return null;
  const at = (f: number, r: number): [number, number] => {
    const a = 2.1 - 4.2 * f;
    return [-Math.sin(a) * r, -Math.cos(a) * r];
  };
  dials().forEach((d, i) => {
    g.save();
    g.translate((i % COLS) * TILE + TILE / 2, Math.floor(i / COLS) * TILE + TILE / 2);
    const R = TILE / 2 - 6;
    // The face: black, a thin cream ring.
    g.fillStyle = '#121311';
    g.beginPath();
    g.arc(0, 0, R, 0, Math.PI * 2);
    g.fill();
    g.strokeStyle = '#d9d2b8';
    g.lineWidth = 2;
    g.beginPath();
    g.arc(0, 0, R - 3, 0, Math.PI * 2);
    g.stroke();
    // The bands, just inside the marks. (A share f lies at canvas angle f * 4.2 - 2.1 - 90 degrees.)
    const ang = (f: number) => f * 4.2 - 2.1 - Math.PI / 2;
    g.lineWidth = 15;
    for (const [a, b, colour] of d.bands) {
      g.strokeStyle = colour;
      g.beginPath();
      g.arc(0, 0, R - 34, ang(Math.max(0, a)), ang(Math.min(1, b)));
      g.stroke();
    }
    // The marks and the figures.
    g.strokeStyle = '#efe8cf';
    for (let k = 0; k <= d.marks; k++) {
      const f = k / d.marks;
      const big = d.figures.some(([ff]) => Math.abs(ff - f) < 1e-3);
      const [x0, y0] = at(f, R - 8);
      const [x1, y1] = at(f, R - (big ? 26 : 18));
      g.lineWidth = big ? 5 : 2.5;
      g.beginPath();
      g.moveTo(x0, y0);
      g.lineTo(x1, y1);
      g.stroke();
    }
    g.fillStyle = '#efe8cf';
    g.textAlign = 'center';
    g.textBaseline = 'middle';
    g.font = `bold ${d.id === 'rev' ? 26 : 30}px Georgia, 'Times New Roman', serif`;
    for (const [f, text] of d.figures) {
      const [x, y] = at(f, R - 62);
      g.fillText(text, x, y);
    }
    // Its name, below the middle; what it is counted in, smaller.
    g.fillStyle = '#d8b25a';
    g.font = "bold 24px Georgia, 'Times New Roman', serif";
    g.fillText(d.name, 0, 56);
    if (d.unit) {
      g.fillStyle = '#b9b29a';
      g.font = "15px Georgia, 'Times New Roman', serif";
      g.fillText(d.unit, 0, 82);
    }
    g.restore();
  });
  // The jewel: a bright dome with a dark rim (tinted by its points' colour).
  {
    const cx = 2 * TILE + TILE / 2;
    const cy = TILE + TILE / 2;
    const grad = g.createRadialGradient(cx - 22, cy - 26, 6, cx, cy, TILE / 2 - 20);
    grad.addColorStop(0, '#ffffff');
    grad.addColorStop(0.5, '#d8d8d8');
    grad.addColorStop(1, '#8c8c8c');
    g.fillStyle = '#0c0c0c';
    g.beginPath();
    g.arc(cx, cy, TILE / 2 - 8, 0, Math.PI * 2);
    g.fill();
    g.fillStyle = grad;
    g.beginPath();
    g.arc(cx, cy, TILE / 2 - 24, 0, Math.PI * 2);
    g.fill();
  }
  const tex = new THREE.CanvasTexture(cv);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = 4;
  return tex;
}

/** A warning lamp's colour lit, and how dim it is unlit. */
const LAMP_COLOURS = { oil: 0xffb020, temp: 0xff3018, charge: 0xff3018 } as const;
export type LampId = keyof typeof LAMP_COLOURS;

/**
 * The faces and the lamps as one mesh on the dash's face (x across, y up it, z out of it).
 * `faces`: each dial's middle and radius; `lamps`: each lamp's middle. Returns the mesh and
 * a function to light it: how bright the faces are (0..1) and which lamps are on.
 */
export function dialPanel(faces: { x: number; u: number; r: number }[], lamps: { id: LampId; x: number; u: number }[], lampRadius: number): { mesh: THREE.Mesh; light: (faces: number, on: Record<LampId, boolean>) => void } {
  const pos: number[] = [];
  const uv: number[] = [];
  const col: number[] = [];
  const idx: number[] = [];
  const quad = (x: number, u: number, r: number, tile: number, lift: number): void => {
    const b = pos.length / 3;
    const tx = tile % COLS;
    const ty = Math.floor(tile / COLS);
    for (const [sx, sy] of [[-1, -1], [1, -1], [1, 1], [-1, 1]]) {
      pos.push(x + sx * r, u + sy * r, lift);
      uv.push((tx + (sx + 1) / 2) / COLS, 1 - (ty + (1 - sy) / 2) / ROWS);
      col.push(1, 1, 1);
    }
    idx.push(b, b + 1, b + 2, b, b + 2, b + 3);
  };
  faces.forEach((f, i) => quad(f.x, f.u, f.r, i, 0));
  lamps.forEach((l) => quad(l.x, l.u, lampRadius, 5, 0.001));
  const geo = new THREE.BufferGeometry();
  geo.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
  geo.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2));
  geo.setAttribute('color', new THREE.Float32BufferAttribute(col, 3));
  geo.setIndex(idx);
  // (Its facing too: the PC's soft shade, view/postChain.ts, reads every mesh's normals, and a face
  // with none came out black on a real graphics card: owner, 23 Nov 2026.)
  geo.computeVertexNormals();
  const mesh = new THREE.Mesh(geo, new THREE.MeshBasicMaterial({ map: atlas(), vertexColors: true, transparent: true, alphaTest: 0.5 }));
  mesh.name = 'dials';
  const c = geo.attributes.color as THREE.BufferAttribute;
  const tint = new THREE.Color();
  const light = (bright: number, on: Record<LampId, boolean>): void => {
    for (let i = 0; i < faces.length * 4; i++) c.setXYZ(i, bright, bright, bright);
    lamps.forEach((l, k) => {
      tint.set(LAMP_COLOURS[l.id]).multiplyScalar(on[l.id] ? 1 : 0.16 * Math.max(0.3, bright));
      for (let i = 0; i < 4; i++) c.setXYZ((faces.length + k) * 4 + i, tint.r, tint.g, tint.b);
    });
    c.needsUpdate = true;
  };
  return { mesh, light };
}
