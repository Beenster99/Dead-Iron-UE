import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import type { DigMap } from './dig';
import { anchorById, anchorPoint, groundHeight } from './terrain';
import { groundSoftness } from './weather';
import type { KitKind, KitPiece, WorldState } from './world';
import { specOf } from './specs';
import { designToWorld, wheelMountsDesign } from './vehicle';
import { len2 } from '../core/math';

/**
 * THE RECOVERY KIT (the owner's brief, Nov 2026; CONFIG.kit): gear carried on the truck, so
 * that being stuck is a job to do with your hands. First pass: planks and the shovel.
 *
 * A piece is stowed on its truck, in a hand, or laid on the ground. The player's hands
 * decide where (app/kitHands.ts, by intents); these are the rules for what a piece then
 * does. Nothing here decides that a truck comes free: a plank only changes what is under a
 * wheel (sim/vehicle.ts reads `plankTop`), and the shovel only changes the ground's shape
 * (sim/dig.ts), and the truck's own model does the rest.
 */
const K = CONFIG.kit;
const P = K.plank;
const RP = K.ramp;

/** Whether a piece of kit is laid along a line for wheels to stand on: a plank, or a drive-up ramp. */
export const isBoard = (kind: KitKind): boolean => kind === 'plank' || kind === 'ramp';
/** A board's length and width (m). */
export const boardLength = (kind: KitKind): number => (kind === 'ramp' ? RP.length : P.length);
export const boardWidth = (kind: KitKind): number => (kind === 'ramp' ? RP.width : P.width);

export function newKit(trucks: readonly { id: EntityId; spec: string }[]): Record<string, KitPiece> {
  const kit: Record<string, KitPiece> = {};
  for (const { id: on, spec } of trucks) {
    // (Her kind's own recovery kit, CONFIG.kit.loadout; `perTruck` for a kind not named there.)
    const counts = (K.loadout[spec]?.kit ?? K.perTruck) as Record<KitKind, number>;
    for (const [kind, n] of Object.entries(counts) as [KitKind, number][]) {
      for (let i = 1; i <= n; i++) {
        const id = `${kind}-${i}@${on}`;
        kit[id] = { id, kind, place: 'stowed', on, holder: null, hand: 1, at: [0, 0], yaw: 0, health: 1, sink: 0, load: 0, full: false, last: -9, anchor: null, ends: [null, null] };
      }
    }
  }
  return kit;
}

/** A hand takes a piece (from the truck, or up off the ground). What that hand's player held of the kit in that hand is put back first. */
export function takeKit(s: WorldState, id: string, player: EntityId, hand: number, end = 0): void {
  const k = s.kit[id];
  if (!k || k.place === 'held') return;
  // (Not the strap while a cable runs through its block.)
  if (k.kind === 'strap' && Object.values(s.trucks).some((t) => t.winch.via?.strap === id)) return;
  // A rigged rope is taken by one end: that end comes off, the other stays on.
  if (k.kind === 'rope') k.ends = k.place === 'rigged' ? [k.ends[end ? 0 : 1], null] : [null, null];
  // A rigged hand winch is taken by its hook: the hook comes off, the winch stays slung round its tree (sim/handWinch.ts).
  if (k.kind === 'puller') {
    if (k.place !== 'rigged') k.anchor = null;
    k.ends = [null, null];
  } else k.anchor = null;
  // The lifting bag: by its hose's end (`end` 1), the hose comes up (off a tailpipe) and the bag stays lying; by the bag, it is picked up empty.
  if (k.kind === 'bag') {
    const lying = k.place === 'laid' || k.place === 'rigged';
    if (lying && end) Object.assign(k, { down: true, ends: [null, null] });
    else Object.assign(k, { down: false, gas: 0, lift: 0, load: 0 });
  }
  for (const o of Object.values(s.kit)) {
    if (o.place !== 'held' || o.holder !== player || o.hand !== (hand ? 1 : 0)) continue;
    // (Back on its truck; one that is no truck's yet, off the shelves, is put down at your feet.)
    if (s.trucks[o.on]) stowKit(s, o.id, player, o.on);
    else {
      const at = s.players[player]?.pose?.position;
      Object.assign(o, { place: 'laid', holder: null, at: at ? [at[0], at[2]] : o.at, yaw: 0, sink: 0, full: false, ends: [null, null], anchor: null });
    }
  }
  k.place = 'held';
  k.holder = player;
  k.hand = hand ? 1 : 0;
  k.load = 0;
}

