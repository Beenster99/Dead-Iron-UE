import { CONFIG } from '../config';
import type { Quat, Vec3 } from '../core/math';
import type { DigMap } from './dig';
import { specOf, type SoftSettings, type VehicleSpec } from './specs';
import { groundHeight, groundNormal, obstaclesNear, type Obstacle } from './terrain';
import { groundSoftness } from './weather';
import type { TruckState } from './world';
import { len2, len3 } from '../core/math';

/**
 * A SOFT BODY (owner, 22 Nov 2026: "soft body physics for one of the vehicles as a test. Fixed
 * timestep, a few hundred to a couple of thousand bodies, sleep anything untouched").
 * Settings: `truck.soft` (CONFIG.vehicles.scout.soft: the Scout is the test kind); tests
 * tests/softBody.test.ts.
 *
 * Her chassis stays the rigid body it always was (sim/vehicle.ts: wheels, driveline, winch).
 * Her SHELL is a lattice of nodes over her outline (`CONFIG.damage.skins.<kind>`), each a small
 * point mass:
 *
 *   - held to its HOME on the chassis by a spring and damper (stiff along her edges, where two
 *     faces meet and the sheet is folded and backed by pillars and rails; soft in a panel's
 *     middle). Each step the spring and damper are solved implicitly for the node alone (so a
 *     stiff spring on a light node is stable at the fixed step), and the same pull, the other
 *     way, is put on the chassis at the home: that is how her shell carries her on her side and
 *     stops her in a fall.
 *   - joined to its neighbours by BEAMS, stiff bars solved by XPBD (compliance in m/N): the sheet.
 *   - pushed out of the ground (with friction, the softer the more it gives), trees, rocks and
 *     other trucks, by moving it out (a position projection).
 *
 * PLASTIC: a home spring stretched beyond its yield pulls no harder; instead its home moves after
 * the node (the panel is bent for good). A beam strained beyond its yield takes its new length.
 * So a hard landing is stopped by the shell crumpling, taking (force x distance) of her energy,
 * and the shell keeps the shape. Nothing scripted: where and how deep follows from where she
 * landed and how hard.
 *
 * SLEEP. The lattice is cut into patches (`patch` m cubes in her design frame). A patch is stepped
 * only while it is near something solid (`margin`, plus how far she goes in a tick) or next to a
 * patch that is; a sleeping patch's nodes are held fixed on her where they last lay, and pull
 * nothing. A patch goes to sleep when nothing is near it and its nodes have stopped moving on her.
 * Driving along on her wheels, or flying through the air, nothing of her shell is stepped.
 *
 * What is kept where. The host's live nodes (positions, speeds, homes, beam lengths) are its own
 * (a WeakMap on the truck's state, like the damage skin's memory), not in the world state. What
 * every player sees is her bent shape, `TruckState.soft`: each moved node's change (mm), made
 * now and then from the nodes as they lie on her (net/softSync.ts sends it only when it changes).
 */

export type SoftSpec = NonNullable<VehicleSpec['soft']>;

/** A kind's soft body with its per-node numbers scaled to her nodes' mass (`nodeMass`, kg): see CONFIG.softBody. */
export type Tuned = SoftSettings & { nodeMass: number };
const tuned = new Map<string, Tuned | null>();

/**
 * A kind's soft-body settings as her nodes use them: CONFIG.softBody's per-node numbers (tuned
 * on the Scout, for a node of `refNode` kg) scaled by her own nodes' mass. A spring, its damper,
 * the ground's spring under the node and the node's mass all in the same ratio: the node's step
 * is as steady as the Scout's, and her shell, per square metre, as strong for her weight. The
 * beams' compliance goes the other way (a heavier node wants a stiffer bar to move it alike).
 * The crunch heard goes with her nodes too (the bending in it is theirs). Null: no soft body.
 */
export function tunedOf(kind: string): Tuned | null {
  if (tuned.has(kind)) return tuned.get(kind)!;
  const spec = specOf({ spec: kind });
  const S = spec.soft;
  const lat = S ? latticeOf(kind) : null;
  let out: Tuned | null = null;
  if (S && lat) {
    const nodeMass = (S.share * spec.mass) / lat.n;
    const q = nodeMass / S.refNode;
    const c = structuredClone(S) as Tuned;
    c.nodeMass = nodeMass;
    for (const sp of [c.edge, c.panel]) {
      sp.k *= q;
      sp.damp *= q;
    }
    c.ground.k *= q;
    c.ground.damp *= q;
    c.beam.compliance /= q;
    c.crunch *= q;
    out = c;
  }
  tuned.set(kind, out);
  return out;
}

/** Her lattice: made once per kind from her outline. */
export interface Lattice {
  n: number;
  /** Each node as made (design frame, m), 3 a node. */
  orig: Float64Array;
  /** The way out of her at each node (unit), 3 a node. */
  normal: Float32Array;
  /** On an edge (1) or in a panel (0). */
  edge: Uint8Array;
  beamA: Uint16Array;
  beamB: Uint16Array;
  beamL: Float32Array;
  /** Each node's patch; each patch's nodes, its centre (design frame), its reach, the patches next to it (itself among them). */
  patchOf: Uint16Array;
  patches: { nodes: number[]; c: Vec3; r: number; near: number[] }[];
  /** The beams that touch each patch's nodes. */
  patchBeams: number[][];
  /** Her shell's box (design frame): least x, y, z, most x, y, z; and its half-diagonal (m). */
  box: number[];
  radius: number;
}

const lattices = new Map<string, Lattice | null>();

/** Her outline at z: top, half-width, bottom (as sim/damage.ts reads the same stations). */
export function stationAt(st: readonly (readonly number[])[], z: number): [number, number, number] {
  if (z <= st[0][0]) return [st[0][1], st[0][2], st[0][3]];
  for (let i = 1; i < st.length; i++) {
    if (z > st[i][0]) continue;
    const a = st[i - 1];
    const b = st[i];
    const u = (z - a[0]) / Math.max(1e-6, b[0] - a[0]);
    return [a[1] + (b[1] - a[1]) * u, a[2] + (b[2] - a[2]) * u, a[3] + (b[3] - a[3]) * u];
  }
  const l = st[st.length - 1];
  return [l[1], l[2], l[3]];
}

