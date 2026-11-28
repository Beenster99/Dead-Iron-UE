import { GEN_KIND, GEN_SMALL } from './generator';
import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import { bayAt, palletAt, heavyAt } from '../world/barnPlan';
import { REGION } from '../world/region';
import { dealDecay } from './decay';
import { fullOf, stowable, truckItems } from './items';
import { newKit } from './kit';
import { inStock, newFitted, placeOf } from './parts';
import { stowSpares } from './cargo';
import { CATALOGUE, ownPart, partOf, slotsOf, type CataloguePart } from './catalogue';
import { conditionFits, faultDef, FAULTS } from './faults';
import { charge } from './rewards';
import { SPECS } from './specs';
import { newTruck } from './vehicle';
import type { Condition, FittedPart, ItemKind, KitKind, TruckState, WorldState } from './world';
import { len2, len3 } from '../core/math';

/**
 * THE SHOP (owner, 19 Nov 2026; CONFIG.shop): the home base sells what a recovery outfit
 * needs, out of the game's money (`WorldState.rewards.total`, which the estate's pay adds to):
 *   - a truck of any kind, in any of her kind's colours, in one of three conditions, with her
 *     kind's whole kit or with none (then she is loaded from the shelves by hand);
 *   - the recovery kit and the shed's supplies, a piece at a time, from the shelves (put back,
 *     paid back);
 *   - a part for any kind, new or reconditioned, which arrives on a pallet by the barn's back
 *     wall (sim/parts.ts takes it from there: carried, put on a truck, bolted).
 * The board in the barn (app/shopBoard.ts) and the shelves (app/shelves.ts) send the intents;
 * these are the rules, run on the host, so everyone in a shared game shares one purse.
 */
const S = CONFIG.shop;

/** The three ways a truck comes: restored (as new, all working), rough (all working, her body her age), a wreck (she will not start). */
export const CONDITIONS = ['restored', 'rough', 'wreck'] as const;
export type BuyCondition = (typeof CONDITIONS)[number];

/** The money there is to spend (£). */
export function money(s: WorldState): number {
  return s.rewards?.total ?? 0;
}

/** The colours a kind comes in. */
export function liveriesOf(kind: string): { name: string; colour?: number; camo?: [number, number] }[] {
  return S.liveries[kind] ?? [{ name: 'As she is' }];
}

/** What her kind's whole kit costs (CONFIG.kit.loadout's supplies and recovery kit, at the shelves' prices). */
export function kitValue(kind: string): number {
  const L = CONFIG.kit.loadout[kind];
  if (!L) return 0;
  let sum = 0;
  for (const k of L.supplies ?? []) sum += S.kit[k] ?? 0;
  for (const [k, n] of Object.entries(L.kit ?? {})) sum += (S.kit[k] ?? 0) * (n as number);
  // (The Scout's small generator, change set 283.)
  if (L.smallGen) sum += CONFIG.generator.small.price;
  return sum;
}

/** What a truck costs: her kind, her condition, and her kit if it comes with her. */
export function truckPrice(kind: string, condition: BuyCondition, equipped: boolean): number {
  return Math.round((S.price[kind] ?? 1000) * S.condition[condition]) + (equipped ? kitValue(kind) : 0);
}

/**
 * The three ways a part comes (owner, 24 Nov 2026): new from the makers, reconditioned (sound, aged),
 * or used from Mr. Hughes (cheap, worn, and with what is wrong with it written in his note).
 */
export const GRADES = ['new', 'recon', 'used'] as const;
export type PartGrade = (typeof GRADES)[number];
/** (The old `recon` flag: true reconditioned, false new.) */
const gradeOf = (g: boolean | PartGrade): PartGrade => (g === true ? 'recon' : g === false ? 'new' : g);