/** Let go on the ground: it lies with its middle at (x, z), along `yaw`. A spadeful on the shovel is lost. */
export function layKit(s: WorldState, id: string, player: EntityId, x: number, z: number, yaw: number): void {
  const k = s.kit[id];
  if (!k || k.place !== 'held' || k.holder !== player || !Number.isFinite(x + z + yaw)) return;
  k.place = 'laid';
  k.holder = null;
  k.at = [x, z];
  k.yaw = yaw;
  k.sink = 0;
  k.full = false;
  k.ends = [null, null];
  k.anchor = null;
}

/** Put back on a truck (any that carries kit: a mate's plank can ride home on yours). */
/** Whether a truck carries a recovery kit: the players' own (`truck-1`, `truck-2`..., and those called out), never the wrecks. (Not "those with no decay record": since change set 62 the start trucks are worn too.) */
export const carriesKit = (id: string): boolean => /^truck-\d+$/.test(id);

/** The recovery kit's names, as the game says them. */
export const KIT_NAMES: Record<KitKind, string> = { plank: 'Plank', shovel: 'Shovel', strap: 'Strap and block', rope: 'Rope', lash: 'Wheel strap', puller: 'Hand winch', bag: 'Lifting bag', ramp: 'Drive-up ramp' };

/**
 * HER KIT, LISTED (CONFIG.kit.list; docs/RESCUE_KIT_EASE_PLAN.md K2): the nearest truck that
 * carries kit, within `list.near` m of her middle on the level, with what is stowed on her: one
 * piece of each kind to take (the first by id) and how many of that kind she has. Null with none
 * near. (A truck carried on a deck still lists hers.)
 */
export function kitNear(s: WorldState, x: number, z: number): { truck: EntityId; spec: string; kinds: { kind: KitKind; id: string; count: number }[] } | null {
  let best: { id: EntityId; spec: string; d: number } | null = null;
  for (const t of Object.values(s.trucks)) {
    if (!carriesKit(t.id)) continue;
    const d = len2(t.pos[0] - x, t.pos[2] - z);
    if (d < K.list.near && (!best || d < best.d)) best = { id: t.id, spec: t.spec, d };
  }
  if (!best) return null;
  const kinds = new Map<KitKind, { kind: KitKind; id: string; count: number }>();
  for (const k of Object.values(s.kit ?? {}).sort((a, b) => (a.id < b.id ? -1 : 1))) {
    if (k.place !== 'stowed' || k.on !== best.id) continue;
    // (A broken plank is still hers, but not the one offered while a whole one is there.)
    const had = kinds.get(k.kind);
    if (!had) kinds.set(k.kind, { kind: k.kind, id: k.id, count: 1 });
    else {
      had.count++;
      if (s.kit[had.id].health <= 0 && k.health > 0) had.id = k.id;
    }
  }
  const order = Object.keys(KIT_NAMES) as KitKind[];
  return { truck: best.id, spec: best.spec, kinds: [...kinds.values()].sort((a, b) => order.indexOf(a.kind) - order.indexOf(b.kind)) };
}

export function stowKit(s: WorldState, id: string, player: EntityId, truck: EntityId): void {
  const k = s.kit[id];
  if (!k || k.place !== 'held' || k.holder !== player || !s.trucks[truck]) return;
  k.place = 'stowed';
  k.holder = null;
  k.on = truck;
  k.sink = 0;
  k.full = false;
  k.ends = [null, null];
  k.anchor = null;
  k.down = false;
  k.gas = 0;
}

