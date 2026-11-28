import type { WorldState } from '../sim/world';

/**
 * A SOFT BODY'S SHAPE OVER THE WIRE (sim/softBody.ts, `TruckState.soft`; change set 170). A
 * crumpled Scout's shape is a thousand or so numbers: too many to send twenty times a second
 * when it changes only while she is being bent. So, like the restoration work (net/workSync.ts),
 * each snapshot carries the world WITHOUT it, and the shape of any truck whose shape is a new
 * array since the last snapshot (the simulation always makes a new one when it changes); the
 * whole of it goes once, in the world sent on joining. `null`: she has no bent shape now.
 */
export type SoftDelta = Record<string, number[] | null>;

/** The host's side: what has changed since the last call. */
export class SoftSender {
  private sent = new Map<string, number[]>();

  diff(s: WorldState): SoftDelta | null {
    let out: SoftDelta | null = null;
    for (const t of Object.values(s.trucks)) {
      const now = t.soft;
      if (now === this.sent.get(t.id)) continue;
      (out ??= {})[t.id] = now ?? null;
      if (now) this.sent.set(t.id, now);
      else this.sent.delete(t.id);
    }
    for (const id of [...this.sent.keys()])
      if (!s.trucks[id]) {
        this.sent.delete(id);
        (out ??= {})[id] = null;
      }
    return out;
  }
}

/** The joining player's side: every truck's shape, kept in step and put back into each snapshot. */
export class SoftReceiver {
  private shapes = new Map<string, number[]>();

  load(s: WorldState): void {
    this.shapes = new Map();
    for (const t of Object.values(s.trucks)) if (t.soft) this.shapes.set(t.id, t.soft);
  }

  apply(d: SoftDelta | undefined): void {
    if (!d) return;
    for (const [id, shape] of Object.entries(d)) {
      if (shape) this.shapes.set(id, shape);
      else this.shapes.delete(id);
    }
  }

  graft(s: WorldState): void {
    for (const [id, shape] of this.shapes) {
      const t = s.trucks[id];
      if (t) t.soft = shape;
    }
  }
}

/** A world for a snapshot: the same, but each truck without her shape (shallow copies only where there is one). */
export function withoutSoft(s: WorldState): WorldState {
  let trucks = s.trucks;
  for (const t of Object.values(s.trucks))
    if (t.soft) {
      if (trucks === s.trucks) trucks = { ...s.trucks };
      const { soft: _, ...rest } = t;
      trucks[t.id] = rest;
    }
  return trucks === s.trucks ? s : { ...s, trucks };
}
