import { CONFIG } from '../config';
import { MADE, REGION } from '../world/region';
import { dryness } from './hinges';
import type { TruckState, WorldState } from './world';
import { len2 } from '../core/math';
import { isWreck, rumourOf } from './rumours';

/**
 * PAY FOR THE WORK (owner, 17 Nov 2026: "you should get rewarded when you recover a truck or
 * when you make it up the road ... gamify the basic stuff"). The estate pays, once a game, for
 * each thing done (amounts `CONFIG.rewards`):
 *   - a truck got running that came to you dead (yours at the start, a wreck out on the hill);
 *   - each marker post on the road up from the yard, and the far gate, reached by a truck
 *     somebody is driving;
 *   - each truck in trouble brought home (stood stopped on her wheels in the yard), and all of
 *     them home;
 *   - each dry hinge oiled (sim/hinges.ts).
 * What is paid is world state (`WorldState.rewards`), worked out on the host from the model's
 * own state, so everyone in a shared game sees the same; the banner and the chime are the
 * app's (view/rewardBanner.ts).
 */
export interface Reward {
  id: string;
  label: string;
  amount: number;
  /** The world's time when it was earned. */
  time: number;
}
export interface Rewards {
  total: number;
  got: string[];
  log: Reward[];
}

export const newRewards = (): Rewards => ({ total: 0, got: [], log: [] });

/** The truck that was out on the hill, and the other recovery jobs (world/generate.ts): who they are, by id. */
export const LOST = 'truck-lost';
const JOB_NAMES: Record<string, string> = { bogged: 'the one in the bog', rolled: 'the one on her side', tank: 'the tank', depot: 'the one at the old depot', fell: 'the one in the river' };
export function jobName(id: string): string {
  if (id === LOST) return 'the one left on the hill';
  if (isWreck(id)) return `the found wreck ${id.slice(12)}`;
  const j = REGION.jobs.find((x) => x.id === id);
  return j ? (JOB_NAMES[j.kind] ?? 'a lost truck') : 'a lost truck';
}

/**
 * The marker posts up the road, yard gate to far gate (a made estate's; none elsewhere):
 * every `markerEvery` m along the drive, the last one `markerEvery / 2` or more short of the
 * far gate. `n` counts from 1; `at` is how far along the drive it stands (m).
 */
export const MARKERS: { n: number; at: number; x: number; z: number; yaw: number }[] = (() => {
  const route = MADE?.route ?? [];
  const R = CONFIG.rewards;
  const out: { n: number; at: number; x: number; z: number; yaw: number }[] = [];
  for (let at = R.markerEvery, n = 1; at < route.length - R.markerEvery / 2; at += R.markerEvery, n++) {
    const [x, z] = route[at];
    const [x0, z0] = route[Math.max(0, at - 3)];
    const [x1, z1] = route[Math.min(route.length - 1, at + 3)];
    out.push({ n, at, x, z, yaw: Math.atan2(-(x1 - x0), -(z1 - z0)) });
  }
  return out;
})();

/** A truck brought home: she stands stopped on her wheels in the yard, engine off. */
export function isHome(t: TruckState): boolean {
  const upright = 1 - 2 * (t.quat[0] * t.quat[0] + t.quat[2] * t.quat[2]) > 0.8;
  return len2(t.pos[0] - REGION.start.x, t.pos[2] - REGION.start.z) < CONFIG.made.lost.homeRadius && !t.engine.running && Math.abs(t.speed) < 0.2 && upright;
}

/** The trucks in trouble out on the place (the one on the hill, the jobs) that are in this world. */
export function outTrucks(s: WorldState): TruckState[] {
  // (And a real place's rumoured wrecks, once found: sim/rumours.ts. Not before: that would give them away.)
  const found = Object.values(s.trucks).filter((t) => t.wreck && rumourOf(s, t.id)?.found);
  return [...[LOST, ...REGION.jobs.map((j) => j.id)].map((id) => s.trucks[id]).filter((t): t is TruckState => !!t), ...found];
}

