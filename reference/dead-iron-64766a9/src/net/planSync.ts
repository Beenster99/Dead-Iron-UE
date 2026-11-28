import type { PlanLine, WorldState } from '../sim/world';

/**
 * THE PLAN BOARDS' LINES OVER THE WIRE (sim/planBoard.ts; docs/PLAN_BOARD_PLAN.md PB1). A board
 * may hold a hundred lines of a few hundred points: too many to send twenty times a second when
 * only the one being drawn grows. So, as with the soft bodies (net/softSync.ts), each snapshot
 * carries the boards WITHOUT their lines, and only the lines that are new objects since the last
 * snapshot (the simulation always makes a new line when it changes), and the ids of those gone.
 * The whole of every board goes once, in the world sent on joining.
 */
export type PlanDelta = Record<string, { set?: PlanLine[]; drop?: string[] }>;

/** The host's side: what has changed since the last call. */
export class PlanSender {
  private sent = new Map<string, Map<string, PlanLine>>();

  diff(s: WorldState): PlanDelta | null {
    let out: PlanDelta | null = null;
    const plans = s.plans ?? {};
    for (const b of Object.values(plans)) {
      const was = this.sent.get(b.id) ?? new Map<string, PlanLine>();
      const now = new Map<string, PlanLine>();
      let set: PlanLine[] | undefined;
      for (const l of b.lines) {
        now.set(l.id, l);
        if (was.get(l.id) !== l) (set ??= []).push(l);
      }
      let drop: string[] | undefined;
      for (const id of was.keys()) if (!now.has(id)) (drop ??= []).push(id);
      this.sent.set(b.id, now);
      if (set || drop) (out ??= {})[b.id] = { ...(set ? { set } : {}), ...(drop ? { drop } : {}) };
    }
    for (const id of [...this.sent.keys()])
      if (!plans[id]) {
        // (A board gone: its lines go with it on the other side, by the board's absence.)
        this.sent.delete(id);
      }
    return out;
  }
}

/** The joining player's side: every board's lines, kept in step and put back into each snapshot. */
export class PlanReceiver {
  private lines = new Map<string, Map<string, PlanLine>>();
  /** The list last grafted onto each board: kept the same array while nothing changed, so the drawing redraws only on a change. */
  private made = new Map<string, PlanLine[]>();

  load(s: WorldState): void {
    this.lines = new Map();
    this.made = new Map();
    for (const b of Object.values(s.plans ?? {})) {
      this.lines.set(b.id, new Map(b.lines.map((l) => [l.id, l])));
      this.made.set(b.id, b.lines);
    }
  }

  apply(d: PlanDelta | undefined): void {
    if (!d) return;
    for (const [board, ch] of Object.entries(d)) {
      let m = this.lines.get(board);
      if (!m) this.lines.set(board, (m = new Map()));
      for (const id of ch.drop ?? []) m.delete(id);
      for (const l of ch.set ?? []) m.set(l.id, l);
      this.made.delete(board);
    }
  }

  graft(s: WorldState): void {
    const plans = s.plans ?? {};
    for (const id of [...this.lines.keys()])
      if (!plans[id]) {
        this.lines.delete(id);
        this.made.delete(id);
      }
    for (const b of Object.values(plans)) {
      let list = this.made.get(b.id);
      if (!list) {
        // (In the order drawn: a Map keeps the order its keys first went in, which is the host's order.)
        list = [...(this.lines.get(b.id)?.values() ?? [])];
        this.made.set(b.id, list);
      }
      b.lines = list;
    }
  }
}

/** A world for a snapshot: the same, but every board without its lines (shallow copies only where there are some). */
export function withoutPlans(s: WorldState): WorldState {
  if (!s.plans) return s;
  let plans = s.plans;
  for (const b of Object.values(s.plans))
    if (b.lines.length) {
      if (plans === s.plans) plans = { ...s.plans };
      plans[b.id] = { ...b, lines: [] };
    }
  return plans === s.plans ? s : { ...s, plans };
}