/**
 * Her lattice (design frame), made once per kind; null for a kind with no soft body. Made as a
 * shell of a grid: every grid point inside her outline with a neighbour outside it (not below:
 * her underside is her chassis), moved out onto the outline along each such way. A node with
 * two or more ways out is on an edge.
 */
export function latticeOf(kind: string): Lattice | null {
  if (lattices.has(kind)) return lattices.get(kind)!;
  const S = specOf({ spec: kind }).soft;
  const st = CONFIG.damage.skins[kind];
  if (!S || !st?.length) {
    lattices.set(kind, null);
    return null;
  }
  const z0 = st[0][0];
  const z1 = st[st.length - 1][0];
  let hm = 0;
  let y0 = Infinity;
  let y1 = -Infinity;
  for (const s of st) {
    hm = Math.max(hm, s[2]);
    y0 = Math.min(y0, s[3]);
    y1 = Math.max(y1, s[1]);
  }
  const inside = (x: number, y: number, z: number): boolean => {
    if (z < z0 - 1e-9 || z > z1 + 1e-9) return false;
    const [top, h, bottom] = stationAt(st, z);
    return Math.abs(x) <= h + 1e-9 && y >= bottom - 1e-9 && y <= top + 1e-9;
  };
  // (A grid that has points on her widest sides and her two ends exactly.)
  const nx = Math.max(2, Math.round((2 * hm) / S.spacing)) + 1;
  const ny = Math.max(2, Math.round((y1 - y0) / S.spacing)) + 1;
  const nz = Math.max(2, Math.round((z1 - z0) / S.spacing)) + 1;
  const dx = (2 * hm) / (nx - 1);
  const dy = (y1 - y0) / (ny - 1);
  const dz = (z1 - z0) / (nz - 1);
  const ways: Vec3[] = [
    [1, 0, 0],
    [-1, 0, 0],
    [0, 1, 0],
    [0, 0, 1],
    [0, 0, -1],
  ];
  const step = [dx, dy, dz];
  const pts: number[] = [];
  const nrm: number[] = [];
  const edges: number[] = [];
  for (let i = 0; i < nx; i++)
    for (let j = 0; j < ny; j++)
      for (let k = 0; k < nz; k++) {
        const x = -hm + i * dx;
        const y = y0 + j * dy;
        const z = z0 + k * dz;
        if (!inside(x, y, z)) continue;
        let px = x;
        let py = y;
        let pz = z;
        let n0 = 0;
        let n1 = 0;
        let n2 = 0;
        let outs = 0;
        for (const w of ways) {
          const a = w[0] ? 0 : w[1] ? 1 : 2;
          const d = step[a];
          if (inside(x + w[0] * d, y + w[1] * d, z + w[2] * d)) continue;
          outs++;
          n0 += w[0];
          n1 += w[1];
          n2 += w[2];
          // (Out to her outline along that way: halved ten times.)
          let lo = 0;
          let hi = d;
          for (let b = 0; b < 10; b++) {
            const m = (lo + hi) / 2;
            if (inside(x + w[0] * m, y + w[1] * m, z + w[2] * m)) lo = m;
            else hi = m;
          }
          px += w[0] * lo;
          py += w[1] * lo;
          pz += w[2] * lo;
        }
        if (!outs) continue;
        const l = len3(n0, n1, n2) || 1;
        pts.push(px, py, pz);
        nrm.push(n0 / l, n1 / l, n2 / l);
        edges.push(outs >= 2 ? 1 : 0);
      }
  const n = pts.length / 3;
  const orig = new Float64Array(pts);
  // Beams: every pair within `reach` spacings (through a hash of cells as wide as that).
  const R = S.reach * S.spacing;
  const cell = (v: number) => Math.floor(v / R);
  const hash = new Map<string, number[]>();
  for (let i = 0; i < n; i++) {
    const key = `${cell(orig[3 * i])},${cell(orig[3 * i + 1])},${cell(orig[3 * i + 2])}`;
    const l = hash.get(key);
    if (l) l.push(i);
    else hash.set(key, [i]);
  }
  const A: number[] = [];
  const B: number[] = [];
  const L: number[] = [];
  for (let i = 0; i < n; i++) {
    const cx = cell(orig[3 * i]);
    const cy = cell(orig[3 * i + 1]);
    const cz = cell(orig[3 * i + 2]);
    for (let a = -1; a <= 1; a++)
      for (let b = -1; b <= 1; b++)
        for (let c = -1; c <= 1; c++)
          for (const j of hash.get(`${cx + a},${cy + b},${cz + c}`) ?? []) {
            if (j <= i) continue;
            const d = len3(orig[3 * i] - orig[3 * j], orig[3 * i + 1] - orig[3 * j + 1], orig[3 * i + 2] - orig[3 * j + 2]);
            if (d > R || d < 1e-4) continue;
            A.push(i);
            B.push(j);
            L.push(d);
          }
  }
  // Patches.
  const P = S.patch;
  const pkey = new Map<string, number>();
  const patches: Lattice['patches'] = [];
  const cellOf: Vec3[] = [];
  const patchOf = new Uint16Array(n);
  for (let i = 0; i < n; i++) {
    const c: Vec3 = [Math.floor(orig[3 * i] / P), Math.floor(orig[3 * i + 1] / P), Math.floor(orig[3 * i + 2] / P)];
    const key = c.join();
    let p = pkey.get(key);
    if (p === undefined) {
      p = patches.length;
      pkey.set(key, p);
      patches.push({ nodes: [], c: [0, 0, 0], r: 0, near: [] });
      cellOf.push(c);
    }
    patches[p].nodes.push(i);
    patchOf[i] = p;
  }
  patches.forEach((pt, p) => {
    for (const i of pt.nodes) for (let a = 0; a < 3; a++) pt.c[a] += orig[3 * i + a] / pt.nodes.length;
    for (const i of pt.nodes) pt.r = Math.max(pt.r, len3(orig[3 * i] - pt.c[0], orig[3 * i + 1] - pt.c[1], orig[3 * i + 2] - pt.c[2]));
    const c = cellOf[p];
    patches.forEach((_, q) => {
      const d = cellOf[q];
      if (Math.abs(c[0] - d[0]) <= 1 && Math.abs(c[1] - d[1]) <= 1 && Math.abs(c[2] - d[2]) <= 1) pt.near.push(q);
    });
  });
  const patchBeams: number[][] = patches.map(() => []);
  for (let b = 0; b < A.length; b++) {
    const pa = patchOf[A[b]];
    const pb = patchOf[B[b]];
    patchBeams[pa].push(b);
    if (pb !== pa) patchBeams[pb].push(b);
  }
  const box = [Infinity, Infinity, Infinity, -Infinity, -Infinity, -Infinity];
  for (let i = 0; i < n; i++)
    for (let a = 0; a < 3; a++) {
      box[a] = Math.min(box[a], orig[3 * i + a]);
      box[a + 3] = Math.max(box[a + 3], orig[3 * i + a]);
    }
  const radius = len3(box[3] - box[0], box[4] - box[1], box[5] - box[2]) / 2;
  const lat: Lattice = { box, radius, n, orig, normal: new Float32Array(nrm), edge: new Uint8Array(edges), beamA: new Uint16Array(A), beamB: new Uint16Array(B), beamL: new Float32Array(L), patchOf, patches, patchBeams };
  lattices.set(kind, lat);
  return lat;
}

