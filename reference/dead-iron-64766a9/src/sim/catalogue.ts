import { CONFIG } from '../config';
import { engineMake, SPECS, specOf } from './specs';
import type { FittedPart, TruckState } from './world';

/**
 * THE PARTS CATALOGUE AND EVERY VEHICLE'S SLOTS (run 2, PLAN.md piece P1). The numbers and
 * the list are `CONFIG.catalogue` (one table, to be read in one sitting) and each kind's
 * `slots`; this file says what fits what, and which part is in each of a truck's slots.
 *
 *   - A PART is `<family>:<variant>`, the variant its tags joined by '-' (`engine:diesel-heavy`).
 *   - A SLOT names a family and the tags it needs (`'starter heavy'`). A part fits a slot of its
 *     own family when its tags include every tag the slot names. Nothing else: a starter off
 *     a Drover goes on a Ranger because both are heavy, whatever her drawing.
 *   - What is in a truck's slots is `TruckState.fit`, but only where it is not simply her own
 *     part as she came (`partIn`): her kind's part, as worn as she is, sound. So a truck with
 *     nothing changed sends nothing more to the other players.
 *   - A slot that is a place of the parts register (sim/parts.ts: the starter, so far) can be
 *     emptied (`gone`) and filled again with any part that fits it.
 */
export interface CataloguePart {
  /** `<family>:<variant>`. */
  id: string;
  family: string;
  tags: string[];
  /** In plain words, with its class: "Starter motor (heavy)". */
  name: string;
  mass: number;
  price: number;
  /** The faults the model gives this part (by name). */
  faults: readonly string[];
}

export interface Slot {
  /** Her slot's name (`starter`, `axleRear`; a wheel's: `wheel0`...). */
  id: string;
  family: string;
  tags: string[];
}

type Family = { name: string; faults: readonly string[]; variants: Record<string, { mass: number; price: number }> };
const FAMILIES = CONFIG.catalogue as unknown as Record<string, Family>;

/** Every part in the catalogue. */
export const CATALOGUE: readonly CataloguePart[] = Object.entries(FAMILIES).flatMap(([family, f]) =>
  Object.entries(f.variants).map(([variant, v]) => {
    const tags = variant.split('-');
    return { id: `${family}:${variant}`, family, tags, name: `${f.name} (${tags.join(', ')})`, mass: v.mass, price: v.price, faults: f.faults };
  }),
);
const BY_ID = new Map(CATALOGUE.map((p) => [p.id, p]));

/** A part of the catalogue by its id. */
export function partOf(id: string): CataloguePart | undefined {
  return BY_ID.get(id);
}

/** A family's name in plain words ("Starter motor"). */
export function familyName(family: string): string {
  return FAMILIES[family]?.name ?? family;
}

/** A slot's words ('starter heavy') as a slot. */
function parse(id: string, words: string): Slot {
  const [family, ...tags] = words.split(/\s+/).filter(Boolean);
  return { id, family, tags };
}

/** How many wheels a kind stands on (two to an axle). */
function wheelsOf(kind: string): number {
  return SPECS[kind]?.axles.rear2 ? 6 : 4;
}

/** A kind by its id, or a truck (whose slots follow the engine in her: sim/specs.ts `engineMake`). */
export type Kindish = string | { spec: string; fit?: Record<string, FittedPart> };
const kindOf = (x: Kindish): string => (typeof x === 'string' ? x : x.spec);
/** Her slots' cache key: her kind, and the engine design in her when it is not her own. */
function slotKey(x: Kindish): string {
  if (typeof x === 'string') return x;
  const make = engineMake(x);
  return make === x.spec ? x.spec : `${x.spec}|${make}`;
}

const SLOTS = new Map<string, Slot[]>();
/** A kind's slots (a truck's: with the engine in her), a wheel's one for each wheel (front left, front right, then back along her). */
export function slotsOf(x: Kindish): readonly Slot[] {
  const key = slotKey(x);
  let out = SLOTS.get(key);
  if (!out) {
    const kind = kindOf(x);
    const spec = typeof x === 'string' ? SPECS[x] : specOf(x);
    out = [];
    for (const [id, words] of Object.entries(spec?.slots ?? {})) {
      if (!words) continue;
      if (id === 'wheel') for (let i = 0; i < wheelsOf(kind); i++) out.push(parse(`wheel${i}`, words));
      else out.push(parse(id, words));
    }
    SLOTS.set(key, out);
  }
  return out;
}

/** One of a kind's (or a truck's) slots. */
export function slotOf(x: Kindish, id: string): Slot | undefined {
  return slotsOf(x).find((s) => s.id === id);
}

/** Whether a part goes in a slot: its family, and every tag the slot asks for. */
export function fits(partId: string, slot: Slot): boolean {
  const p = partOf(partId);
  return !!p && p.family === slot.family && slot.tags.every((t) => p.tags.includes(t));
}

/** The part a kind (or a truck, with the engine in her) comes with in a slot: the catalogue's first that fits it. */
export function ownPart(x: Kindish, slot: string): string | undefined {
  const s = slotOf(x, slot);
  return s ? CATALOGUE.find((p) => fits(p.id, s))?.id : undefined;
}

/** How worn her own parts are: as old as she is (a wreck's age; one that is nobody's wreck, `decay.own`; bought restored, new). */
export function ownWear(t: TruckState): number {
  return t.decay?.age ?? (t.bought === 'restored' ? 0 : CONFIG.decay.own);
}

/** What is in a slot of hers now (null: nothing: the slot is empty). */
export function partIn(t: TruckState, slot: string): FittedPart | null {
  if (t.gone?.includes(slot)) return null;
  const f = t.fit?.[slot];
  if (f) return f;
  const own = ownPart(t, slot);
  return own ? { part: own, wear: ownWear(t), faults: {} } : null;
}

/** A fault of the part in a slot of hers (0: none, or no part there). */
export function faultIn(t: TruckState, slot: string, fault: string): number {
  // (Her own parts, not listed in `fit`, have nothing wrong with them: asked many times a step, so not made up to be read.)
  if (t.gone?.includes(slot)) return 0;
  return t.fit?.[slot]?.faults[fault] ?? 0;
}

/** A fault given to the part in a slot of hers (it is then hers to keep as a record of its own). */
export function setFault(t: TruckState, slot: string, fault: string, amount: number): void {
  const f = partIn(t, slot);
  if (!f) return;
  (t.fit ??= {})[slot] = { ...f, faults: { ...f.faults, [fault]: amount } };
}
