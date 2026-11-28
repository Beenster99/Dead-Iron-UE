import { specOf } from './specs';
import { faultIn, partIn, setFault } from './catalogue';
import { isPetrol } from './ignition';
import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import { clamp } from '../core/math';
import type { ItemKind, ItemState, TruckState, WorldState } from './world';
import { groundHeight } from './terrain';

/**
 * Tools and supplies, and what using them does to the truck. The player's hands decide where
 * a thing is and when it is used (app/toolkit.ts); these are the rules for what that changes:
 *   - the booster pack, let go at the open battery locker, goes on her batteries (and comes
 *     off again in the hand, or by itself if she is driven away with it on);
 *   - the charged pair of batteries, let go there, takes the old pair's place for good;
 *   - a can pours only into its own open filler: diesel into the tank, water into the
 *     radiator, oil into the engine;
 *   - the can of penetrating oil wets the pump's stop lever.
 * (The spanner, the screwdriver and the multimeter change nothing here: the spanner's turn is
 * the bleed screw's own intent, a bolt's or a screw's is `bolt` (sim/parts.ts), and the
 * multimeter only reads.)
 */
const TL = CONFIG.tools;

// (Change set 270, the owner: "the brush, the hammer, the paints ... should just behave like the rest of the
// hand tools. So you either have them in your hand or not, and they're conceptually in your backpack." The
// hand restoration tools are the backpack's: each player's own, never put down, never on a shelf or the bench.
// The power tools, the grinder and the welder, stay the workshop's: they want power.)
export const BACKPACK: readonly ItemKind[] = ['multimeter', 'spanner', 'oilcan', 'pump', 'screwdriver', 'gauge', 'tester', 'tyreGauge', 'brush', 'hammer', 'primer', 'paint'];
// (Run 3: a can of primer and one of paint on the workshop's bench, for the places with no barn and its shelves.)
// (Run 3, S2: the workshop's own tools on its bench: the angle grinder, the welder's torch, the hammer and dolly.)
// (Effects FX1, the owner: "a hand tool to wash the trucks back at the barn": the pressure washer's lance, on its hose from the machine under the bench.)
// (GE2: the battery charger and the work lamp, for the field generator: the workshop's too, standing under the bench: view/itemsView.ts `UNDER`.)
export const BENCH: readonly ItemKind[] = ['booster', 'batteries', 'jerry', 'water', 'engineOil', 'grinder', 'welder', 'lance', 'drainPan', 'oilFilter', 'charger', 'lamp'];

export function newItems(): Record<string, ItemState> {
  const items: Record<string, ItemState> = {};
  for (const kind of [...BACKPACK, ...BENCH]) {
    const amount = fullOf(kind);
    items[kind] = { id: kind, kind, place: 'home', holder: null, hand: 1, amount, on: null };
  }
  return items;
}

/**
 * A SET OF TOOLS FOR EACH PLAYER (docs/MP_BUGS_PLAN.md M5; owner, 22 Nov 2026: "only one person
 * at a time can use a tool"). The first player has the backpack's tools by their own names
 * (`spanner`...: one player's game is as it was); each player after them has a set of their own,
 * `<kind>~<player>`, made when they join and gone when they leave. Anything asking for "the
 * spanner" by its kind means the asking player's own (`ownTool`): the simulation turns an intent's
 * `ref` that names a backpack kind into the player's own before it is applied.
 */
export const OWN_TOOL = '~';
/** A player's own tool of a kind: `<kind>~<player>` if they have one, else the first player's (`<kind>`). */
export function ownTool(s: WorldState, player: EntityId, kind: ItemKind): string {
  const own = `${kind}${OWN_TOOL}${player}`;
  return s.items[own] ? own : kind;
}
/** Whether a thing is one of a backpack's tools (anyone's), not a shelf's or a truck's. */
export function isBackpackTool(it: ItemState): boolean {
  return BACKPACK.includes(it.kind) && (it.id === it.kind || it.id.startsWith(`${it.kind}${OWN_TOOL}`));
}
/**
 * Whether a thing in the hands may be stowed on a truck (her lockers, her bed, her floor): anything of
 * the shed's, the shelves', the bench's or another truck's, but the backpack's tools (they live in the
 * backpack) and the pressure washer's lance (on its hose). Until change set 270 only a thing off the
 * shelves or a truck's own; the owner: "you should be able to place them in a vehicle and take them out easily".
 */
