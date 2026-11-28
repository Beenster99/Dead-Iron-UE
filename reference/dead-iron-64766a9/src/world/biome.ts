import { SPECS } from '../sim/specs';
import { CONFIG } from '../config';

/**
 * Biomes: the kind of country a made estate is (CONFIG.biomes). A biome is a set of changes
 * laid over the game's settings BEFORE the estate is made and anything is drawn: the
 * generator, the ground's shader, the sky and the trees all read the settings as they then stand.
 */
export type BiomeId = keyof typeof CONFIG.biomes;
export const BIOMES = Object.keys(CONFIG.biomes) as BiomeId[];
export const isBiome = (id: string | null | undefined): id is BiomeId => !!id && (BIOMES as string[]).includes(id);

type Tree = { [key: string]: unknown };
const isTree = (v: unknown): v is Tree => typeof v === 'object' && v !== null && !Array.isArray(v);

/** Lays `over` onto `into`, branch by branch (a list or a number replaces what was there). */
function lay(into: Tree, over: Tree): void {
  for (const [k, v] of Object.entries(over)) {
    if (isTree(v) && isTree(into[k])) lay(into[k] as Tree, v);
    else into[k] = isTree(v) ? structuredClone(v) : Array.isArray(v) ? [...v] : v;
  }
}

/** Each kind of vehicle's tyre grip as it stood before any biome. */
const grips: Record<string, number> = {};

/** The settings a biome may change, as they stood before any biome was laid on (to go back to). */
let plain: { made: Tree; terrain: Tree; scenery: Tree; mud: Tree; weather: Tree; air: Tree; grip: number } | null = null;
export let BIOME: BiomeId = 'forest';

/**
 * (W4) "By the estate number": the country chosen from the seed, and for some seeds
 * (`CONFIG.biomeMix.share`) a second country's GROUND mixed in (`biomeMix.weight` of the way
 * toward it): its mud, its softness, its trees' cover and its hazards; the look stays the first's.
 * A fixed rule from the seed, so everyone in a room makes the same country from the code.
 */
export function biomeForSeed(seed: number): { id: BiomeId; also: BiomeId | null } {
  const h = (salt: number): number => {
    let x = Math.imul(seed ^ salt, 0x45d9f3b);
    x = Math.imul(x ^ (x >>> 16), 0x45d9f3b);
    return ((x ^ (x >>> 16)) >>> 0) / 4294967296;
  };
  // (Nor the long route or the trial ground: maps of their own, chosen by name.)
  const pool = BIOMES.filter((b) => b !== 'snow' && b !== 'long' && b !== 'trial' && b !== 'glen' && b !== 'saddell' && b !== 'alpine' && b !== 'rubicon' && b !== 'yungas');
  // (In turn by the number, so neighbouring estates are never the same country.)
  const id = pool[seed % pool.length];
  const others = pool.filter((b) => b !== id);
  const also = h(0x77) < CONFIG.biomeMix.share ? others[Math.floor(h(0x93) * others.length)] : null;
  return { id, also };
}

/** Lays the numbers of `over` onto `into` `w` of the way (numbers only; lists and words: `over`'s if `w` is a half or more). */
function blend(into: Tree, over: Tree, w: number): void {
  for (const [k, v] of Object.entries(over)) {
    if (isTree(v) && isTree(into[k])) blend(into[k] as Tree, v, w);
    else if (typeof v === 'number' && typeof into[k] === 'number') into[k] = (into[k] as number) + (v - (into[k] as number)) * w;
    else if (w >= 0.5) into[k] = isTree(v) ? structuredClone(v) : Array.isArray(v) ? [...v] : v;
  }
}

/** Makes the settings those of a biome (and, with `also`, that country's ground mixed in). Call before the estate is made. */
export function applyBiome(id: BiomeId, also: BiomeId | null = null): void {
  const C = CONFIG as unknown as { made: Tree; terrain: Tree; scenery: Tree; weather: Tree; air: Tree; truck: { tyre: { mu: number }; mud: Tree } };
  plain ??= { made: structuredClone(C.made), terrain: structuredClone(C.terrain), scenery: structuredClone(C.scenery), mud: structuredClone(C.truck.mud), weather: structuredClone(C.weather), air: structuredClone(C.air), grip: C.truck.tyre.mu };
  lay(C.made, structuredClone(plain.made));
  lay(C.terrain, structuredClone(plain.terrain));
  lay(C.scenery, structuredClone(plain.scenery));
  lay(C.truck.mud, structuredClone(plain.mud));
  lay(C.weather, structuredClone(plain.weather));
  lay(C.air, structuredClone(plain.air));
  const b = CONFIG.biomes[id] as unknown as { grip: number; made: Tree; terrain: Tree; scenery: Tree; mud?: Tree; weather?: Tree; air?: Tree };
  lay(C.made, b.made);
  lay(C.terrain, b.terrain);
  lay(C.scenery, b.scenery);
  // (What the soft ground is made of: snow is not mud. The truck's mud model reads these each step.)
  if (b.mud) lay(C.truck.mud, b.mud);
  // (Its weather: what falls, and how it is drawn: snow, not rain.)
  if (b.weather) lay(C.weather, b.weather);
  // (Its air's own haze in the valleys (the PC's, CONFIG.air): the Sierra's is clear, the Yungas' cloud forest thick. Drawing only.)
  if (b.air) lay(C.air, b.air);
  // (Every kind of vehicle's tyres: sim/specs.ts.)
  for (const [id, spec] of Object.entries(SPECS)) {
    grips[id] ??= spec.tyre.mu;
    spec.tyre.mu = grips[id] * b.grip;
  }
  void plain.grip;
  BIOME = id;
  ALSO = also;
  if (also && also !== id) {
    const o = CONFIG.biomes[also] as unknown as { made: Tree & { softness?: Tree; trees?: Tree; hazards?: Tree }; mud?: Tree };
    const w = CONFIG.biomeMix.weight;
    if (o.mud) blend(C.truck.mud, o.mud, w);
    const md = C.made as Tree;
    for (const k of ['softness', 'trees', 'hazards'] as const) if (o.made[k]) blend(md[k] as Tree, o.made[k] as Tree, w);
  }
}

/** The second country mixed in (null: none). */
export let ALSO: BiomeId | null = null;

/** What the country is called, mix and all. */
export const biomeLabel = (): string => (ALSO ? `${CONFIG.biomes[BIOME].label}, with ${CONFIG.biomes[ALSO].label.toLowerCase()} ground` : CONFIG.biomes[BIOME].label);
