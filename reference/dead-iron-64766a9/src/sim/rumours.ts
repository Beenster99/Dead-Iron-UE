import { CONFIG } from '../config';
import { REGION } from '../world/region';
import { len2 } from '../core/math';
import { groundHeight, obstaclesNear, surfaceAt, inField } from './terrain';
import { waterAt } from './water';
import { award } from './rewards';
import { specOf } from './specs';
import type { EntityId } from '../core/ids';
import type { TruckState, WorldState } from './world';

/**
 * RUMOURED WRECKS (docs/REAL_PLACES_PLAN.md R2; the owner, 27 Nov 2026: "the vehicles are not
 * predefined on the maps ... there has to be more of a little bit maybe like Forza Horizon, where
 * it's like the barn finds ... I've heard a rumour that there's a truck in this condition, in this
 * location, this general direction"; CONFIG.rumours).
 *
 * On a real place (`Region.rumours`) the map marks no wreck. Each game deals a few from a POOL OF
 * SITES worked out from the ground itself (`wreckSites`: level enough to stand on, clear of trees
 * and the tracks, off from the barn), so they lie somewhere new every game:
 *   - PROJECTS: nearly whole, sat a few years (a job of the first or second class: sim/severity.ts);
 *   - DONORS: old and stripped, some on their side, the engine seized: worth only their parts.
 * They are in the world from the start, as any truck is, and may be come upon by chance; but the
 * way to find one is the RADIO (the menu's radio page, at the barn or in a cab): each listen
 * passes on one tip, as a person would say it ("a forester says..."), which way from the barn
 * and roughly how far, as a wedge on the map (`Rumour.sector`). A wreck is found when anyone
 * comes near her; then she is one of the trucks to be brought home (sim/rewards.ts `outTrucks`).
 *
 * Bearings are degrees from north (world -z), clockwise (east is +x), as on the paper map.
 * Everything here is world state, worked out on the host; the map table (R3) and the paper map
 * only draw `WorldState.rumours`.
 */
export interface Rumour {
  /** `rumour-1`, `rumour-2`... in the order heard. */
  id: string;
  /** The wreck it is about (`s.trucks[truck]`). */
  truck: EntityId;
  /** What the radio said: a sentence or two. */
  text: string;
  /** A short line for a list: "A Scout, north-west, about 1.5 km". */
  title: string;
  /** The world's time when it was heard (s). */
  heard: number;
  /** The middle of where she may be (world m), and how far out from it (m). */
  x: number;
  z: number;
  r: number;
  /** The wedge she is in: from a landmark (world x, z), a bearing range (degrees from north, clockwise; min, max), a distance range (m; min, max). Drawn in place of the ring when present. */
  sector?: { from: [number, number]; bearing: [number, number]; dist: [number, number] };
  /** Someone has come to her. */
  found?: boolean;
  /** Nearly whole, or a wreck to strip. */
  what: 'project' | 'donor';
  /** Come upon with no tip heard. */
  chance?: boolean;
}

export type Setting = 'track' | 'trees' | 'open';
export interface WreckSite {
  x: number;
  z: number;
  yaw: number;
  setting: Setting;
}

/** A dealt wreck's id: `truck-wreck-<n>`. */
export const WRECK_PREFIX = 'truck-wreck-';
export const isWreck = (id: string): boolean => id.startsWith(WRECK_PREFIX);

/** A small random stream from a number (the same number, the same stream). */
export function stream(seed: number): () => number {
  let s = (Math.abs(Math.floor(seed)) % 2147483646) + 1;
  return () => ((s = (s * 16807) % 2147483647) - 1) / 2147483646;
}

/** A fixed number in 0..1 from a place (the same place, the same number). */
function hash(x: number, z: number, k: number): number {
  const v = Math.sin(x * 12.9898 + z * 78.233 + k * 37.719) * 43758.5453;
  return v - Math.floor(v);
}

let SITES: WreckSite[] | null = null;

