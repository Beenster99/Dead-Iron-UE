import { CONFIG } from '../config';
import type { Region } from './region';

/**
 * THE TRIAL GROUND (owner, 25 Nov 2026: "trial sections ... with more detailed ground, so that
 * they're more of a test for the truck"; "you could just do a trial separate map to test first").
 * A quarry floor with three SECTIONS side by side, as at a European truck trial, each a winding
 * course of numbered gates north from a road along the south side, harder from west to east.
 *
 * Its ground is held every `CONFIG.trialGround.cell` m (0.5 m: an estate's is 2.5 m), so the
 * shapes a trial is made of can be built at the size of a wheel: holes under one wheel at a
 * time, rock ledges, logs, a rock garden. The wheels and the drawing read this grid as they read
 * any place's; nothing else in the game is changed for it.
 *
 * Each section is a list of ELEMENTS (`CONFIG.trialGround`), laid along its course in turn with
 * level ground between, each entered through a numbered timber gate with solid posts. How hard
 * each element is (`hard`, 0 to 1) is the section's.
 */
const TG = CONFIG.trialGround;

/** Smooth value noise, 0..1, the same everywhere it is asked. */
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

const sstep = (t: number): number => {
  const c = Math.max(0, Math.min(1, t));
  return c * c * (3 - 2 * c);
};
const mix = (r: readonly number[], t: number): number => r[0] + (r[1] - r[0]) * t;
/** A repeatable number 0..1 from three whole numbers (for the rock garden's rocks). */
const hash = (a: number, b: number, c: number): number => {
  const s = Math.sin(a * 12.9898 + b * 78.233 + c * 37.719) * 43758.5453;
  return s - Math.floor(s);
};

type P2 = [number, number];
interface Element {
  kind: string;
  /** Where along the course it starts and ends (m). */
  from: number;
  to: number;
}
interface Section {
  name: string;
  hard: number;
  pts: P2[];
  elements: Element[];
}

/** How long an element is along the course (m). */
function lengthOf(kind: string, hard: number): number {
  if (kind === 'twister') return 3 + (TG.twister.holes - 1) * TG.twister.pitch + TG.twister.radius;
  if (kind === 'steps') return 2 + 2 * TG.steps.count * TG.steps.run + TG.steps.top;
  if (kind === 'logs') return 3 + (TG.logs.count - 1) * TG.logs.pitch;
  if (kind === 'rocks') return TG.rocks.length;
  if (kind === 'mound') return 4 + (2 * mix(TG.mound.height, hard)) / mix(TG.mound.grade, hard) + TG.mound.top;
  if (kind === 'camber') return TG.camber.hold + 2 * TG.camber.ramp;
  if (kind === 'mud') return TG.mud.length + 4;
  return TG.ditch.width + 2;
}

/**
 * The height an element adds at `s` m along it and `t` m to the left of the course's middle
 * (`L` its length, `k` which section, for the rock garden's own rocks).
 */
