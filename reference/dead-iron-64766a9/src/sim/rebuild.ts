import { CONFIG } from '../config';
import { standOf } from './stands';
import type { Vec3 } from '../core/math';
import type { EntityId } from '../core/ids';
import { barnWasher } from '../world/barnPlan';
import { REGION } from '../world/region';
import { partOf } from './catalogue';
import { inWorkshop } from './restore';
import { groundHeight } from './terrain';
import type { FittedPart, ItemState, LoosePart, WorldState } from './world';
import { len3 } from '../core/math';

/**
 * MECHANICAL REBUILDS (run 3, PLAN.md piece S3; CONFIG.restore.wash, kits; tests/rebuild.test.ts).
 *
 * A catalogue part off a truck (`LoosePart.fit`: a starter, a carburettor, a distributor, a
 * radiator, an engine...) comes off as grimy as it is worn (`grimeOf`). THE PARTS WASHER, the
 * workshop's tank by the bench (`washerAt`), cleans one held in it (`wash`). Clean, lying in the
 * workshop, a REBUILD KIT from the shelves (`CONFIG.restore.kits`) worked on it (`rebuild`) mends
 * the faults its kit names and leaves it nearly as new (`rebuilt` wear): worn brushes, a gummed
 * carburettor, dirty points and a cracked cap, a leaking core, a worn or seized engine. The kit
 * is used up. Fouled plugs come clean in the washer itself. A dead coil has no kit.
 */
const W = CONFIG.restore;

/** How grimy a part is (0..1): as worn as it is, until it has been washed. */
export function grimeOf(f: FittedPart): number {
  return f.grime ?? f.wear;
}

/** Where the parts washer stands (world): in the barn by the bench; on a place with no barn, beside the bench. */
export function washerAt(): Vec3 {
  const b = REGION.barn;
  if (b) {
    const w = barnWasher(b);
    return [w.x, groundHeight(w.x, w.z) + 0.9, w.z];
  }
  const B = REGION.bench;
  const x = B.x + Math.cos(B.yaw) * 1.6;
  const z = B.z - Math.sin(B.yaw) * 1.6;
  return [x, groundHeight(x, z) + 0.9, z];
}

/** The part a player holds that has a catalogue fit, if any. */
export function heldFit(s: WorldState, player: EntityId): LoosePart | null {
  return Object.values(s.parts).find((o) => o.where === 'held' && o.holder === player && o.fit) ?? null;
}

/**
 * A part held in the parts washer for `dt` seconds (`at`: where the hands hold it, world, within
 * the washer's reach): its grime comes off; clean, fouled plugs are clean too. Returns whether it washed.
 */
export function wash(s: WorldState, player: EntityId, id: string, at: Vec3, dt: number): boolean {
  const o = s.parts[id];
  if (!o?.fit || o.where !== 'held' || o.holder !== player || !(dt > 0)) return false;
  const w = washerAt();
  if (len3(at[0] - w[0], at[1] - w[1], at[2] - w[2]) > W.wash.reach) return false;
  const g = Math.max(0, grimeOf(o.fit) - Math.min(dt, 0.2) / W.wash.time);
  o.fit.grime = g;
  if (g <= 0 && o.fit.faults.fouled) delete o.fit.faults.fouled;
  return true;
}

/** The kit a player holds, if any, and what it is for. */
export function kitOf(s: WorldState, player: EntityId): { item: ItemState; kit: (typeof W.kits)[string] } | null {
  const item = Object.values(s.items).find((it) => it.place === 'held' && it.holder === player && W.kits[it.kind]);
  return item ? { item, kit: W.kits[item.kind] } : null;
}

/** Why a kit will not go on a part (for the hands' line), or null if it will. */
export function rebuildRefusal(s: WorldState, item: ItemState, o: LoosePart): string | null {
  const kit = W.kits[item.kind];
  if (!kit || !o.fit) return 'wrong';
  if (partOf(o.fit.part)?.family !== kit.family) return 'wrong';
  if (o.where !== 'lying' && o.where !== 'carried' && o.where !== 'stand') return 'down';
  const at = partWhere(s, o);
  if (!at || !inWorkshop(at[0], at[2])) return 'workshop';
  if (grimeOf(o.fit) > W.wash.clean) return 'dirty';
  return null;
}

function partWhere(s: WorldState, o: LoosePart): Vec3 | null {
  if (o.where === 'lying') return [o.at[0], 0, o.at[1]];
  // (On a work stand in the workshop: sim/stands.ts.)
  const st = o.where === 'stand' ? standOf(o.on) : undefined;
  if (st) return [st.x, st.y, st.z];
  const t = o.on ? s.trucks[o.on] : null;
  return t ? [t.pos[0], t.pos[1], t.pos[2]] : null;
}

/**
 * A kit worked on a part for `dt` seconds by the player holding it. Done (its `time`), the part's
 * faults the kit names are mended and it is left `rebuilt` worn; the kit is used up. Returns
 * 'working', 'done', or why not.
 */
export function rebuild(s: WorldState, player: EntityId, id: string, dt: number): 'working' | 'done' | string {
  const held = kitOf(s, player);
  const o = s.parts[id];
  if (!held || !o) return 'none';
  const no = rebuildRefusal(s, held.item, o);
  if (no) return no;
  // (How far the work has got is kept on the kit in hand.)
  held.item.amount += Math.min(dt, 0.2);
  if (held.item.amount < held.kit.time) return 'working';
  const f = o.fit!;
  for (const fault of held.kit.fixes) delete f.faults[fault];
  f.wear = Math.min(f.wear, W.rebuilt);
  f.grime = Math.min(grimeOf(f), W.rebuilt);
  // (Mr. Hughes's note said what was wrong: it is put right now.)
  delete o.note;
  delete s.items[held.item.id];
  return 'done';
}
