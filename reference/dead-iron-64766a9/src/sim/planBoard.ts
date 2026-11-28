import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import type { Quat, Vec3 } from '../core/math';
import type { PlanBoard, PlanLine, WorldState } from './world';
import { designToWorld } from './vehicle';
import { len2 } from '../core/math';
import { REGION } from '../world/region';
import { toWorld as barnToWorld } from '../world/barnPlan';
import { groundHeight } from './terrain';

/**
 * THE PLAN BOARD'S RULES (owner, 23 Nov 2026; docs/PLAN_BOARD_PLAN.md PB1; CONFIG.plan).
 *
 * Each player has one board, `plan~<player>`. Rolled out it lies where they put it, on a truck
 * (and then goes with her) or on the ground. Its photo is a DRONE's, taken looking straight down
 * (`shotPlan`): only where and how wide goes over the wire, and each player's own view draws the
 * site from above there (`photo` counts the changes, so all of them draw a new one together). Anyone
 * draws on it; only its owner rolls it up. Run on the host, like everything else, so a shared
 * game shares it.
 *
 * A line is built a few points at a time as it is drawn (intent `planDraw`). Every change makes a
 * NEW line object and a new list: the network sends only the lines that are new objects
 * (net/planSync.ts), and the drawing redraws only when the list is new.
 */
export const planId = (player: EntityId): string => `plan~${player}`;

/** The barn's map table (CONFIG.mapTable; docs/REAL_PLACES_PLAN.md R3): a board nobody owns. */
export const TABLE_ID = 'plan~table';

/**
 * How many metres of ground the map table's square covers: the paper map's whole printed sheet
 * (view/paperMap.ts `mapTexture`: the place fills `pixels` along its longer side, with a margin of
 * 4.5 % of that all round, which holds the grid's numbers), so the sheet is that picture, edge to edge.
 */
export function tableSpan(): number {
  const px = CONFIG.map.pixels;
  const margin = Math.round(px * 0.045);
  return (Math.max(REGION.sizeX, REGION.sizeZ) * (px + 2 * margin)) / px;
}

/** A drawn line's points at least this far apart (m of ground), and at most this many: the table's are its map's. */
export const stepOf = (b: PlanBoard): number => (b.table ? Math.max(CONFIG.plan.step, b.span * CONFIG.mapTable.step) : CONFIG.plan.step);
export const mostOf = (b: PlanBoard): number => (b.table ? CONFIG.mapTable.most : CONFIG.plan.most);

/**
 * The map table, made where there is a barn: in the barn's frame at `mapTable.at`, its top
 * `height` above the floor, the printed north toward the back wall (so whoever stands at it from
 * the barn's middle reads it the right way up), the place's middle at the sheet's middle.
 */
export function makeTable(s: WorldState): PlanBoard | null {
  const T = CONFIG.mapTable;
  const barn = REGION.barn;
  if (!T.on || !barn) return null;
  const [x, z] = barnToWorld(barn, T.at[0], T.at[1]);
  // (Its own -z, the printed north, toward the barn's back wall: turned the barn's yaw and half round.)
  const a = (barn.yaw + Math.PI) / 2;
  const b: PlanBoard = { id: TABLE_ID, owner: '', rolled: false, on: null, at: [x, groundHeight(x, z) + T.height, z], q: [0, Math.sin(a), 0, Math.cos(a)], centre: [0, 0], span: tableSpan(), photo: 1, shot: false, lines: [], table: true };
  (s.plans ??= {})[TABLE_ID] = b;
  return b;
}

/**
 * Rolls out (or moves) a player's board. Its photo is their last drone shot if that was near; else it is plain paper until one comes. Its lines are kept.
 * With `map` (change set 294, docs/MAP_FEATURE_PLAN.md M1) it is THEIR MAP rolled out from the hand: the barn's
 * table carried (`table` set, and an owner): the whole place, the rumours, the newest line measured.
 */
export function layPlan(s: WorldState, by: EntityId, on: EntityId | null, at: Vec3, q: Quat, map = false): PlanBoard | null {
  if (![...at, ...q].every(Number.isFinite)) return null;
  if (on && !s.trucks[on]) return null;
  const id = planId(by);
  const plans = (s.plans ??= {});
  const old = plans[id];
  const where = on ? designToWorld(s.trucks[on], at) : at;
  const shot = s.planShots?.[by];
  const near = !!shot && len2(shot.centre[0] - where[0], shot.centre[1] - where[2]) < CONFIG.plan.site;
  const b: PlanBoard = {
    id,
    owner: by,
    rolled: false,
    on,
    at: [at[0], at[1], at[2]],
    q: [q[0], q[1], q[2], q[3]],
    centre: near && shot ? [shot.centre[0], shot.centre[1]] : [where[0], where[2]],
    span: near && shot ? shot.span : CONFIG.plan.blank,
    photo: (old?.photo ?? 0) + 1,
    shot: near,
    lines: old?.lines ?? [],
  };
  if (map) Object.assign(b, { centre: [0, 0], span: tableSpan(), shot: false, table: true });
  plans[id] = b;
  return b;
}

/**
 * A drone's photo straight down (owner, 23 Nov 2026: "the drone should be the camera"): the
 * ground under it at (x, z), `span` m across. It is kept as the player's last shot, and goes onto
 * their own board if it is out near it, else the nearest board out within `site` m of it.
 * Returns the board it went onto, if any.
 */
