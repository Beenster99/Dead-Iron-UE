import { specOf } from './specs';
import { designToWorld, kitOf, wheelMountsDesign } from './vehicle';
import type { EntityId } from '../core/ids';
import type { TruckState, WorldState } from './world';

type Vec3 = [number, number, number];

/**
 * WHEEL STRAPS (owner, 21 Nov 2026: "add some straps we can take from the low loader and put on
 * the wheels of the transported truck"; CONFIG.lash).
 *
 * A transporter carries a strap for each wheel of what she takes (kit kind `lash`, stowed on her).
 * With a truck home on her deck, a strap is taken off the lorry and put over each of the truck's
 * wheels (a tracked vehicle: over each track). A strap on a wheel is a kit piece `rigged`, its
 * `anchor` the strapping point (`truck-2/lash3`). Whether the truck is held is the deck's
 * business (sim/deck.ts reads `isLashed`): held on the rails while every point has its strap;
 * otherwise only while the lorry is slow.
 */

/** How many places on a truck want a strap: each wheel; a tracked vehicle's two tracks. */
export function lashCount(t: TruckState): number {
  return specOf(t).track ? 2 : t.wheels.length;
}

/** The strapping point's id: `truck-2/lash3`. */
export const lashId = (t: TruckState | string, i: number): string => `${typeof t === 'string' ? t : t.id}/lash${i}`;

/** Where each strapping point is now (world): the top of the tyre; a track's middle at its top. */
export function lashPoints(t: TruckState): { id: string; at: Vec3 }[] {
  const T = specOf(t);
  const mounts = wheelMountsDesign(T);
  const R = kitOf(T).R;
  if (T.track) {
    // (One strap over each track: at its side, the middle of the road wheels, the top run.)
    const zMid = mounts.reduce((n, m) => n + m[2], 0) / Math.max(1, mounts.length);
    const out = Math.max(...mounts.map((m) => Math.abs(m[0])));
    return [-1, 1].map((side, i) => ({ id: lashId(t, i), at: designToWorld(t, [side * out, R * 2.2, zMid]) }));
  }
  return mounts.map((m, i) => ({ id: lashId(t, i), at: designToWorld(t, [m[0], R * 1.8, m[2]]) }));
}

/** The straps on a truck's wheels: the pieces. */
export function strapsOn(s: WorldState, truck: EntityId): string[] {
  return Object.values(s.kit ?? {})
    .filter((k) => k.kind === 'lash' && k.place === 'rigged' && k.anchor?.startsWith(`${truck}/`))
    .map((k) => k.anchor!);
}

/** Does every strapping point of the truck have its strap? */
export function isLashed(s: WorldState, t: TruckState): boolean {
  const on = new Set(strapsOn(s, t.id));
  for (let i = 0; i < lashCount(t); i++) if (!on.has(lashId(t, i))) return false;
  return true;
}

/** A held wheel strap put over a wheel of a truck that is on a transporter's deck. Returns whether it went on. */
export function lashOn(s: WorldState, id: string, player: EntityId, point: string): boolean {
  const k = s.kit[id];
  const [truck, name] = point.split('/');
  const t = s.trucks[truck];
  if (!k || k.kind !== 'lash' || k.place !== 'held' || k.holder !== player || !t?.carried || !/^lash\d+$/.test(name ?? '')) return false;
  if (Number(name.slice(4)) >= lashCount(t) || strapsOn(s, truck).includes(point)) return false;
  k.place = 'rigged';
  k.holder = null;
  k.anchor = point;
  return true;
}

/**
 * Each tick: a strap on a truck that is no longer carried (she was let go, or has gone) goes back
 * on the lorry it belongs to.
 */
export function tidyLashes(s: WorldState): void {
  for (const k of Object.values(s.kit ?? {})) {
    if (k.kind !== 'lash' || k.place !== 'rigged') continue;
    const t = s.trucks[(k.anchor ?? '').split('/')[0]];
    if (t?.carried) continue;
    Object.assign(k, { place: 'stowed', anchor: null, holder: null });
  }
}