/** Paid once: `id` is what it is for (never paid twice in a game). Returns whether it was paid now. */
export function award(s: WorldState, id: string, label: string, amount: number): boolean {
  const r = (s.rewards ??= newRewards());
  if (r.got.includes(id)) return false;
  r.got.push(id);
  r.total += amount;
  r.log.push({ id, label, amount, time: s.time });
  return true;
}

/** Something the yard charges for (a truck sent out): taken off the game's total, shown as a payment the other way. */
export function charge(s: WorldState, label: string, amount: number): void {
  const r = (s.rewards ??= newRewards());
  r.total -= amount;
  r.log.push({ id: `charge:${r.log.length}`, label, amount: -amount, time: s.time });
}

/** A squirt of oil on a hinge: paid for a hinge that was dry before it (call before oiling it). */
export function oilPay(s: WorldState, t: TruckState, hinge: string): void {
  const R = CONFIG.rewards;
  if (dryness(t, hinge) >= R.oilFrom) award(s, `oil:${t.id}:${hinge}`, 'A squeak oiled', R.oil);
}

/** A time taken, as a person says it: "12 min 40 s", "45 s". */
export function clock(seconds: number): string {
  const n = Math.max(0, Math.round(seconds));
  const m = Math.floor(n / 60);
  return m ? `${m} min ${n % 60} s` : `${n} s`;
}

/** Each tick on the host: what has been done since. (Looked at a few times a second.) */
export function stepRewards(s: WorldState): void {
  if (s.tick % 15 !== 0) return;
  const R = CONFIG.rewards;
  const out = outTrucks(s);
  for (const t of Object.values(s.trucks)) {
    // Got her running: any truck that came dead to you.
    // (Not one that came to you running: sent out by the yard, or bought restored or rough.)
    const dead = !t.called && t.bought !== 'restored' && t.bought !== 'rough' && !s.rewards?.got.includes(`runs:${t.id}`);
    // (When someone first came to her dead, for the time it took to get her going: the owner's timed diagnosis, run 2 P8.)
    if (dead && !t.engine.running && t.reached === undefined && Object.values(s.players).some((p) => p.pose && len2(p.pose.position[0] - t.pos[0], p.pose.position[2] - t.pos[2]) < R.reachedWithin)) t.reached = s.time;
    if (dead && t.engine.running) {
      const took = t.reached !== undefined ? ` (after ${clock(s.time - t.reached)})` : '';
      award(s, `runs:${t.id}`, (out.includes(t) ? `Running again: ${jobName(t.id)}` : 'She runs') + took, out.includes(t) ? R.wreckRuns : R.runs);
    }
    // Up the road: a marker post, the far gate, reached by a truck being driven.
    if (!t.driver || t.carried) continue;
    for (const m of MARKERS) if (len2(t.pos[0] - m.x, t.pos[2] - m.z) < R.markerReach) award(s, `marker:${m.n}`, `Marker post ${m.n}`, R.marker);
    const F = REGION.finish;
    if (MADE && len2(t.pos[0] - F.x, t.pos[2] - F.z) < F.r) award(s, 'farGate', 'Up to the far gate', R.farGate);
  }
  // Places worth finding (W5): the first time anyone comes to one.
  for (const p of REGION.pois ?? []) {
    if (s.rewards?.got.includes(`found:${p.name}`)) continue;
    if (Object.values(s.players).some((pl) => pl.pose && len2(pl.pose.position[0] - p.x, pl.pose.position[2] - p.z) < p.r)) award(s, `found:${p.name}`, `Found: ${p.name.toLowerCase()}`, R.found);
  }
  // Brought home.
  let home = 0;
  for (const t of out) {
    if (!isHome(t)) continue;
    home++;
    award(s, `home:${t.id}`, `Brought home: ${jobName(t.id)}`, t.id === LOST ? R.home.lost : t.wreck ? R.home[t.wreck] : (R.home[REGION.jobs.find((j) => j.id === t.id)?.kind ?? 'bogged'] ?? R.home.bogged));
    // (And the scout's report, if it was right about her as she was found: run 2, P6.)
    if (t.found && s.reports?.[t.id] === t.found.cls) award(s, `scouted:${t.id}`, `A good report: ${jobName(t.id)}`, R.scouted);
  }
  if (out.length > 1 && home === out.length) award(s, 'allHome', 'All of them home', R.allHome);
}
