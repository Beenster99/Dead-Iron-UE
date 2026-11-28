import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import type { Vec3 } from '../core/math';
import { anchorById, anchorPoint } from './terrain';
import { specOf } from './specs';
import { towPointWorld } from './vehicle';
import type { KitPiece, WorldState } from './world';
import { len3 } from '../core/math';

/**
 * THE HAND WINCH (CONFIG.kit.puller; owner, 21 Nov 2026: "the scouts should be as independent
 * as possible ... some hand ratchet system where they'd be able to attach it to a tree at a
 * certain angle and winch it in"). A lever-worked wire-rope puller, as a light 4x4 carries:
 * its body slung round a tree or a post, its wire's hook on one of a truck's tow points.
 *
 * What is modelled:
 *   - The wire is a spring that only pulls, between the anchor and the hook, with `cable` m of
 *     it out. Slack, it does nothing; stretched, it pulls the truck toward the tree where it is
 *     hooked (her roof rail: it turns her about whatever she rests on).
 *   - A swing of the lever draws in `stroke` m, on ANY truck's tow point (owner, 23 Nov 2026: "it
 *     should be able to try ... on the big truck, but it should of course then snap if it's beyond
 *     a certain amount"). Its lever's SHEAR PIN (`shear` N, a little over its rating `rated`, as a
 *     real puller's) breaks when a swing would make the wire pull harder than that: the winch is
 *     out of action and lies where it was. So a light pull on a heavy truck (a nudge, a small
 *     tip) works, and righting one from the mud breaks the pin; a light 4x4 on her side comes over
 *     under it.
 *   - The other lever lets wire out a stroke at a time, whatever it carries.
 *   - Pulled over its `strength` (a truck rolling away on it), the wire parts.
 * Nothing here decides that a truck comes upright or free: the force goes into her model.
 */
const W = CONFIG.kit.puller;

/** Whether any piece of the kit is round this tree or post (one thing to an anchor). */
function anchorTaken(s: WorldState, anchorId: string): boolean {
  return Object.values(s.kit).some((o) => o.anchor === anchorId && (o.place === 'rigged' || (o.kind === 'puller' && o.place === 'held')));
}

/** The hand winch in your hand is slung round a tree or post; you keep its hook in hand. */
export function slingPuller(s: WorldState, id: string, player: EntityId, anchorId: string): boolean {
  const k = s.kit[id];
  if (!k || k.kind !== 'puller' || k.place !== 'held' || k.holder !== player || k.anchor || k.health <= 0) return false;
  if (!anchorById(anchorId) || anchorTaken(s, anchorId)) return false;
  k.anchor = anchorId;
  return true;
}

/** A truck's tow point the hook can go on: her own tow points (not a part's lifting eye). */
export function pullerPoint(s: WorldState, ref: string): boolean {
  const [id, name] = ref.split('/');
  const t = s.trucks[id];
  return !!t && !!name && name in (specOf(t).towPoints as unknown as Record<string, Vec3>);
}

/** The hook, carried from the slung winch, goes on a tow point within the wire's length: rigged, the wire hand-tight. */
export function hookPuller(s: WorldState, id: string, player: EntityId, ref: string): boolean {
  const k = s.kit[id];
  const anchor = k?.anchor ? anchorById(k.anchor) : null;
  if (!k || k.kind !== 'puller' || k.place !== 'held' || k.holder !== player || !anchor || !pullerPoint(s, ref)) return false;
  const at = towPointWorld(s.trucks, ref);
  if (!at) return false;
  const a = anchorPoint(anchor);
  const d = len3(at.at[0] - a[0], at.at[1] - a[1], at.at[2] - a[2]);
  if (d > W.cable + 0.3) return false;
  k.place = 'rigged';
  k.holder = null;
  k.ends = [ref, null];
  k.cable = Math.max(W.minCable, d);
  k.load = 0;
  k.at = [a[0], a[2]];
  return true;
}

