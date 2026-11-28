import type { Region } from './region';

/**
 * The proving ground: a flat field with three test lanes, for tuning the truck (build steps
 * 1 to 3). You start in the yard at the south end, facing north (-z).
 *
 *   Lane A (x = 0), the track: firm gravel, a long SOFT section (softness about 0.6), firm
 *     again, then a BOG in a hollow (softness up to 1) with posts and trees beyond it for
 *     the winch, and a gate at the far end.
 *   Lane B (x = +40), the hill: a 1 in 6 climb steepening to 1 in 3.5, a level top, and a
 *     1 in 5 run down. For low range and stalling.
 *   Lane C (x = -40), the rough: humps under alternate wheels (for the springs), then a
 *     SPLIT strip, mud under the right-hand wheels only (for the differential lock).
 *   Lane D (x = +90), the straight: 340 m of hard standing, dead level, for top speed and
 *     the brakes.
 *
 * The softness is "painted by hand" here as a list of brush strokes (`STROKES`): rectangles
 * with soft edges. The real place's softness map will be painted the same way over its
 * terrain (docs/LOCATION.md).
 */
const SIZE = 400;
const CELL = 2;
const SOFT_CELL = 1;

/** A brush stroke: a rectangle (centre, half sizes), fading out over `edge` m, laying down `value`. */
interface Stroke {
  x: number;
  z: number;
  hx: number;
  hz: number;
  edge: number;
  value: number;
}

/** Surfaces (firm: they set the softness low, and the colour). 1 gravel, 2 concrete. */
const SURFACES: (Stroke & { surface: 1 | 2 })[] = [
  // The yard's pad.
  { x: 0, z: 70, hx: 18, hz: 15, edge: 1, value: 0, surface: 2 },
  // Lane A: the track, the yard to the far gate.
  { x: 0, z: -50, hx: 3.2, hz: 110, edge: 1, value: 0.03, surface: 1 },
  // Across the south end to the other lanes, and each lane's own track.
  { x: 0, z: 50, hx: 46, hz: 3.2, edge: 1, value: 0.03, surface: 1 },
  { x: 40, z: -50, hx: 3.2, hz: 100, edge: 1, value: 0.03, surface: 1 },
  { x: -40, z: -30, hx: 3.2, hz: 80, edge: 1, value: 0.03, surface: 1 },
  // Lane D: the straight, hard all the way.
  { x: 90, z: -10, hx: 4, hz: 170, edge: 1, value: 0, surface: 2 },
  { x: 68, z: 50, hx: 24, hz: 3.2, edge: 1, value: 0.03, surface: 1 },
];

/** The mud, painted over the surfaces. */
const STROKES: Stroke[] = [
  // Lane A: the long soft section, softer in two patches.
  { x: 0, z: -15, hx: 11, hz: 30, edge: 4, value: 0.6 },
  { x: -1.5, z: -5, hx: 3, hz: 6, edge: 3, value: 0.7 },
  { x: 1.5, z: -30, hx: 3, hz: 6, edge: 3, value: 0.7 },
  // Lane A: the bog, with its core.
  { x: 0, z: -99, hx: 14, hz: 19, edge: 5, value: 0.85 },
  { x: 0, z: -100, hx: 8, hz: 12, edge: 4, value: 1.0 },
  // Lane C: mud under the right-hand wheels only (the lane's middle is x = -40).
  { x: -37.6, z: -60, hx: 2.2, hz: 18, edge: 0.4, value: 0.9 },
];

/** How much of a stroke lies at a point, 0..1. */
function coverage(s: Stroke, x: number, z: number): number {
  const ox = Math.max(0, Math.abs(x - s.x) - s.hx);
  const oz = Math.max(0, Math.abs(z - s.z) - s.hz);
  const d = Math.hypot(ox, oz);
  const t = Math.max(0, 1 - d / Math.max(0.01, s.edge));
  return t * t * (3 - 2 * t);
}

/** Smooth value noise, 0..1, the same everywhere it is asked (no random numbers at run time). */
function noise(x: number, z: number): number {
  const xi = Math.floor(x);
  const zi = Math.floor(z);
  const fx = x - xi;
  const fz = z - zi;
  const h = (a: number, b: number) => {
    const s = Math.sin(a * 127.1 + b * 311.7) * 43758.5453;
    return s - Math.floor(s);
  };
  const u = fx * fx * (3 - 2 * fx);
  const v = fz * fz * (3 - 2 * fz);
  return (h(xi, zi) * (1 - u) + h(xi + 1, zi) * u) * (1 - v) + (h(xi, zi + 1) * (1 - u) + h(xi + 1, zi + 1) * u) * v;
}

const smooth = (t: number) => {
  const c = Math.max(0, Math.min(1, t));
  return c * c * (3 - 2 * c);
};

/** The hill's height along lane B (z going north, i.e. falling). */
function hillProfile(z: number): number {
  // South foot at z = 25; 1 in 6 to z = -5 (5 m up); 1 in 3.5 to z = -25 (5.7 m more);
  // level to z = -55; 1 in 5 down to z = -108.5.
  if (z > 25) return 0;
  if (z > -5) return (25 - z) / 6;
  if (z > -25) return 5 + (-5 - z) / 3.5;
  if (z > -55) return 5 + 20 / 3.5;
  const top = 5 + 20 / 3.5;
  return Math.max(0, top - (-55 - z) / 5);
}