/** The host's live shell of one truck. */
interface Live {
  /** Each node's home on her (design frame, m). */
  home: Float64Array;
  /** Where each node lies on her (design frame): kept up to date for sleeping nodes, the shape as bent. */
  rest: Float64Array;
  /** World place and speed of the awake nodes. */
  x: Float64Array;
  v: Float64Array;
  /** A scratch copy of the awake nodes' places at the step's start, and before the sheet's pull. */
  x0: Float64Array;
  xb: Float64Array;
  /** The ground's height under each awake node this step. */
  gy: Float64Array;
  /** The way out of what each node was pushed out of this step, and how hard (N; 0: nothing). */
  cn: Float32Array;
  fn: Float32Array;
  /** How deep each node was in the ground when she was made or moved (m): let off while she settles. */
  sunk: Float32Array;
  /** Each beam's length now (plastic), and its XPBD multiplier this step. */
  L: Float32Array;
  lambda: Float32Array;
  /** Scratch: each beam done this pass. */
  done: Uint8Array;
  awake: Uint8Array;
  /** Steps each awake patch has been quiet. */
  quiet: Uint16Array;
  /** Her shape as last published (`TruckState.soft`): if her state carries another, she was put back (a new game): made again. */
  published: number[] | undefined;
  /** Bent since the last publish; time since it (s); age (s: nothing bends in the first `settle`). */
  bent: boolean;
  since: number;
  age: number;
  /** Bending done since `takeCrunch` (J). */
  work: number;
  /** Where she was at the last step (a jump means she was moved: recovered, put on a deck). */
  last: Vec3;
  /** Steps taken: how many nodes were stepped (for the readout and the tests); calls made. */
  stepped: number;
  calls: number;
}
const lives = new WeakMap<TruckState, Live>();

function liveOf(t: TruckState, lat: Lattice): Live {
  let L = lives.get(t);
  if (L && L.published === t.soft) return L;
  const n = lat.n;
  const home = new Float64Array(lat.orig);
  const s = t.soft ?? [];
  for (let k = 0; k + 3 < s.length; k += 4) {
    const i = s[k];
    if (i < 0 || i >= n) continue;
    home[3 * i] += s[k + 1] / 1000;
    home[3 * i + 1] += s[k + 2] / 1000;
    home[3 * i + 2] += s[k + 3] / 1000;
  }
  const beams = lat.beamA.length;
  const len = new Float32Array(beams);
  for (let b = 0; b < beams; b++) {
    const i = lat.beamA[b];
    const j = lat.beamB[b];
    len[b] = len3(home[3 * i] - home[3 * j], home[3 * i + 1] - home[3 * j + 1], home[3 * i + 2] - home[3 * j + 2]);
  }
  L = {
    home,
    rest: new Float64Array(home),
    x: new Float64Array(3 * n),
    v: new Float64Array(3 * n),
    x0: new Float64Array(3 * n),
    xb: new Float64Array(3 * n),
    gy: new Float64Array(n),
    cn: new Float32Array(3 * n),
    fn: new Float32Array(n),
    sunk: new Float32Array(n),
    L: len,
    lambda: new Float32Array(beams),
    done: new Uint8Array(beams),
    awake: new Uint8Array(lat.patches.length),
    quiet: new Uint16Array(lat.patches.length),
    published: t.soft,
    bent: false,
    since: 0,
    age: 0,
    work: 0,
    last: [t.pos[0], t.pos[1], t.pos[2]],
    stepped: 0,
    calls: 0,
  };
  lives.set(t, L);
  return L;
}

/** The chassis's pose for a step: where her centre of mass is, her turning, her speed. */
export interface Chassis {
  pos: { x: number; y: number; z: number };
  quat: { x: number; y: number; z: number; w: number };
  vel: { x: number; y: number; z: number };
  angVel: { x: number; y: number; z: number };
  /** Her centre of mass in her design frame. */
  com: { x: number; y: number; z: number };
}

// Scratch (the step makes no garbage).
const M = new Float64Array(9);
const near: Obstacle[] = [];
const solid: { x: number; z: number; r: number }[] = [];
const gn: [number, number, number] = [0, 1, 0];
const F: Vec3 = [0, 0, 0];

/** Her rotation as a matrix (row-major: world = M · design). */
function matrix(q: Chassis['quat']): void {
  const { x, y, z, w } = q;
  M[0] = 1 - 2 * (y * y + z * z);
  M[1] = 2 * (x * y - z * w);
  M[2] = 2 * (x * z + y * w);
  M[3] = 2 * (x * y + z * w);
  M[4] = 1 - 2 * (x * x + z * z);
  M[5] = 2 * (y * z - x * w);
  M[6] = 2 * (x * z - y * w);
  M[7] = 2 * (y * z + x * w);
  M[8] = 1 - 2 * (x * x + y * y);
}

/**
 * One fixed step of her shell (sim/vehicle.ts calls it in each of her steps, with her chassis as
 * it stands at the step's start). `push(f, at)`: a force on her chassis at a world point.
 * `others`: other trucks' and gates' posts. Returns how many nodes were stepped.
 */