/** Where a slung or rigged hand winch's anchor and hook are (world); the hook null while it is in a hand. */
export function pullerEnds(s: WorldState, k: KitPiece): { a: Vec3; b: Vec3 | null } | null {
  const anchor = k.kind === 'puller' && k.anchor ? anchorById(k.anchor) : null;
  if (!anchor) return null;
  const b = k.place === 'rigged' ? towPointWorld(s.trucks, k.ends[0]) : null;
  return { a: anchorPoint(anchor), b: b ? b.at : null };
}

/**
 * A swing of a lever by whoever is at it: `dir` 1 the lever that draws wire in, -1 the one
 * that lets it out. Returns what happened, for the sound: `in` or `out` a stroke made, `snap`
 * the swing broke its shear pin (the winch is out of action), or null (too
 * soon after the last, or not rigged).
 */
export function haulPuller(s: WorldState, id: string, dir: number): 'in' | 'out' | 'snap' | null {
  const k = s.kit[id];
  if (!k || k.kind !== 'puller' || k.place !== 'rigged' || k.cable == null) return null;
  if (s.time - k.last < W.strokeTime) return null;
  k.last = s.time;
  if (dir < 0) {
    k.cable = Math.min(W.cable, k.cable + W.stroke);
    return 'out';
  }
  const ends = pullerEnds(s, k);
  if (!ends?.b) return null;
  const d = len3(ends.b[0] - ends.a[0], ends.b[1] - ends.a[1], ends.b[2] - ends.a[2]);
  // A full stroke, unless it would make the wire pull past the shear pin: then the pin goes.
  const want = Math.max(W.minCable, k.cable - W.stroke);
  if (W.stiffness * (d - want) > W.shear) {
    Object.assign(k, { place: 'laid', anchor: null, ends: [null, null], holder: null, load: 0, health: 0, at: [ends.a[0], ends.a[2]], yaw: Math.atan2(ends.b[0] - ends.a[0], ends.b[2] - ends.a[2]) });
    return 'snap';
  }
  k.cable = want;
  return 'in';
}

/** Each tick, before the trucks: every rigged hand winch's pull on the truck it is hooked to. */
export function stepPullers(s: WorldState, emit: (kind: 'crack') => void): void {
  for (const t of Object.values(s.trucks)) t.haul = null;
  for (const k of Object.values(s.kit)) {
    if (k.kind !== 'puller' || k.place !== 'rigged') continue;
    const ends = pullerEnds(s, k);
    const hook = towPointWorld(s.trucks, k.ends[0]);
    if (!ends || !hook) {
      // (Its tree or its truck has gone: a new game.)
      Object.assign(k, { place: 'stowed', anchor: null, ends: [null, null], holder: null, load: 0 });
      continue;
    }
    const t = hook.truck;
    if (t.carried) continue;
    const [a, b] = [ends.a, hook.at];
    const dx = a[0] - b[0];
    const dy = a[1] - b[1];
    const dz = a[2] - b[2];
    const d = len3(dx, dy, dz);
    const stretch = d - (k.cable ?? d);
    if (stretch <= 0 || d < 1e-6) {
      k.load = 0;
      continue;
    }
    const ux = dx / d;
    const uy = dy / d;
    const uz = dz / d;
    // How fast the hook is going away from the tree.
    const opening = -(hook.vel[0] * ux + hook.vel[1] * uy + hook.vel[2] * uz);
    const f = Math.max(0, W.stiffness * stretch + W.damping * opening);
    if (f > W.strength) {
      // The wire parts: the winch falls off its tree with the broken wire.
      Object.assign(k, { place: 'laid', anchor: null, ends: [null, null], holder: null, load: 0, health: 0, at: [a[0], a[2]], yaw: Math.atan2(ux, uz) });
      emit('crack');
      continue;
    }
    k.load = f;
    (t.haul ??= []).push({ at: b, f: [ux * f, uy * f, uz * f] });
  }
}
