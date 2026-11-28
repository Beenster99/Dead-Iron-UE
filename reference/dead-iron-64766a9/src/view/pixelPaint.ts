import * as THREE from 'three';
import { CONFIG } from '../config';
import { rustGlsl } from '../sim/rustField';

/**
 * Pixel painting, from Workboat World (its render/pixelPaint.ts): detail painted onto the
 * truck's flat panels as small, crisp, low-resolution images, Stormworks style: faded army
 * paint with rust breaking through, weathered planks, chequer plate, oily machinery. The
 * shapes, and the draw calls, stay as they were.
 *
 * - The images ("tiles") are made here in code at start-up: nothing to download. Each is
 *   64 x 64 pixels. Their brightness is mid-grey on average and multiplies the part's own
 *   colour (mid-grey leaves it as it is), so one tile serves every colour of paint.
 * - A tile's fourth channel says how much PAINT is left at each pixel. Where it is gone the
 *   pixel is rusty steel instead (`CONFIG.truckPaint.rust`), however the part was painted;
 *   how far that goes is the material's `weathering` (0 as new .. 1 abandoned for years).
 * - A part says which tile it wears (`part(shape, colour, 'army')`, view/geometry.ts); where
 *   on the tile each point falls is worked out when parts are merged: a flat projection in
 *   metres along the face, so the pixels are the same size everywhere.
 * - Pixels are kept crisp up close but their edges are blended over a fraction of a screen
 *   pixel, and far away they average out (mipmaps): plain hard pixels crawl in VR.
 * - MUD: the same shader browns a part from the bottom up (or a wheel from the tread in) as
 *   the material's `dirt` rises (0 clean .. 1 caked), with a ragged edge. The truck's view
 *   raises it as she churns through soft ground (view/truckView.ts).
 */
export const PAINTS = ['army', 'chassis', 'rust', 'planks', 'canvas', 'chequer', 'machinery', 'rubber', 'mat', 'core', 'crackle', 'bare'] as const;
export type PaintName = (typeof PAINTS)[number];

/** A tile's index in the texture (0: none). */
export const paintIndex = (p?: PaintName): number => (p ? PAINTS.indexOf(p) + 1 : 0);

/** Pixels along each side of a tile. */
export const TILE = 64;