export function stepSoft(t: TruckState, dt: number, C: Chassis, dig: DigMap | null, others: readonly { x: number; z: number; r: number }[], push: (f: Vec3, at: Vec3) => void): number {
  const S = tunedOf(t.spec);
  const lat = S ? latticeOf(t.spec) : null;
  if (!S || !lat || t.carried) return 0;
  const L = liveOf(t, lat);
  L.age += dt;
  L.since += dt;
  matrix(C.quat);
  const px = C.pos.x;
  const py = C.pos.y;
  const pz = C.pos.z;
  const cx = C.com.x;
  const cy = C.com.y;
  const cz = C.com.z;
  const wx = C.angVel.x;
  const wy = C.angVel.y;
  const wz = C.angVel.z;
  // (Moved, not driven: put back on her, nothing bent by it.)
  const jumped = len3(px - L.last[0], py - L.last[1], pz - L.last[2]) > 0.5;
  L.last[0] = px;
  L.last[1] = py;
  L.last[2] = pz;
  if (jumped) {
    L.awake.fill(0);
    L.age = 0;
  }
  const P = lat.patches;
  let anyAwake = false;
  for (let p = 0; p < P.length && !anyAwake; p++) if (L.awake[p]) anyAwake = true;
  // (All asleep, she is looked over once a tick, not in each of her steps: her margin is a tick's
  // travel. Driving along with nothing near, that is all her shell costs.)
  L.calls++;
  if (!anyAwake && !jumped && L.calls % CONFIG.tick.substeps !== 0) return (L.stepped = 0);
  const g = (x: number, z: number): number => groundHeight(x, z) + (dig ? dig.heightAt(x, z) : 0);
  // A design-frame point to world (into `out` at `o`).
  const toWorld = (d: Float64Array, i: number, out: Float64Array | Vec3, o: number): void => {
    const ax = d[3 * i] - cx;
    const ay = d[3 * i + 1] - cy;
    const az = d[3 * i + 2] - cz;
    out[o] = px + M[0] * ax + M[1] * ay + M[2] * az;
    out[o + 1] = py + M[3] * ax + M[4] * ay + M[5] * az;
    out[o + 2] = pz + M[6] * ax + M[7] * ay + M[8] * az;
  };
  const speed = len3(C.vel.x, C.vel.y, C.vel.z) + len3(wx, wy, wz) * 2.5;
  const reachOut = S.margin + speed / CONFIG.tick.rate;
  obstaclesNear(px, pz, Math.max(6, lat.radius + 2), near);
  // (Only what could reach her shell before the next tick: trees and rocks, and other trucks' and
  // shut gates' posts, which come for the whole estate. Her box's half-diagonal and her margin.)
  const far = lat.radius + reachOut;
  for (let k = near.length - 1; k >= 0; k--) if (len2(near[k].x - px, near[k].z - pz) > near[k].r + far) near.splice(k, 1);
  solid.length = 0;
  for (const o of others) if (len2(o.x - px, o.z - pz) <= o.r + far) solid.push(o);
  others = solid;
  const W: Vec3 = [0, 0, 0];
  // ---- Wake what is near something (and its neighbours). ----
  // (First the corners of her shell's box: clear of the ground and of anything standing, with
  // nothing awake, there is nothing to look at patch by patch. Driving along, that is all she costs.)
  const wakeList: number[] = [];
  // Her box's corners are her shell's furthest points: none of them nearer the ground than her
  // margin, the ground can wake none of her.
  let groundClear = true;
  const bx = lat.box;
  for (let c = 0; c < 8 && groundClear; c++) {
    const ax = bx[c & 1 ? 3 : 0] - cx;
    const ay = bx[c & 2 ? 4 : 1] - cy;
    const az = bx[c & 4 ? 5 : 2] - cz;
    const X = px + M[0] * ax + M[1] * ay + M[2] * az;
    const Y = py + M[3] * ax + M[4] * ay + M[5] * az;
    const Z = pz + M[6] * ax + M[7] * ay + M[8] * az;
    if (Y - g(X, Z) < reachOut) groundClear = false;
  }
  // And only what stands within her box (grown by its own girth and her margin), seen from above
  // in her own frame, can wake her: a tree beside the track a metre off cannot.
  const inBox = (o: { x: number; z: number; r: number }): boolean => {
    const dx = o.x - px;
    const dz = o.z - pz;
    // (Into her design frame: the transpose of her rotation, at her centre's height.)
    const lx = M[0] * dx + M[6] * dz + cx;
    const lz = M[2] * dx + M[8] * dz + cz;
    const grow = o.r + reachOut;
    // (Tilted far over, her box seen from above is not her footprint: anything near counts.)
    if (Math.abs(M[4]) < 0.7) return true;
    return lx > bx[0] - grow && lx < bx[3] + grow && lz > bx[2] - grow && lz < bx[5] + grow;
  };
  for (let k = near.length - 1; k >= 0; k--) if (!inBox(near[k])) near.splice(k, 1);
  for (let k = others.length - 1; k >= 0; k--) if (!inBox(others[k])) solid.splice(k, 1);
  const clear = !anyAwake && groundClear && near.length + others.length === 0;
  for (let p = 0; p < P.length && !clear; p++) {
    if (L.awake[p]) continue;
    const pt = P[p];
    const ax = pt.c[0] - cx;
    const ay = pt.c[1] - cy;
    const az = pt.c[2] - cz;
    W[0] = px + M[0] * ax + M[1] * ay + M[2] * az;
    W[1] = py + M[3] * ax + M[4] * ay + M[5] * az;
    W[2] = pz + M[6] * ax + M[7] * ay + M[8] * az;
    const lift = groundClear ? Infinity : W[1] - g(W[0], W[2]);
    let close = lift < pt.r + reachOut;
    if (!close && (groundClear || lift < S.treeHeight + pt.r))
      for (let k = 0; k < near.length + others.length && !close; k++) {
        const o = k < near.length ? near[k] : others[k - near.length];
        close = len2(W[0] - o.x, W[2] - o.z) < o.r + pt.r + reachOut;
      }
    if (close) wakeList.push(p);
  }
  for (const p of wakeList) for (const q of P[p].near) wake(q);
  function wake(q: number): void {
    if (L.awake[q] === 1) {
      L.quiet[q] = 0;
      return;
    }
    L.awake[q] = 1;
    L.quiet[q] = 0;
    for (const i of P[q].nodes) {
      toWorld(L.rest, i, L.x, 3 * i);
      // (In the ground already, as she was made or moved there: let off that much while she settles.)
      L.sunk[i] = L.age < S!.settle ? Math.max(0, g(L.x[3 * i], L.x[3 * i + 2]) - L.x[3 * i + 1]) : 0;
      // (Going with her: her speed and her turning there.)
      const rx = L.x[3 * i] - px;
      const ry = L.x[3 * i + 1] - py;
      const rz = L.x[3 * i + 2] - pz;
      L.v[3 * i] = C.vel.x + wy * rz - wz * ry;
      L.v[3 * i + 1] = C.vel.y + wz * rx - wx * rz;
      L.v[3 * i + 2] = C.vel.z + wx * ry - wy * rx;
    }
  }
  if (!anyAwake && !wakeList.length) return (L.stepped = 0);

  const m = S.nodeMass;
  const inv = 1 / m;
  const nodeAwake = (i: number): boolean => L.awake[lat.patchOf[i]] === 1;
  const H: Vec3 = [0, 0, 0];
  let stepped = 0;
  // ---- Each awake node: its home spring and damper, and the ground (or a tree) under it, solved
  // together and implicitly for the node (her chassis moving on as it is going). ----
  // The ground is a stiff one-sided spring and damper along its normal (`ground.k`, `ground.damp`
  // a node), softer where the ground is soft (`give`), with friction up to `friction` of its push.
  // It must be IN the node's solve: a node is light, between her heavy chassis and the ground, and
  // moved back out of the ground after its step (a projection) its push never reaches her: on her
  // side she sank to her chassis's points. The pull on her chassis is then what the home spring
  // and damper did to the node: its change of momentum, less the ground's push (exactly, so
  // nothing is made from nowhere).
  const G = S.ground;
  // (A truck made with her shell already in the ground, on a bank, is eased out of it over her
  // first `settle` s, not kicked out at once: measured, a Scout laid on her side on a river bank
  // was thrown back onto her wheels. Only those nodes, each by as deep as it began (`sunk`): the
  // rest bear her at once. All of them eased, a Ranger made on her side on a slope fell through to
  // her hard stops and bounced off down it.)
  const fade = Math.max(0, 1 - L.age / S.settle);
  for (let p = 0; p < P.length; p++) {
    if (!L.awake[p]) continue;
    for (const i of P[p].nodes) {
      stepped++;
      const o = 3 * i;
      toWorld(L.home, i, H, 0);
      const rx = H[0] - px;
      const ry = H[1] - py;
      const rz = H[2] - pz;
      const hvx = C.vel.x + wy * rz - wz * ry;
      const hvy = C.vel.y + wz * rx - wx * rz;
      const hvz = C.vel.z + wx * ry - wy * rx;
      const sp = lat.edge[i] ? S.edge : S.panel;
      const k = sp.k;
      const c = sp.damp;
      const x = L.x[o];
      const y = L.x[o + 1];
      const z = L.x[o + 2];
      const vx = L.v[o];
      const vy = L.v[o + 1];
      const vz = L.v[o + 2];
      L.x0[o] = x;
      L.x0[o + 1] = y;
      L.x0[o + 2] = z;
      // What it is against, if anything: how deep (m, along the way out) and the way out.
      let pen = -1;
      let nx = 0;
      let ny = 1;
      let nz = 0;
      let kg = G.k;
      const ground = g(x, z);
      L.gy[i] = ground;
      if (ground - y > -G.skin) {
        groundNormal(x, z, gn);
        nx = gn[0];
        ny = gn[1];
        nz = gn[2];
        pen = Math.min(G.deepest, (ground - y - L.sunk[i] * fade) * ny);
        kg *= 1 - S.give * groundSoftness(x, z);
      } else if (y - ground < S.treeHeight)
        for (let q = 0; q < near.length + others.length; q++) {
          const ob = q < near.length ? near[q] : others[q - near.length];
          const ex = x - ob.x;
          const ez = z - ob.z;
          const d = len2(ex, ez);
          if (d >= ob.r + G.skin || d < 1e-6) continue;
          // (Another truck or a gate is only a row of fat upright posts down her middle, which her
          // shell's corners overlap where her real body would not: her shell meets one only in a
          // crash, closing on it faster than `othersSpeed` m/s; touching slowly, her rigid rub
          // points meet it as they always did. Met by her shell at any speed, a truck winched up
          // close was shoved half a metre off her handbrake. Measured, change set 177.)
          if (q >= near.length && -(vx * ex + vz * ez) / d < S.othersSpeed) continue;
          pen = Math.min(G.deepest, ob.r - d);
          nx = ex / d;
          ny = 0;
          nz = ez / d;
          break;
        }
      // m (v' - v) = dt [ -k (x' - h') - c (v' - vh) + n (kg (pen - dt v'.n) - cg v'.n) ],  x' = x + dt v'.
      const A = m + dt * dt * k + dt * c;
      const a = dt * dt * k + dt * c;
      let Rx = m * vx - dt * k * (x - H[0]) + a * hvx;
      let Ry = m * vy - dt * k * (y - H[1]) + a * hvy;
      let Rz = m * vz - dt * k * (z - H[2]) + a * hvz;
      let ux = Rx / A;
      let uy = Ry / A;
      let uz = Rz / A;
      let fn = 0;
      let wx0 = ux;
      let wy0 = uy;
      let wz0 = uz;
      if (pen > -G.skin) {
        const b = dt * dt * kg + dt * G.damp;
        const Rn0 = dt * kg * pen;
        Rx += Rn0 * nx;
        Ry += Rn0 * ny;
        Rz += Rn0 * nz;
        // (A I + b n n)^-1 R = (R - b/(A + b) n (n.R)) / A
        const nr = Rx * nx + Ry * ny + Rz * nz;
        const f = b / (A + b);
        const tx = (Rx - f * nr * nx) / A;
        const ty = (Ry - f * nr * ny) / A;
        const tz = (Rz - f * nr * nz) / A;
        const vn = tx * nx + ty * ny + tz * nz;
        // (Only if it still presses at the step's end: the ground pushes, it never pulls.)
        fn = kg * (pen - dt * vn) - G.damp * vn;
        if (fn > 0) {
          ux = tx;
          uy = ty;
          uz = tz;
          wx0 = tx;
          wy0 = ty;
          wz0 = tz;
          {
            // Friction: its speed along the ground stopped, so far as `friction` of the push can.
            let sx = ux - vn * nx;
            let sy = uy - vn * ny;
            let sz = uz - vn * nz;
            const sl = len3(sx, sy, sz);
            if (sl > 1e-9) {
              const cut = Math.min(sl, (S.friction * fn * dt) / m) / sl;
              sx *= cut;
              sy *= cut;
              sz *= cut;
              ux -= sx;
              uy -= sy;
              uz -= sz;
            }
          }
        } else fn = 0;
      }
      // (Its push and the way out, for the friction at the step's end: after the sheet has pulled it too.)
      L.fn[i] = fn;
      if (fn > 0) {
        L.cn[o] = nx;
        L.cn[o + 1] = ny;
        L.cn[o + 2] = nz;
      }
      L.v[o] = ux;
      L.v[o + 1] = uy;
      L.v[o + 2] = uz;
      L.x[o] = x + ux * dt;
      L.x[o + 1] = y + uy * dt;
      L.x[o + 2] = z + uz * dt;
      // The home spring's pull on the node this step: its change of momentum in the solve (before
      // the friction, which is the ground's), less the ground's push. Her chassis: the other way.
      // So her chassis, the node and the ground between them keep their momentum exactly.
      F[0] = fn * nx - (m * (wx0 - vx)) / dt;
      F[1] = fn * ny - (m * (wy0 - vy)) / dt;
      F[2] = fn * nz - (m * (wz0 - vz)) / dt;
      push(F, H);
    }
  }
  // (Where each awake node stands before the sheet pulls on it: the friction after it holds back only what the sheet moved.)
  for (let p = 0; p < P.length; p++) {
    if (!L.awake[p]) continue;
    for (const i of P[p].nodes) {
      L.xb[3 * i] = L.x[3 * i];
      L.xb[3 * i + 1] = L.x[3 * i + 1];
      L.xb[3 * i + 2] = L.x[3 * i + 2];
    }
  }
  // ---- The sheet (beams, XPBD), `iterations` passes. ----
  const B = lat.beamA.length;
  L.lambda.fill(0);
  const alpha = S.beam.compliance / (dt * dt);
  const done = L.done;
  for (let it = 0; it < S.iterations; it++) {
    done.fill(0);
    for (let p = 0; p < P.length; p++) {
      if (!L.awake[p]) continue;
      for (const b of lat.patchBeams[p]) {
        if (done[b]) continue;
        done[b] = 1;
        const i = lat.beamA[b];
        const j = lat.beamB[b];
        // (Only between two awake nodes. A beam out to a sleeping patch is left alone until that
        // patch wakes: an awake patch is held to her by its home springs alone at its edge, and
        // the patches next to one touching anything are always awake, so that edge is a patch
        // away from where she is being bent.)
        if (!nodeAwake(i) || !nodeAwake(j)) continue;
        const ex = L.x[3 * i] - L.x[3 * j];
        const ey = L.x[3 * i + 1] - L.x[3 * j + 1];
        const ez = L.x[3 * i + 2] - L.x[3 * j + 2];
        const d = len3(ex, ey, ez);
        if (d < 1e-9) continue;
        const Cn = d - L.L[b];
        const dl = (-Cn - alpha * L.lambda[b]) / (2 * inv + alpha);
        L.lambda[b] += dl;
        const s = (inv * dl) / d;
        L.x[3 * i] += s * ex;
        L.x[3 * i + 1] += s * ey;
        L.x[3 * i + 2] += s * ez;
        L.x[3 * j] -= s * ex;
        L.x[3 * j + 1] -= s * ey;
        L.x[3 * j + 2] -= s * ez;
      }
    }
  }
  // ---- Friction, the second half: what the sheet's pull dragged each touching node along what it
  // touches, held back so far as `friction` of its push can. (Friction only before the beams left
  // the sheet free to drag touching nodes along the ground, and a Ranger on her side was dragged
  // 5 m by a hand winch; friction on everything after them pinned her roof's edge as she rocked
  // landing, and a 30 cm drop bent it. Measured, change set 177.) ----
  for (let p = 0; p < P.length; p++) {
    if (!L.awake[p]) continue;
    for (const i of P[p].nodes) {
      const fn = L.fn[i];
      if (!(fn > 0)) continue;
      L.fn[i] = 0;
      const o = 3 * i;
      const nx = L.cn[o];
      const ny = L.cn[o + 1];
      const nz = L.cn[o + 2];
      // (What the sheet dragged it along what it touches, since the ground's friction already met the
      // rest. But a node RESTING on it, sliding slower than `stickSpeed`, is held to its spot outright,
      // so far as its friction goes, as her chassis's points always were: let slip a little each step,
      // a wreck lying in a burn's current crept down it for good and never slept. Measured.)
      const slow = len3(L.x[o] - L.x0[o], L.x[o + 1] - L.x0[o + 1], L.x[o + 2] - L.x0[o + 2]) < S.stickSpeed * dt;
      const from = slow ? L.x0 : L.xb;
      let dx = L.x[o] - from[o];
      let dy = L.x[o + 1] - from[o + 1];
      let dz = L.x[o + 2] - from[o + 2];
      const dn = dx * nx + dy * ny + dz * nz;
      dx -= dn * nx;
      dy -= dn * ny;
      dz -= dn * nz;
      const dl = len3(dx, dy, dz);
      if (dl < 1e-12) continue;
      const cut = Math.min(dl, (S.friction * fn * dt * dt) / m) / dl;
      L.x[o] -= dx * cut;
      L.x[o + 1] -= dy * cut;
      L.x[o + 2] -= dz * cut;
    }
  }
  // ---- Speeds, the pull on her, bending, sleep. ----
  const settled = L.age >= S.settle;
  for (let p = 0; p < P.length; p++) {
    if (!L.awake[p]) continue;
    let quiet = true;
    for (const i of P[p].nodes) {
      const o = 3 * i;
      for (let ax = 0; ax < 3; ax++) L.v[o + ax] = (L.x[o + ax] - L.x0[o + ax]) / dt;
      toWorld(L.home, i, H, 0);
      const rx = H[0] - px;
      const ry = H[1] - py;
      const rz = H[2] - pz;
      const hvx = C.vel.x + wy * rz - wz * ry;
      const hvy = C.vel.y + wz * rx - wx * rz;
      const hvz = C.vel.z + wx * ry - wy * rx;
      const sp = lat.edge[i] ? S.edge : S.panel;
      // (The home where it is at the step's END: the node has been moved through the step, her
      // chassis will be. Against the home at the start the node would always seem to lag, and
      // that lag, felt by her chassis, is a damper strong enough to shake her to pieces.)
      H[0] += hvx * dt;
      H[1] += hvy * dt;
      H[2] += hvz * dt;
      const ex = L.x[o] - H[0];
      const ey = L.x[o + 1] - H[1];
      const ez = L.x[o + 2] - H[2];
      // Bent: the home follows the node, so the spring is never stretched past its yield. Sheet
      // metal bends easily pushed straight in and hardly at all along its own surface: the stretch
      // along the way out of her there (her node's normal) yields at `yield`, the rest only at
      // `shear` times it. (Alike every way, a Scout dropped 30 cm on her roof bent 11 cm: her roof's
      // edge held by the ground's friction while she rocked, sheared sideways. Measured.)
      const nx0 = lat.normal[o];
      const ny0 = lat.normal[o + 1];
      const nz0 = lat.normal[o + 2];
      const wnx = M[0] * nx0 + M[1] * ny0 + M[2] * nz0;
      const wny = M[3] * nx0 + M[4] * ny0 + M[5] * nz0;
      const wnz = M[6] * nx0 + M[7] * ny0 + M[8] * nz0;
      const en = ex * wnx + ey * wny + ez * wnz;
      const tx = ex - en * wnx;
      const ty = ey - en * wny;
      const tz = ez - en * wnz;
      const et = len3(tx, ty, tz);
      const yld = sp.yield * S.strength;
      const overN = Math.abs(en) - yld;
      const overT = et - yld * S.shear;
      if (settled && (overN > 0 || overT > 0)) {
        // (How far the home goes, world frame: in or out along the normal, and along the sheet.)
        let mx = 0;
        let my = 0;
        let mz = 0;
        if (overN > 0) {
          const sgn = Math.sign(en) * overN;
          mx += wnx * sgn;
          my += wny * sgn;
          mz += wnz * sgn;
          L.work += sp.k * yld * overN;
        }
        if (overT > 0) {
          mx += (tx / et) * overT;
          my += (ty / et) * overT;
          mz += (tz / et) * overT;
          L.work += sp.k * yld * S.shear * overT;
        }
        // (Into her design frame: the transpose of her rotation.)
        const hx = L.home[o] + M[0] * mx + M[3] * my + M[6] * mz;
        const hy = L.home[o + 1] + M[1] * mx + M[4] * my + M[7] * mz;
        const hz = L.home[o + 2] + M[2] * mx + M[5] * my + M[8] * mz;
        // (No further than `room` from where she was made: what is behind the panel.)
        const ox = hx - lat.orig[o];
        const oy = hy - lat.orig[o + 1];
        const oz = hz - lat.orig[o + 2];
        const ol = len3(ox, oy, oz);
        const f = ol > S.room ? S.room / ol : 1;
        L.home[o] = lat.orig[o] + ox * f;
        L.home[o + 1] = lat.orig[o + 1] + oy * f;
        L.home[o + 2] = lat.orig[o + 2] + oz * f;
        L.bent = true;
      }
      if (quiet) {
        const rel = len3(L.v[o] - hvx, L.v[o + 1] - hvy, L.v[o + 2] - hvz);
        if (rel > S.sleepSpeed || L.x[o + 1] - L.gy[i] < S.margin) quiet = false;
      }
    }
    if (quiet && !wakeList.includes(p)) L.quiet[p]++;
    else L.quiet[p] = 0;
  }
  // The beams bent: a strain past its yield is the beam's new length.
  if (settled)
    for (let b = 0; b < B; b++) {
      const i = lat.beamA[b];
      const j = lat.beamB[b];
      if (!nodeAwake(i) || !nodeAwake(j)) continue;
      const d = len3(L.x[3 * i] - L.x[3 * j], L.x[3 * i + 1] - L.x[3 * j + 1], L.x[3 * i + 2] - L.x[3 * j + 2]);
      const l = L.L[b];
      const strain = (d - l) / l;
      if (strain > S.beam.stretch) L.L[b] = d / (1 + S.beam.stretch);
      else if (strain < -S.beam.squash) L.L[b] = d / (1 - S.beam.squash);
      else continue;
      // (No more than half as long again, or half as short, as made.)
      const l0 = lat.beamL[b];
      L.L[b] = Math.min(1.5 * l0, Math.max(0.5 * l0, L.L[b]));
    }
  // Asleep: where its nodes lie on her now is where they stay.
  let slept = false;
  for (let p = 0; p < P.length; p++) {
    if (!L.awake[p]) continue;
    for (const i of P[p].nodes) restOf(L, i, C, dt);
    if (L.quiet[p] > S.sleepTicks * CONFIG.tick.substeps) {
      L.awake[p] = 0;
      L.quiet[p] = 0;
      slept = true;
    }
  }
  if (L.bent && (L.since >= S.publish || slept)) publish(t, L, lat, S);
  L.stepped = stepped;
  return stepped;
}

