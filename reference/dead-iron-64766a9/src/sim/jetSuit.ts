import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import { clamp } from '../core/math';
import { groundHeight } from './terrain';
import type { ItemState, WorldState } from './world';

/**
 * THE JET SUIT AS A THING (docs/JET_SUIT_PLAN.md): the rules for wearing it and its diesel. Its
 * flight is the wearer's own game's (src/jetsuit/flight.ts); the host keeps only what is in its
 * tank (`ItemState.amount`, litres) and who wears it (`place: 'worn'`, `holder`).
 */

/** The jet suit a player wears, if any. */
export function wornSuit(s: WorldState, player: EntityId): ItemState | null {
  for (const it of Object.values(s.items)) if (it.kind === 'jetsuit' && it.place === 'worn' && it.holder === player) return it;
  return null;
}

/**
 * Put on a suit lying on the ground (owner, 28 Nov 2026: "pick up and set on floor then click again
 * to wear it"), or one in your own hands. Not while wearing one already.
 */
export function wearSuit(s: WorldState, id: string, player: EntityId): boolean {
  const it = s.items[id];
  if (!it || it.kind !== 'jetsuit' || wornSuit(s, player)) return false;
  if (it.place !== 'ground' && !(it.place === 'held' && it.holder === player)) return false;
  it.place = 'worn';
  it.holder = player;
  it.on = null;
  delete it.at;
  return true;
}

/** Take the suit you wear off: it is set down on the ground at `x`, `z` (in front of you), from where it is picked up and stowed as anything else. */
export function takeOffSuit(s: WorldState, id: string, player: EntityId, x: number, z: number, yaw: number): boolean {
  const it = s.items[id];
  if (!it || it.kind !== 'jetsuit' || it.place !== 'worn' || it.holder !== player || !Number.isFinite(x + z + yaw)) return false;
  it.place = 'ground';
  it.holder = null;
  it.at = [x, groundHeight(x, z), z];
  it.yaw = yaw;
  return true;
}

/** What its turbines have burnt (litres), sent by the wearer's game. */
export function burnSuit(s: WorldState, id: string, player: EntityId, litres: number): void {
  const it = s.items[id];
  if (!it || it.kind !== 'jetsuit' || it.place !== 'worn' || it.holder !== player || !Number.isFinite(litres)) return;
  it.amount = Math.max(0, it.amount - clamp(litres, 0, 2));
}

/** A jerry can in the player's hand poured into a suit nobody wears or holds: `litres` this tick, as much as there is room for. Returns what went in. */
export function pourSuit(s: WorldState, id: string, can: string, player: EntityId, litres: number): number {
  const it = s.items[id];
  const c = s.items[can];
  if (!it || it.kind !== 'jetsuit' || it.place === 'worn' || (it.place === 'held' && it.holder !== player) || !c || c.kind !== 'jerry' || c.place !== 'held' || c.holder !== player) return 0;
  const go = Math.max(0, Math.min(litres, c.amount, CONFIG.jetSuit.tank - it.amount));
  if (!(go > 0)) return 0;
  c.amount -= go;
  it.amount += go;
  return go;
}
