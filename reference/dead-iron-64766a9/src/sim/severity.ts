import { CONFIG } from '../config';
import { ownPart, partOf, slotsOf } from './catalogue';
import { FAULTS, faultApplies, type FaultDef } from './faults';
import type { EntityId } from '../core/ids';
import type { TruckState, WorldState } from './world';
import { len2 } from '../core/math';

/**
 * HOW BAD A WRECK IS (run 2, PLAN.md piece P6; CONFIG.severity, tests/severity.test.ts).
 *
 * Every fault says what putting it right takes (`FaultDef.needs`, sim/faults.ts), and a truck is
 * the worst of what is wrong with her now, one of four classes of job:
 *   1  quick fixes: mended with what a truck carries (tools, supplies);
 *   2  carried parts: a part carried out to her (a starter, a radiator, a wheel, plugs...);
 *   3  a crane job: a major part lifted in (her engine);
 *   4  low loader or tow: not mended out there (a stripped gearbox).
 * A part missing from one of her slots counts too: a major one (her engine, gearbox, an axle) as
 * a crane job, any other as a carried part.
 *
 * Nothing in the game says a truck's class. It is what a scout works out from the same checks as
 * any other diagnosis, and reports (the yard radio or the board: intent `report`); the board then
 * says what that class needs brought out. A made estate's trucks in trouble are dealt three
 * different classes from its seed (`estateClasses`, `dealClass`; `CONFIG.severity.estate` empty:
 * none dealt, as the recovery jobs' tests want them).
 */
export type JobClass = 1 | 2 | 3 | 4;

/** Whether her own part in a slot is one only a crane lifts (over `CONFIG.parts.handMost`: an engine, a heavy gearbox; an axle, which never comes off). */
function major(kind: string, slot: string, family: string): boolean {
  if (family === 'axle') return true;
  return (partOf(ownPart(kind, slot) ?? '')?.mass ?? 0) > CONFIG.parts.handMost;
}

/** The class of job she is now (0: nothing wrong that the classes count). */
export function severityOf(t: TruckState): number {
  let worst = 0;
  for (const f of FAULTS) if (f.needs > worst && faultApplies(f, t.spec) && f.present(t) > 0) worst = f.needs;
  for (const sl of slotsOf(t)) if (t.gone?.includes(sl.id)) worst = Math.max(worst, major(t.spec, sl.id, sl.family) ? 3 : 2);
  return worst;
}

/** A class's name and what the board says to bring for it. */
export function classOf(cls: number): { name: string; bring: string } | null {
  return CONFIG.severity.classes[cls - 1] ?? null;
}

/** A small random stream from a number (the same number, the same stream). */
function stream(seed: number): () => number {
  let s = (Math.abs(Math.floor(seed)) % 2147483646) + 1;
  return () => ((s = (s * 16807) % 2147483647) - 1) / 2147483646;
}

/**
 * The classes an estate's trucks in trouble are dealt, in the order given (`n` of them): all
 * different while there are classes enough, shuffled by `seed` (the estate's: from where they lie).
 */
export function estateClasses(seed: number, n: number): (JobClass | 0)[] {
  const r = stream(seed);
  r();
  const pool = [...CONFIG.severity.estate] as JobClass[];
  if (!pool.length) return Array.from({ length: n }, () => 0);
  for (let i = pool.length - 1; i > 0; i--) {
    const j = Math.floor(r() * (i + 1));
    [pool[i], pool[j]] = [pool[j], pool[i]];
  }
  return Array.from({ length: n }, (_, i) => pool[i % pool.length]);
}

/**
 * Makes her a job of class `cls` (0: as she is), from `seed`: if what she has is less, one fault of exactly that
 * class (one her kind can have) is dealt on top; then where she lies and what she is are
 * remembered (`TruckState.found`). (A class-1 truck with nothing wrong is dealt a quick fault, so
 * every one of them has something to find.)
 */
export function dealClass(t: TruckState, cls: JobClass | 0, seed: number): void {
  const r = stream(seed);
  r();
  if (cls && severityOf(t) < cls) {
    const pool: FaultDef[] = FAULTS.filter((f) => f.needs === cls && f.estate !== false && faultApplies(f, t.spec) && f.present(t) === 0);
    if (pool.length) pool[Math.floor(r() * pool.length) % pool.length].deal(t, r);
  }
  t.found = { x: t.pos[0], z: t.pos[2], cls: severityOf(t) };
}

/**
 * An estate's trucks in trouble (the one on the hill, then the jobs) made jobs of different
 * classes: the classes shuffled by where they all lie (so by the estate's seed), each one's fault
 * by where she lies.
 */
export function dealJobs(trucks: TruckState[]): void {
  const where = (t: TruckState): number => Math.round(t.pos[0] * 31 + t.pos[2] * 17);
  const classes = estateClasses(trucks.reduce((a, t) => a + where(t), 7), trucks.length);
  trucks.forEach((t, i) => dealClass(t, classes[i], where(t) * 13 + 5));
}

/** Whether a report on her may still be made or changed: she lies within `lockFrom` m of where she was found. */
export function reportOpen(t: TruckState): boolean {
  return !!t.found && len2(t.pos[0] - t.found.x, t.pos[2] - t.found.z) < CONFIG.severity.lockFrom;
}

/** A scout's report: truck `id` is a job of class `cls` (0 takes it back). Returns whether it was taken. */
export function report(s: WorldState, id: EntityId, cls: number): boolean {
  const t = s.trucks[id];
  if (!t?.found || !reportOpen(t) || !(cls >= 0 && cls <= 4)) return false;
  const reports = (s.reports ??= {});
  if (cls === 0) delete reports[id];
  else reports[id] = Math.round(cls);
  return true;
}