/** Where a node lies on her now (design frame), from its world place. */
function restOf(L: Live, i: number, C: Chassis, dt: number): void {
  const o = 3 * i;
  // (Against her as she will stand at the step's end: her pose now, moved on by her speed and turning.)
  let ax = L.x[o] - C.pos.x;
  let ay = L.x[o + 1] - C.pos.y;
  let az = L.x[o + 2] - C.pos.z;
  const { x: wx, y: wy, z: wz } = C.angVel;
  ax -= (C.vel.x + wy * az - wz * ay) * dt;
  ay -= (C.vel.y + wz * ax - wx * az) * dt;
  az -= (C.vel.z + wx * ay - wy * ax) * dt;
  L.rest[o] = C.com.x + M[0] * ax + M[3] * ay + M[6] * az;
  L.rest[o + 1] = C.com.y + M[1] * ax + M[4] * ay + M[7] * az;
  L.rest[o + 2] = C.com.z + M[2] * ax + M[5] * ay + M[8] * az;
}

/** Her shape as bent into her state: every node moved `least` or more from where it was made, in mm. */
function publish(t: TruckState, L: Live, lat: Lattice, S: SoftSpec): void {
  const out: number[] = [];
  for (let i = 0; i < lat.n; i++) {
    const dx = L.rest[3 * i] - lat.orig[3 * i];
    const dy = L.rest[3 * i + 1] - lat.orig[3 * i + 1];
    const dz = L.rest[3 * i + 2] - lat.orig[3 * i + 2];
    if (len3(dx, dy, dz) < S.least) continue;
    out.push(i, Math.round(dx * 1000), Math.round(dy * 1000), Math.round(dz * 1000));
  }
  t.soft = out;
  L.published = out;
  L.bent = false;
  L.since = 0;
}