export function stowable(it: ItemState): boolean {
  return !isBackpackTool(it) && it.kind !== 'lance';
}
/** A set of the backpack's tools for a player who has joined (all at home, in their pack). */
export function playerTools(player: EntityId): Record<string, ItemState> {
  const items: Record<string, ItemState> = {};
  for (const kind of BACKPACK) {
    const id = `${kind}${OWN_TOOL}${player}`;
    items[id] = { id, kind, place: 'home', holder: null, hand: 1, amount: fullOf(kind), on: null };
  }
  return items;
}

/**
 * What each player's truck carries of the shed's things, by her kind (CONFIG.kit.loadout): a
 * jerry can, the booster pack... each its own, `<kind>@<truck>`, stowed on her load floor.
 * Let go of, one of hers goes back on her, wherever she is.
 */
export function truckItems(trucks: readonly { id: EntityId; spec: string }[]): Record<string, ItemState> {
  const items: Record<string, ItemState> = {};
  for (const t of trucks) {
    for (const kind of CONFIG.kit.loadout[t.spec]?.supplies ?? []) {
      const k = kind as ItemKind;
      const id = `${k}@${t.id}`;
      items[id] = { id, kind: k, place: 'stowed', holder: null, hand: 1, amount: fullOf(k), on: null, stow: t.id };
    }
  }
  return items;
}
export const fullOf = (kind: ItemKind): number => (kind === 'jerry' ? TL.cans.jerry : kind === 'water' ? TL.cans.water : kind === 'engineOil' ? TL.cans.engineOil : kind === 'spray' ? CONFIG.truck.engine.ether.can : kind === 'primer' || kind === 'paint' || kind === 'patchKit' ? CONFIG.restore.cans : kind === 'link' ? 2 : kind === 'oilFilter' ? 1 : kind === 'grinder' ? 1 : kind === 'jetsuit' ? CONFIG.jetSuit.comesWith : 0);

/** Where a thing goes when it is let go: back on its truck if it is one of hers, else to the bench. */
function putBack(it: ItemState): void {
  it.place = it.stow ? 'stowed' : 'home';
  it.on = null;
  // (A drain pan back at the bench is emptied into the barn's waste drum: change set 233.)
  if (it.kind === 'drainPan' && it.place === 'home') it.amount = 0;
}

/** A player takes a thing in a hand (0 left, 1 right). What that hand held goes home. */
export function takeItem(s: WorldState, t: TruckState, id: string, player: EntityId, hand: number): void {
  const it = s.items[id];
  if (!it || (it.place === 'held' && it.holder !== player) || it.place === 'packed') return;
  // The charged pair, once fitted, stays fitted.
  if (it.kind === 'batteries' && it.place === 'fitted') return;
  // (A jack still pumped up under her stays there: let it down first.)
  if (it.kind === 'jack' && it.place === 'fitted') {
    const on = s.trucks[it.on ?? ''];
    if (on && (on.jacks?.[it.wheel ?? -1] ?? 0) > 0) return;
    if (on?.jacks) delete on.jacks[it.wheel ?? -1];
    delete it.wheel;
  }
  // (The compression gauge unscrewed: its needle drops back. The spark tester unclipped.)
  if (it.kind === 'gauge' || it.kind === 'tester') {
    delete it.cyl;
    delete it.peak;
  }
  // (And the booster comes off only the truck it is on... which is whichever you are at.)
  for (const other of Object.values(s.items)) if (other !== it && other.place === 'held' && other.holder === player && other.hand === hand) dropItem(s, t, other.id, player, false);
  if (it.kind === 'booster' && it.place === 'fitted') {
    const was = s.trucks[it.on ?? t.id];
    if (was) was.systems.boost = false;
  }
  it.on = null;
  it.place = 'held';
  it.holder = player;
  it.hand = hand ? 1 : 0;
}

/**
 * A player lets go of a thing. `fit`: it was let go at the place on the truck it belongs
 * (only the booster pack and the batteries have one, and only with the locker open);
 * otherwise it goes home.
 */
/**
 * A thing in a player's hand put down on the ground at (x, z), lying `yaw` (owner, 21 Nov 2026):
 * it stays there, whoever's it was, until someone picks it up. True if it went down.
 */
export function layItem(s: WorldState, id: string, player: EntityId, x: number, z: number, yaw: number): boolean {
  const it = s.items[id];
  if (!it || it.place !== 'held' || it.holder !== player || !Number.isFinite(x + z + yaw)) return false;
  it.place = 'ground';
  it.holder = null;
  it.on = null;
  it.at = [x, groundHeight(x, z), z];
  it.yaw = yaw;
  return true;
}

