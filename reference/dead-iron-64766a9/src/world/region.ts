import { generate, type Made } from './generate';
import { provingGround } from './provingGround';
import { trialGround } from './trialGround';
import { compactGlen } from './compact';
import { CONFIG } from '../config';
import { applyBiome, biomeForSeed, biomeLabel, isBiome } from './biome';
import { scaleHaze } from '../tier';
import { PLACE, seedFrom } from './seed';

/**
 * A place the game is played in, as plain numbers: the ground's heights on a grid, and its
 * SOFTNESS on a finer one (0 hard ground, 1 bog: the extra layer the mud needs), plus what
 * stands on it. The field is a rectangle centred on the origin; x runs east, z south.
 *
 * Three kinds of place:
 *   - a MADE ESTATE (world/generate.ts): worked out from a seed number, a new one for each
 *     seed. This is the game's (the owner, Nov 2026: "drop real ground");
 *   - Saddell on Kintyre (world/saddell.ts: real ground from Scotland's LiDAR survey), kept
 *     for `?place=saddell` and its tests, and loaded only if asked for (it is 2 MB);
 *   - the proving ground (world/provingGround.ts), a flat field with test lanes made by code,
 *     which most tests drive on and `?place=proving` brings up.
 */
export interface Region {
  id: string;
  name: string;
  /** The field's size east-west and north-south (m). */
  sizeX: number;
  sizeZ: number;
  /** Heights: `nx` x `nz` points `cell` m apart, row-major (`row * nx + col`; rows along z). */
  cell: number;
  nx: number;
  nz: number;
  heights: Float32Array;
  /**
   * FINE GROUND (the compact estate, world/compact.ts; docs/COMPACT_ESTATES_PLAN.md): where the
   * ground is shaped finer than the grid, in whole squares of `tile` grid cells a side (the
   * drawing's own tiles, `CONFIG.terrain.tileCells`), `across` of them along x. A square that has
   * it holds its own heights every `cell` m, (tile x the grid's cell / `cell` + 1) points a side,
   * row-major like `heights`; null where the grid is all there is. The grid's own points inside
   * such a square hold the same heights as the fine points they coincide with, so the ground
   * drawn from far off (from the grid) is the fine ground with points left out.
   */
  fine?: { cell: number; tile: number; across: number; tiles: (Float32Array | null)[] };
  /** Softness, 0..255 for 0..1: `softNx` x `softNz` points `softCell` m apart, row-major. */
  softCell: number;
  softNx: number;
  softNz: number;
  softness: Uint8Array;
  /** What the ground is surfaced with, on the softness grid: 0 grass, 1 gravel, 2 concrete or tarmac, 3 a track's bare earth. */
  surface: Uint8Array;
  /** Is all soft ground here bare earth (the test field's lanes), or only what is marked 3 in `surface` (a real hill, which is green until it is truly wet)? */
  bareSoft: boolean;
  /** The sea's height on the field's own datum (m), where the place has a shore (null: none). */
  seaLevel: number | null;
  /** A real place's datum: the height above the sea of its field's 0 (m; a made estate has none). Read for things that live in a band of height (the animals). */
  datum?: number;
  /** Things the winch hook can go round. `y` is filled in from the ground. */
  anchors: Anchor[];
  /** Painted boards that say what a lane is for. */
  signs: { x: number; z: number; yaw: number; text: string }[];
  /** Gateways: a pair of posts either side of (x, z), the opening `width` m, across the heading `yaw`. */
  gates: { x: number; z: number; yaw: number; width: number; label?: string }[];
  /** Trees for the look of the place (not solid, not for the winch): x, z and a size factor each. */
  trees: [number, number, number][];
  /** Where the truck stands at the start, and the workbench (heading: rad about +y, 0 faces north). */
  start: { x: number; z: number; yaw: number };
  bench: { x: number; z: number; yaw: number };
  /** A shed over the workbench, its open front the way `yaw` faces (null: the bench stands in the open). */
  shed: { x: number; z: number; yaw: number } | null;
  /** The home base on a made estate: the barn (world/barnPlan.ts), its open front the way `yaw` faces; null elsewhere. */
  barn?: { x: number; z: number; yaw: number } | null;
  /**
   * A second truck, abandoned somewhere out on the place, to be found and brought home (null:
   * none): where she stands, and `seen`: where the map says she was last seen, roughly (a ring `r` m across).
   */
  /** (`find`: how she is found: standing on the hill track, in an old byre beside it, or off it in the bushes.) */
  lost: { x: number; z: number; yaw: number; find: 'hill' | 'byre' | 'bushes'; seen: { x: number; z: number; r: number } } | null;
  /**
   * The other recovery jobs: trucks in trouble out on the place, to be got out and brought home
   * (world/generate.ts stage 5b). `id` is the truck's; `roll` (rad) lays her on her side; `seen`
   * is the map's pencilled ring and `note` what is written by it.
   * (`cls`: the class of job she is, 1 to 4, where the map says; else dealt from where she lies.)
   */
  jobs: { id: string; kind: 'bogged' | 'rolled' | 'tank' | 'depot' | 'fell'; x: number; z: number; yaw: number; roll: number; seen: { x: number; z: number; r: number }; note: string; cls?: number }[];
  /** Boulders: solid, to be steered round (x, z, radius, height: m). */
  rocks: [number, number, number, number][];
  /** Buildings (view/sceneryView.ts draws each kind; they are solid): where, and which way their front faces. */
  /** (`byre`: an open-fronted shed a truck can stand in and be driven out of: its front, toward its track, has no wall.) */
  buildings: { kind: 'house' | 'barn' | 'bothy' | 'hut' | 'ruin' | 'mast' | 'byre' | 'cairn'; x: number; z: number; yaw: number }[];
  /** A made estate's built tracks, each as points a metre apart (for the drawing of their wheel marks; none elsewhere). */
  ways?: [number, number][][];
  /**
   * Its side trails (generate.ts stage 6): old ways that are not built, just two wheel marks
   * over the ground, as points a metre apart. `spur`: off a track to somewhere; `shortcut`:
   * across a loop of a track. `name`: written along it on the map (or nothing).
   */
  trails?: { pts: [number, number][]; kind: 'spur' | 'shortcut'; name: string }[];
  /** Running water, for the look of it: each burn as a line of points and its width (m). */
  /**
   * (W2: `surface`, the water's height at each point, where the place says it: a made estate's;
   * else it stands 0.22 m above the ground at its line. `depth`, how deep it is over its bed
   * as designed; `current`, its speed at the middle (m/s), downstream: toward the lower end.)
   */
  streams: { pts: [number, number][]; width: number; surface?: number[]; depth?: number; current?: number }[];
  /** (W2) Where each track crosses a burn: the middle of the crossing, the track's heading (0 north), and which burn (an index into `streams`; 0 the river). */
  fords?: { x: number; z: number; yaw: number; burn: number }[];
  /** (W5) The old roads, to the fallen old bridges, as points a metre apart (drawn and mapped as trails are). */
  oldRoads?: [number, number][][];
  /** (W3) The old fords beside the bridges: a way down to the river and up again, as points a metre apart. */
  oldFords?: [number, number][][];
  /** (W3) Bridges: a deck from (x0, y0, z0) to (x1, y1, z1) (its top at each end), `width` m wide, and its weight limit (tonnes). Its state, standing or down, is the world's (sim/bridges.ts). */
  bridges?: { id: string; x0: number; z0: number; y0: number; x1: number; z1: number; y1: number; width: number; limit: number; ruined?: boolean }[];
  /** (W5) Places worth finding: what, its name, where, and how near counts as found (m). */
  pois?: { kind: 'depot' | 'viewpoint' | 'oldbridge' | 'gate'; name: string; x: number; z: number; r: number }[];
  /** (W5) Field gates across old roads: a hinged gate between two posts, shut as the estate is made (its state is the world's). */
  fieldGates?: { id: string; x: number; z: number; yaw: number; width: number }[];
  /** Standing water: a tarn's middle, radius and surface height (m). */
  tarns: { x: number; z: number; r: number; y: number }[];
  /** Small plants: x, z, a size factor, and the kind (0 a bush, 1 a clump of reeds). */
  bushes: [number, number, number, number][];
  /** Named places, for the paper map. */
  places: { x: number; z: number; name: string }[];
  /** Where the drive ends: stopped within `r` m of here with the engine stopped. */
  finish: { x: number; z: number; r: number };
  /** Marker stakes down the test lanes (the proving ground only). */
  lanes: { x: number; from: number; to: number; off: number }[];
  /** Who the ground's data is owed to. */
  credits: string;
  /** A real place whose wrecks are dealt each game and heard of by radio (sim/rumours.ts; docs/REAL_PLACES_PLAN.md R2). */
  rumours?: boolean;
}