/** The pool of places a wreck may be dealt to on this place (none but on a real place). The same every time. */
export function wreckSites(): WreckSite[] {
  if (SITES) return SITES;
  const R = REGION;
  if (!R.rumours) return (SITES = []);
  const C = CONFIG.rumours.sites;
  // The look's trees, by 10 m square, for "clear of trees" and "in the trees".
  const trees = new Map<number, [number, number][]>();
  const tkey = (x: number, z: number): number => Math.floor(x / 10) * 100003 + Math.floor(z / 10);
  for (const [x, z] of R.trees) {
    const k = tkey(x, z);
    let l = trees.get(k);
    if (!l) trees.set(k, (l = []));
    l.push([x, z]);
  }
  const treesWithin = (x: number, z: number, r: number): number => {
    let n = 0;
    for (let gx = Math.floor((x - r) / 10); gx <= Math.floor((x + r) / 10); gx++)
      for (let gz = Math.floor((z - r) / 10); gz <= Math.floor((z + r) / 10); gz++)
        for (const [tx, tz] of trees.get(gx * 100003 + gz) ?? []) if (len2(tx - x, tz - z) < r) n++;
    return n;
  };
  // A track within `r` m: the ground's surface map read round a ring.
  const trackWithin = (x: number, z: number, r: number): boolean => {
    if (surfaceAt(x, z) > 0) return true;
    for (let d = 2.5; d <= r; d += 2.5)
      for (let a = 0; a < 12; a++) if (surfaceAt(x + Math.cos((a * Math.PI) / 6) * d, z + Math.sin((a * Math.PI) / 6) * d) > 0) return true;
    return false;
  };
  const out: WreckSite[] = [];
  const half = (n: number): number => n / 2 - C.margin;
  for (let z0 = -half(R.sizeZ); z0 <= half(R.sizeZ); z0 += C.step) {
    for (let x0 = -half(R.sizeX); x0 <= half(R.sizeX); x0 += C.step) {
      const x = x0 + (hash(x0, z0, 1) - 0.5) * C.step * 0.8;
      const z = z0 + (hash(x0, z0, 2) - 0.5) * C.step * 0.8;
      if (!inField(x, z, C.margin)) continue;
      if (R.barn && len2(x - R.barn.x, z - R.barn.z) < C.fromBarn) continue;
      const y = groundHeight(x, z);
      if (R.seaLevel !== null && y < R.seaLevel + C.aboveSea) continue;
      if (waterAt(x, z)) continue;
      // (Level enough to stand on: the rise across 6 m each way, and between the corners.)
      const gx = (groundHeight(x + 3, z) - groundHeight(x - 3, z)) / 6;
      const gz = (groundHeight(x, z + 3) - groundHeight(x, z - 3)) / 6;
      if (len2(gx, gz) > C.slope) continue;
      if (treesWithin(x, z, C.clear) > 0) continue;
      if (obstaclesNear(x, z, C.clear + 2).some((o) => len2(o.x - x, o.z - z) < C.clear + o.r)) continue;
      if (trackWithin(x, z, C.offTrack)) continue;
      const setting: Setting = trackWithin(x, z, C.byTrack) ? 'track' : treesWithin(x, z, 20) >= C.wood ? 'trees' : 'open';
      out.push({ x: Math.round(x * 10) / 10, z: Math.round(z * 10) / 10, yaw: hash(x0, z0, 3) * Math.PI * 2, setting });
    }
  }
  return (SITES = out);
}

/** Which wrecks a game has, and where: `projects` then `donors`, from the sites, `apart` m or more from each other. A mix of places: by a track, in the trees, in the open (donors never by a track where it can be helped). */
export function dealSites(seed: number): { id: EntityId; site: WreckSite; what: 'project' | 'donor'; kind: string; r: () => number }[] {
  const C = CONFIG.rumours;
  const r = stream(seed);
  r();
  const pool = wreckSites().slice();
  // (Shuffled by the game's number.)
  for (let i = pool.length - 1; i > 0; i--) {
    const j = Math.floor(r() * (i + 1));
    [pool[i], pool[j]] = [pool[j], pool[i]];
  }
  const taken: WreckSite[] = [];
  const free = (s: WreckSite): boolean => taken.every((t) => len2(t.x - s.x, t.z - s.z) >= C.apart);
  const out: ReturnType<typeof dealSites> = [];
  const wants: ('project' | 'donor')[] = [...Array(C.projects).fill('project'), ...Array(C.donors).fill('donor')];
  wants.forEach((what, n) => {
    // (A mix of places, as the pool allows: the first project by a track, the next in the trees; a donor in the trees, else off the tracks.)
    const want: (Setting | null)[] = what === 'project' ? [(['track', 'trees', null] as const)[n % 3] ?? null] : n % 2 ? ['open'] : ['trees'];
    const site = pool.find((s) => free(s) && want.includes(s.setting)) ?? (what === 'donor' ? pool.find((s) => s.setting !== 'track' && free(s)) : undefined) ?? pool.find(free);
    if (!site) return;
    taken.push(site);
    const kinds = C.kinds.filter((k) => !!CONFIG.vehicles[k as keyof typeof CONFIG.vehicles] || k === 'ranger');
    out.push({ id: `${WRECK_PREFIX}${n + 1}`, site, what, kind: kinds[Math.floor(r() * kinds.length) % kinds.length], r: stream(Math.floor(r() * 1e9)) });
  });
  return out;
}