/** The strap, let go at a tree or a post: it goes round it (one strap to an anchor). */
export function rigStrap(s: WorldState, id: string, player: EntityId, anchorId: string): boolean {
  const k = s.kit[id];
  const anchor = anchorById(anchorId);
  if (!k || k.kind !== 'strap' || k.place !== 'held' || k.holder !== player || !anchor || k.health <= 0) return false;
  if (Object.values(s.kit).some((o) => o.place === 'rigged' && o.anchor === anchorId)) return false;
  k.place = 'rigged';
  k.holder = null;
  k.anchor = anchorId;
  k.at = [anchor.x, anchor.z];
  return true;
}

/** Where a rigged strap's block is (world), or null. */
export function blockAt(k: KitPiece | undefined): [number, number, number] | null {
  const anchor = k && k.kind === 'strap' && k.place === 'rigged' ? anchorById(k.anchor) : null;
  return anchor ? anchorPoint(anchor) : null;
}

/**
 * A stroke of the shovel by whoever holds it: empty, it takes a spadeful out of the ground
 * at (x, z); full, it throws it to land there. Returns whether a stroke was made.
 */
export function shovelStroke(s: WorldState, dig: DigMap, id: string, player: EntityId, x: number, z: number): boolean {
  const k = s.kit[id];
  if (!k || k.kind !== 'shovel' || k.place !== 'held' || k.holder !== player || !Number.isFinite(x + z)) return false;
  if (s.time - k.last < K.shovel.stroke) return false;
  dig.spade(x, z, k.full);
  k.full = !k.full;
  k.last = s.time;
  return true;
}

/** A laid, unbroken plank as the wheels need it: its middle, its direction, and the ground's height at its two ends. */
export interface PlankLine {
  piece: KitPiece;
  /** A drive-up ramp (change set 229), not a plank: it rises along (`ux`, `uz`) from its toe. */
  ramp: boolean;
  x: number;
  z: number;
  ux: number;
  uz: number;
  e0: number;
  e1: number;
}

/** The ground's surface as it is now: the survey, with its ruts and heaps. */
const surface = (x: number, z: number, dig: DigMap | null): number => groundHeight(x, z) + (dig ? dig.heightAt(x, z) : 0);

/** Every plank lying whole on the ground (worked out once a tick, for the trucks' steps). */
export function plankLines(s: WorldState, dig: DigMap | null): PlankLine[] {
  const out: PlankLine[] = [];
  for (const k of Object.values(s.kit)) {
    if (!isBoard(k.kind) || k.place !== 'laid' || k.health <= 0) continue;
    // (yaw 0 lies along z; positive turns it as a truck's heading turns.)
    const ux = -Math.sin(k.yaw);
    const uz = -Math.cos(k.yaw);
    const h = boardLength(k.kind) / 2;
    out.push({ piece: k, ramp: k.kind === 'ramp', x: k.at[0], z: k.at[1], ux, uz, e0: surface(k.at[0] - ux * h, k.at[1] - uz * h, dig), e1: surface(k.at[0] + ux * h, k.at[1] + uz * h, dig) });
  }
  return out;
}

/** What `plankTop` found: the height of the plank's top there, and how far the ground is below its underside (a span). */
export const plankHit = { top: 0, gap: 0 };

/**
 * Is (x, z) over this plank? If so `plankHit` has its top's height there. The plank lies
 * straight between its ends where the ground between is lower (a span), and on the ground
 * where the ground is higher; and it has been pressed in by `sink`.
 */
export function plankTop(p: PlankLine, x: number, z: number, dig: DigMap | null): boolean {
  const dx = x - p.x;
  const dz = z - p.z;
  const a = dx * p.ux + dz * p.uz;
  const h = (p.ramp ? RP.length : P.length) / 2;
  if (Math.abs(a) > h || Math.abs(dx * p.uz - dz * p.ux) > (p.ramp ? RP.width : P.width) / 2) return false;
  const here = surface(x, z, dig);
  const line = p.e0 + (p.e1 - p.e0) * ((a + h) / (2 * h));
  const base = Math.max(line, here);
  // (A steel ramp spans nothing that weakens it: its gap is never counted.)
  plankHit.gap = p.ramp ? 0 : base - here;
  plankHit.top = base + (p.ramp ? rampRise(a + h) : P.thick) - p.piece.sink;
  return true;
}