/** What a part costs (£): a catalogue part's its own price (CONFIG.catalogue), a body part by its weight; reconditioned or used, less. */
export function partPrice(kind: string, place: string, grade: boolean | PartGrade): number {
  const g = gradeOf(grade);
  const p = placeOf(kind, place);
  const own = newFitted(kind, place, 0);
  // (An add-on, her snorkel, has its own price: CONFIG.truck.snorkel.)
  const addon = p?.addon && place === 'snorkel' ? SPECS[kind]?.snorkel?.price : kind === GEN_KIND ? (place === GEN_SMALL ? CONFIG.generator.small.price : CONFIG.generator.price) : undefined;
  const full = own ? (partOf(own.part)?.price ?? S.part.least) : (addon ?? Math.max(S.part.least, Math.round((p?.mass ?? 10) * S.part.perKg)));
  return g === 'new' ? full : Math.max(1, Math.round(full * (g === 'recon' ? S.part.recon : S.used.price)));
}

// ---- the makers' stock, and Mr. Hughes's used parts ----

/** A small seeded random stream (mulberry32): the same seed gives the same numbers on every machine. */
function seeded(seed: number): () => number {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}
/** A string's number (FNV-1a), to seed a stream by name. */
function hashOf(text: string): number {
  let h = 0x811c9dc5;
  for (let k = 0; k < text.length; k++) h = Math.imul(h ^ text.charCodeAt(k), 0x01000193);
  return h >>> 0;
}

/**
 * Which family of stock a part is (CONFIG.shop.stock): a catalogue part's family (`starter`), `body`
 * for a body panel, or null for an add-on (a snorkel, the generator), which never runs short.
 */
export function stockFamily(kind: string, place: string): string | null {
  const p = placeOf(kind, place);
  if (!p || p.addon || kind === GEN_KIND) return null;
  const own = newFitted(kind, place, 0);
  return own ? (partOf(own.part)?.family ?? null) : 'body';
}

/** Every family the makers' stock is dealt for. */
export const STOCK_FAMILIES: readonly string[] = [...Object.keys(CONFIG.catalogue), 'body'];

/** The makers' stock dealt afresh (a new morning): each family out for the day by its chance. */
export function dealStock(s: WorldState, rand: () => number = Math.random): void {
  const C = S.stock.chance;
  const out = STOCK_FAMILIES.filter((f) => rand() < (C[f] ?? C.default));
  s.stock = { day: (s.stock?.day ?? -1) + 1, seed: Math.floor(rand() * 2 ** 31), out, sold: {} };
}

/**
 * Each tick on the host, after the clock has moved on from `before`: the first tick deals the
 * stock; each time the clock passes `stock.restock` o'clock (a new morning), it is dealt again.
 */
export function stepStock(s: WorldState, before: number, rand: () => number = Math.random): void {
  if (!s.stock) return dealStock(s, rand);
  const h = S.stock.restock;
  const now = s.clock;
  const passed = now >= before ? before < h && now >= h : before < h || now >= h;
  if (passed) dealStock(s, rand);
}

/** Whether a part is out at the makers today (so neither new nor reconditioned can be ordered). */
export function outOfStock(s: WorldState, kind: string, place: string): boolean {
  const f = stockFamily(kind, place);
  return !!f && !!s.stock?.out.includes(f);
}

/** What Mr. Hughes has for a place today: the part's condition, how old it looks, and his note. */
export interface UsedOffer {
  fit?: FittedPart;
  age: number;
  note: string;
}

/** How he says what is wrong, by fault (a fault not here is never sold: CONFIG.shop.used). */
const HUGHES_SAYS: Record<string, string> = {
  'starter:seized': 'Seized solid',
  'starter:weak': 'Drags: the brushes are done',
  'radiator:leak': 'Weeps at the bottom tank',
  'engine:compression': 'Low on compression',
  'engine:seized': 'Seized: will not turn by hand',
  'carburettor:gummed': 'Gummed up from standing',
  'distributor:points': 'The points are burnt',
  'distributor:cap': 'The cap is cracked',
};

/** The repair kit on the shelves that mends a fault of a family, or null if none does. */
function kitFor(family: string, fault: string): string | null {
  const kits = CONFIG.restore.kits as Record<string, { family: string; fixes: string[] }>;
  return Object.keys(kits).find((k) => kits[k].family === family && kits[k].fixes.includes(fault)) ?? null;
}