/** The wrecks dealt in this world. */
export function wrecks(s: WorldState): TruckState[] {
  return Object.values(s.trucks).filter((t) => !!t.wreck);
}

/** The rumour about truck `id`, if any. */
export function rumourOf(s: WorldState, id: EntityId): Rumour | undefined {
  for (const k in s.rumours ?? {}) if (s.rumours![k].truck === id) return s.rumours![k];
  return undefined;
}

/** A wreck nobody has found yet (heard of or not): left off the map table and the lists. Any other truck: false. */
export function unseen(s: WorldState, t: TruckState): boolean {
  return !!t.wreck && !rumourOf(s, t.id)?.found;
}

/** Whether player `pid` is at a radio: in the barn, or in any truck's seat. Null: yes; else why not, in words. */
export function radioRefusal(s: WorldState, pid: EntityId): string | null {
  if (!REGION.rumours) return 'Nothing on the radio about wrecks here';
  for (const t of Object.values(s.trucks)) if (t.driver === pid || t.passenger === pid) return null;
  const p = s.players[pid]?.pose?.position;
  const B = REGION.barn;
  if (p && B && len2(p[0] - B.x, p[2] - B.z) < CONFIG.rumours.barnReach) return null;
  return 'The radio is in the barn, and in every cab';
}

/** The next wreck the radio could tell of (null: none, or `open` tips already out unfound). */
export function nextTip(s: WorldState): TruckState | null {
  const out = Object.values(s.rumours ?? {}).filter((r) => !r.found).length;
  if (out >= CONFIG.rumours.open) return null;
  return wrecks(s).find((t) => !rumourOf(s, t.id)) ?? null;
}

const POINTS = ['north', 'north-east', 'east', 'south-east', 'south', 'south-west', 'west', 'north-west'];
/** A bearing (degrees from north) as a person says it. */
export const compass = (deg: number): string => POINTS[Math.round((((deg % 360) + 360) % 360) / 45) % 8];
/** A distance as a person says it: "about 600 m", "about 1.5 km". */
export function roughly(m: number): string {
  if (m < 950) return `about ${Math.round(m / 100) * 100} m`;
  const km = Math.round(m / 250) / 4;
  return `about ${km % 1 ? km.toFixed(km * 4 % 2 ? 2 : 1) : km.toFixed(0)} km`;
}

const WHO = ['A forester on the radio says', 'Word from the hotel bar:', 'The postie reckons', 'A shepherd on the farm channel:', 'Somebody at the fuel stop says', 'The gamekeeper mentions'];
const WHERE: Record<Setting, string[]> = {
  track: ['just off a track', 'pulled off beside a track', 'by the side of a track'],
  trees: ['in among the trees', 'grown in with the trees', 'hidden in the plantation'],
  open: ['out on the open ground', 'out on the hill on her own', 'sat out in the open'],
};

