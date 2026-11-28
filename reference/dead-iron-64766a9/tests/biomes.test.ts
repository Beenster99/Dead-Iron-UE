import { expect, it, vi } from 'vitest';

/**
 * COUNTRIES (the richer-worlds run, W4; CONFIG.biomes, world/biome.ts): each makes a clearly
 * different place, measured: how much is planted, how soft the ground is, how much loose rock,
 * how much is under the sea, how much concrete, and how the ground takes a wheel (its mud).
 * Ten estates "by the estate number" differ from each other the same way.
 */
const env = (globalThis as unknown as { process: { env: Record<string, string> } }).process.env;

interface Look {
  name: string;
  trees: number;
  soft: number;
  rocks: number;
  sea: number;
  concrete: number;
  grass: number;
  /** How much of it is water half a metre deep or more (the river, the pits, the sea). */
  water: number;
  mud: number[];
}

async function lookOf(seed: number, biome: string): Promise<Look> {
  vi.resetModules();
  env.DEAD_IRON_PLACE = 'made';
  env.DEAD_IRON_SEED = String(seed);
  env.DEAD_IRON_BIOME = biome;
  const { REGION } = await import('../src/world/region');
  const { CONFIG } = await import('../src/config');
  const { waterDepth } = await import('../src/sim/water');
  const R = REGION;
  let soft = 0;
  let n = 0;
  for (let i = 0; i < R.softness.length; i += 11, n++) soft += R.softness[i] / 255;
  let sea = 0;
  let m = 0;
  for (let i = 0; i < R.heights.length; i += 11, m++) if (R.seaLevel !== null && R.heights[i] < R.seaLevel) sea++;
  let water = 0;
  let w = 0;
  for (let x = -R.sizeX / 2; x < R.sizeX / 2; x += 6) for (let z = -R.sizeZ / 2; z < R.sizeZ / 2; z += 6, w++) if (waterDepth(x, z) > 0.5) water++;
  let concrete = 0;
  for (let i = 0; i < R.surface.length; i++) if (R.surface[i] === 2) concrete++;
  const M = CONFIG.truck.mud;
  return { name: R.name, trees: R.trees.length, soft: soft / n, rocks: R.rocks.length, sea: sea / m, concrete, grass: CONFIG.terrain.colours.grass, water: water / w, mud: [M.muLoss, M.dragSoft, M.digRate, M.staticSink] };
}

/** How different two places are: the largest of their differences, each scaled to what is a clear difference. */
function apart(a: Look, b: Look): number {
  const ch = (c: number) => [(c >> 16) & 255, (c >> 8) & 255, c & 255];
  const [ar, ag, ab] = ch(a.grass);
  const [br, bg, bb] = ch(b.grass);
  return Math.max(
    Math.abs(a.trees - b.trees) / Math.max(2000, 0.35 * Math.max(a.trees, b.trees)),
    Math.abs(a.soft - b.soft) / 0.04,
    Math.abs(a.rocks - b.rocks) / Math.max(150, 0.5 * Math.max(a.rocks, b.rocks)),
    Math.abs(a.sea - b.sea) / 0.03,
    Math.abs(a.concrete - b.concrete) / 200,
    Math.abs(a.water - b.water) / Math.max(0.004, 0.4 * Math.max(a.water, b.water)),
    Math.hypot(ar - br, ag - bg, ab - bb) / 20,
    Math.max(...a.mud.map((v, i) => Math.abs(v - b.mud[i]) / 0.06)),
  );
}

it('the six countries each make a clearly different place on the same estate number', async () => {
  const looks: Look[] = [];
  for (const b of ['forest', 'moor', 'valley', 'quarry', 'base', 'coast']) looks.push(await lookOf(4242, b));
  for (let i = 0; i < looks.length; i++) for (let j = i + 1; j < looks.length; j++) expect(apart(looks[i], looks[j]), `${looks[i].name} against ${looks[j].name}`).toBeGreaterThan(1);
  // What each is known by.
  const by = Object.fromEntries(looks.map((l, k) => [['forest', 'moor', 'valley', 'quarry', 'base', 'coast'][k], l]));
  expect(by.moor.trees).toBeLessThan(by.forest.trees / 5);
  expect(by.moor.soft).toBeGreaterThan(by.forest.soft);
  expect(by.quarry.rocks).toBeGreaterThan(by.forest.rocks * 3);
  expect(by.quarry.soft).toBeLessThan(by.forest.soft);
  expect(by.coast.sea).toBeGreaterThan(0.03);
  expect(by.base.concrete).toBeGreaterThan(200);
  expect(by.valley.trees).toBeGreaterThan(by.moor.trees * 10);
}, 200_000);

it('ten estates by the estate number are ten clearly different places, of several countries', async () => {
  const looks: Look[] = [];
  for (let seed = 1; seed <= 10; seed++) looks.push(await lookOf(seed * 7907, 'any'));
  const country = (l: Look): string => l.name.replace(/ \d+$/, '').split(',')[0];
  const kinds = new Set(looks.map(country));
  expect(kinds.size, [...kinds].join('; ')).toBeGreaterThanOrEqual(5);
  for (let i = 0; i < looks.length; i++) for (let j = i + 1; j < looks.length; j++) {
    // (Two of one country on two seeds differ by their ground's lie; two countries by everything.)
    if (country(looks[i]) === country(looks[j])) continue;
    expect(apart(looks[i], looks[j]), `${looks[i].name} against ${looks[j].name}`).toBeGreaterThan(1);
  }
}, 300_000);