function shape(e: Element, s: number, t: number, hard: number, k: number): number {
  const L = e.to - e.from;
  if (e.kind === 'twister') {
    // Holes in the wheel lines, left and right in turn: one wheel drops in, the diagonal one lifts.
    const W = TG.twister;
    let h = 0;
    for (let i = 0; i < W.holes; i++) {
      const r = Math.hypot(s - (1.5 + i * W.pitch), t - (i % 2 ? 1 : -1) * W.line);
      if (r < W.radius) h = Math.min(h, (-mix(W.depth, hard) * (1 + Math.cos((Math.PI * r) / W.radius))) / 2);
    }
    return h;
  }
  if (e.kind === 'steps') {
    // Rock ledges up, a flat top, and down again: each riser sharp (as sharp as the grid holds).
    const S = TG.steps;
    const rise = mix(S.rise, hard);
    let h = 0;
    for (let j = 0; j < S.count; j++) {
      h += rise * sstep((s - (1 + j * S.run)) / 0.3);
      h -= rise * sstep((s - (1 + S.count * S.run + S.top + j * S.run)) / 0.3);
    }
    return h;
  }
  if (e.kind === 'logs') {
    // Half-round humps across the course, as logs laid over it.
    const G = TG.logs;
    let h = 0;
    for (let j = 0; j < G.count; j++) {
      const u = (s - (1.5 + j * G.pitch)) / (G.width / 2);
      if (Math.abs(u) < 1) h = Math.max(h, mix(G.height, hard) * Math.sqrt(1 - u * u));
    }
    return h;
  }
  if (e.kind === 'rocks') {
    // A rock garden: rounded rocks in the ground, the same every time (by the section and the rock's number).
    const R = TG.rocks;
    let h = 0;
    for (let j = 0; j < R.count; j++) {
      const rs = 1 + hash(k, j, 1) * (L - 2);
      const rt = (hash(k, j, 2) * 2 - 1) * 2.3;
      const rr = mix(R.radius, hash(k, j, 3));
      const r = Math.hypot(s - rs, t - rt);
      if (r < rr) h = Math.max(h, (mix(R.height, hard) * (0.7 + 0.3 * hash(k, j, 4)) * (1 + Math.cos((Math.PI * r) / rr))) / 2);
    }
    return h;
  }
  if (e.kind === 'mound') {
    // An earth mound with steep faces; its crest and feet rounded over a metre and a half (or a long truck's belly would be cut in two).
    const M = TG.mound;
    const H = mix(M.height, hard);
    const g = mix(M.grade, hard);
    const raw = (u: number): number => Math.max(0, Math.min(H, g * (u - 2), g * (L - 2 - u)));
    let sum = 0;
    for (let d = -1.5; d <= 1.5001; d += 0.25) sum += raw(s + d);
    return sum / 13;
  }
  if (e.kind === 'camber') {
    // The course tilted across, eased in and out.
    const C = TG.camber;
    return mix(C.tilt, hard) * t * sstep(s / C.ramp) * sstep((L - s) / C.ramp);
  }
  if (e.kind === 'mud') return -TG.mud.depth * sstep(s / 2) * sstep((L - s) / 2) * (1 - Math.min(1, (t / 3.2) ** 2));
  // A ditch across: a V from lip to lip.
  return -mix(TG.ditch.depth, hard) * Math.max(0, 1 - Math.abs(s - L / 2) / (TG.ditch.width / 2));
}

/** The sections as laid (for the tests and tools: each one's line, how hard, and its elements in order, metres along it). */
export const TRIAL_SECTIONS: { name: string; hard: number; pts: [number, number][]; elements: { kind: string; from: number; to: number }[] }[] = [];

