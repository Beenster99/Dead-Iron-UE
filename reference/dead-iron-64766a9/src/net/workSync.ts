import { touchWork } from '../sim/restore';
import type { WorkMap, WorldState } from '../sim/world';

/**
 * RESTORATION WORK OVER THE WIRE (run 3, S4). A part's work is kept cell by cell
 * (sim/restore.ts): a truck half restored holds tens of thousands of cells, near a megabyte as
 * JSON, too much to send whole twenty times a second. So, as with the ground's ruts
 * (sim/dig.ts), the whole of it goes once, when a player joins, and each snapshot then carries
 * the world WITHOUT its work and only the cells changed since the last one.
 *
 * Where a cell changes the simulation always puts a new array in its place (restore.ts), so
 * the host knows what has changed by keeping the arrays it last sent and comparing by identity:
 * no copying, no deep comparison.
 *
 * A target is a place on a truck (`t:<truck>:<place>`) or a loose part (`p:<part>`). A change
 * is `[target, cell, value]`: the cell's new value, or 0 where it is gone (rusted back as found).
 * `drop` lists targets whose work is all gone (finished, or the part gone).
 */
export type WorkCell = WorkMap[string];
export interface WorkDelta {
  set: [string, string, WorkCell | 0][];
  drop: string[];
}

/** Every work map in a world, by target. */
export function workTargets(s: WorldState): Map<string, WorkMap> {
  const out = new Map<string, WorkMap>();
  for (const t of Object.values(s.trucks)) for (const [place, m] of Object.entries(t.work ?? {})) out.set(`t:${t.id}:${place}`, m);
  for (const o of Object.values(s.parts)) if (o.work) out.set(`p:${o.id}`, o.work);
  return out;
}

/** A cell as sent: its times to a tenth of a second, its progress to a hundredth (it is drawn by state alone). */
function wire(c: WorkCell): WorkCell {
  const out: WorkCell = [c[0], Math.round(c[1] * 10) / 10, Math.round(c[2] * 100) / 100];
  if (c[3] || c[4]) out[3] = Math.round((c[3] ?? 0) * 100) / 100;
  // (A painted cell's colour, change set 271.)
  if (c[4]) out[4] = c[4];
  return out;
}

/** The host's side: what has changed since the last call. */
export class WorkSender {
  /** What was last sent: each target's map, and the cell arrays it then held. */
  private sent = new Map<string, { map: WorkMap; cells: Map<string, WorkCell> }>();

  diff(s: WorldState): WorkDelta {
    const set: WorkDelta['set'] = [];
    const drop: string[] = [];
    const now = workTargets(s);
    for (const [target, map] of now) {
      let was = this.sent.get(target);
      if (!was || was.map !== map) {
        // (A map new to this target, or moved to it, a part come off or put on: sent whole, after a drop of what was there.)
        if (was) drop.push(target);
        was = { map, cells: new Map() };
        this.sent.set(target, was);
      }
      // (`for in`: no arrays made for the tens of thousands of cells looked at twenty times a second.)
      let n = 0;
      for (const key in map) {
        n++;
        const cell = map[key];
        if (was.cells.get(key) !== cell) {
          was.cells.set(key, cell);
          set.push([target, key, wire(cell)]);
        }
      }
      // (Every cell of the map is now among those sent: any more were taken out, rusted back as found.)
      if (was.cells.size > n)
        for (const key of was.cells.keys())
          if (!(key in map)) {
            was.cells.delete(key);
            set.push([target, key, 0]);
          }
    }
    for (const target of [...this.sent.keys()])
      if (!now.has(target)) {
        this.sent.delete(target);
        drop.push(target);
      }
    return { set, drop };
  }
}

/** The joining player's side: its own copy of every work map, kept in step and put back into each snapshot. */
export class WorkReceiver {
  private maps = new Map<string, WorkMap>();

  /** The whole of it, from the world sent on joining. */
  load(s: WorldState): void {
    this.maps = new Map();
    for (const [target, map] of workTargets(s)) this.maps.set(target, map);
  }

  apply(d: WorkDelta | undefined): void {
    if (!d) return;
    // (Drops first: a map moved to a target is dropped there and then sent whole.)
    for (const target of d.drop) this.maps.delete(target);
    const touched = new Map<WorkMap, string[]>();
    for (const [target, key, cell] of d.set) {
      let m = this.maps.get(target);
      if (!m) this.maps.set(target, (m = {}));
      if (cell === 0) delete m[key];
      else m[key] = cell;
      if (!touched.has(m)) touched.set(m, []);
      touched.get(m)!.push(key);
    }
    // (So the drawing knows to redraw them.)
    for (const [m, keys] of touched) touchWork(m, keys);
  }

  /** Puts the work into a snapshot that came without it. */
  graft(s: WorldState): void {
    for (const [target, map] of this.maps) {
      if (target.startsWith('t:')) {
        const at = target.indexOf(':', 2);
        const t = s.trucks[target.slice(2, at)];
        if (t) (t.work ??= {})[target.slice(at + 1)] = map;
      } else {
        const o = s.parts[target.slice(2)];
        if (o) o.work = map;
      }
    }
  }
}

/** A world for a snapshot: the same, but each truck and loose part without its work (shallow copies only where there is some). */
export function withoutWork(s: WorldState): WorldState {
  let trucks = s.trucks;
  let parts = s.parts;
  for (const t of Object.values(s.trucks))
    if (t.work) {
      if (trucks === s.trucks) trucks = { ...s.trucks };
      const { work: _, ...rest } = t;
      trucks[t.id] = rest;
    }
  for (const o of Object.values(s.parts))
    if (o.work) {
      if (parts === s.parts) parts = { ...s.parts };
      const { work: _, ...rest } = o;
      parts[o.id] = rest;
    }
  return trucks === s.trucks && parts === s.parts ? s : { ...s, trucks, parts };
}