/** A drive-up ramp's top above its feet, `s` m from its toe: the slope, the flat, the stop. */
function rampRise(s: number): number {
  if (s < RP.slope) return (RP.height * Math.max(0, s)) / RP.slope;
  return s < RP.length - RP.stopLen ? RP.height : RP.height + RP.stop;
}

/**
 * What `rampHold` found: the height the wheel's centre must stand at least R above (`ground`),
 * where the tyre touches (`p`), and the way the ramp pushes on it there (`n`, a unit vector).
 */
export const rampHit = { ground: 0, p: [0, 0, 0] as [number, number, number], n: [0, 1, 0] as [number, number, number] };

/**
 * A ROUND TYRE AGAINST A RAMP'S EDGES (change set 229). The wheel model reads the ground
 * straight below the wheel's centre, which is right for ground that changes gently; but a
 * ramp's tall end, its stop, and the start of its slope are met by the tyre AHEAD of (or behind)
 * its centre. Here the tyre is a circle of radius `R` round the wheel's centre at (`hx`, `hz`), in
 * the upright plane along the ramp, and the ramp's side outline is its corners and its faces: the
 * lowest the centre can be without the circle cutting the outline is worked out from each corner
 * (within R of the centre along the ramp: the centre stands sqrt(R^2 - d^2) above it) and each
 * sloping or flat face (the circle resting on it). The one that holds it highest is where the tyre
 * touches, and the ramp pushes along the line from there to the centre: nearly level against a tall
 * edge, so that a tyre rolling into the ramp's tall end is stopped as by a chock, and only a hard
 * enough drive climbs it (as over a kerb). False when this ramp is not under or beside this tyre.
 */
export function rampHold(p: PlankLine, hx: number, hz: number, R: number, dig: DigMap | null): boolean {
  if (!p.ramp) return false;
  const dx = hx - p.x;
  const dz = hz - p.z;
  const sHub = dx * p.ux + dz * p.uz;
  const across = dx * p.uz - dz * p.ux;
  const h = RP.length / 2;
  if (Math.abs(across) > RP.width / 2 + RP.across || Math.abs(sHub) > h + R) return false;
  // Its feet: on the line between the ground at its two ends, or on the ground where that is higher.
  const sink = p.piece.sink;
  const feet = (a: number): number => Math.max(p.e0 + (p.e1 - p.e0) * ((a + h) / (2 * h)), surface(p.x + p.ux * a, p.z + p.uz * a, dig)) - sink;
  const f0 = feet(-h);
  const f1 = feet(h);
  const top = (a: number): number => feet(a) + rampRise(a + h);
  const aStop = h - RP.stopLen;
  const aCrest = -h + RP.slope;
  // Its outline from the toe: the toe, the slope's crest, the stop's foot and top, the tall end's top and foot.
  const A = [-h, aCrest, aStop, aStop, h, h];
  const Y = [f0, top(aCrest), top(aStop - 1e-4), top(aStop - 1e-4) + RP.stop, top(aStop - 1e-4) + RP.stop, f1];
  let best = -Infinity;
  let ca = 0;
  let cy = 0;
  for (let i = 0; i < 6; i++) {
    const d = sHub - A[i];
    if (Math.abs(d) >= R) continue;
    const yc = Y[i] + Math.sqrt(R * R - d * d);
    if (yc > best) [best, ca, cy] = [yc, A[i], Y[i]];
  }
  // The faces that are not upright (the slope, the flat, the stop's top): the tyre resting on one.
  for (const [i, j] of [[0, 1], [1, 2], [3, 4]]) {
    const run = A[j] - A[i];
    if (run <= 1e-6) continue;
    const len = len2(run, Y[j] - Y[i]);
    const sn = (Y[j] - Y[i]) / len;
    const cs = run / len;
    // (The face's outward normal is (-sin, cos): the tyre touches it R back along that from its centre.)
    const at = sHub + R * sn;
    if (at < A[i] || at > A[j]) continue;
    const yc = Y[i] + (Y[j] - Y[i]) * ((at - A[i]) / run) + R * cs;
    if (yc > best) [best, ca, cy] = [yc, at, Y[i] + (Y[j] - Y[i]) * ((at - A[i]) / run)];
  }
  if (best === -Infinity) return false;
  rampHit.ground = best - R;
  rampHit.p = [p.x + p.ux * ca + p.uz * across, cy, p.z + p.uz * ca - p.ux * across];
  const ns = (sHub - ca) / R;
  const ny = (best - cy) / R;
  const l = len2(ns, ny) || 1;
  rampHit.n = [(ns * p.ux) / l, ny / l, (ns * p.uz) / l];
  return true;
}