/**
 * The HAMMER AND DOLLY on her shell (sim/restore.ts, the `hammer` at `p`, her design frame, for
 * `dt` s): every node of her shell as it now lies within `beat.reach` m of the blow is beaten back
 * toward where it was made, by up to `beat.rate` m a second (less toward the reach's edge), so a
 * deep crush takes longer than a dint. Her bent shape is her state: a new `TruckState.soft`, so
 * every player sees it, and the host's live shell is made again from it on her next step.
 * Returns how many nodes it moved (0: nothing bent there).
 */
export function beatSoft(t: TruckState, p: Vec3, dt: number): number {
  const S = specOf(t).soft;
  const lat = latticeOf(t.spec);
  if (!S || !lat || !t.soft?.length || !(dt > 0)) return 0;
  const B = S.beat;
  const out: number[] = [];
  let moved = 0;
  for (let k = 0; k + 3 < t.soft.length; k += 4) {
    const i = t.soft[k];
    let dx = t.soft[k + 1] / 1000;
    let dy = t.soft[k + 2] / 1000;
    let dz = t.soft[k + 3] / 1000;
    if (i >= 0 && i < lat.n) {
      // (Where the node lies now, bent: what the hammer meets.)
      const d = len3(lat.orig[3 * i] + dx - p[0], lat.orig[3 * i + 1] + dy - p[1], lat.orig[3 * i + 2] + dz - p[2]);
      const l = len3(dx, dy, dz);
      if (d < B.reach && l > 0) {
        const f = Math.max(0, l - B.rate * dt * (1 - d / B.reach)) / l;
        dx *= f;
        dy *= f;
        dz *= f;
        moved++;
      }
    }
    if (len3(dx, dy, dz) < S.least) continue;
    out.push(i, Math.round(dx * 1000), Math.round(dy * 1000), Math.round(dz * 1000));
  }
  if (moved) t.soft = out;
  return moved;
}