/**
 * What Mr. Hughes has for `kind`'s `place` now: worked out from the day's stock seed and how many of
 * that part he has sold today, so the board's note and the part that comes are the same, on every
 * machine, and the next one he has may be different. Its faults are dealt by the fault model's own
 * `deal` (the same numbers a wreck's are dealt with), on a scratch truck of the kind, and kept only
 * where a repair kit on the shelves mends every fault it gives.
 */
export function usedOffer(s: WorldState, kind: string, place: string): UsedOffer {
  const key = `${kind}|${place}`;
  const name = `${s.stock?.seed ?? 0}|${key}|${s.stock?.sold[key] ?? 0}`;
  // (The board asks every frame: worked out once for each.)
  let offer = OFFERS.get(name);
  if (!offer) {
    if (OFFERS.size > 400) OFFERS.clear();
    OFFERS.set(name, (offer = dealOffer(kind, place, seeded(hashOf(name)))));
  }
  return { ...offer, ...(offer.fit ? { fit: structuredClone(offer.fit) } : {}) };
}
const OFFERS = new Map<string, UsedOffer>();

function dealOffer(kind: string, place: string, rand: () => number): UsedOffer {
  const U = S.used;
  const age = U.wear[0] + (U.wear[1] - U.wear[0]) * rand();
  const fit = newFitted(kind, place, age);
  const from = (SPECS[kind] as { name?: string }).name ?? kind;
  if (!fit) return { age, note: `Off a ${from}. Tired, but it is all there` };
  const family = partOf(fit.part)?.family ?? '';
  fit.grime = U.grime;
  // (The faults this part can come with: those of its slot that only a shelf kit's work puts right.)
  const scratch = newTruck('used', 0, 0, 0, 'healthy', 0, undefined, kind);
  const dealt = (id: string): string[] => {
    const t = structuredClone(scratch);
    faultDef(id)?.deal(t, rand);
    return Object.keys(t.fit?.[place]?.faults ?? {});
  };
  const pool = FAULTS.filter((d) => d.slot === place).filter((d) => {
    const gives = dealt(d.id);
    return gives.length > 0 && gives.every((f) => HUGHES_SAYS[`${family}:${f}`] && kitFor(family, f));
  });
  const n = Math.min(pool.length, rand() < U.second ? 2 : 1);
  const said: string[] = [];
  const kits = new Set<string>();
  for (let k = 0; k < n; k++) {
    const d = pool.splice(Math.min(pool.length - 1, Math.floor(rand() * pool.length)), 1)[0];
    faultDef(d.id)!.deal(scratch, rand);
  }
  // (A seized part is all that is said of it: nothing else wrong is kept with it.)
  const dealtFaults = scratch.fit?.[place]?.faults ?? {};
  if (dealtFaults.seized) for (const f of Object.keys(dealtFaults)) if (f !== 'seized') delete dealtFaults[f];
  for (const [f, amount] of Object.entries(dealtFaults)) {
    if (!(amount > 0)) continue;
    fit.faults[f] = amount;
    said.push(HUGHES_SAYS[`${family}:${f}`]);
    kits.add(kitFor(family, f)!);
  }
  const wants = [...kits].map((k) => SUPPLY_NAMES[k] ?? k).join(' and ');
  const note = said.length ? `Off a ${from}. ${said.join('. ')}. Wants ${wants}` : `Off a ${from}. Tired, but it works`;
  return { fit, age, note };
}

/** Paid for, if there is the money: true when it was. */
function pay(s: WorldState, label: string, amount: number): boolean {
  if (amount > money(s)) return false;
  charge(s, label, amount);
  return true;
}

/** Paid back (something put back on the shelves). */
function refund(s: WorldState, label: string, amount: number): void {
  if (amount > 0) charge(s, label, -amount);
}

/** The players' own trucks bought or started with (`truck-1`...; not those the yard sent out, `truck-11` and on). */
function boughtIds(s: WorldState): number[] {
  return Object.keys(s.trucks)
    .map((id) => /^truck-(\d+)$/.exec(id))
    .filter((m): m is RegExpExecArray => !!m)
    .map((m) => Number(m[1]))
    .filter((n) => n < CONFIG.call.idFrom);
}

