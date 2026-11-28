import type { TruckState, WorldState } from './world';
import { unseen } from './rumours';

/**
 * WHAT THE MAP TABLE SHOWS OF THE RUMOURS (docs/REAL_PLACES_PLAN.md R2 and R3).
 *
 * The rumours are the radio's (stage R2, sim/rumours.ts, built beside this): each is where a wreck
 * may be, a ring round a guessed middle or a wedge from a landmark, and whether she has been found.
 * The table only reads them. This is their shape as agreed between the two pieces of work, read
 * from the world as it is; until the radio's own piece lands there are simply none.
 */
export interface TableRumour {
  id: string;
  truck: string;
  text: string;
  heard: number;
  /** The middle of where she may be (world m) and how far out from it (m). */
  x: number;
  z: number;
  r: number;
  /** Or a wedge: from a landmark (world x, z), bearings from north clockwise (deg: least, most), distances (m: least, most). */
  sector?: { from: [number, number]; bearing: [number, number]; dist: [number, number] };
  found?: boolean;
  what: 'project' | 'donor';
}

/** The rumours heard so far, in the order heard. */
export function tableRumours(s: WorldState): TableRumour[] {
  const r = (s as { rumours?: Record<string, TableRumour> }).rumours;
  return r ? Object.values(r).sort((a, b) => a.heard - b.heard) : [];
}

/** A wreck nobody has found yet is never shown on the table as a truck (only her rumour is). */
export function hiddenOnTable(s: WorldState, t: TruckState): boolean {
  // (A wreck the radio placed, rumoured or not, until found: sim/rumours.ts `unseen`; or any truck a rumour is about, until found.)
  return unseen(s, t) || tableRumours(s).some((r) => r.truck === t.id && !r.found);
}

/** What changes the table's drawing of them: kept short, compared each frame. */
export function rumourKey(s: WorldState): string {
  return tableRumours(s)
    .map((r) => `${r.id}${r.found ? '+' : ''}`)
    .join(',');
}
