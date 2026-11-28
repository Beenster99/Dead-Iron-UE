import { PAINT, RAIL } from './layout';
import { drum, panel, panelSince, pipe, rod, span, type G } from './shapes';

const P = PAINT;

/**
 * The Carrick Surveyor from the cab back (an original design; CONFIG.vehicles.surveyor): what
 * she has in place of the Ranger's cargo bed and rear end. Forward of this she is the Ranger:
 * the same cab, bonnet and front axle, on the same frame.
 *
 *   - the frame carried on aft over the bogie's second axle, to a heavy rear crossmember with
 *     a towing jaw and her lamps;
 *   - a recovery body behind the cab: a steel-framed locker body, a locker door each side;
 *   - an open deck over the bogie, with a long flat guard over each pair of wheels;
 *   - the jib: an A-frame hinged at the deck, leaning out over her tail, stayed back to the
 *     body, a sheave at its head with the hook hanging (it does not lift yet: plan step V5);
 *   - the recovery winch's drum on the deck under it.
 *
 * `end`: where her frame ends (m aft of the mid-point between the Ranger's axles).
 */
/** How far out a cross member may reach over a pair of wheels (m): inside the tyres' inner faces (0.77). */
const INSIDE_TYRES = 0.72;

export function surveyorRearParts(end = 4.0): G[] {
  const g: G[] = [];
  const R = RAIL;
  const deck = 1.47;
  const half = 1.15;
  // ---- the frame, on aft of the Ranger's, and the rear crossmember ----
  for (const s of [-1, 1]) g.push(span(s * R.x - 0.05, s * R.x + 0.05, R.bottom, R.top, R.rear - 0.02, end, P.chassis, 'chassis'));
  g.push(span(-0.6, 0.6, 0.78, 1.08, end - 0.06, end + 0.04, P.chassis, 'chassis'));
  g.push(span(-0.09, 0.09, 0.86, 1.0, end + 0.04, end + 0.16, P.iron, 'machinery'));
  g.push(drum('y', 0.03, 0.2, [0, 0.93, end + 0.12], P.iron, 6, 'bare'));
  for (const s of [-1, 1]) {
    g.push(span(s * 0.95 - 0.14, s * 0.95 + 0.14, 0.86, 1.06, end - 0.04, end + 0.03, P.oliveDark, 'army'));
    g.push(drum('z', 0.045, 0.03, [s * 1.0, 0.96, end + 0.04], P.lampRed, 8));
    g.push(drum('z', 0.035, 0.03, [s * 0.9, 0.96, end + 0.04], P.lampAmber, 8));
  }
  // ---- cross bearers and the deck, from the cab's back to her tail ----
  // (Over the bogie they stop inside the tyres: full width, the tyres on their springs came up through them.)
  for (const z of [0.5, 1.3, 2.1, 2.9, 3.7]) {
    const w = z > 1.35 ? INSIDE_TYRES : half;
    g.push(span(-w, w, 1.06, deck - 0.05, z - 0.05, z + 0.05, P.chassis, 'chassis'));
  }
  g.push(span(-half, half, deck - 0.05, deck, 0.3, end, P.oliveDark, 'chequer'));
  // ---- the recovery body: lockers behind the cab ----
  const b0 = 0.36;
  const b1 = 1.55;
  const top = 2.28;
  // (Hollow: a locker each side of a middle wall, the top and the ends; each locker's door is the
  // view's, on its hinge: CONFIG surveyor.lockers.)
  // (The locker body comes off whole, its doors with it: the part `lockers`. Change set 300.)
  const lk = g.length;
  g.push(span(-0.07, 0.07, deck, top, b0, b1, P.olive, 'army'));
  g.push(span(-half, half, top - 0.02, top, b0, b1, P.olive, 'army'));
  for (const [a, b] of [[b0, b0 + 0.04], [b1 - 0.04, b1]]) g.push(span(-half, half, deck, top, a, b, P.olive, 'army'));
  g.push(span(-half - 0.02, half + 0.02, top, top + 0.04, b0 - 0.02, b1 + 0.02, P.oliveDark, 'army'));
  panelSince(g, lk, 'lockers');
  for (const s of [-1, 1]) {
    // The long guard over the bogie's wheels, turned down at each end: a part that comes off (`guardR`, `guardL`).
    g.push(
      ...panel(s > 0 ? 'guardR' : 'guardL', [
        span(s * 0.74, s * 1.2, 1.4, 1.43, 1.36, end - 0.02, P.olive, 'army'),
        span(s * 0.74, s * 1.2, 1.12, 1.43, 1.33, 1.36, P.olive, 'army'),
        span(s * 0.74, s * 1.2, 1.05, 1.43, end - 0.02, end + 0.01, P.rubber, 'rubber'),
      ]),
    );
  }
  // A spare wheel's carrier and tool rolls on the body's top are left for her own drawing.
  // ---- the recovery winch's drum on the deck, wound with cable ----
  g.push(drum('x', 0.2, 0.62, [0, deck + 0.24, 2.05], P.iron, 12, 'machinery'));
  for (const s of [-1, 1]) g.push(drum('x', 0.3, 0.04, [s * 0.33, deck + 0.24, 2.05], P.chassis, 12, 'chassis'));
  g.push(span(-0.4, 0.4, deck, deck + 0.06, 1.75, 2.35, P.chassis, 'chassis'));
  // ---- the jib ----
  const jib: G[] = [];
  const foot = 2.7;
  const head: [number, number, number] = [0, 3.72, end + 0.55];
  for (const s of [-1, 1]) {
    jib.push(rod([s * 0.95, deck, foot], head, 0.055, P.oliveDark, 6, 'army'));
    jib.push(span(s * 0.95 - 0.1, s * 0.95 + 0.1, deck, deck + 0.1, foot - 0.1, foot + 0.1, P.chassis, 'chassis'));
    // Stays back to the body's top.
    jib.push(rod(head, [s * 0.9, top + 0.04, b1 - 0.1], 0.018, P.chassis, 4, 'chassis'));
  }
  // Two cross braces between the legs.
  for (const k of [0.35, 0.68]) {
    const y = deck + (head[1] - deck) * k;
    const z = foot + (head[2] - foot) * k;
    const x = 0.95 * (1 - k);
    jib.push(rod([-x, y, z], [x, y, z], 0.03, P.oliveDark, 5, 'army'));
  }
  // The sheave at the head, and the cable from the drum up to it. (The fall and the hook below it are
  // her winch's own, drawn live: her winch pays out here, `vehicles.surveyor.winch.fairlead`.)
  jib.push(drum('x', 0.13, 0.07, head, P.iron, 10, 'machinery'));
  jib.push(...pipe([[0, deck + 0.44, 2.05], [0, head[1] + 0.12, head[2]]], 0.012, P.chassis, 4));
  g.push(...panel('jib', jib));
  return g;
}