export function dropItem(s: WorldState, t: TruckState, id: string, player: EntityId, fit: boolean): void {
  const it = s.items[id];
  if (!it || it.place !== 'held' || it.holder !== player) return;
  it.holder = null;
  putBack(it);
  if (!fit || !t.parts.locker) return;
  if (it.kind === 'booster') {
    it.place = 'fitted';
    it.on = t.id;
    t.systems.boost = true;
  } else if (it.kind === 'charger') {
    // (GE2: the battery charger clamped on her batteries; it charges them while its lead has power: sim/generator.ts.)
    it.place = 'fitted';
    it.on = t.id;
  } else if (it.kind === 'batteries') {
    it.place = 'fitted';
    it.on = t.id;
    t.systems.health = 1;
    t.systems.charge = 1;
  }
}

/** A held can pours `litres` into the filler it belongs to, if that is open. Returns what went in. */
export function pourItem(s: WorldState, t: TruckState, id: string, player: EntityId, litres: number): number {
  const it = s.items[id];
  if (!it || it.place !== 'held' || it.holder !== player) return 0;
  const sys = t.systems;
  let room = 0;
  if (it.kind === 'jerry' && t.parts.fuelCap) room = specOf(t).fuelSystem.capacity - sys.tank;
  else if (it.kind === 'water' && t.parts.radCap && !t.gone?.includes('radiator')) room = (1 - sys.coolant) * TL.cans.radiator;
  else if (it.kind === 'engineOil' && t.parts.oilCap) room = (1 - sys.oilLevel) * TL.cans.sump;
  const poured = clamp(litres, 0, Math.min(it.amount, Math.max(0, room)));
  if (poured <= 0) return 0;
  it.amount -= poured;
  if (it.kind === 'jerry') sys.tank += poured;
  else if (it.kind === 'water') sys.coolant = Math.min(1, sys.coolant + poured / TL.cans.radiator);
  else {
    // Fresh oil mixed with what is left in her: her oil is as worn as the mix (sim/oilChange.ts).
    const add = poured / TL.cans.sump;
    sys.oilAge = sys.oilLevel + add > 0 ? ((sys.oilAge ?? 0) * Math.max(0, sys.oilLevel)) / (Math.max(0, sys.oilLevel) + add) : 0;
    sys.oilLevel = Math.min(1, sys.oilLevel + add);
  }
  return poured;
}

/**
 * STARTING SPRAY (run 2, P3): a held can, squirted for `seconds` into her air intake (the hands
 * decide that it is at the intake). The ether is hers now (`systems.ether`): sim/engine.ts.
 */
export function sprayEther(s: WorldState, t: TruckState, id: string, player: EntityId, seconds: number): number {
  const it = s.items[id];
  if (!it || it.kind !== 'spray' || it.place !== 'held' || it.holder !== player) return 0;
  const go = clamp(seconds, 0, Math.min(0.5, it.amount));
  if (go <= 0) return 0;
  it.amount -= go;
  t.systems.ether = (t.systems.ether ?? 0) + go;
  return go;
}

/** How many cylinders she has (her kind's engine). */
export const cylindersOf = (t: TruckState): number => specOf(t).engine.cylinders;

/** A cylinder's own share of her engine's wear, 0.5 .. 1 (worn rings and valves are never even): fixed by her id. */
export function wearShare(t: TruckState, cyl: number): number {
  let h = 2166136261;
  for (const ch of `${t.id}:${cyl}`) h = Math.imul(h ^ ch.charCodeAt(0), 16777619);
  return 0.5 + 0.5 * (((h >>> 0) % 1000) / 999);
}

/**
 * What a cylinder squeezes to with her turning at `rpm` (bar): a sound one `compressionBar.sound`
 * once she turns at `fullAt`; less by its share of her wear (the engine's fault `compression`).
 */
export function compressionAt(t: TruckState, cyl: number, rpm: number): number {
  const C = specOf(t).engine.compressionBar;
  const worn = faultIn(t, 'engine', 'compression') * wearShare(t, cyl);
  // (Only once the crank truly turns: a stroke must come round to squeeze the air.)
  return C.sound * (1 - worn) * clamp((Math.abs(rpm) - 20) / (C.fullAt - 20), 0, 1);
}

/**
 * THE COMPRESSION GAUGE screwed into a cylinder of hers in place of its injector (or plug); or THE
 * SPARK TESTER (run 2, P4) clipped between a plug and its lead, a petrol engine's. Her bonnet open.
 */