/** Whether her shell is bent anywhere (a soft-bodied kind): the hammer has work on her. */
export function softBent(t: TruckState): boolean {
  return !!specOf(t).soft && !!t.soft?.length;
}

/** Whether each truck's shell is stepped now (set by the simulation each tick: someone near her). Not set: yes. */
const active = new WeakMap<TruckState, boolean>();

/**
 * The bendable bodywork switched on or off for the whole game (the menu's Debug, on the host:
 * owner, 23 Nov 2026, the Quest's frame rate). Off, every shell is as one out of everyone's reach
 * (`setSoftActive` false): she stands on her full-size rigid points, her bends kept as they are.
 */
export const SOFT = { on: true };

/**
 * Her shell stepped or not (sim/simulation.ts, each tick): only with a player within `wakeNear` m
 * of her, or aboard her (or no player's place known: the tests). Out of everyone's reach she
 * stands on her chassis's points at full size as before her shell, her shell frozen as it is
 * bent: a wreck lying in a burn's current, nobody near, kept her shell awake for good (2 ms a
 * tick here, measured). Brought back, her shell is let into the ground gently (`settle`).
 */
export function setSoftActive(t: TruckState, on: boolean): void {
  const was = active.get(t) ?? true;
  active.set(t, on);
  if (on === was) return;
  const L = lives.get(t);
  if (!L) return;
  L.awake.fill(0);
  L.quiet.fill(0);
  L.stepped = 0;
  if (on) L.age = 0;
}
export function softActive(t: TruckState): boolean {
  return active.get(t) ?? true;
}