/** What the radio says of wreck `t` (and the wedge it puts her in), from the barn, roughly. `r`: the tip's own luck. */
export function tipFor(t: TruckState, r: () => number): Omit<Rumour, 'id' | 'heard'> {
  const C = CONFIG.rumours;
  const B = REGION.barn ?? { x: REGION.start.x, z: REGION.start.z };
  const dx = t.pos[0] - B.x;
  const dz = t.pos[2] - B.z;
  const trueDeg = (Math.atan2(dx, -dz) * 180) / Math.PI;
  const trueDist = len2(dx, dz);
  // The tip is a little off, both ways, as people's words are.
  const deg = trueDeg + (r() * 2 - 1) * C.skew;
  const dist = trueDist * (1 + (r() * 2 - 1) * C.far);
  const sector = {
    from: [B.x, B.z] as [number, number],
    bearing: [Math.round(deg - C.spread), Math.round(deg + C.spread)] as [number, number],
    dist: [Math.round(Math.max(60, dist * (1 - C.depth / 2))), Math.round(dist * (1 + C.depth / 2))] as [number, number],
  };
  const rad = (deg * Math.PI) / 180;
  const x = B.x + Math.sin(rad) * dist;
  const z = B.z - Math.cos(rad) * dist;
  const T = specOf(t);
  const kind = T.name.split(' ').slice(-1)[0];
  const rolled = 1 - 2 * (t.quat[0] * t.quat[0] + t.quat[2] * t.quat[2]) < 0.5;
  const setting = (t.wreckAt ?? 'open') as Setting;
  const pick = <X>(l: X[]): X => l[Math.floor(r() * l.length) % l.length];
  const height = groundHeight(t.pos[0], t.pos[2]) - groundHeight(B.x, B.z);
  const up = height > 60 ? ', well up the hill' : height < -30 ? ', down below the barn' : '';
  const what = t.wreck === 'donor' ? 'donor' : 'project';
  const state =
    what === 'project'
      ? pick(['Near enough all there, by the sound of it: just sat a few years.', 'Not been driven in years, but nobody has taken anything off her.', 'Parked up and forgotten, they say. Could be a good one.'])
      : rolled
        ? pick(['Over on her side, years back, and left there. More rust than truck, but there will be good bits on her.', 'Went over and was never righted. Not worth saving, but her parts might be.'])
        : pick(['Stripped half bare and rotting where she stands. Nothing to save but what is still bolted on.', 'An old shell with the engine gone solid. Worth a look for parts.']);
  const text = `${pick(WHO)} there is an old ${kind} ${pick(WHERE[setting])}, ${compass(deg)} of the barn, ${roughly(dist)} off${up}. ${state}`;
  const title = `${what === 'project' ? 'A' : 'A wrecked'} ${kind}: ${compass(deg)}, ${roughly(dist)}`;
  return { truck: t.id, text, title, x: Math.round(x), z: Math.round(z), r: Math.round((sector.dist[1] - sector.dist[0]) / 2), sector, what };
}

/** A listen at the radio by player `pid`: the next tip, if there is one and they are at a radio. Returns the rumour heard. */
export function listen(s: WorldState, pid: EntityId): Rumour | null {
  if (radioRefusal(s, pid)) return null;
  const t = nextTip(s);
  if (!t) return null;
  const list = (s.rumours ??= {});
  const n = Object.keys(list).length + 1;
  const tip = tipFor(t, stream(Math.round(t.pos[0] * 31 + t.pos[2] * 17 + n * 7919)));
  const out: Rumour = { id: `rumour-${n}`, heard: Math.round(s.time * 10) / 10, ...tip };
  list[out.id] = out;
  return out;
}

/** On the host, a few times a second: a wreck someone has come to is found (and paid for, once). */
export function stepRumours(s: WorldState): void {
  if (s.tick % 30 !== 7 || !REGION.rumours) return;
  const W = CONFIG.rumours.findWithin;
  for (const t of Object.values(s.trucks)) {
    if (!t.wreck) continue;
    const had = rumourOf(s, t.id);
    if (had?.found) continue;
    let near = false;
    for (const id in s.players) {
      const p = s.players[id].pose?.position;
      if (p && len2(p[0] - t.pos[0], p[2] - t.pos[2]) < W) near = true;
    }
    if (!near) continue;
    if (had) had.found = true;
    else {
      // (Come upon with no tip: put down as a rumour already found, so the map and table have her.)
      const list = (s.rumours ??= {});
      const n = Object.keys(list).length + 1;
      const kind = specOf(t).name.split(' ').slice(-1)[0];
      list[`rumour-${n}`] = { id: `rumour-${n}`, truck: t.id, text: `Come upon by chance: an old ${kind}.`, title: `Found by chance: ${kind}`, heard: Math.round(s.time * 10) / 10, x: Math.round(t.pos[0]), z: Math.round(t.pos[2]), r: 20, what: t.wreck, found: true, chance: true };
    }
    award(s, `foundWreck:${t.id}`, `Found: an old ${specOf(t).name.split(' ').slice(-1)[0]}`, CONFIG.rewards.foundWreck);
  }
}