/**
 * Where a truck can stand: the barn's bays first, then the yard's row by the road (the start's
 * row, as before there was a barn); the first with no truck on it. With `k`, that place.
 */
export function standingPlaces(): { x: number; z: number; yaw: number }[] {
  const out: { x: number; z: number; yaw: number }[] = [];
  const b = REGION.barn;
  if (b) for (let k = 0; k < CONFIG.made.barn.bays; k++) out.push(bayAt(b, k));
  const s = REGION.start;
  for (let k = 0; k < 6; k++) out.push({ x: s.x + Math.cos(s.yaw) * k * CONFIG.net.spacing, z: s.z - Math.sin(s.yaw) * k * CONFIG.net.spacing, yaw: s.yaw });
  return out;
}

/** The first standing place with nothing on it (`except` a truck that may be counted out: one being stood there). */
export function freePlace(s: WorldState, except?: EntityId): { x: number; z: number; yaw: number; bay: number } | null {
  const places = standingPlaces();
  for (let k = 0; k < places.length; k++) {
    const p = places[k];
    if (!Object.values(s.trucks).some((t) => t.id !== except && len2(t.pos[0] - p.x, t.pos[2] - p.z) < CONFIG.net.spacing * 0.8)) return { ...p, bay: k };
  }
  return null;
}

/**
 * A fault for a wreck from the shop: one of those that stop a truck starting (a starter motor,
 * water in the filter too), or the abandoned truck's pair. (A leaking radiator does not stop
 * her: it comes as well, now and then: `shop.wreckLeak`.)
 */
const WRECK_FAULTS: readonly Condition[] = ['batteries', 'fuel', 'stop', 'abandoned', 'starter', 'weakStarter', 'water', 'worn', 'coil', 'points', 'cap', 'plugs', 'gummed'];
const RUNNING_FAULTS = ['jammedSelector', 'stuckBrakes', 'perishedTyre', 'missingTyre', 'brokenWheel'];
function wreckFault(r: number, kind: string): Condition {
  // (Those her kind can have: a petrol engine's ignition, a diesel's fuel pump.)
  const pool = WRECK_FAULTS.filter((c) => conditionFits(c, kind));
  return pool[Math.min(pool.length - 1, Math.floor(r * pool.length))];
}

/** The kinds the board sells as trucks: not the workshop's engine crane, which comes with the barn (change set 243). */
export const SOLD_KINDS = (): string[] => Object.keys(SPECS).filter((k) => !SPECS[k].crane?.hand);

/**
 * Why a truck cannot be bought now, in words for the board, or null if she can (the board asks
 * this, and `buyTruck` refuses on it: so the board never says she is in the barn when she is not).
 */
export function buyRefusal(s: WorldState, kind: string, condition: BuyCondition, equipped: boolean): string | null {
  if (!SPECS[kind] || !CONDITIONS.includes(condition) || !SOLD_KINDS().includes(kind)) return 'The yard does not sell those.';
  if (boughtIds(s).length >= S.most) return `You have ${S.most} trucks: sell one first (Your trucks…).`;
  if (!freePlace(s)) return 'No room: take a truck out of the barn first.';
  const price = truckPrice(kind, condition, equipped);
  if (price > (s.rewards?.total ?? 0)) return `Not enough money: she is £${price.toLocaleString('en-GB')}.`;
  return null;
}

/**
 * Buy a truck: of `kind`, in her colour number `livery`, in `condition`, with her kit or
 * without. She stands in the first free bay. `rand` deals her wear and (a wreck) her fault.
 * Returns her id, or null if not bought (no money, no room, too many, no such kind).
 */