/**
 * Each tick, after the trucks: what the wheels' loads have done to each plank (`load`: the
 * most one wheel put on it this tick, and `gap`, by the wheel that did). It settles into
 * soft ground; over its strength it cracks.
 */
export function stepKit(s: WorldState, dt: number, emit: (kind: 'crack') => void): void {
  const M = CONFIG.truck.mud;
  // The strap on a snatch block: what the two lines put on it this tick, against what it will take.
  const S = K.strap;
  for (const t of Object.values(s.trucks)) {
    const via = t.winch.via;
    if (!via) continue;
    const k = s.kit[via.strap];
    const load = via.load;
    if (!k || k.place !== 'rigged') {
      t.winch.via = null;
      continue;
    }
    const strength = S.rating * (S.worn + (1 - S.worn) * k.health);
    if (load > S.fatigueFrom * strength) k.health = Math.max(0, k.health - S.fray * dt);
    if (load > strength) {
      // It parts: the block falls away, the cable runs straight (and slack) to the hook.
      k.health = 0;
      k.place = 'laid';
      k.anchor = null;
      k.yaw = 0;
      t.winch.via = null;
      emit('crack');
    }
  }
  for (const k of Object.values(s.kit)) {
    if (!isBoard(k.kind) || k.place !== 'laid' || k.load <= 0) continue;
    const load = k.load;
    const spanning = k.full;
    k.load = 0;
    k.full = false;
    if (k.health <= 0) continue;
    // (A drive-up ramp: steel on feet, by its own numbers; the same rules.)
    const B = k.kind === 'ramp' ? { ...RP, groundLoad: RP.rated, bridgeLoad: RP.rated } : P;
    // Settling: as a tyre would there, but with the load spread; and creeping on down while it is stood on.
    const soft = groundSoftness(k.at[0], k.at[1]);
    const settle = M.staticSink * soft * Math.min(1.5, load / 17000) * B.spread;
    if (k.sink < settle) k.sink += (settle - k.sink) * Math.min(1, dt / 0.5);
    k.sink = Math.min(B.maxSink, k.sink + B.creep * soft * dt);
    // Cracking (a ramp: bending): over its strength (a plank's less across a gap), and tiring near it.
    const limit = spanning ? B.bridgeLoad : B.groundLoad;
    const over = load / limit;
    if (over > 1) k.health -= (over - 1) * B.crackRate * dt;
    else if (over > B.fatigueFrom) k.health -= B.fatigue * dt;
    if (k.health <= 0) {
      k.health = 0;
      emit('crack');
    }
  }
}

/**
 * PACK UP (docs/RESCUE_KIT_EASE_PLAN.md K2, its second half; CONFIG.kit.packUp): every piece of
 * kit within `near` m of a truck that is doing no work comes off what it is on and goes home on
 * her, in one go, from the menu. What is doing work stays where it is, and the menu's line says
 * how many: a strap with a winch's cable through its block, a rope with both ends on hooks, a hand
 * winch pulling, a lifting bag with air in it, a wheel strap holding a truck on a deck, a plank
 * with a wheel on it. A piece in another player's hands is theirs: it is left alone.
 */
