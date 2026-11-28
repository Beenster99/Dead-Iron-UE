import type { EntityId } from '../core/ids';
import { categoryOf, type Category } from './items';
import { kitNear } from './kit';
import { looseLabel, looseMass } from './parts';
import type { ItemKind, WorldState } from './world';

/**
 * HER STORES (docs/RESCUE_KIT_EASE_PLAN.md 6.3, I2): everything the truck beside you carries, in
 * one list by category, for the Tab panel. Her recovery kit by kind (`kitNear`, change set 185);
 * the supplies, equipment and parts stowed on her (`ItemState` `stowed` with `stow` her: in her
 * lockers or on her floor); the loose parts riding on her load floor (`LoosePart` `carried`). Any
 * of it is taken straight into your hands from the list (the same intents as taking it from her by
 * hand: `itemTake`, `partTake`). Null with no truck that carries kit within `CONFIG.kit.list.near`.
 */
export interface Stores {
  truck: EntityId;
  spec: string;
  kit: { kind: string; id: string; count: number }[];
  items: { id: string; kind: ItemKind; cat: Category }[];
  parts: { id: string; label: string; kg: number; kind: string; place: string }[];
}

export function storesNear(s: WorldState, x: number, z: number): Stores | null {
  const near = kitNear(s, x, z);
  if (!near) return null;
  const items = Object.values(s.items)
    .filter((it) => it.place === 'stowed' && it.stow === near.truck)
    .sort((a, b) => (a.id < b.id ? -1 : 1))
    .map((it) => ({ id: it.id, kind: it.kind, cat: categoryOf(it.kind) }));
  const parts = Object.values(s.parts)
    .filter((o) => o.where === 'carried' && o.on === near.truck)
    .sort((a, b) => (a.id < b.id ? -1 : 1))
    .map((o) => ({ id: o.id, label: looseLabel(o), kg: looseMass(o), kind: o.kind, place: o.place }));
  return { truck: near.truck, spec: near.spec, kit: near.kinds, items, parts };
}