export function trialGround(): Region {
  const SIZE = TG.size;
  const CELL = TG.cell;
  const half = SIZE / 2;
  const n = Math.round(SIZE / CELL) + 1;

  // The sections: each north from the road, winding to either side.
  const sections: Section[] = TG.sections.map((d, k) => {
    const pts: P2[] = [];
    for (let z = TG.road; z >= -TG.end; z -= 0.5) {
      const u = TG.road - z;
      pts.push([d.x + TG.swing * Math.sin((2 * Math.PI * u) / TG.wave + k) * sstep(u / 12), z]);
    }
    // (Points a metre apart along the line itself.)
    const line: P2[] = [pts[0]];
    let carry = 0;
    for (let i = 1; i < pts.length; i++) {
      const a = pts[i - 1];
      const b = pts[i];
      const l = Math.hypot(b[0] - a[0], b[1] - a[1]);
      let at = 1 - carry;
      while (at <= l) {
        line.push([a[0] + ((b[0] - a[0]) * at) / l, a[1] + ((b[1] - a[1]) * at) / l]);
        at += 1;
      }
      carry = l - (at - 1);
    }
    let from: number = TG.first;
    const elements: Element[] = [];
    for (const kind of d.elements) {
      const len = lengthOf(kind, d.hard);
      if (from + len > line.length - 4) break;
      elements.push({ kind, from, to: from + len });
      from += len + TG.gap;
    }
    return { name: d.name, hard: d.hard, pts: line, elements };
  });

  TRIAL_SECTIONS.length = 0;
  TRIAL_SECTIONS.push(...sections);
  // Every grid point near a section's line: which section, how far along (m) and how far to its left (m).
  const which = new Int8Array(n * n).fill(-1);
  const along = new Float32Array(n * n);
  const across = new Float32Array(n * n);
  const nearest = new Float32Array(n * n).fill(1e6);
  const reach = 12;
  sections.forEach((sec, k) => {
    const p = sec.pts;
    for (let i = 0; i < p.length; i++) {
      const [px, pz] = p[i];
      const a = p[Math.max(0, i - 1)];
      const b = p[Math.min(p.length - 1, i + 1)];
      const l = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1;
      const dx = (b[0] - a[0]) / l;
      const dz = (b[1] - a[1]) / l;
      const c0 = Math.round((px + half) / CELL);
      const r0 = Math.round((pz + half) / CELL);
      const span = Math.ceil(reach / CELL);
      for (let r = Math.max(0, r0 - span); r <= Math.min(n - 1, r0 + span); r++) {
        for (let c = Math.max(0, c0 - span); c <= Math.min(n - 1, c0 + span); c++) {
          const x = -half + c * CELL - px;
          const z = -half + r * CELL - pz;
          const d = Math.hypot(x, z);
          const j = r * n + c;
          if (d > reach || d >= nearest[j]) continue;
          nearest[j] = d;
          which[j] = k;
          along[j] = i;
          // (To the left of the way she goes: the course runs north, so her left is west.)
          across[j] = x * dz - z * dx;
        }
      }
    }
  });

  const heights = new Float32Array(n * n);
  const softness = new Uint8Array(n * n);
  const surface = new Uint8Array(n * n);
  for (let r = 0; r < n; r++) {
    for (let c = 0; c < n; c++) {
      const i = r * n + c;
      const x = -half + c * CELL;
      const z = -half + r * CELL;
      // The quarry's floor, rolling a little; its faces rising at the edge.
      const edge = Math.max(Math.abs(x), Math.abs(z)) - (half - TG.rim.from);
      let h = TG.base + (noise(x / 17, z / 17) - 0.5) * 0.6 + TG.rim.height * sstep(edge / TG.rim.from) + (noise(x / 5 + 7, z / 5) - 0.5) * 2 * sstep(edge / 4);
      // (The floor grassed over; the courses gravel, as an estate's tracks are, so they and what is in them stand out.)
      let s = 0.12 + 0.08 * noise(x / 7 + 20, z / 7);
      let kind = 0;
      // The road along the south side, and the yard.
      const road = Math.abs(z - TG.road - 4) < 4 && Math.abs(x) < TG.sections[TG.sections.length - 1].x + 6;
      const yard = Math.abs(x) < 16 && z > TG.road + 4 && z < TG.road + 26;
      if (road || yard) {
        h = TG.base;
        s = 0.04;
        kind = yard ? 2 : 1;
      }
      const k = which[i];
      if (k >= 0) {
        const t = across[i];
        const sec = sections[k];
        const lane = 1 - sstep((Math.abs(t) - 3.4) / 2);
        // The course itself level (its rolls smoothed away), and gravel.
        h = h * (1 - lane) + TG.base * lane;
        if (Math.abs(t) < 3.4) {
          kind = 1;
          s = 0.06;
        }
        for (const e of sec.elements) {
          const sAt = along[i] - e.from;
          if (sAt < 0 || sAt > e.to - e.from) continue;
          // (Each element is the course's own, fading out over a metre and a half beyond its edge; but a
          // mound is a broad bank, full height a metre beyond the course and falling away over 6 m
          // more, or she would be perched on a ridge with a drop either side.)
          const fade = e.kind === 'mound' ? 1 - sstep((Math.abs(t) - 4.5) / 6) : 1 - sstep((Math.abs(t) - 3.2) / 1.3);
          if (fade > 0) h += shape(e, sAt, Math.max(-3.4, Math.min(3.4, t)), sec.hard, k) * fade;
          if (e.kind === 'mud' && Math.abs(t) < 3.6) {
            s = Math.max(s, TG.mud.softness * sstep(sAt / 2) * sstep((e.to - e.from - sAt) / 2));
            kind = 3;
          }
        }
      }
      heights[i] = h;
      softness[i] = Math.round(Math.max(0, Math.min(1, s)) * 255);
      surface[i] = kind;
    }
  }

  // Each element entered through a numbered gate, across the course's own heading there.
  const gates: Region['gates'] = [{ x: 0, z: TG.road + 9, yaw: 0, width: 6 }];
  const anchors: Region['anchors'] = [];
  const signs: Region['signs'] = [];
  const places: Region['places'] = [];
  sections.forEach((sec, k) => {
    const yawAt = (i: number): number => {
      const a = sec.pts[Math.max(0, i - 2)];
      const b = sec.pts[Math.min(sec.pts.length - 1, i + 2)];
      return Math.atan2(-(b[0] - a[0]), -(b[1] - a[1]));
    };
    const side = (i: number, off: number): P2 => {
      const y = yawAt(i);
      const [x, z] = sec.pts[Math.min(sec.pts.length - 1, Math.max(0, i))];
      // (Her left, facing along yaw: (-cos yaw, sin yaw).)
      return [x - Math.cos(y) * off, z + Math.sin(y) * off];
    };
    sec.elements.forEach((e, j) => {
      const i = Math.round(e.from);
      gates.push({ x: sec.pts[i][0], z: sec.pts[i][1], yaw: yawAt(i), width: TG.gateWidth, label: String(j + 1) });
      // Posts to winch from beyond the mud and the mound, both sides.
      if (e.kind === 'mud' || e.kind === 'mound') {
        for (const o of [-7, 7]) {
          const [ax, az] = side(Math.round(e.to + 4), o);
          anchors.push({ id: `post-${anchors.length + 1}`, kind: 'post', x: Math.round(ax * 100) / 100, z: Math.round(az * 100) / 100 });
        }
      }
    });
    const [sx, sz] = side(2, -6);
    signs.push({ x: sx, z: sz, yaw: 0, text: `SECTION ${k + 1}\n${sec.name}` });
    places.push({ x: sec.pts[Math.floor(sec.pts.length / 2)][0], z: sec.pts[Math.floor(sec.pts.length / 2)][1], name: `Section ${k + 1}` });
  });
  gates.push({ x: 0, z: -TG.end - 6, yaw: 0, width: 6, label: 'END' });

  // Trees on the quarry's lip, for the look of it.
  const trees: Region['trees'] = [];
  for (let a = -half + 6; a < half - 6; a += 9) {
    for (const [x, z] of [[a, -half + 6], [a, half - 6], [-half + 6, a], [half - 6, a]] as P2[]) trees.push([x + (noise(a, x) - 0.5) * 4, z + (noise(z, a) - 0.5) * 4, 0.8 + 0.4 * noise(x / 3, z / 3)]);
  }

  return {
    id: 'trial',
    name: 'The trial ground',
    sizeX: SIZE,
    sizeZ: SIZE,
    cell: CELL,
    nx: n,
    nz: n,
    heights,
    softCell: CELL,
    softNx: n,
    softNz: n,
    softness,
    surface,
    bareSoft: false,
    seaLevel: null,
    anchors,
    signs,
    gates,
    trees,
    start: { x: 0, z: TG.road + 15, yaw: 0 },
    bench: { x: -9, z: TG.road + 18, yaw: Math.PI / 2 },
    shed: null,
    lost: null,
    jobs: [],
    rocks: [],
    buildings: [],
    ways: [[[-(TG.sections[TG.sections.length - 1].x + 4), TG.road + 4], [TG.sections[TG.sections.length - 1].x + 4, TG.road + 4]], ...sections.map((sec) => sec.pts)].map((w) => w as [number, number][]),
    streams: [],
    tarns: [],
    bushes: [],
    places,
    finish: { x: 0, z: -TG.end - 6, r: 14 },
    lanes: [],
    credits: '',
  };
}