export function buyTruck(s: WorldState, kind: string, livery: number, condition: BuyCondition, equipped: boolean, rand: () => number = Math.random): EntityId | null {
  if (buyRefusal(s, kind, condition, equipped)) return null;
  const spot = freePlace(s)!;
  const price = truckPrice(kind, condition, equipped);
  const name = SPECS[kind].name ?? kind;
  if (!pay(s, `Bought: a ${name}`, price)) return null;
  let n = 1;
  while (s.trucks[`truck-${n}`]) n++;
  const id = `truck-${n}`;
  const seed = Math.floor(rand() * 1e9);
  const L = liveriesOf(kind);
  const colour = Math.max(0, Math.min(L.length - 1, Math.floor(livery) || 0));
  let t: TruckState;
  if (condition === 'restored') t = newTruck(id, spot.x, spot.z, spot.yaw, 'healthy', 0, undefined, kind);
  else {
    const wear = dealDecay(seed, (condition === 'rough' ? S.wear.rough : S.wear.wreck) as unknown as [number, number]);
    t = newTruck(id, spot.x, spot.z, spot.yaw, condition === 'rough' ? 'healthy' : wreckFault(rand(), kind), 0, wear, kind);
    if (condition === 'wreck' && rand() < S.wreckLeak) faultDef('radiatorLeak')?.deal(t, rand);
    // (And now and then something in her running gear too: run 2, P5.)
    if (condition === 'wreck' && rand() < S.wreckRunning) faultDef(RUNNING_FAULTS[Math.min(RUNNING_FAULTS.length - 1, Math.floor(rand() * RUNNING_FAULTS.length))])?.deal(t, rand);
  }
  // (Wear deals her a faded colour too: the one chosen is the one she wears.)
  if (t.decay) t.decay.livery = 0;
  t.paint = `${kind}:${colour}`;
  t.bay = spot.bay;
  t.bought = condition;
  s.trucks[id] = t;
  if (equipped) {
    Object.assign(s.kit, newKit([t]));
    Object.assign(s.items, truckItems([t]));
    stowSpares(s, [t]);
  }
  return id;
}

// ---- the shelves ----

/** The recovery kit's pieces and the shed's supplies the shelves hold (never running out). */
export const SHELF_KIT: readonly KitKind[] = ['plank', 'shovel', 'strap', 'rope', 'puller', 'bag', 'ramp'];
export const SHELF_SUPPLIES: readonly ItemKind[] = ['jerry', 'water', 'engineOil', 'booster', 'batteries', 'spray', 'patchKit', 'kitStarter', 'kitCarb', 'kitDistributor', 'kitRadiator', 'kitEngine', 'link', 'jack', 'drainPan', 'oilFilter', 'jetsuit'];

/** A piece of the kit off the shelves, into a hand (paid for). Returns its id. */
export function kitFromShelf(s: WorldState, kind: KitKind, player: EntityId, hand: number): string | null {
  if (!SHELF_KIT.includes(kind)) return null;
  const h = hand ? 1 : 0;
  // (Not into a hand that holds a piece already.)
  for (const o of Object.values(s.kit)) if (o.place === 'held' && o.holder === player && o.hand === h) return null;
  if (!pay(s, `From the shelves: a ${KIT_NAMES[kind]}`, S.kit[kind] ?? 0)) return null;
  let n = 1;
  while (s.kit[`${kind}-${n}@shelf`]) n++;
  const id = `${kind}-${n}@shelf`;
  s.kit[id] = { id, kind, place: 'held', on: '', holder: player, hand: h, at: [0, 0], yaw: 0, health: 1, sink: 0, load: 0, full: false, last: -9, anchor: null, ends: [null, null] };
  return id;
}

/** A piece of the kit put back on the shelves (any: one off a truck too), paid back. */
export function kitToShelf(s: WorldState, id: string, player: EntityId): boolean {
  const k = s.kit[id];
  if (!k || k.place !== 'held' || k.holder !== player) return false;
  delete s.kit[id];
  refund(s, `Back on the shelves: a ${KIT_NAMES[k.kind]}`, S.kit[k.kind] ?? 0);
  return true;
}

/** One of the shed's supplies off the shelves, into a hand (paid for). Returns its id. */
export function supplyFromShelf(s: WorldState, kind: ItemKind, player: EntityId, hand: number): string | null {
  if (!SHELF_SUPPLIES.includes(kind)) return null;
  const h = hand ? 1 : 0;
  if (Object.values(s.items).some((o) => o.place === 'held' && o.holder === player && o.hand === h)) return null;
  if (!pay(s, `From the shelves: ${SUPPLY_NAMES[kind]}`, S.kit[kind] ?? 0)) return null;
  let n = 1;
  while (s.items[`${kind}#${n}`]) n++;
  const id = `${kind}#${n}`;
  const full = fullOf(kind);
  s.items[id] = { id, kind, place: 'held', holder: player, hand: h, amount: full, on: null, shelf: true };
  return id;
}