function pieceAt(s: WorldState, k: KitPiece): [number, number] {
  const a = k.anchor ? anchorById(k.anchor) : null;
  if (a) return [a.x, a.z];
  const t = k.ends[0] ? s.trucks[k.ends[0].split('/')[0]] : null;
  if (t) return [t.pos[0], t.pos[2]];
  if (k.place === 'held') {
    const p = s.players[k.holder ?? '']?.pose?.position;
    if (p) return [p[0], p[2]];
  }
  return k.at;
}

/** Whether a piece is doing work now (and so stays where it is when her kit is packed up). */
export function underLoad(s: WorldState, k: KitPiece): boolean {
  if (k.kind === 'strap') return k.place === 'rigged' && Object.values(s.trucks).some((t) => t.winch.via?.strap === k.id);
  if (k.kind === 'rope') return k.place === 'rigged' && !!k.ends[0] && !!k.ends[1];
  if (k.kind === 'puller') return k.place === 'rigged' && (k.load ?? 0) > 0;
  if (k.kind === 'bag') return (k.place === 'laid' || k.place === 'rigged') && ((k.gas ?? 0) > 0 || (k.lift ?? 0) > 0.01);
  if (k.kind === 'lash') return k.place === 'rigged';
  if (isBoard(k.kind) && k.place === 'laid') {
    // (A wheel on it, or against a ramp's end: any truck's wheel within the board's lie, with a little to spare.)
    const P = { length: boardLength(k.kind), width: boardWidth(k.kind) };
    const c = Math.cos(k.yaw);
    const sn = Math.sin(k.yaw);
    for (const t of Object.values(s.trucks)) {
      if (len2(t.pos[0] - k.at[0], t.pos[2] - k.at[1]) > 12) continue;
      for (const m of wheelMountsDesign(specOf(t))) {
        const w = designToWorld(t, [m[0], 0, m[2]]);
        const dx = w[0] - k.at[0];
        const dz = w[2] - k.at[1];
        // (Along the plank: its yaw is the way it points, -z at yaw 0, as a truck's heading.)
        const along = -dx * sn - dz * c;
        const across = dx * c - dz * sn;
        if (Math.abs(along) < P.length / 2 + (k.kind === 'ramp' ? 0.75 : 0.3) && Math.abs(across) < P.width / 2 + 0.4) return true;
      }
    }
  }
  return false;
}

/** Her kit's pieces out within reach of her: those that would come home, and those that would stay (doing work). */
export function packUpCount(s: WorldState, truck: EntityId, player: EntityId): { home: string[]; stay: string[] } {
  const t = s.trucks[truck];
  const out = { home: [] as string[], stay: [] as string[] };
  if (!t || !carriesKit(truck)) return out;
  for (const k of Object.values(s.kit)) {
    if (k.place === 'stowed') continue;
    if (k.place === 'held' && k.holder !== player) continue;
    const [x, z] = pieceAt(s, k);
    if (len2(x - t.pos[0], z - t.pos[2]) > K.packUp.near) continue;
    (underLoad(s, k) ? out.stay : out.home).push(k.id);
  }
  return out;
}

/** Pack up: every piece that would come home (`packUpCount`) is stowed on her. Returns how many. */
export function packUpKit(s: WorldState, truck: EntityId, player: EntityId): number {
  const { home } = packUpCount(s, truck, player);
  for (const id of home) {
    const k = s.kit[id];
    // (Off whatever it is on: a cable's block let go of first, as `takeKit` would refuse otherwise.)
    for (const t of Object.values(s.trucks)) if (t.winch.via?.strap === id) t.winch.via = null;
    Object.assign(k, { place: 'stowed', holder: null, on: truck, sink: 0, full: false, ends: [null, null], anchor: null, down: false, gas: 0, lift: 0, load: 0 });
  }
  return home.length;
}
