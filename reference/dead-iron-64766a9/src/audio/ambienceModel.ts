import { CONFIG } from '../config';

/**
 * How much of each of the world's own sounds there is, from where you are and what the day
 * is doing (change set 245; settings `CONFIG.audio.ambience`). Pure, so the tests can ask it
 * what a dawn on a moor or a gale on a crest does; audio/ambience.ts makes the noises.
 */
export interface AmbientEnv {
  /** The hour of the day, 0..24, and the daylight (0 night .. 1 day, view/skyView.ts `daylightAt`). */
  hour: number;
  daylight: number;
  /** The weather now (sim/weather.ts `weatherNow`): rain, cloud and fog 0..1. */
  rain: number;
  cloud: number;
  fog: number;
  /** The kind of country (world/biome.ts). */
  biome: string;
  /** Tree cover where you are, 0..1 (sim/weather.ts `coverAt`). */
  cover: number;
  /** How far above the ground round about you stand (m): positive on a crest, negative in a hollow. */
  crest: number;
}

const clamp = (v: number, lo: number, hi: number): number => Math.min(hi, Math.max(lo, v));

/** A biome's numbers (those not given: as it were). */
export function biomeAmbience(id: string): { birds: number; wind: number; water: number; calls?: Partial<Record<Bird, number>>; owl?: 'tawny' | 'horned' } {
  const B = CONFIG.audio.ambience.biomes;
  return B[id] ?? B.forest;
}

/** The wind, 0 still .. about 1.5 a gale: always some; the weather's, the crest's, less under trees. */
export function windLevel(e: AmbientEnv): number {
  const W = CONFIG.audio.ambience.wind;
  const base = W.base + e.rain * W.rain + e.cloud * W.cloud - e.fog * W.fog;
  const lie = 1 + 0.5 * clamp(e.crest / W.crest, -1, 1);
  return clamp(base * biomeAmbience(e.biome).wind * lie * (1 - W.shelter * e.cover), 0.03, 1.6);
}

/** How much the trees say in the wind, 0..: from the cover and the wind (audio/natureProcessor.js makes the leaves' and needles' sound). */
export function treeHiss(e: AmbientEnv, wind: number): number {
  return e.cover * Math.pow(clamp(wind, 0, 1.6), 1.5);
}

/** How near the first or last light of the day it is, 0..1 (the birds' chorus). */
export function dawnness(hour: number): number {
  const D = CONFIG.day;
  const near = (h: number, width: number): number => {
    const d = Math.min(Math.abs(hour - h), 24 - Math.abs(hour - h));
    return Math.exp(-((d / width) ** 2));
  };
  return Math.max(near(D.sunrise, 1.3), near(D.sunset, 1.6));
}

/** Bird calls a minute, within hearing: most at dawn and dusk and over trees, none at night, in the rain or in a gale. */
export function birdRate(e: AmbientEnv): number {
  const K = CONFIG.audio.ambience.birds;
  const wind = windLevel(e);
  const density = K.open + (1 - K.open) * e.cover;
  const dry = 1 - clamp(e.rain / K.quiet, 0, 1);
  const calm = 1 - clamp((wind - 0.5) / (K.windy - 0.5), 0, 1);
  const chorus = 1 + (K.dawn - 1) * dawnness(e.hour);
  return K.rate * biomeAmbience(e.biome).birds * clamp(e.daylight, 0, 1) ** 2 * density * dry * calm * chorus;
}

/** An owl's calls a minute at night, more under trees, none in rain. */
export function owlRate(e: AmbientEnv): number {
  const K = CONFIG.audio.ambience.birds;
  const night = (1 - clamp(e.daylight * 1.6, 0, 1)) ** 2;
  return K.owls * biomeAmbience(e.biome).birds * night * (0.25 + 0.75 * e.cover) * (1 - clamp(e.rain / 0.4, 0, 1)) * (1 - clamp((windLevel(e) - 0.6) / 0.6, 0, 1));
}

export type Bird = 'chaffinch' | 'blackbird' | 'pigeon' | 'cuckoo' | 'curlew' | 'oystercatcher' | 'chickadee' | 'thrush' | 'warbler' | 'tinamou';

/**
 * Which bird calls (`r` a random number 0..1): finches, blackbirds and pigeons in the trees, a
 * cuckoo now and then where there are some, curlews on open ground, oystercatchers by the sea.
 * (All of them birds whose calls are whistles and coos, which can be computed well; a crow's
 * caw or a gull's cry cannot, and a bad one is worse than none.) A real place far from Scotland
 * names its own birds (`ambience.biomes.<id>.calls`: how much each is heard under trees, 1 the most;
 * on open ground the woodland birds are heard less, as at home): the Sierra's and the Rockies'
 * chickadees, hermit thrushes and warblers; the Andes' cloud forest's tinamous and thrushes.
 */
export function pickBird(e: AmbientEnv, r: number): Bird {
  const open = 1 - e.cover;
  const own = biomeAmbience(e.biome).calls;
  const moor = e.biome === 'moor' || e.biome === 'valley' || e.biome === 'coast' ? 1 : 0.3;
  const w: [Bird, number][] = own ? (Object.entries(own) as [Bird, number][]).map(([b, k]) => [b, k * (0.3 + 0.7 * e.cover)]) : [
    ['chaffinch', 0.1 + 0.6 * e.cover],
    ['blackbird', 0.08 + 0.45 * e.cover + 0.35 * dawnness(e.hour)],
    ['pigeon', 0.05 + 0.4 * e.cover],
    ['cuckoo', 0.12 * (0.3 + e.cover)],
    ['curlew', 0.6 * open * moor],
    ['oystercatcher', e.biome === 'coast' ? 0.8 : 0],
  ];
  const total = w.reduce((s, [, k]) => s + k, 0);
  let x = r * total;
  for (const [b, k] of w) {
    x -= k;
    if (x <= 0) return b;
  }
  return w[0]?.[0] ?? 'chaffinch';
}

/** How a sound falls away with distance `d` (m) to its range `range`: close to full at the edge, thinning quickly and gone at the range. */
export function fall(d: number, range: number): number {
  return clamp(1 - d / range, 0, 1) / (1 + d / 6);
}

/** A burn's loudness at `d` m from its edge (0..1 of CONFIG.audio.ambience.burn.gain): swifter and in spate louder, wider a little. */
export function burnLevel(d: number, current: number, width: number, flood: number, biome: string): number {
  const K = CONFIG.audio.ambience.burn;
  const swift = 0.45 + 0.55 * clamp(current / K.current, 0, 1);
  const size = 0.8 + 0.2 * clamp(width / 4, 0, 1);
  return fall(d, K.range) * swift * size * (1 + (K.flood - 1) * clamp(flood, 0, 1)) * biomeAmbience(biome).water;
}

/** How far off a burn sounds, 0 at hand (each bubble heard) .. 1 only its wash (beyond CONFIG.audio.ambience.burn.far m). */
export function burnFar(d: number): number {
  return clamp(d / CONFIG.audio.ambience.burn.far, 0, 1);
}

/** A tarn's lapping or the sea's swell at `d` m (0..1 of CONFIG.audio.ambience.shore.gain). */
export function shoreLevel(d: number, biome: string): number {
  return fall(d, CONFIG.audio.ambience.shore.range) * biomeAmbience(biome).water;
}
