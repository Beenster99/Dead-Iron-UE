import { CONFIG } from '../config';

/**
 * WHICH VEHICLE? (docs/WRECKS_AND_VEHICLES_PLAN.md, step V1.)
 *
 * A vehicle's description: everything that makes one kind of truck what she is (her mass and
 * balance, axles and wheels, springs, engine, gearbox, winch, where her seats, tow points and
 * working parts are). There was one truck and her numbers were read straight from
 * `CONFIG.truck` wherever they were wanted. Now each truck's state names her kind
 * (`TruckState.spec`) and everything asks for that kind's description: `specOf(truck)`.
 *
 * A new kind of vehicle is another description of the same shape, listed here. The
 * simulation needs nothing more; the view needs her drawn (app/App.ts, the views by kind).
 *
 * One thing in a description is not the vehicle's own: `mud` is the ground's (how soft
 * ground drags and sinks; a biome changes it). It is read from `CONFIG.truck.mud` whatever
 * the vehicle (sim/vehicle.ts).
 */
export type VehicleSpec = Omit<Widen<typeof CONFIG.truck>, 'soft'> & { soft: SoftSettings | null };
/** A soft body's whole settings (CONFIG.softBody with her own laid over: sim/softBody.ts). */
export type SoftSettings = Widen<typeof CONFIG.softBody>;

/** The same shape with its particular numbers and words forgotten (so that another vehicle's fit it). */
type Widen<T> = T extends number ? number : T extends string ? string : T extends boolean ? boolean : T extends readonly unknown[] ? (number extends T['length'] ? Widen<T[number]>[] : { -readonly [K in keyof T]: Widen<T[K]> }) : T extends object ? { -readonly [K in keyof T]: Widen<T[K]> } : T;

/** Every kind of vehicle, by its id. */
export const SPECS: Record<string, VehicleSpec> = { [CONFIG.truck.id]: CONFIG.truck as unknown as VehicleSpec };

/** A copy of `base` with `over` laid on it: a plain value or a list replaces, a group of settings is gone into. */
function laid<T>(base: T, over: unknown): T {
  const out = structuredClone(base) as Record<string, unknown>;
  for (const [k, v] of Object.entries(over as Record<string, unknown>)) {
    const into = out[k];
    out[k] = v && typeof v === 'object' && !Array.isArray(v) && into && typeof into === 'object' && !Array.isArray(into) ? laid(into, v) : structuredClone(v);
  }
  return out as T;
}
// The other kinds: each what differs from the Ranger (CONFIG.vehicles).
for (const over of Object.values(CONFIG.vehicles)) SPECS[over.id] = laid(SPECS[CONFIG.truck.id], over);
// (Her soft body, where she has one: the shared settings, her own laid over them. Change set 177.)
for (const spec of Object.values(SPECS)) if (spec.soft) spec.soft = laid(CONFIG.softBody as unknown as SoftSettings, spec.soft);

/** The kind a truck is when nothing says otherwise. */
export const DEFAULT_SPEC: string = CONFIG.truck.id;

/**
 * ENGINE SWAPS (the prep, change set 188). An engine is a DESIGN: her kind's own, another kind's,
 * or one of `CONFIG.engines` (a design no kind comes with: the petrol four). What runs is the
 * design in her engine slot, so an engine carries its numbers with it, unlike every other part
 * (sim/catalogue.ts: a part brings its condition only). `FittedPart.make` names the design; a
 * part without one is the `CONFIG.engines` design whose `part` it is, else her own kind's.
 *
 * Her description follows it: `specOf(t)` is her kind's with that design's `engine`, and the
 * slots that go with an engine (`ENGINE_SLOTS`: its fuel system and ignition) as that design has
 * them. Everything that asks `specOf(t)` (the engine model, petrol or diesel, her starter, the
 * hints, the tools) then reads the engine in her. What does not follow yet: her drawing (she
 * looks as her kind's engine) and the parts register (a petrol engine's plugs and distributor
 * are slots of hers to the model, but no places to take off): the rest of a swap, PLAN.md.
 */
export interface EngineDesign {
  name: string;
  /** The catalogue part it is (`engine:diesel-light`...). */
  part: string;
  engine: VehicleSpec['engine'];
  /** Her slots that go with this engine (`ENGINE_SLOTS`); null: she has none of that with it. */
  slots: Partial<Record<string, string | null>>;
}
/** The slots that go with an engine rather than with her: the engine itself, its fuel system and its ignition. */
export const ENGINE_SLOTS = ['engine', 'injection', 'fuelPump', 'fuelFilter', 'carburettor', 'plugs', 'distributor', 'coil'] as const;
/** The engine designs that are no kind's own (`CONFIG.engines`), each laid over the base engine's settings. */
export const ENGINES: Record<string, EngineDesign> = Object.fromEntries(
  Object.entries(CONFIG.engines).map(([id, d]) => [id, { name: d.name, part: d.part, engine: laid(SPECS[CONFIG.truck.id].engine, d.engine), slots: d.slots }]),
);
const DESIGN_BY_PART = new Map(Object.entries(ENGINES).map(([id, d]) => [d.part, id]));

/** A design by its name: a kind's own engine, or one of `CONFIG.engines`. */
export function engineDesign(make: string): EngineDesign | undefined {
  const own = SPECS[make];
  if (own) return { name: own.name, part: '', engine: own.engine, slots: Object.fromEntries(ENGINE_SLOTS.map((k) => [k, (own.slots as Record<string, string | null>)[k] ?? null])) };
  return ENGINES[make];
}

/** Anything that names a kind and may have an engine of another design fitted (a truck's state; a pose has none). */
type Kindish = { spec: string; fit?: Record<string, { part: string; make?: string } | undefined> };

/** Which engine design is in her: her engine part's `make`, else the design its part is, else her kind's. */
export function engineMake(t: Kindish): string {
  const f = t.fit?.engine;
  if (!f) return t.spec;
  return f.make ?? DESIGN_BY_PART.get(f.part) ?? t.spec;
}

const SWAPPED = new Map<string, VehicleSpec>();
/** Her kind's description with another design's engine and its slots (made once for each pairing). */
function swapped(kind: string, make: string): VehicleSpec {
  const key = `${kind}|${make}`;
  let out = SWAPPED.get(key);
  if (!out) {
    const base = SPECS[kind];
    const d = engineDesign(make);
    out = d ? { ...base, engine: d.engine, slots: { ...base.slots, ...d.slots } as VehicleSpec['slots'] } : base;
    SWAPPED.set(key, out);
  }
  return out;
}

/** A truck's description (anything that says which kind it is: a truck's state, or a pose that carries it), with the engine that is in her. */
export function specOf(t: Kindish): VehicleSpec {
  const s = SPECS[t.spec];
  if (!s) throw new Error(`No such vehicle: ${t.spec}`);
  if (!t.fit?.engine) return s;
  const make = engineMake(t);
  return make === t.spec ? s : swapped(t.spec, make);
}

/** The kinds that are vehicles in their own right: all but trailers, which have no engine, slots or seat (run 4, H3). */
export const POWERED: readonly string[] = Object.keys(SPECS).filter((k) => !SPECS[k].trailer);
