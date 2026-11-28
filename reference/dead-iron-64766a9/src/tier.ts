import { CONFIG } from './config';

/**
 * QUALITY TIERS (CONFIG.tiers): which one this game is drawn at, and laying its settings over
 * CONFIG. Only how the world is drawn changes; the simulation reads none of these settings
 * (tests/tier.test.ts), so players on different tiers share one game.
 *
 * Which tier: `?tier=light|high` in the address; else the first page's choice (remembered as
 * `deadiron.tier`); else by the device. A standalone headset's browser (the Quest's, a
 * Pico's), a phone or a tablet is `light`; anything else, a PC's browser, is `high`.
 */
export type TierId = keyof typeof CONFIG.tiers;
export const TIERS = Object.keys(CONFIG.tiers) as TierId[];
export const isTier = (id: unknown): id is TierId => typeof id === 'string' && (TIERS as string[]).includes(id);

/** The tier a device would get by itself, from what its browser says it is. */
export function detectTier(agent: string, touchPoints = 0): TierId {
  // Standalone headsets: the Quest's browser calls itself OculusBrowser and names the Quest; Pico's and Android XR's are Android.
  if (/OculusBrowser|Quest|Pico|Android|iPhone|iPad|Mobile/i.test(agent)) return 'light';
  // An iPad asking for the desktop site says it is a Mac, but a Mac has no touchscreen.
  if (/Macintosh/.test(agent) && touchPoints > 1) return 'light';
  return 'high';
}

/** The tier asked for: the address, then the first page's choice, then the device. */
export function chooseTier(): TierId {
  if (typeof location === 'undefined' || typeof navigator === 'undefined') return 'light';
  const asked = new URLSearchParams(location.search).get('tier');
  if (isTier(asked)) return asked;
  try {
    const kept = localStorage.getItem('deadiron.tier');
    if (isTier(kept)) return kept;
  } catch {
    /* no storage */
  }
  return detectTier(navigator.userAgent, navigator.maxTouchPoints ?? 0);
}

/** The tier the game is drawn at (null until `applyTier`: the tests never apply one, and play on CONFIG as it stands, the light tier's numbers). */
export let TIER: TierId | null = null;

type Tree = Record<string, unknown>;

/** Sets the CONFIG setting at a dotted path (a list is copied, so the tiers' own are never changed). */
export function setPath(root: Tree, path: string, value: unknown): void {
  const keys = path.split('.');
  let at = root;
  for (const k of keys.slice(0, -1)) {
    if (typeof at[k] !== 'object' || at[k] === null) throw new Error(`no setting ${path}`);
    at = at[k] as Tree;
  }
  const last = keys[keys.length - 1];
  if (!(last in at)) throw new Error(`no setting ${path}`);
  at[last] = structuredClone(value);
}

/** Reads the CONFIG setting at a dotted path. */
export function getPath(root: Tree, path: string): unknown {
  let at: unknown = root;
  for (const k of path.split('.')) at = (at as Tree)?.[k];
  return at;
}

/**
 * Lays a tier's settings over CONFIG. Called once by the first page (main.ts) before the
 * game's code loads, so every view reads them as it is built; a second call does nothing.
 */
export function applyTier(id: TierId): void {
  if (TIER) return;
  for (const [path, value] of Object.entries(CONFIG.tiers[id].set)) setPath(CONFIG as unknown as Tree, path, value);
  // For comparing on the headset (owner, 24 Nov 2026): `?patch=off` draws no real-shape ruts (the ground's shader ruts stay), `?water=lit` / `?water=flat` the PC's or the cheap water.
  if (typeof location !== 'undefined') {
    const q = new URLSearchParams(location.search);
    if (q.get('patch') === 'off') (CONFIG.dig.patch as { on: boolean }).on = false;
    // `?ground=old`: the ground drawn as before the lighter ground (change set 250): blocks kept in tiles to 360 m, tiles' distance to their bounding sphere, two-sided skirts, the light tier's 30 m rut patch.
    if (q.get('ground') === 'old') {
      Object.assign(CONFIG.terrain as { farFrom: number; square: boolean; skirtSides: number }, { farFrom: 3, square: false, skirtSides: 2 });
      if (id === 'light') (CONFIG.dig.patch as { span: number }).span = 30;
    }
    // For comparing on the headset (owner, 25 Nov 2026): `?ground=close` pulls the ground's levels of detail in (full detail to 40 m, not 60, and so on: fewer triangles, and far blocks drawn whole from 110 m); `?ground=simple` takes the ground's per-pixel extras off (tufts and stones in its colour, the tyre-mark dabs, the dark discs under rocks, the standing tufts), a plainer ground that costs the screen less.
    if (q.get('ground') === 'close') {
      setPath(CONFIG as unknown as Tree, 'terrain.detail', [
        { every: 1, within: 40 },
        { every: 2, within: 110 },
        { every: 4, within: 250 },
        { every: 8, within: 550 },
        { every: 16, within: 1e9 },
      ]);
    }
    if (q.get('ground') === 'simple') {
      for (const path of ['terrain.surfaceDetail.on', 'terrain.marks.on', 'terrain.contact.on', 'terrain.clutter.on']) setPath(CONFIG as unknown as Tree, path, false);
    }
    const water = q.get('water');
    if (water === 'lit' || water === 'flat') {
      (CONFIG.waterLook as { look: string }).look = water;
      (CONFIG.splash as { look: string }).look = water === 'lit' ? 'spray' : 'drops';
    }
  }
  TIER = id;
}

let hazed = false;
/** The tier's share of the place's own haze: called once the place and its biome are settled (world/region.ts), as a biome sets its own haze. */
export function scaleHaze(): void {
  if (!TIER || hazed) return;
  (CONFIG.terrain as { haze: number }).haze *= CONFIG.tiers[TIER].hazeScale;
  hazed = true;
}