function height(x: number, z: number): number {
  // The field rolls a little everywhere (so she is never on a billiard table), except the yard.
  const yard = coverage({ x: 0, z: 70, hx: 20, hz: 17, edge: 8, value: 0 }, x, z);
  const straight = coverage({ x: 90, z: -10, hx: 5, hz: 172, edge: 6, value: 0 }, x, z);
  let h = (noise(x / 23, z / 23) - 0.5) * 0.5 * (1 - yard) * (1 - straight);
  // Lane B: the hill, 16 m wide on top, its sides falling away over 10 m.
  const across = 1 - smooth((Math.abs(x - 40) - 8) / 10);
  // Its changes of slope are rounded off a little by averaging along the lane.
  const hill = (hillProfile(z - 2) + 2 * hillProfile(z) + hillProfile(z + 2)) / 4;
  h += hill * across;
  // Lane A: the bog lies in a hollow, 1.1 m down.
  h -= 1.1 * coverage({ x: 0, z: -99, hx: 9, hz: 14, edge: 14, value: 0 }, x, z);
  // Lane C: humps 0.28 m high every 7 m, under the left wheels then the right.
  if (z < 36 && z > -22 && Math.abs(x + 40) < 4) {
    const phase = (36 - z) / 7;
    const side = Math.floor(phase) % 2 === 0 ? -1 : 1;
    const along = Math.sin((phase - Math.floor(phase)) * Math.PI) ** 2;
    const lateral = smooth(1 - Math.abs(x + 40 - side * 0.95) / 1.3);
    h += 0.28 * along * lateral;
  }
  return h;
}

export function provingGround(): Region {
  const n = SIZE / CELL + 1;
  const heights = new Float32Array(n * n);
  for (let row = 0; row < n; row++) {
    for (let col = 0; col < n; col++) heights[row * n + col] = height(-SIZE / 2 + col * CELL, -SIZE / 2 + row * CELL);
  }
  const softN = SIZE / SOFT_CELL + 1;
  const softness = new Uint8Array(softN * softN);
  const surface = new Uint8Array(softN * softN);
  for (let row = 0; row < softN; row++) {
    for (let col = 0; col < softN; col++) {
      const x = -SIZE / 2 + col * SOFT_CELL;
      const z = -SIZE / 2 + row * SOFT_CELL;
      // Pasture: firm, a little softer here and there.
      let s = 0.06 + 0.06 * noise(x / 9 + 40, z / 9);
      let kind = 0;
      for (const f of SURFACES) {
        const c = coverage(f, x, z);
        s += (f.value - s) * c;
        if (c > 0.5) kind = f.surface;
      }
      for (const m of STROKES) {
        const c = coverage(m, x, z);
        // Mud is never even: firmer and softer spots a few metres across.
        const v = m.value * (0.88 + 0.24 * noise(x / 2.7 + 9, z / 2.7 + 3));
        if (c > 0) s = Math.max(s, s + (v - s) * c);
        if (c > 0.5) kind = 0;
      }
      softness[row * softN + col] = Math.round(Math.max(0, Math.min(1, s)) * 255);
      surface[row * softN + col] = kind;
    }
  }
  return {
    id: 'proving',
    name: 'The proving ground',
    sizeX: SIZE,
    sizeZ: SIZE,
    cell: CELL,
    nx: n,
    nz: n,
    heights,
    softCell: SOFT_CELL,
    softNx: softN,
    softNz: softN,
    softness,
    surface,
    bareSoft: true,
    lost: null,
    jobs: [],
    rocks: [],
    places: [],
    buildings: [],
    streams: [],
    tarns: [],
    bushes: [],
    seaLevel: null,
    anchors: [
      // Beyond the bog, on firm ground: the pull straight through.
      { id: 'post-1', kind: 'post', x: -4.5, z: -126 },
      { id: 'post-2', kind: 'post', x: 4.5, z: -126 },
      { id: 'tree-1', kind: 'tree', x: 0, z: -136 },
      { id: 'tree-2', kind: 'tree', x: -11, z: -131 },
      { id: 'tree-3', kind: 'tree', x: 11, z: -131 },
      // Either side of the bog, for a pull at an angle.
      { id: 'post-3', kind: 'post', x: -17, z: -108 },
      { id: 'post-4', kind: 'post', x: 17, z: -108 },
      // Past the soft section, and at the end of the split strip.
      { id: 'post-5', kind: 'post', x: 5, z: -52 },
      { id: 'post-6', kind: 'post', x: -35, z: -86 },
      // By the yard, to try the winch on firm ground.
      { id: 'post-7', kind: 'post', x: 6, z: 46 },
    ],
    signs: [
      { x: 5.5, z: 22, yaw: 0, text: 'SOFT GROUND' },
      { x: 5.5, z: -70, yaw: 0, text: 'BOG\nwinch posts beyond' },
      { x: 45.5, z: 34, yaw: 0, text: 'HILL\n1 in 6, then 1 in 3.5' },
      { x: -34.5, z: 42, yaw: 0, text: 'HUMPS\nthen mud one side' },
      { x: 96, z: 44, yaw: 0, text: 'THE STRAIGHT\nspeed and brakes' },
      { x: -8, z: 52, yaw: 0.5, text: 'A  TRACK, MUD, BOG   straight on\nB  HILL   right\nC  HUMPS, SPLIT GRIP   left\nD  THE STRAIGHT   far right' },
    ],
    gates: [
      { x: 0, z: 54, yaw: 0, width: 5 },
      { x: 0, z: -156, yaw: 0, width: 5, label: 'END' },
    ],
    trees: [],
    start: { x: 0, z: 70, yaw: 0 },
    bench: { x: -4.6, z: 71.5, yaw: Math.PI / 2 },
    shed: null,
    finish: { x: 0, z: -156, r: 14 },
    lanes: [
      { x: 0, from: 48, to: -150, off: 4.6 },
      { x: 40, from: 44, to: -108, off: 8.5 },
      { x: -40, from: 44, to: -100, off: 4.6 },
      { x: 90, from: 150, to: -170, off: 5 },
    ],
    credits: '',
  };
}