/** A supply put back on the shelves (one from them, or one a truck carried), paid back by what is left in it. */
export function supplyToShelf(s: WorldState, id: string, player: EntityId): boolean {
  const it = s.items[id];
  if (!it || it.place !== 'held' || it.holder !== player || !(it.shelf || it.stow)) return false;
  delete s.items[id];
  const full = fullOf(it.kind);
  // (A can is paid back for what is in it.)
  const share = full > 0 ? it.amount / full : 1;
  refund(s, `Back on the shelves: ${SUPPLY_NAMES[it.kind]}`, Math.round((S.kit[it.kind] ?? 0) * share));
  return true;
}

/** A supply in a hand put on a truck's load floor: she carries it from now on (it goes back on her when let go). */
export function stowSupply(s: WorldState, id: string, player: EntityId, truck: EntityId, slot?: number): boolean {
  const it = s.items[id];
  const t = s.trucks[truck];
  if (!it || !t || it.place !== 'held' || it.holder !== player || !stowable(it)) return false;
  // (Into a place of hers that nothing else of hers is in; none named, the next free one.)
  const at = slot !== undefined && slot >= 0 && Number.isInteger(slot) && !Object.values(s.items).some((o) => o !== it && o.place === 'stowed' && o.stow === truck && o.slot === slot) ? slot : undefined;
  Object.assign(it, { place: 'stowed', holder: null, stow: truck, shelf: undefined, on: null });
  delete it.shelf;
  if (at === undefined) delete it.slot;
  else it.slot = at;
  return true;
}

// ---- parts ----

/** A part ordered: it arrives lying on the first pallet clear of others by the barn's back wall (or by the bench where there is no barn). Returns its id. */
export function orderPart(s: WorldState, kind: string, place: string, grade: boolean | PartGrade): string | null {
  const g = gradeOf(grade);
  if (!inStock(kind, place)) return null;
  // (New and reconditioned come from the makers, who may have none today; Mr. Hughes always has one.)
  if (g !== 'used' && outOfStock(s, kind, place)) return null;
  const own = newFitted(kind, place, 0);
  const label = (own ? partOf(own.part)?.name : undefined) ?? placeOf(kind, place)?.label ?? place;
  const offer = g === 'used' ? usedOffer(s, kind, place) : null;
  if (!pay(s, `Ordered: ${g === 'used' ? 'a used' : g === 'recon' ? 'a reconditioned' : 'a new'} ${label.toLowerCase()}`, partPrice(kind, place, g))) return null;
  if (offer && s.stock) s.stock.sold[`${kind}|${place}`] = (s.stock.sold[`${kind}|${place}`] ?? 0) + 1;
  let n = 1;
  while (s.parts[`${place}@shop#${n}`]) n++;
  const id = `${place}@shop#${n}`;
  const b = REGION.barn;
  let at: { x: number; z: number; yaw: number } = { x: REGION.bench.x + 2, z: REGION.bench.z + 2, yaw: REGION.bench.yaw };
  if (b) {
    // (The pallet with the fewest parts on it.)
    const count = (p: { x: number; z: number }): number => Object.values(s.parts).filter((o) => o.where === 'lying' && len2(o.at[0] - p.x, o.at[1] - p.z) < 0.9).length;
    let best = Infinity;
    // (One too heavy for hands, an engine, out in front where a crane can reach it: run 2, P7.)
    const heavy = (partOf(newFitted(kind, place, 0)?.part ?? '')?.mass ?? placeOf(kind, place)?.mass ?? 0) > CONFIG.parts.handMost;
    for (let k = 0; k < 4; k++) {
      const p = heavy ? heavyAt(b, k) : palletAt(b, k);
      const c = count(p);
      if (c < best) [best, at] = [c, p];
    }
  }
  const age = offer ? offer.age : g === 'recon' ? S.part.reconAge : 0;
  const fit = offer ? offer.fit : newFitted(kind, place, age);
  s.parts[id] = { id, kind, place, from: 'shop', where: 'lying', holder: null, hand: 1, at: [at.x, at.z], yaw: at.yaw, on: null, look: { age, livery: 0 }, ...(fit ? { fit } : {}), ...(offer ? { note: offer.note } : {}) };
  return id;
}