export function shotPlan(s: WorldState, by: EntityId, x: number, z: number, span: number): string | null {
  const P = CONFIG.plan;
  if (![x, z, span].every(Number.isFinite)) return null;
  const sp = Math.max(P.shot.least, Math.min(P.shot.most, span));
  (s.planShots ??= {})[by] = { centre: [x, z], span: sp };
  const plans = s.plans ?? {};
  const where = (b: PlanBoard): Vec3 => (b.on && s.trucks[b.on] ? designToWorld(s.trucks[b.on], b.at) : b.at);
  const near = Object.values(plans)
    .filter((b) => !b.rolled && !b.table)
    .map((b) => ({ b, d: len2(where(b)[0] - x, where(b)[2] - z) }))
    .filter((o) => o.d < P.site);
  const to = near.find((o) => o.b.owner === by)?.b ?? near.sort((a, c) => a.d - c.d)[0]?.b;
  if (!to) return null;
  plans[to.id] = { ...to, centre: [x, z], span: sp, photo: to.photo + 1, shot: true };
  return to.id;
}

/** Rolled up by its owner (its lines kept). */
export function rollPlan(s: WorldState, board: string, by: EntityId): boolean {
  const b = s.plans?.[board];
  if (!b || b.owner !== by || b.rolled) return false;
  s.plans![board] = { ...b, rolled: true };
  return true;
}

/**
 * Points added to a line (made if new): `n` is the drawer's own count for the line, `pts` world
 * x, z in metres, in pairs. A point nearer than `step` to the last is left out; a line holds at
 * most `most` points, a board `lines` lines (the oldest go).
 */
export function drawPlan(s: WorldState, board: string, by: EntityId, n: number, pen: number, pts: number[]): boolean {
  const P = CONFIG.plan;
  const b = s.plans?.[board];
  if (!b || b.rolled || !Number.isFinite(n) || pts.length < 2) return false;
  const id = `${by}#${Math.floor(n)}`;
  const k = b.lines.findIndex((l) => l.id === id);
  const old: PlanLine | undefined = k >= 0 ? b.lines[k] : undefined;
  const out = old ? [...old.pts] : [];
  // (Only near the sheet's ground: a line runs at most a span beyond its photo's edge.)
  const far = b.span;
  const step = stepOf(b);
  const most = mostOf(b);
  for (let i = 0; i + 1 < pts.length; i += 2) {
    const x = pts[i];
    const z = pts[i + 1];
    if (!Number.isFinite(x) || !Number.isFinite(z) || Math.abs(x - b.centre[0]) > far || Math.abs(z - b.centre[1]) > far) continue;
    const cx = Math.round(x * 100);
    const cz = Math.round(z * 100);
    if (out.length >= 2 && len2(cx - out[out.length - 2], cz - out[out.length - 1]) < step * 100) continue;
    if (out.length >= most * 2) break;
    out.push(cx, cz);
  }
  if (old && out.length === old.pts.length) return false;
  if (!old && !out.length) return false;
  const line: PlanLine = { id, by, pen: Math.max(0, Math.min(P.pens.length - 1, Math.floor(old ? old.pen : pen))), pts: out };
  const lines = [...b.lines];
  if (k >= 0) lines[k] = line;
  else {
    lines.push(line);
    while (lines.length > P.lines) lines.shift();
  }
  s.plans![board] = { ...b, lines };
  return true;
}

/** A straight line (from one point to another) in place of whatever line `n` was: the desktop's Shift. */
export function straightPlan(s: WorldState, board: string, by: EntityId, n: number, pen: number, from: [number, number], to: [number, number]): boolean {
  const b = s.plans?.[board];
  if (!b || b.rolled) return false;
  const id = `${by}#${Math.floor(n)}`;
  const k = b.lines.findIndex((l) => l.id === id);
  if (k >= 0) s.plans![board] = { ...b, lines: b.lines.filter((_, j) => j !== k) };
  return drawPlan(s, board, by, n, pen, [from[0], from[1], to[0], to[1]]);
}

/** A player's last line on the board taken away. */
export function undoPlan(s: WorldState, board: string, by: EntityId): boolean {
  const b = s.plans?.[board];
  if (!b || b.rolled) return false;
  for (let k = b.lines.length - 1; k >= 0; k--)
    if (b.lines[k].by === by) {
      s.plans![board] = { ...b, lines: b.lines.filter((_, j) => j !== k) };
      return true;
    }
  return false;
}

/** Every line on the board wiped. */
export function clearPlan(s: WorldState, board: string): boolean {
  const b = s.plans?.[board];
  if (!b || b.rolled || !b.lines.length) return false;
  s.plans![board] = { ...b, lines: [] };
  return true;
}

/** A board on a truck that is no longer in the world is rolled up (each tick: cheap, there are few). */
export function stepPlans(s: WorldState): void {
  // (The map table: made on the first tick of a game with a barn, and again after a reset.)
  if (!s.plans?.[TABLE_ID] && CONFIG.mapTable.on && REGION.barn) makeTable(s);
  if (!s.plans) return;
  for (const [id, b] of Object.entries(s.plans)) if (!b.rolled && b.on && !s.trucks[b.on]) s.plans[id] = { ...b, rolled: true };
}