export interface Anchor {
  id: string;
  kind: 'post' | 'tree';
  x: number;
  z: number;
}

/** The made estate this game is on, with what the tests and the map want of its design (null on the other places). */
export let MADE: Made | null = null;

/**
 * Which place. In the browser: a made estate from the seed the first page settled (or
 * `?seed=`; none given: a new one each visit), unless the address says `?place=proving` or
 * `?place=saddell`, `?place=alpine`, `?place=rubicon` or `?place=yungas`. Outside a browser (the tests): the proving ground, unless the test asked
 * for another by name before loading the game's code (DEAD_IRON_PLACE = saddell, or made with DEAD_IRON_SEED).
 */
async function choose(): Promise<Region> {
  // (The kind of country is laid over the settings first: the estate is made from them.)
  // (The trial ground: a map of its own, with the forest's colours; its ground drawn in larger tiles. The PC's finer drawing is left off it by the ground's view itself, view/terrainView.ts.)
  const trial = (): Region => {
    applyBiome('forest');
    (CONFIG.terrain as { tileCells: number }).tileCells = CONFIG.trialGround.tileCells;
    return trialGround();
  };
  // (The compact glen, world/compact.ts: a designed map of its own, in forest country; its ground drawn in tiles the size of its fine squares.)
  const glen = (): Region => {
    applyBiome('forest');
    (CONFIG.terrain as { tileCells: number }).tileCells = CONFIG.compact.tile;
    MADE = compactGlen().made;
    return MADE.region;
  };
  // (A real, surveyed place, baked ahead by tools/terrain/: a map of its own, in its own country (Saddell: forest; the
  // Alpine Loop, world/alpine.ts: `CONFIG.biomes.alpine`, high mountain; the Rubicon Trail, world/rubicon.ts: `CONFIG.biomes.rubicon`, Sierra granite; the Yungas road, world/yungas.ts: `CONFIG.biomes.yungas`, Andean cloud forest); its ground drawn in tiles the size of its fine squares.)
  const real = async (place: 'saddell' | 'alpine' | 'rubicon' | 'yungas' = 'saddell'): Promise<Region> => {
    applyBiome(place === 'saddell' ? 'forest' : place);
    const region =
      place === 'alpine'
        ? (await import('./alpine')).alpine()
        : place === 'rubicon'
          ? (await import('./rubicon')).rubicon()
          : place === 'yungas'
            ? (await import('./yungas')).yungas()
            : (await import('./saddell')).saddell();
    if (region.fine) (CONFIG.terrain as { tileCells: number }).tileCells = region.fine.tile;
    return region;
  };
  const made = (seed: number, biome: string | null | undefined): Region => {
    if (biome === 'trial') return trial();
    if (biome === 'glen') return glen();
    // ('any': the country by the estate number, with sometimes a second's ground mixed in: W4.)
    const pick = biome === 'any' ? biomeForSeed(seed) : { id: isBiome(biome) ? biome : 'forest', also: null };
    applyBiome(pick.id, pick.also);
    MADE = generate(seed);
    MADE.region.name = `${biomeLabel()} ${seed}`;
    return MADE.region;
  };
  if (typeof location === 'undefined') {
    const env = (globalThis as { process?: { env?: Record<string, string | undefined> } }).process?.env;
    if (env?.DEAD_IRON_PLACE === 'saddell') return real();
    if (env?.DEAD_IRON_PLACE === 'alpine') return real('alpine');
    if (env?.DEAD_IRON_PLACE === 'rubicon') return real('rubicon');
    if (env?.DEAD_IRON_PLACE === 'yungas') return real('yungas');
    if (env?.DEAD_IRON_PLACE === 'trial') return trial();
    if (env?.DEAD_IRON_PLACE === 'glen') return glen();
    if (env?.DEAD_IRON_PLACE === 'made') return made(seedFrom(env.DEAD_IRON_SEED) ?? 1, env.DEAD_IRON_BIOME);
    return provingGround();
  }
  const q = new URLSearchParams(location.search);
  if (q.get('place') === 'proving') return provingGround();
  if (q.get('place') === 'trial') return trial();
  if (q.get('place') === 'glen') return glen();
  if (q.get('place') === 'saddell' || (PLACE.biome ?? q.get('biome')) === 'saddell') return real();
  if (q.get('place') === 'alpine' || (PLACE.biome ?? q.get('biome')) === 'alpine') return real('alpine');
  if (q.get('place') === 'rubicon' || (PLACE.biome ?? q.get('biome')) === 'rubicon') return real('rubicon');
  if (q.get('place') === 'yungas' || (PLACE.biome ?? q.get('biome')) === 'yungas') return real('yungas');
  return made(PLACE.seed ?? seedFrom(q.get('seed')) ?? 1 + Math.floor(Math.random() * 99999), PLACE.biome ?? q.get('biome'));
}

export const REGION: Region = await choose();
// (The quality tier's haze over the place's own: src/tier.ts. Nothing in the tests: no tier is applied there.)
scaleHaze();

/** Heights of the cable's place on an anchor above its foot (m). */
export const ANCHOR_HEIGHT = { post: 0.75, tree: 0.6 } as const;