/**
 * The catalogue's parts the board sells (sim/catalogue.ts): each that some kind can take off and
 * put on (a slot that is a place of her parts register), with that slot and the kinds it is
 * her own part for. Ordered for one of them (`orderPart(kinds[0], slot, ...)`), it fits them all.
 */
export function catalogueStock(): { part: CataloguePart; slot: string; kinds: string[] }[] {
  const out: { part: CataloguePart; slot: string; kinds: string[] }[] = [];
  for (const part of CATALOGUE) {
    // (Each part once, by the first slot of a kind's it is her own part in: a wheel is a wheel, whichever corner.)
    for (const slot of new Set(Object.keys(SPECS).flatMap((k) => slotsOf(k).map((sl) => sl.id)))) {
      const kinds = Object.keys(SPECS).filter((k) => inStock(k, slot) && ownPart(k, slot) === part.id);
      if (!kinds.length) continue;
      out.push({ part, slot, kinds });
      break;
    }
  }
  return out;
}

export const KIT_NAMES: Record<KitKind, string> = { plank: 'plank', shovel: 'shovel', strap: 'tree strap and block', rope: 'kinetic rope', lash: 'wheel strap', puller: 'hand winch', bag: 'lifting bag', ramp: 'drive-up ramp' };
export const SUPPLY_NAMES: Record<string, string> = { link: 'a pair of spare track links', jerry: 'a jerry can of fuel', water: 'a can of water', engineOil: 'a can of engine oil', drainPan: 'a drain pan', oilFilter: 'an oil filter', booster: 'a booster pack', batteries: 'a charged pair of batteries', spray: 'a can of starting spray', primer: 'a can of primer', paint: 'a can of paint', patchKit: 'a tin of body filler and patches', kitStarter: 'a starter rebuild kit', kitCarb: 'a carburettor rebuild kit', kitDistributor: 'a distributor kit (points and a cap)', kitRadiator: 'a radiator core', kitEngine: 'an engine rebuild kit', brush: 'a wire brush', hammer: 'a hammer and dolly', jack: 'a jack', jetsuit: 'a jet suit (its tank full)' };

/**
 * After the intents each tick: anything off the shelves that was let go where it has no home
 * (not on a truck) goes back on them, paid back: a supply sent "home" (the bench is not its
 * home), a piece of the kit stowed on no truck (its player left the game holding it).
 */
export function sweepShelves(s: WorldState): void {
  for (const it of Object.values(s.items)) {
    if (!it.shelf || it.place !== 'home') continue;
    it.place = 'held';
    supplyToShelf(s, it.id, (it.holder = '#shelf'));
  }
  for (const k of Object.values(s.kit)) {
    if (k.place !== 'stowed' || s.trucks[k.on]) continue;
    k.place = 'held';
    kitToShelf(s, k.id, (k.holder = '#shelf'));
  }
}

// ---- sending a truck away ----

/** A player's own truck the board may send away now, and why not if it may not (null: it may). */
export function cannotSell(s: WorldState, id: EntityId): string | null {
  const why = heldFast(s, id);
  if (why) return why;
  const t = s.trucks[id];
  if (!standingPlaces().some((p) => len2(t.pos[0] - p.x, t.pos[2] - p.z) < S.sell.near)) return 'bring her back to the barn first';
  return null;
}