/** The bending she has taken since last asked (J): the host hears it as a crunch. */
export function takeCrunch(t: TruckState): number {
  const L = lives.get(t);
  if (!L) return 0;
  const w = L.work;
  L.work = 0;
  return w;
}

/** How many of her nodes were stepped last step (0: her shell asleep). */
export function softAwake(t: TruckState): number {
  return lives.get(t)?.stepped ?? 0;
}

/** Her shape as bent (`TruckState.soft`), each node's change (m, design frame), 3 a node: for her view. */
export function softField(kind: string, soft: readonly number[] | undefined): Float32Array | null {
  const lat = latticeOf(kind);
  if (!lat || !soft?.length) return null;
  const d = new Float32Array(3 * lat.n);
  for (let k = 0; k + 3 < soft.length; k += 4) {
    const i = soft[k];
    if (i < 0 || i >= lat.n) continue;
    d[3 * i] = soft[k + 1] / 1000;
    d[3 * i + 1] = soft[k + 2] / 1000;
    d[3 * i + 2] = soft[k + 3] / 1000;
  }
  return d;
}

/** Her quaternion as the step's chassis wants it (a helper for callers with plain arrays). */
export function chassisOf(pos: Vec3, quat: Quat, vel: Vec3, angVel: Vec3, com: Vec3): Chassis {
  return { pos: { x: pos[0], y: pos[1], z: pos[2] }, quat: { x: quat[0], y: quat[1], z: quat[2], w: quat[3] }, vel: { x: vel[0], y: vel[1], z: vel[2] }, angVel: { x: angVel[0], y: angVel[1], z: angVel[2] }, com: { x: com[0], y: com[1], z: com[2] } };
}

/** (Tests and the readout.) The host's live shell of a truck, if it has one. */
export function softLive(t: TruckState): { home: Float64Array; rest: Float64Array; x: Float64Array; awake: Uint8Array } | null {
  return lives.get(t) ?? null;
}