/** A small seeded random number generator (mulberry32), so the tiles are the same every time. */
function rng(seed: number): () => number {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

/** Seamless value noise over the tile: random values on a grid every `cell` pixels, blended smoothly between. */
function noise(seed: number, cell: number): (x: number, y: number) => number {
  const r = rng(seed);
  const n = TILE / cell;
  const g = Array.from({ length: n * n }, () => r());
  const at = (i: number, j: number) => g[((j + n) % n) * n + ((i + n) % n)];
  const s = (t: number) => t * t * (3 - 2 * t);
  return (x, y) => {
    const fx = x / cell;
    const fy = y / cell;
    const i = Math.floor(fx);
    const j = Math.floor(fy);
    const u = s(fx - i);
    const v = s(fy - j);
    return (at(i, j) * (1 - u) + at(i + 1, j) * u) * (1 - v) + (at(i, j + 1) * (1 - u) + at(i + 1, j + 1) * u) * v;
  };
}

/** A pixel: its brightness (0..1, 0.5 leaves the part's colour alone) and how much paint is left (1 all .. 0 bare rust). */
type Pixel = readonly [number, number];
const wrap = (i: number) => ((i % TILE) + TILE) % TILE;

/**
 * Paint that has stood outside for years: `fade` is how blotchy it has gone, `rust` how much
 * of it has let go (the share of the tile that is rust), `runs` how many rust runs streak
 * down from the worst spots, `chips` how many small knocks show bare metal.
 */
function oldPaint(seed: number, o: { fade: number; rust: number; runs: number; chips: number }): (x: number, y: number) => Pixel {
  const r = rng(seed);
  const big = noise(seed + 1, 16);
  const mid = noise(seed + 2, 8);
  const fine = noise(seed + 3, 4);
  const bright = new Float32Array(TILE * TILE);
  const paint = new Float32Array(TILE * TILE).fill(1);
  // Where the blotchy noise runs highest the paint has gone: rust blooms with ragged edges.
  // The level is set so that just `rust` of the tile is above it.
  const field = new Float32Array(TILE * TILE);
  for (let y = 0; y < TILE; y++) for (let x = 0; x < TILE; x++) field[y * TILE + x] = 0.55 * big(x, y) + 0.3 * mid(x, y) + 0.15 * fine(x, y);
  const level = Array.from(field).sort((a, b) => a - b)[Math.min(TILE * TILE - 1, Math.floor(TILE * TILE * (1 - o.rust)))];
  for (let y = 0; y < TILE; y++) {
    for (let x = 0; x < TILE; x++) {
      const i = y * TILE + x;
      bright[i] = 0.5 + o.fade * (big(x + 20, y + 9) - 0.5) + 0.04 * (fine(x, y) - 0.5) + (r() - 0.5) * 0.025;
      const over = field[i] - level;
      if (over > 0) {
        paint[i] = Math.max(0, 1 - over * 30);
        // Rust itself is uneven: scale and pits.
        bright[i] = 0.4 + 0.2 * mid(x + 7, y + 3) + (r() < 0.12 ? -0.1 : 0);
      } else if (over > -0.02) bright[i] -= 0.06; // paint lifting at the edge of a bloom
    }
  }
  // Runs: rust washed down the panel from a spot (y is up the face, so a run goes down).
  for (let k = 0; k < o.runs; k++) {
    const x0 = Math.floor(r() * TILE);
    const y0 = Math.floor(r() * TILE);
    const len = 5 + Math.floor(r() * 16);
    paint[y0 * TILE + x0] = 0;
    for (let i = 1; i <= len; i++) {
      const j = wrap(y0 - i) * TILE + x0;
      paint[j] = Math.min(paint[j], 0.45 + (0.5 * i) / len);
    }
  }
  // Chips: a pixel or two knocked to bare metal, a touch brighter.
  for (let k = 0; k < o.chips; k++) {
    const i = Math.floor(r() * TILE * TILE);
    paint[i] = 0.1;
    bright[i] = 0.62;
    if (r() < 0.5) paint[wrap(i + 1)] = 0.3;
  }
  return (x, y) => [bright[y * TILE + x], paint[y * TILE + x]];
}

/** Each tile's pixels: (x, y), y up the face. Every tile repeats seamlessly. */
const PAINTERS: Record<PaintName, () => (x: number, y: number) => Pixel> = {
  /** The body's matt army paint: faded in soft patches, rust blooms and runs, knocks. */
  army: () => oldPaint(211, { fade: 0.2, rust: 0.055, runs: 10, chips: 18 }),
  /** The chassis's black paint: far gone, more rust than paint in places. */
  chassis: () => oldPaint(223, { fade: 0.1, rust: 0.3, runs: 6, chips: 20 }),
  /** Bare steel rusted right through (the exhaust, old chain): all rust, scaly. */
  rust: () => {
    const r = rng(113);
    const big = noise(114, 16);
    const mid = noise(115, 8);
    const px = Array.from({ length: TILE * TILE }, (_, i) => 0.42 + 0.14 * big(i % TILE, Math.floor(i / TILE)) + 0.1 * mid(i % TILE, Math.floor(i / TILE)) + (r() < 0.08 ? -0.1 : 0) + (r() - 0.5) * 0.05);
    return (x, y) => [px[y * TILE + x], 0];
  },
  /**
   * The bed's boards, weathered grey: planks 12.5 cm wide (8 pixels at 1 m) running along
   * the face's first direction, a dark gap between, each board its own tone, grain along it,
   * a pair of nail heads where it crosses a bearer.
   */
  planks: () => {
    const r = rng(37);
    const rows = TILE / 8;
    const board = Array.from({ length: rows }, () => ({ tone: 0.42 + 0.16 * r(), grain: Array.from({ length: TILE }, () => (r() - 0.5) * 0.07), split: Math.floor(r() * TILE) }));
    const fleck = Array.from({ length: TILE * TILE }, () => (r() - 0.5) * 0.04);
    return (x, y) => {
      const k = y % 8;
      const b = board[Math.floor(y / 8)];
      if (k === 0) return [0.2, 1]; // the gap
      if (k === 7) return [b.tone - 0.08, 1]; // the board's edge in shadow
      if ((x === 15 || x === 47) && (k === 2 || k === 5)) return [0.28, 1]; // nail heads
      // A split along the grain in some boards.
      if (k === 4 && x >= b.split && x < b.split + 9) return [b.tone - 0.14, 1];
      return [b.tone + b.grain[(x + k * 5) % TILE] * (k % 2 ? 1 : 0.5) + fleck[y * TILE + x], 1];
    };
  },
  /** Canvas (seats, the rolled tilt): a coarse weave of 2-pixel threads, stained in soft patches. */
  canvas: () => {
    const r = rng(53);
    const stain = noise(54, 16);
    const fuzz = Array.from({ length: TILE * TILE }, () => (r() - 0.5) * 0.07);
    return (x, y) => [(((x >> 1) + (y >> 1)) % 2 ? 0.53 : 0.47) + fuzz[y * TILE + x] - 0.16 * Math.max(0, stain(x, y) - 0.5), 1];
  },
  /** Chequer (tread) plate: raised bars, alternately one way and the other, worn bright on top, rust between. */
  chequer: () => {
    const r = rng(41);
    const wear = noise(42, 16);
    const fleck = Array.from({ length: TILE * TILE }, () => (r() - 0.5) * 0.04);
    return (x, y) => {
      const cx = x % 8;
      const cy = y % 8;
      const cell = (Math.floor(x / 8) + Math.floor(y / 8)) % 2;
      const bar = cell ? cx === cy && cx > 0 && cx < 7 : cx === 7 - cy && cx > 0 && cx < 7;
      const w = wear(x, y);
      if (bar) return [0.7, 1];
      return [0.44 + fleck[y * TILE + x], w > 0.72 ? 0.55 : 1];
    };
  },
  /** Painted machinery (the engine, gearbox, axles): a cast surface's speckle, dark oil stains with runs, chips. */
  machinery: () => {
    const r = rng(161);
    const mottle = noise(162, 16);
    const stain = noise(163, 8);
    const px = Array.from({ length: TILE * TILE }, (_, i) => {
      const x = i % TILE;
      const y = Math.floor(i / TILE);
      const s = stain(x, y);
      const oil = s > 0.62 ? 0.12 + 0.3 * (s - 0.62) : 0;
      return 0.52 + 0.06 * (mottle(x, y) - 0.5) + (r() - 0.5) * 0.06 - oil;
    });
    for (let k = 0; k < 8; k++) {
      const x0 = Math.floor(r() * TILE);
      const y0 = Math.floor(r() * TILE);
      const len = 6 + Math.floor(r() * 14);
      for (let i = 0; i < len; i++) px[wrap(y0 - i) * TILE + x0] -= 0.13 * (1 - i / len);
    }
    const rusty = noise(164, 8);
    return (x, y) => [px[y * TILE + x], rusty(x, y) > 0.74 ? 0.3 : 1];
  },
  /** Old rubber (tyres, hoses): a fine speckle, hairline cracks, dried mud in pale flecks. */
  rubber: () => {
    const r = rng(83);
    const px = Array.from({ length: TILE * TILE }, () => 0.47 + (r() - 0.5) * 0.07);
    for (let k = 0; k < 22; k++) {
      let x = Math.floor(r() * TILE);
      let y = Math.floor(r() * TILE);
      const len = 3 + Math.floor(r() * 7);
      for (let i = 0; i < len; i++) {
        px[wrap(y) * TILE + wrap(x)] = 0.3;
        x += 1;
        if (r() < 0.4) y += r() < 0.5 ? 1 : -1;
      }
    }
    for (let k = 0; k < 40; k++) px[Math.floor(r() * TILE * TILE)] = 0.66;
    return (x, y) => [px[y * TILE + x], 1];
  },
  /** Ribbed rubber floor matting: ribs every 4 pixels, scuffed. */
  mat: () => {
    const r = rng(29);
    const scuff = noise(30, 8);
    const fleck = Array.from({ length: TILE * TILE }, () => (r() - 0.5) * 0.05);
    return (x, y) => [(y % 4 === 0 ? 0.36 : y % 4 === 1 ? 0.58 : 0.48) + fleck[y * TILE + x] + 0.1 * (scuff(x, y) - 0.5), 1];
  },
  /** A radiator's core: fine upright tubes and fins between them, a few fins bent, flies. */
  core: () => {
    const r = rng(67);
    const dent = noise(68, 8);
    return (x, y) => {
      const tube = x % 4 === 0;
      const fin = y % 2 === 0;
      const d = dent(x, y) > 0.7 ? -0.12 : 0;
      return [(tube ? 0.62 : fin ? 0.44 : 0.3) + d + (r() - 0.5) * 0.04, 1];
    };
  },
  /** Crackle-finish black (the dash, instrument cases): a tight speckle, worn through at knocks. */
  crackle: () => {
    const r = rng(97);
    const wear = noise(98, 16);
    const px = Array.from({ length: TILE * TILE }, () => (r() < 0.3 ? 0.62 : 0.44) + (r() - 0.5) * 0.05);
    return (x, y) => [px[y * TILE + x], wear(x, y) > 0.86 ? 0.5 : 1];
  },
  /** Bare worked steel (the winch cable's drum, lever shafts, hooks): streaks along it, dull, a little rust. */
  bare: () => {
    const r = rng(139);
    const row = Array.from({ length: TILE }, () => (r() - 0.5) * 0.14);
    const fleck = Array.from({ length: TILE * TILE }, () => (r() - 0.5) * 0.04);
    const rusty = noise(140, 8);
    return (x, y) => [0.5 + row[y] + fleck[y * TILE + x], rusty(x, y) > 0.68 ? 0.45 : 1];
  },
};

/** Every tile's pixels as RGBA bytes, one tile after another (the texture's layers, after an empty layer 0). */
export function paintPixels(): Uint8Array {
  const data = new Uint8Array(TILE * TILE * 4 * (PAINTS.length + 1));
  for (let i = 0; i < TILE * TILE; i++) data.set([128, 128, 128, 255], i * 4);
  PAINTS.forEach((name, k) => {
    const at = PAINTERS[name]();
    const base = (k + 1) * TILE * TILE * 4;
    for (let y = 0; y < TILE; y++) {
      for (let x = 0; x < TILE; x++) {
        const [b, p] = at(x, y);
        const v = Math.round(255 * Math.min(1, Math.max(0, b)));
        data.set([v, v, v, Math.round(255 * Math.min(1, Math.max(0, p)))], base + (y * TILE + x) * 4);
      }
    }
  });
  return data;
}

let tiles: THREE.DataArrayTexture | undefined;

/** The tiles as one texture (made once). */
function paintTexture(): THREE.DataArrayTexture {
  if (tiles) return tiles;
  tiles = new THREE.DataArrayTexture(paintPixels(), TILE, TILE, PAINTS.length + 1);
  tiles.wrapS = tiles.wrapT = THREE.RepeatWrapping;
  tiles.magFilter = THREE.LinearFilter;
  tiles.minFilter = THREE.LinearMipmapLinearFilter;
  tiles.generateMipmaps = true;
  tiles.needsUpdate = true;
  return tiles;
}

/** What a painted material can be told afterwards (view/truckView.ts). */
export interface PaintControls {
  /** 0 as new .. 1 abandoned for years: how much of the tiles' rust shows. */
  weathering: { value: number };
  /** 0 clean .. 1 caked in mud. */
  dirt: { value: number };
  /** What she was painted, as a tint of the army green her paint is drawn in (white: as drawn), and how faded it is (0..1). */
  livery: { value: THREE.Color };
  fade: { value: number };
  /** How far her big sheet panels are rusted through, 0 not at all .. 1 as far as it goes. */
  holes: { value: number };
  /**
   * Where the rust field (sim/rustField.ts, change set 271) is under these, her metal is rusted
   * through (`holeCut`) or thick scale (`thickCut`); -1 none. Read in her design frame (`workFrame`).
   */
  holeCut: { value: number };
  thickCut: { value: number };
  /** Where the field (lowered where rust starts) is under this, the paint has gone to surface rust (`bloomCut`, change set 297); -1: the old even freckling. */
  bloomCut: { value: number };
  /** Moss on her upward faces, 0 none .. 1 most of them green. */
  moss: { value: number };
  /**
   * A colour she was bought in (sim/shop.ts, CONFIG.shop.liveries): `recolour` 1 paints her
   * main paint `colour` instead of tinting it, keeping its light and shade by its brightness
   * against `baseLum` (the brightness of the colour she is drawn in); `camo` 1 lays blotches of
   * `camoA` and `camoB` over it, `camoSize` m across.
   */
  colour: { value: THREE.Color };
  recolour: { value: number };
  baseLum: { value: number };
  camo: { value: number };
  camoA: { value: THREE.Color };
  camoB: { value: THREE.Color };
  camoSize: { value: number };
  /**
   * Restoration work on the part (run 3; view/workMask.ts): `work` its cells' states as a small
   * 3D picture (0 none), on while `workOn` is 1. A point's cell: the drawn point taken into her
   * design frame by `workFrame` (the part's place there as it sits shut), over `workCell` m, less
   * `workMin` (the picture's first cell), over `workStep` (cells to a texel: 2 on the light tier),
   * within `workDims` texels.
   */
  work: { value: THREE.Data3DTexture };
  workOn: { value: number };
  workMin: { value: THREE.Vector3 };
  workDims: { value: THREE.Vector3 };
  workStep: { value: number };
  workCell: { value: number };
  workFrame: { value: THREE.Matrix4 };
  /**
   * WHERE HER MUD IS (docs/EFFECTS_PLAN.md FX1; shared by all of one truck's painted materials,
   * set by view/truckView.ts): her wheels' centres in her design frame (up to six: `mudWheels`)
   * and how much each has thrown onto her (`mudAmounts`, 0..1), their `mudRadius` (m); how wet
   * her mud is (`mudWet`: 1 just thrown, dark .. 0 dried pale) and how far water has run it down
   * in streaks (`mudWashed`). `mudFrame` is the material's own: it takes its drawn points into
   * her design frame (a door's or a bonnet panel's place as it sits shut).
   */
  mudWheels: { value: THREE.Vector3[] };
  mudAmounts: { value: number[] };
  mudRadius: { value: number };
  mudWet: { value: number };
  mudWashed: { value: number };
  mudFrame: { value: THREE.Matrix4 };
}

/** How many wheels' mud a truck's paint can show (the uniform arrays' length). */
export const MUD_WHEELS = 6;

/**
 * Which way mud is drawn on a truck's body, for every truck at once: 1 the spatter pattern
 * (thrown up round and behind each wheel), 0 the old tide line from the ground up. The menu's
 * setting turns it (to compare, and to check the headset's frame rate); CONFIG.truckPaint.mudLook starts it.
 */
export const MUD_LOOK = { value: mudLookAtStart() === 'line' ? 0 : 1 };

/** The address's `?mud=line|spatter`, else what the menu last set (`deadiron.mud`), else CONFIG's. */
function mudLookAtStart(): string {
  try {
    if (typeof location !== 'undefined') {
      const asked = new URLSearchParams(location.search).get('mud');
      if (asked === 'line' || asked === 'spatter') return asked;
      const kept = localStorage.getItem('deadiron.mud');
      if (kept === 'line' || kept === 'spatter') return kept;
    }
  } catch {
    /* no storage */
  }
  return CONFIG.truckPaint.mudLook;
}

/** No work: one empty texel (every painted material starts with it). */
const NO_WORK = (() => {
  const t = new THREE.Data3DTexture(new Uint8Array(1), 1, 1, 1);
  t.format = THREE.RedFormat;
  t.needsUpdate = true;
  return t;
})();

/**
 * Teaches a material to draw the tiles: it reads each vertex's `paint` (which tile) and
 * `paintUv` (metres along the face). `mud` says how mud climbs it: 'height' from the bottom
 * of the truck up (the part's own y is height above the ground), 'radial' from a wheel's
 * tread inward (the part is centred on its hub, the axle along x).
 */
export function withPixelPaint<M extends THREE.Material>(material: M, mud: 'height' | 'radial' = 'height'): M & { userData: { paint: PaintControls } } {
  const P = CONFIG.truckPaint;
  const controls: PaintControls = { weathering: { value: P.weathering }, dirt: { value: 0 }, livery: { value: new THREE.Color(1, 1, 1) }, fade: { value: 0 }, holes: { value: 0 }, holeCut: { value: -1 }, thickCut: { value: -1 }, bloomCut: { value: -1 }, moss: { value: 0 }, colour: { value: new THREE.Color(1, 1, 1) }, recolour: { value: 0 }, baseLum: { value: 0.1 }, camo: { value: 0 }, camoA: { value: new THREE.Color(0, 0, 0) }, camoB: { value: new THREE.Color(0, 0, 0) }, camoSize: { value: 0.7 }, work: { value: NO_WORK }, workOn: { value: 0 }, workMin: { value: new THREE.Vector3() }, workDims: { value: new THREE.Vector3(1, 1, 1) }, workStep: { value: 1 }, workCell: { value: 0.04 }, workFrame: { value: new THREE.Matrix4() }, mudWheels: { value: Array.from({ length: MUD_WHEELS }, () => new THREE.Vector3()) }, mudAmounts: { value: new Array(MUD_WHEELS).fill(0) }, mudRadius: { value: 0.5 }, mudWet: { value: 0 }, mudWashed: { value: 0 }, mudFrame: { value: new THREE.Matrix4() } };
  material.userData.paint = controls;
  material.onBeforeCompile = (shader) => {
    Object.assign(shader.uniforms, {
      paintTiles: { value: paintTexture() },
      paintMetres: { value: [1, ...PAINTS.map((p) => P.tileMetres[p])] },
      paintStrength: { value: P.strength },
      paintWeathering: controls.weathering,
      paintDirt: controls.dirt,
      paintLivery: controls.livery,
      paintFade: controls.fade,
      paintHoles: controls.holes,
      paintHoleCut: controls.holeCut,
      paintThickCut: controls.thickCut,
      paintBloomCut: controls.bloomCut,
      paintMoss: controls.moss,
      paintColour: controls.colour,
      paintRecolour: controls.recolour,
      paintBaseLum: controls.baseLum,
      paintCamo: controls.camo,
      paintCamoA: controls.camoA,
      paintCamoB: controls.camoB,
      paintCamoSize: controls.camoSize,
      paintWork: controls.work,
      paintWorkOn: controls.workOn,
      paintWorkMin: controls.workMin,
      paintWorkDims: controls.workDims,
      paintWorkStep: controls.workStep,
      paintWorkCell: controls.workCell,
      paintWorkFrame: controls.workFrame,
      paintMossColour: { value: new THREE.Color(P.moss) },
      paintRust: { value: new THREE.Color(P.rust) },
      paintMud: { value: new THREE.Color(P.mud) },
      paintRadial: { value: mud === 'radial' ? 1 : 0 },
      paintMudWheels: controls.mudWheels,
      paintMudAmounts: controls.mudAmounts,
      paintMudRadius: controls.mudRadius,
      paintMudWet: controls.mudWet,
      paintMudWashed: controls.mudWashed,
      paintMudFrame: controls.mudFrame,
      paintMudLook: MUD_LOOK,
      paintMudDry: { value: new THREE.Color(P.mudDry) },
    });
    if (P.mudRich) shader.defines = { ...(shader.defines ?? {}), MUD_RICH: '' };
    shader.vertexShader = shader.vertexShader
      .replace('#include <common>', '#include <common>\nattribute float paint;\nattribute vec2 paintUv;\nattribute vec4 rustBox;\nvarying float vPaint;\nvarying vec2 vPaintUv;\nvarying vec3 vPaintAt;\nvarying vec4 vRustBox;')
      .replace('#include <begin_vertex>', '#include <begin_vertex>\nvPaint = paint;\nvPaintUv = paintUv;\nvPaintAt = position;\nvRustBox = rustBox;');
    shader.fragmentShader = shader.fragmentShader
      .replace(
        '#include <common>',
        `#include <common>
uniform highp sampler2DArray paintTiles;
uniform float paintMetres[${PAINTS.length + 1}];
uniform float paintStrength;
uniform float paintWeathering;
uniform float paintDirt;
uniform vec3 paintLivery;
uniform float paintFade;
uniform float paintHoles;
uniform float paintHoleCut;
uniform float paintThickCut;
uniform float paintBloomCut;
uniform float paintMoss;
uniform vec3 paintColour;
uniform float paintRecolour;
uniform float paintBaseLum;
uniform float paintCamo;
uniform vec3 paintCamoA;
uniform vec3 paintCamoB;
uniform float paintCamoSize;
uniform highp sampler3D paintWork;
uniform float paintWorkOn;
uniform vec3 paintWorkMin;
uniform vec3 paintWorkDims;
uniform float paintWorkStep;
uniform float paintWorkCell;
uniform mat4 paintWorkFrame;
uniform vec3 paintMossColour;
uniform vec3 paintRust;
uniform vec3 paintMud;
uniform float paintRadial;
uniform vec3 paintMudWheels[${MUD_WHEELS}];
uniform float paintMudAmounts[${MUD_WHEELS}];
uniform float paintMudRadius;
uniform float paintMudWet;
uniform float paintMudWashed;
uniform mat4 paintMudFrame;
uniform float paintMudLook;
uniform vec3 paintMudDry;
float mudHash(vec3 p) { return fract(sin(dot(p, vec3(127.1, 311.7, 74.7))) * 43758.5453); }
// A smooth noise in 3D, 0..1 (value noise: a random number at each whole point, blended between them).
float camoHash(vec3 p) { return fract(sin(dot(p, vec3(127.1, 311.7, 74.7))) * 43758.5453); }
float camoNoise(vec3 p) {
  vec3 i = floor(p);
  vec3 f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  float a = mix(mix(camoHash(i), camoHash(i + vec3(1, 0, 0)), f.x), mix(camoHash(i + vec3(0, 1, 0)), camoHash(i + vec3(1, 1, 0)), f.x), f.y);
  float b = mix(mix(camoHash(i + vec3(0, 0, 1)), camoHash(i + vec3(1, 0, 1)), f.x), mix(camoHash(i + vec3(0, 1, 1)), camoHash(i + vec3(1, 1, 1)), f.x), f.y);
  return mix(a, b, f.z);
}
varying float vPaint;
varying vec2 vPaintUv;
varying vec3 vPaintAt;
varying vec4 vRustBox;
${rustGlsl()}
// The paint colours a can may be tinted to (CONFIG.restore.colours; the first, her own, unused here).
const vec3 paintPalette[${CONFIG.restore.colours.length}] = vec3[](${CONFIG.restore.colours.map((c) => { const k = new THREE.Color(c.colour ?? 0xffffff); return `vec3(${k.r.toFixed(4)}, ${k.g.toFixed(4)}, ${k.b.toFixed(4)})`; }).join(', ')});
// THICK RUST (change set 271): scale, dark and crusted, flecked with bright rust and pitted;
// darker still and eaten thin round a hole. \`rf\` the rust field there, \`d\` the point (design frame).
vec3 rustCrust(vec3 was, float rf, vec3 d) {
  float sc = rustHash(ivec3(floor(d * 70.0)));
  float flake = rustHash(ivec3(floor(d * 26.0)) + ivec3(7, 3, 1));
  vec3 crust = mix(paintRust * 0.42, paintRust * 1.18, sc * sc) * (flake > 0.8 ? 0.6 : 1.0);
  float nearHole = paintHoleCut > 0.0 ? smoothstep(paintHoleCut, paintHoleCut + ${CONFIG.restore.field.rim}, rf) : 1.0;
  crust *= mix(0.32, 1.0, nearHole);
  return mix(was, crust, smoothstep(paintThickCut, paintThickCut - 0.025, rf));
}`,
      )
      .replace(
        '#include <color_fragment>',
        `#include <color_fragment>
{
  int layer = clamp(int(vPaint + 0.5), 0, ${PAINTS.length});
  vec2 px = vPaintUv / paintMetres[layer] * ${TILE}.0;
  vec2 dx = dFdx(px);
  vec2 dy = dFdy(px);
  float grain = 0.5;
  // The rust field where this point is (sim/rustField.ts, change set 271): holes and thick rust, on painted metal only.
  vec3 rustAt = (paintWorkFrame * vec4(vPaintAt, 1.0)).xyz;
  float rf = 2.0;
  // (Whether this point has been worked: ground, primed, painted, patched or filled. No moss grows there. Change set 290.)
  bool worked = false;
  bool metal = layer == ${paintIndex('army')} || layer == ${paintIndex('chassis')} || layer == ${paintIndex('chequer')};
  bool holey = fract(vPaint + 0.5) > 0.6;
  // (Lowered where rust starts: her panels' edges and seams, the lower lips of upright panels, low on her. Change set 295.)
  if (metal && (paintHoleCut > 0.0 || paintThickCut > 0.0 || paintBloomCut > 0.0)) rf = rustStart(rustAt, vRustBox) + (rustHash(ivec3(floor(rustAt * 85.0))) - 0.5) * ${CONFIG.restore.field.ragged};
  // (Her paint as it would be fresh, before fading and rust: what painted work shows. Run 3.)
  vec3 workFresh = diffuseColor.rgb;
  // Her livery: the army paint tinted to what she wore, and faded toward grey with her age.
  if (layer == 1) {
    vec3 worn = diffuseColor.rgb * paintLivery;
    if (paintRecolour > 0.5) {
      // Her bought colour, with the light and shade the part was drawn with (a darker trim stays darker).
      vec3 col = paintColour;
      if (paintCamo > 0.5) {
        // Camouflage: two sets of blotches over the ground colour, from a smooth noise of where on her
        // the point is (her own frame, so they ride with her), stepped into crisp edges a few cm square.
        vec3 q = floor(vPaintAt / 0.06) * 0.06 / paintCamoSize;
        float a = camoNoise(q);
        float b = camoNoise(q * 1.7 + vec3(5.2, 1.3, 7.9));
        col = a > 0.58 ? paintCamoA : (b > 0.62 ? paintCamoB : paintColour);
      }
      worn = col * (dot(diffuseColor.rgb, vec3(0.3, 0.55, 0.15)) / paintBaseLum);
    }
    workFresh = worn;
    diffuseColor.rgb = mix(worn, vec3(dot(worn, vec3(0.3, 0.55, 0.15))) * 1.25, paintFade);
  }
  if (layer > 0 && paintStrength > 0.0) {
    // Crisp pixels with their edges blended over about one screen pixel (no crawl in VR).
    vec2 fw = max(abs(dx) + abs(dy), vec2(1e-4));
    vec2 cell = floor(px + 0.5);
    vec2 p = cell + clamp((px - cell) / fw, -0.5, 0.5);
    vec4 t4 = textureGrad(paintTiles, vec3(p / ${TILE}.0, float(layer)), dx / ${TILE}.0, dy / ${TILE}.0);
    grain = t4.r;
    // Paint where there is paint, rust where it has gone (as far as the weathering lets it).
    float gone = (1.0 - t4.a) * paintWeathering;
    // SURFACE RUST where it starts (change set 297): the paint gone where the field is under the
    // bloom cut, its edge broken by the tile's own rust pixels (blistering ahead of it); elsewhere
    // only a light freckling of chips.
    if (paintBloomCut > 0.0 && metal) gone = max(smoothstep(paintBloomCut + 0.02, paintBloomCut - 0.02, rf + (t4.a - 0.5) * 0.1), gone * ${CONFIG.restore.prone.chips});
    // Rusted through (a sheet panel marked for it: its paint number carries a quarter, see holey in view/geometry.ts):
    // where the rust field is lowest (sim/rustField.ts: ragged, as the tools find it), there is no metal left.
    if (paintWorkOn < 0.5 && holey && rf < paintHoleCut) discard;
    vec3 painted = diffuseColor.rgb * mix(1.0, t4.r * 2.0, paintStrength);
    // (Rust takes a little of what it grew on: darker on black iron than on pale paint.)
    diffuseColor.rgb = mix(painted, mix(paintRust, diffuseColor.rgb, 0.3) * (t4.r * 2.0), gone * paintStrength);
    // Thick scale where it is deepest, round the holes most (the grinder's work).
    if (paintWorkOn < 0.5 && rf < paintThickCut + 0.03) diffuseColor.rgb = rustCrust(diffuseColor.rgb, rf, rustAt);
  }
  // (On painted sheet metal and the chassis only: not tyres, canvas, planks or bright metal.)
  if ((layer == ${paintIndex('army')} || layer == ${paintIndex('chassis')} || layer == ${paintIndex('chequer')}) && paintStrength <= 0.0 && paintWeathering > 0.3) {
    // THE CEL-SHADED LOOK has no pixel paint, so rust is drawn as it would be in a cel drawing:
    // flat patches of it, in two shades (the deep middle darker), their edges ragged, a hand or
    // two to a metre across, more of her covered the older she is (paintWeathering). Where it
    // is deepest on a sheet panel marked for it (holey), it has gone right through.
    vec3 q = vPaintAt * 2.3;
    vec3 i0 = floor(q);
    vec3 f0 = fract(q);
    f0 = f0 * f0 * (3.0 - 2.0 * f0);
    float h000 = fract(sin(dot(i0, vec3(127.1, 311.7, 74.7))) * 43758.5453);
    float h100 = fract(sin(dot(i0 + vec3(1, 0, 0), vec3(127.1, 311.7, 74.7))) * 43758.5453);
    float h010 = fract(sin(dot(i0 + vec3(0, 1, 0), vec3(127.1, 311.7, 74.7))) * 43758.5453);
    float h110 = fract(sin(dot(i0 + vec3(1, 1, 0), vec3(127.1, 311.7, 74.7))) * 43758.5453);
    float h001 = fract(sin(dot(i0 + vec3(0, 0, 1), vec3(127.1, 311.7, 74.7))) * 43758.5453);
    float h101 = fract(sin(dot(i0 + vec3(1, 0, 1), vec3(127.1, 311.7, 74.7))) * 43758.5453);
    float h011 = fract(sin(dot(i0 + vec3(0, 1, 1), vec3(127.1, 311.7, 74.7))) * 43758.5453);
    float h111 = fract(sin(dot(i0 + vec3(1, 1, 1), vec3(127.1, 311.7, 74.7))) * 43758.5453);
    float n = mix(mix(mix(h000, h100, f0.x), mix(h010, h110, f0.x), f0.y), mix(mix(h001, h101, f0.x), mix(h011, h111, f0.x), f0.y), f0.z);
    // (The edge broken up finer.)
    n += (fract(sin(dot(floor(vPaintAt * 11.0), vec3(269.5, 183.3, 246.1))) * 43758.5453) - 0.5) * 0.12;
    // Rust gathers low on her, where the wet stays: more of it toward her sills.
    // (The patches' pattern lies mostly between 0.3 and 0.7: from about a quarter of her at middle age to two thirds when very old.)
    float cover = 0.22 + (paintWeathering - 0.3) * 0.55 + (1.0 - smoothstep(0.4, 1.4, vPaintAt.y)) * 0.1;
    // (Where rust starts, change set 297: the patches from the same field as the holes, out from her edges, seams and lower lips.)
    if (paintBloomCut > 0.0) {
      n = rf + (n - 0.5) * 0.06;
      cover = paintBloomCut;
    }
    if (n < cover) {
      diffuseColor.rgb = mix(paintRust, diffuseColor.rgb, 0.18) * (n < cover * 0.55 ? 0.72 : 1.05);
    }
    // (Its holes and thick scale where the rust field says, as in the plain look: flat, in the cel's way.)
    if (paintWorkOn < 0.5 && holey && rf < paintHoleCut) discard;
    if (paintWorkOn < 0.5 && rf < paintThickCut) diffuseColor.rgb = paintRust * (rf < paintHoleCut + ${CONFIG.restore.field.rim} ? 0.38 : 0.6);
  }
  if (paintWorkOn > 0.5 && (layer == ${paintIndex('army')} || layer == ${paintIndex('chassis')})) {
    // RESTORATION WORK (run 3; view/workMask.ts): the cell of her surface this point is in, and
    // what has been done to it (a texel: its state times 32, plus how dull bare metal has gone):
    // BARE metal (bright and scratched, dulling to rust the longer it is left), PRIMED (flat
    // grey), PAINTED (her paint, fresh: no fade, no rust), a WELDED patch (grey steel, a bright
    // bead round its edge where it meets the old metal), FILLER (pale grey-green), an open HOLE
    // where she is rusted through (nothing: ragged).
    vec3 d = (paintWorkFrame * vec4(vPaintAt, 1.0)).xyz;
    vec3 c = floor((floor(d / paintWorkCell) - paintWorkMin) / paintWorkStep);
    if (all(greaterThanEqual(c, vec3(0.0))) && all(lessThan(c, paintWorkDims))) {
      float v = texelFetch(paintWork, ivec3(c), 0).r * 255.0;
      float state = floor(v / 32.0 + 0.001);
      worked = state > 0.5 && (state < 4.5 || state > 5.5);
      float dull = mod(v, 32.0) / 31.0;
      float speck = fract(sin(dot(floor(d * vec3(90.0, 23.0, 90.0)), vec3(12.9898, 78.233, 37.719))) * 43758.5453);
      if (state < 0.5) {
        // (Untouched: thick scale where it is.)
        if (rf < paintThickCut + 0.03) diffuseColor.rgb = rustCrust(diffuseColor.rgb, rf, d);
      } else if (state > 4.5 && state < 5.5) {
        // An open hole (only sheet metal rusts through; on anything else a deep pit): its own ragged edge, the rust field's, and the eaten rim round it.
        if (holey && rf < paintHoleCut) discard;
        diffuseColor.rgb = rf < paintHoleCut ? paintRust * 0.2 : rustCrust(diffuseColor.rgb, min(rf, paintThickCut - 0.03), d);
      } else if (state > 0.5 && state < 1.5) diffuseColor.rgb = mix(vec3(0.62, 0.63, 0.66) * (0.82 + 0.3 * speck), mix(paintRust, vec3(0.45), 0.25), dull * 0.9);
      else if (state > 1.5 && state < 2.5) diffuseColor.rgb = vec3(0.5, 0.51, 0.49) * (0.95 + 0.1 * grain);
      else if (state > 2.5 && state < 3.5) {
        // Painted: her own colour, or the can's (its number in the texel's low bits: change set 271).
        int tint = int(mod(v, 32.0) + 0.5);
        diffuseColor.rgb = tint > 0 && tint < ${CONFIG.restore.colours.length} ? paintPalette[tint] * (0.93 + 0.14 * grain) : workFresh;
      }
      else if (state > 3.5 && state < 4.5) {
        // A welded patch: its bead where a side of the cell meets a cell that is not patch.
        vec3 f = fract(d / (paintWorkCell * paintWorkStep));
        float bead = 0.0;
        for (int a = 0; a < 3; a++) {
          for (int s = -1; s <= 1; s += 2) {
            float near = s < 0 ? f[a] : 1.0 - f[a];
            if (near > 0.16) continue;
            ivec3 o = ivec3(c);
            o[a] += s;
            float nv = texelFetch(paintWork, clamp(o, ivec3(0), ivec3(paintWorkDims) - 1), 0).r * 255.0;
            if (floor(nv / 32.0 + 0.001) != 4.0) bead = 1.0;
          }
        }
        // (Change set 271: the patch is cut to the hole's own shape, a little over it, its bead
        // round that edge; past it, the metal ground bright round the weld.)
        float over = rf - (paintHoleCut + 0.07);
        if (paintHoleCut > 0.0 && over > 0.0) diffuseColor.rgb = over < 0.014 ? vec3(0.78, 0.76, 0.7) * (0.8 + 0.4 * speck) : vec3(0.66, 0.67, 0.7) * (0.82 + 0.3 * speck);
        else diffuseColor.rgb = mix(vec3(0.44, 0.45, 0.47) * (0.9 + 0.2 * speck), vec3(0.78, 0.76, 0.7) * (0.8 + 0.4 * speck), paintHoleCut > 0.0 ? 0.0 : bead);
      } else if (state > 6.5) {
        // A hole ground clean round its edge (change set 290): the hole's own ragged shape, bright
        // steel right up to it (dulling if left), ready to weld.
        if (holey && rf < paintHoleCut) discard;
        vec3 clean = mix(vec3(0.66, 0.67, 0.7) * (0.82 + 0.3 * speck), mix(paintRust, vec3(0.45), 0.25), dull * 0.9);
        diffuseColor.rgb = rf < paintHoleCut ? vec3(0.1) : rf < paintHoleCut + 0.012 ? clean * 1.18 : clean;
      } else if (state > 5.5) {
        // Filler: over the hole and feathered out past it, sanded smooth.
        float over = rf - (paintHoleCut + 0.09);
        vec3 filler = vec3(0.6, 0.62, 0.54) * (0.94 + 0.12 * speck);
        diffuseColor.rgb = paintHoleCut > 0.0 ? mix(filler, vec3(0.66, 0.67, 0.7) * (0.82 + 0.3 * speck), smoothstep(-0.01, 0.02, over)) : filler;
      }
    }
  }
  // (Not on rubber nor an engine's machinery: a tyre or an engine lying loose faces up where it never did on her. Change set 243.)
  // (Not where it has been worked: a panel ground to bare steel shows none of the moss it had, change set 290.)
  if (paintMoss > 0.0 && !worked && layer > 0 && layer != ${paintIndex('rubber')} && layer != ${paintIndex('machinery')}) {
    // Moss: on faces that look up (where the wet lies), in soft-edged patches, more of them the longer she has stood.
    vec3 facing = normalize(cross(dFdx(vPaintAt), dFdy(vPaintAt)));
    vec3 cell = floor(vPaintAt * 7.0);
    float blot = fract(sin(dot(cell, vec3(269.5, 183.3, 246.1))) * 43758.5453);
    float lies = smoothstep(0.45, 0.8, abs(facing.y)) * step(blot, paintMoss * 0.85);
    diffuseColor.rgb = mix(diffuseColor.rgb, paintMossColour * (0.8 + 0.4 * grain), lies * 0.85);
  }
  // MUD (docs/EFFECTS_PLAN.md FX1). Wet mud is dark; dried, it is pale and dusty.
  vec3 mudColour = mix(paintMudDry, paintMud * 0.72, paintMudWet) * (0.8 + 0.4 * grain);
  if (paintRadial > 0.5) {
    // A wheel: from the tread in, its edge broken up by the tile's own grain and a coarse blotch.
    if (paintDirt > 0.0) {
      float blotch = fract(sin(dot(floor(vPaintAt.zy * 9.0) + floor(vPaintAt.xx * 9.0), vec2(127.1, 311.7))) * 43758.5453);
      float ragged = (grain - 0.5) * 0.5 + (blotch - 0.5) * 0.3;
      float reach = smoothstep(0.62 - 0.5 * paintDirt, 0.5, length(vPaintAt.yz) + ragged * 0.2);
      diffuseColor.rgb = mix(diffuseColor.rgb, mudColour, clamp(reach * min(1.0, paintDirt * 2.2), 0.0, 1.0) * 0.92);
    }
  } else if (paintMudLook < 0.5) {
    // (The old way, kept to compare: one tide line from the ground up, to about 1.5 m when caked.)
    if (paintDirt > 0.0) {
      float blotch = fract(sin(dot(floor(vPaintAt.zy * 9.0) + floor(vPaintAt.xx * 9.0), vec2(127.1, 311.7))) * 43758.5453);
      float ragged = (grain - 0.5) * 0.5 + (blotch - 0.5) * 0.3;
      float reach = 1.0 - smoothstep(0.35 + 0.9 * paintDirt, 0.6 + 1.3 * paintDirt, vPaintAt.y + ragged);
      diffuseColor.rgb = mix(diffuseColor.rgb, mudColour, clamp(reach * min(1.0, paintDirt * 2.2), 0.0, 1.0) * 0.92);
    }
  } else {
    // Her body: mud is where her wheels throw it. Round each wheel a halo that grows with what
    // it has thrown, and a fan behind and ahead of it along her side, lower the further off;
    // only on what is near that wheel's own side of her. Then a low film along her sills from
    // just driving through it. All of it SPATTER: solid where thick, thinning to spots.
    vec3 mp = (paintMudFrame * vec4(vPaintAt, 1.0)).xyz;
    float field = 0.0;
    float R = paintMudRadius;
    for (int i = 0; i < ${MUD_WHEELS}; i++) {
      float a = paintMudAmounts[i];
      if (a <= 0.0) continue;
      vec3 d = mp - paintMudWheels[i];
      float side = 1.0 - smoothstep(0.3, 0.8, abs(d.x));
      float near = 1.0 - smoothstep(R * 1.0, R * (1.3 + 0.8 * a), length(d.yz));
      float fan = (1.0 - smoothstep(0.0, 0.4 + 1.6 * a, abs(d.z) - R)) * (1.0 - smoothstep(R * (0.1 + 0.5 * a), R * (0.7 + 2.0 * a), d.y));
      field = max(field, min(1.0, a * 2.5) * max(near, 0.8 * fan) * side);
    }
    if (paintDirt > 0.0) field = max(field, min(1.0, paintDirt * 2.2) * 0.8 * (1.0 - smoothstep(0.25 + 0.4 * paintDirt, 0.45 + 0.8 * paintDirt, mp.y + (grain - 0.5) * 0.3)));
    if (field > 0.0) {
      // Spots of two sizes (a palm's width, a fingertip's), each cell with its own number: the
      // thicker the mud there, the more of them are covered.
      // (Sharpened: thick near the wheel, falling away fast, so the spots are a fringe and not a pattern all over her.)
      field = pow(field, 1.5);
      float big = mudHash(floor(mp * 11.0));
      float cover = max(smoothstep(0.3, 0.5, field), step(0.06 + 0.94 * big, field * 1.8));
#ifdef MUD_RICH
      cover = max(cover, step(0.05 + 0.95 * mudHash(floor(mp * 34.0) + 5.0), field * 1.3));
      // Water has run it down: clean streaks, a few centimetres wide, from the top of the mud down.
      float streak = mudHash(vec3(floor(mp.x * 24.0), 3.0, floor(mp.z * 24.0)));
      cover *= 1.0 - paintMudWashed * smoothstep(0.25, 0.6, streak + (mp.y - 0.7) * 0.25);
#endif
      diffuseColor.rgb = mix(diffuseColor.rgb, mudColour, cover * 0.94);
    }
  }
}`,
      );
  };
  material.customProgramCacheKey = () => 'pixelPaint';
  return material as M & { userData: { paint: PaintControls } };
}