/** Why she cannot be taken away now (sold, or sent back to the yard), or null: someone in her, moving, on a deck, or something made fast to her. */
function heldFast(s: WorldState, id: EntityId): string | null {
  const t = s.trucks[id];
  if (!t || !/^truck-\d+$/.test(id)) return 'not one of yours';
  if (t.driver || t.passenger) return 'someone is aboard';
  if (len3(t.vel[0], t.vel[1], t.vel[2]) > 0.5) return 'she is moving';
  if (t.carried || Object.values(s.trucks).some((o) => o.carried?.by === id)) return 'she is on a deck, or carrying a truck';
  const fast = (ref: string | null | undefined) => !!ref && ref.split('/')[0] === id;
  if (t.winch.hook === 'held' || t.winch.hook === 'anchored') return 'her winch is out';
  if (Object.values(s.trucks).some((o) => o !== t && fast(o.winch.anchor))) return 'a winch is on her';
  if (Object.values(s.kit).some((k) => k.ends.some(fast))) return 'a rope is on her';
  return null;
}

/**
 * SENDING A CALLED TRUCK BACK (owner, 23 Nov 2026: "sometimes I spawn in the wrong truck ... there
 * also should be a button to despawn trucks"): one the yard sent out (`TruckState.called`) taken
 * away again from the menu, wherever she stands, as a sale takes one (her kit and supplies on her
 * go with her, parts on her deck are laid beside her). The call's fee comes back if she goes within
 * `CONFIG.call.refund` s of being sent. Why not now, or null.
 */
export function cannotSendBack(s: WorldState, id: EntityId): string | null {
  const t = s.trucks[id];
  if (!t?.called) return 'not one the yard sent';
  return heldFast(s, id);
}

export function sendBack(s: WorldState, id: EntityId): boolean {
  if (cannotSendBack(s, id)) return false;
  const t = s.trucks[id];
  const name = SPECS[t.spec]?.name ?? t.spec;
  const quick = t.calledAt != null && s.time - t.calledAt <= CONFIG.call.refund;
  takeAway(s, id);
  if (quick) refund(s, `Sent back: the ${name}`, CONFIG.call.cost);
  return true;
}

/** What she fetches: `sell.back` of her price as she was bought, and her kit and supplies still on her at the shelves' prices. */
export function sellValue(s: WorldState, id: EntityId): number {
  const t = s.trucks[id];
  if (!t) return 0;
  let sum = Math.round(truckPrice(t.spec, t.bought ?? 'rough', false) * S.sell.back);
  for (const k of Object.values(s.kit)) if (k.on === id && k.place === 'stowed') sum += S.kit[k.kind] ?? 0;
  for (const it of Object.values(s.items)) if (it.stow === id && it.place === 'stowed') sum += S.kit[it.kind] ?? 0;
  return sum;
}

/**
 * Send one of your trucks away (sold back): she goes, with the kit and supplies on her, paid
 * for; anything else of hers is let go where she stood (a part on her deck lies on the floor; a
 * thing of hers in a hand stays in that hand, no longer hers). True if she went.
 */
export function sellTruck(s: WorldState, id: EntityId): boolean {
  if (cannotSell(s, id)) return false;
  const t = s.trucks[id];
  const value = sellValue(s, id);
  const name = SPECS[t.spec]?.name ?? t.spec;
  takeAway(s, id);
  refund(s, `Sold: the ${name}`, value);
  return true;
}

/** She goes from the estate: her kit and supplies stowed on her with her, the rest let go of her, parts on her deck laid beside where she stood. */
function takeAway(s: WorldState, id: EntityId): void {
  const t = s.trucks[id];
  for (const [kid, k] of Object.entries(s.kit)) {
    if (k.on !== id) continue;
    if (k.place === 'stowed') delete s.kit[kid];
  }
  for (const [iid, it] of Object.entries(s.items)) {
    if (it.stow === id && it.place === 'stowed') delete s.items[iid];
    else if (it.stow === id) delete it.stow;
    if (it.on === id) Object.assign(it, { place: 'home', on: null, holder: null });
  }
  // (Parts on her deck: laid in a row on the floor beside where she stood.)
  let n = 0;
  for (const p of Object.values(s.parts ?? {})) {
    if (p.where !== 'carried' || p.on !== id) continue;
    Object.assign(p, { where: 'lying', on: null, at: [t.pos[0] + 2.2 + (n % 3) * 0.9, t.pos[2] + Math.floor(n / 3) * 0.9] });
    n++;
  }
  delete s.trucks[id];
}