export function fitGauge(s: WorldState, t: TruckState, id: string, player: EntityId, cyl: number): boolean {
  const it = s.items[id];
  const c = Math.round(cyl);
  if (!it || !(it.kind === 'gauge' || (it.kind === 'tester' && isPetrol(specOf(t)))) || it.place !== 'held' || it.holder !== player || !(t.bonnet[0] || t.bonnet[1]) || !(c >= 0 && c < cylindersOf(t))) return false;
  Object.assign(it, { place: 'fitted', on: t.id, holder: null, cyl: c, peak: 0 });
  if (it.kind === 'tester') delete it.peak;
  return true;
}

/**
 * THE JACK (run 2, P5): set under the axle end at one of her wheels (a wheel that has none
 * there already). Its lift is hers (`TruckState.jacks`), which her model reads (sim/vehicle.ts).
 */
export function placeJack(s: WorldState, t: TruckState, id: string, player: EntityId, wheel: number): boolean {
  const it = s.items[id];
  const w = Math.round(wheel);
  if (!it || it.kind !== 'jack' || it.place !== 'held' || it.holder !== player || !(w >= 0 && w < t.wheels.length) || t.jacks?.[w] != null) return false;
  Object.assign(it, { place: 'fitted', on: t.id, holder: null, wheel: w });
  // (Set just under the axle, not yet bearing.)
  (t.jacks ??= {})[w] = -0.02;
  return true;
}

/** The jack under her worked for `seconds`: pumped up (`up`), or let down by its release valve. */
export function workJack(t: TruckState, wheel: number, seconds: number, up: boolean): boolean {
  const J = specOf(t).running.jack;
  const now = t.jacks?.[wheel];
  if (now == null || !t.jacks) return false;
  const dt = clamp(seconds, 0, 0.5);
  t.jacks[wheel] = clamp(now + (up ? J.lift : -J.lower) * dt, -J.under, J.most);
  return true;
}

/**
 * Cleaning a petrol engine's distributor points: the screwdriver (in this player's hand) at her
 * open distributor for `seconds`: their dirt comes off (`engine.ignition.points.clean` a second).
 */
export function cleanPoints(s: WorldState, t: TruckState, player: EntityId, seconds: number): boolean {
  const sd = s.items[ownTool(s, player, 'screwdriver')];
  if (!sd || sd.place !== 'held' || sd.holder !== player || !(t.bonnet[0] || t.bonnet[1]) || !partIn(t, 'distributor')) return false;
  const dirt = faultIn(t, 'distributor', 'points');
  if (dirt <= 0) return false;
  const left = Math.max(0, dirt - specOf(t).engine.ignition.points.clean * clamp(seconds, 0, 0.5));
  setFault(t, 'distributor', 'points', left < 0.02 ? 0 : left);
  return true;
}

/** Each tick: driven off with the booster pack's leads still on, they pull off and it is left behind (it goes home). A compression gauge screwed in holds the highest it has read. */
export function stepItems(s: WorldState, t: TruckState): void {
  for (const g of Object.values(s.items)) {
    if ((g.kind !== 'gauge' && g.kind !== 'tester') || g.place !== 'fitted' || g.on !== t.id || g.cyl == null) continue;
    // (Driven off with it in: it is pulled out, and goes back in the backpack.)
    if (Math.abs(t.speed) > TL.boosterSlipSpeed) {
      putBack(g);
      delete g.cyl;
      delete g.peak;
      continue;
    }
    if (g.kind === 'gauge') g.peak = Math.max(g.peak ?? 0, compressionAt(t, g.cyl, t.engine.rpm));
  }
  for (const b of Object.values(s.items)) {
    if (b.kind !== 'booster' || b.place !== 'fitted' || (b.on ?? t.id) !== t.id || Math.abs(t.speed) <= TL.boosterSlipSpeed) continue;
    putBack(b);
    t.systems.boost = false;
  }
}

/**
 * THE PACK (owner, 20 Nov 2026: "an inventory system for hand held items ... and a hot bar"):
 * each player carries a pack of their own for the shed's things (the booster pack, the
 * batteries, the cans, the workshop's tools...), up to `CONFIG.inventory.packKg` of them (not the large ones), besides
 * the backpack's tools (which are always to hand: `BACKPACK`). A thing put away goes into it, not
 * back to the shelves or the bench; taken out, it is in a hand again. Run on the host.
 */
export function packCount(s: WorldState, player: EntityId): number {
  return Object.values(s.items).filter((o) => o.place === 'packed' && o.holder === player).length;
}

