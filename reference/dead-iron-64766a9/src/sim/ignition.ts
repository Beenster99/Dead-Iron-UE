import { clamp } from '../core/math';
import { faultIn, partIn } from './catalogue';
import { specOf, type VehicleSpec } from './specs';
import type { TruckState } from './world';

/**
 * THE PETROL ENGINE'S IGNITION (run 2, PLAN.md piece P4; CONFIG engine.ignition). A diesel
 * lights her fuel by compression alone; a petrol engine needs a spark at the right plug at the
 * right moment:
 *
 *   batteries --(ignition: the master switch)--> COIL --> DISTRIBUTOR (points, rotor, cap) --> lead --> PLUG
 *
 * Every link is a part in her slots (sim/catalogue.ts) and can carry a fault: a dead coil, dirty
 * points, a cracked cap, fouled plugs. Nothing here knows which fault she was dealt: the spark at
 * each lead and whether each cylinder fires are worked out from the parts as they are, and the
 * engine (sim/engine.ts) and the spark tester (sim/items.ts) read them.
 */

/** Whether a kind's engine is a petrol one (lit by a spark), not a diesel. */
export function isPetrol(T: VehicleSpec): boolean {
  return T.engine.fuel === 'petrol';
}

/** A fixed 0..1 for a plug of hers (fouling takes some plugs before others): by her id and the cylinder. */
function plugShare(t: TruckState, cyl: number): number {
  let h = 2166136261;
  for (const ch of `${t.id}:plug:${cyl}`) h = Math.imul(h ^ ch.charCodeAt(0), 16777619);
  return ((h >>> 0) % 1000) / 1000;
}

/** A repeatable 0..1 for the nth firing (the cap tracks in spells: sim/engine.ts uses the same kind of number). */
function chance(n: number): number {
  const x = Math.sin(n * 91.3458 + 47.853) * 43758.5453;
  return x - Math.floor(x);
}

/**
 * How strong a spark reaches a plug lead, 0..1, with `volts` at the batteries (the starter's
 * sag while it cranks): none with the ignition off, no coil or distributor, or a dead coil;
 * weaker with sagging volts and with dirty points. (The cap's tracking takes whole sparks: see
 * `sparkThisTime`.) The same for every lead: what differs between cylinders is the plug.
 */
export function sparkAtLead(t: TruckState, volts: number): number {
  const T = specOf(t);
  if (!isPetrol(T) || !t.master) return 0;
  if (!partIn(t, 'coil') || !partIn(t, 'distributor')) return 0;
  if (faultIn(t, 'coil', 'dead') > 0.5) return 0;
  const S = T.engine.ignition.spark;
  const v = clamp((volts - S.noVolts) / (S.lowVolts - S.noVolts), 0, 1);
  return v * clamp(1 - faultIn(t, 'distributor', 'points'), 0, 1);
}

/** Whether the nth spark gets to its lead, or tracks to earth through a cracked cap. */
export function sparkThisTime(t: TruckState, n: number): boolean {
  return chance(n) >= faultIn(t, 'distributor', 'cap');
}

/** Whether a cylinder's plug fires when its spark arrives (fouled plugs don't; no plugs, nothing). */
export function plugFires(t: TruckState, cyl: number): boolean {
  if (!partIn(t, 'plugs')) return false;
  return plugShare(t, cyl) >= faultIn(t, 'plugs', 'fouled');
}

/** Whether cylinder `cyl` fires on the nth firing, at these volts. */
export function cylinderSparks(t: TruckState, cyl: number, n: number, volts: number): boolean {
  const T = specOf(t);
  return sparkAtLead(t, volts) >= T.engine.ignition.spark.fires && sparkThisTime(t, n) && plugFires(t, cyl);
}

/** The share of her firings that could fire now (0: none: she cannot catch at all). */
export function sparkShare(t: TruckState, volts: number): number {
  const T = specOf(t);
  if (sparkAtLead(t, volts) < T.engine.ignition.spark.fires) return 0;
  let plugs = 0;
  for (let c = 0; c < T.engine.cylinders; c++) if (plugFires(t, c)) plugs++;
  return (plugs / T.engine.cylinders) * clamp(1 - faultIn(t, 'distributor', 'cap'), 0, 1);
}

/** Cold, with the choke in: a petrol engine's mixture is too thin to catch. */
export function chokeWanted(t: TruckState): boolean {
  const T = specOf(t);
  return isPetrol(T) && t.engine.warm < T.engine.ignition.choke.coldBelow && !t.stop;
}

/** Warm, with the choke still out: too rich. */
export function tooRich(t: TruckState): boolean {
  const T = specOf(t);
  return isPetrol(T) && t.engine.warm >= T.engine.ignition.choke.coldBelow && t.stop;
}