/**
 * SIZES AND WEIGHTS (22 Nov 2026, docs/CONTROLS_PLAN.md 11 to 15; `CONFIG.inventory.kinds`):
 * small things go on the belt (the hot bar) or in the pack, medium ones in the pack, large ones
 * only in the hands. The pack takes `packKg`; more than `heavyKg` in the hands slows you.
 */
export type ItemSize = 'small' | 'medium' | 'large';

export function sizeOf(kind: ItemKind): ItemSize {
  return CONFIG.inventory.kinds[kind]?.size ?? 'medium';
}

/** What a thing weighs now (kg): itself, and a can's contents. */
export function massOf(it: ItemState): number {
  const I = CONFIG.inventory;
  return (I.kinds[it.kind]?.kg ?? 1) + (I.density[it.kind] ?? 0) * Math.max(0, it.amount);
}

/** What a player's pack weighs (kg). */
export function packKg(s: WorldState, player: EntityId): number {
  return Object.values(s.items).reduce((m, o) => m + (o.place === 'packed' && o.holder === player ? massOf(o) : 0), 0);
}

/** What a player carries in their hands (kg): tools and supplies (the kit and parts are reckoned by their own hands). */
export function handsKg(s: WorldState, player: EntityId): number {
  return Object.values(s.items).reduce((m, o) => m + (o.place === 'held' && o.holder === player ? massOf(o) : 0), 0);
}

/** Why a thing in the hand will not go in the pack, or null if it will (not a backpack tool, which has its own place). */
/**
 * WHAT EACH THING IS FOR (docs/RESCUE_KIT_EASE_PLAN.md 6.2, I2): the five categories by use (the
 * recovery kit, the fifth, is its own system: sim/kit.ts). `tool`: a hand tool, on your belt;
 * `supply`: used up, carried and packed; `equipment`: heavy and kept, it lives on a truck or in the
 * barn, never in the backpack; `part`: goes on a truck (the batteries fit her battery box), carried
 * as cargo, never in the backpack.
 */
export type Category = 'tool' | 'supply' | 'equipment' | 'part';
const CATEGORY: Record<ItemKind, Category> = {
  multimeter: 'tool', spanner: 'tool', oilcan: 'tool', pump: 'tool', screwdriver: 'tool', gauge: 'tool', tester: 'tool', tyreGauge: 'tool', brush: 'tool', hammer: 'tool', primer: 'tool', paint: 'tool',
  jerry: 'supply', water: 'supply', engineOil: 'supply', spray: 'supply', patchKit: 'supply', link: 'supply',
  kitStarter: 'supply', kitCarb: 'supply', kitDistributor: 'supply', kitRadiator: 'supply',
  booster: 'equipment', drainPan: 'equipment', oilFilter: 'supply', jack: 'equipment', welder: 'equipment', grinder: 'equipment', lance: 'equipment', charger: 'equipment', lamp: 'equipment', jetsuit: 'equipment',
  batteries: 'part', kitEngine: 'part',
};
export function categoryOf(kind: ItemKind): Category {
  return CATEGORY[kind] ?? 'supply';
}

export function packRefusal(s: WorldState, it: ItemState, player: EntityId): 'large' | 'heavy' | 'truck' | null {
  // (Equipment and parts live on a truck or in the barn, whatever their size.)
  const cat = categoryOf(it.kind);
  if (cat === 'equipment' || cat === 'part') return 'truck';
  if (sizeOf(it.kind) === 'large') return 'large';
  if (packKg(s, player) + massOf(it) > CONFIG.inventory.packKg + 1e-6) return 'heavy';
  return null;
}

/** A thing in a player's hand into their pack. True if it went in (not a backpack tool; not large; the pack not too heavy for it). */
export function packItem(s: WorldState, id: string, player: EntityId): boolean {
  const it = s.items[id];
  if (!it || it.place !== 'held' || it.holder !== player || BACKPACK.includes(it.kind)) return false;
  if (packRefusal(s, it, player)) return false;
  it.place = 'packed';
  it.on = null;
  return true;
}

/** A thing out of the player's own pack into a hand (0 left, 1 right). What that hand held goes into the pack if it can, else where it lives. True if taken. */
export function unpackItem(s: WorldState, id: string, player: EntityId, hand: number): boolean {
  const it = s.items[id];
  if (!it || it.place !== 'packed' || it.holder !== player) return false;
  const h = hand ? 1 : 0;
  for (const other of Object.values(s.items)) {
    if (other === it || other.place !== 'held' || other.holder !== player || other.hand !== h) continue;
    if (!packItem(s, other.id, player)) {
      other.holder = null;
      putBack(other);
    }
  }
  it.place = 'held';
  it.hand = h;
  return true;
}
