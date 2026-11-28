import * as THREE from 'three';
import { CONFIG } from '../../config';
import { part } from '../geometry';

type PaintName = Parameters<typeof part>[2];
import { PAINT, RAIL } from './layout';
import { drum, panel, panelSince, rod, span, type G } from './shapes';
import { len2 } from '../../core/math';

const P = PAINT;
const D = CONFIG.vehicles.carrier.deck;
/** The rails' three points (design frame): the ramps' foot, the ramps' hinge at the tail's end, the deck's rear edge. */
const [FOOT, HINGE, EDGE] = D.rail;

/** A flat slab from (z0, y0) to (z1, y1), its top face on that line, `thick` deep, from x0 to x1. */
function slab(x0: number, x1: number, z0: number, y0: number, z1: number, y1: number, thick: number, color: number, paint?: PaintName): G {
  const len = len2(z1 - z0, y1 - y0);
  // (Turning about x by a positive angle tips +z downward.)
  const g = new THREE.BoxGeometry(Math.abs(x1 - x0), thick, len).translate((x0 + x1) / 2, -thick / 2, len / 2).rotateX(Math.atan2(y0 - y1, z1 - z0)).translate(0, y0, z0);
  return part(g, color, paint);
}

/**
 * The Lomond Carrier from the cab back (an original design; CONFIG.vehicles.carrier). Forward
 * of this she is the Ranger: the same cab, bonnet and front axle.
 *
 *   - a long frame on aft over the two-axle bogie;
 *   - a flat chequer-plate deck with a kerb rail each side, a headboard behind the cab;
 *   - the deck winch at the headboard, its drum across her, the cable leading aft;
 *   - the tail: the deck sloping down behind the bogie to the ramps' hinge;
 *   - lamps and a towing jaw under the tail.
 *
 * Her two ramps are a part of their own (`carrierRamps`), because they fold.
 */
export function carrierRearParts(): G[] {
  const g: G[] = [];
  const R = RAIL;
  const deck = EDGE[1];
  const half = 1.2;
  const end = HINGE[0];
  // ---- the frame, on aft of the Ranger's, dropping under the tail ----
  for (const s of [-1, 1]) {
    g.push(span(s * R.x - 0.05, s * R.x + 0.05, R.bottom, R.top, R.rear - 0.02, EDGE[0] + 0.2, P.chassis, 'chassis'));
    g.push(slab(s * R.x - 0.05, s * R.x + 0.05, EDGE[0] + 0.1, R.top, end - 0.05, HINGE[1] - 0.08, 0.2, P.chassis, 'chassis'));
  }
  // ---- cross bearers, the deck, its kerb rails ----
  // (Over the bogie's tyres they stop inside them: full width, a tyre on its spring came up through them.)
  const C = CONFIG.vehicles.carrier;
  const overTyres = (z: number): boolean => [C.axles.rear, C.axles.rear2].some((a) => a && Math.abs(z - a.z) < CONFIG.truck.wheel.radius + 0.12);
  for (let z = 0.6; z < EDGE[0]; z += 0.9) {
    const w = overTyres(z) ? 0.72 : half;
    g.push(span(-w, w, R.top, deck - 0.05, z - 0.05, z + 0.05, P.chassis, 'chassis'));
  }
  g.push(span(-half, half, deck - 0.05, deck, 0.32, EDGE[0], P.oliveDark, 'chequer'));
  for (const s of [-1, 1]) {
    // Her kerb rail and the skirt under it, with their lashing rings: a part that comes off (`kerbR`, `kerbL`. Change set 300).
    const kerb: G[] = [span(s * (half - 0.07), s * half, deck, deck + 0.09, 0.32, EDGE[0], P.olive, 'army'), span(s * (half - 0.02), s * half, deck - 0.22, deck - 0.05, 0.32, EDGE[0], P.olive, 'army')];
    for (let z = 1.2; z < EDGE[0]; z += 1.5) kerb.push(part(new THREE.TorusGeometry(0.05, 0.012, 5, 8).rotateY(Math.PI / 2).translate(s * (half + 0.02), deck - 0.12, z), P.steel, 'bare'));
    g.push(...panel(s > 0 ? 'kerbR' : 'kerbL', kerb));
  }
  // ---- the tail: sloping down to the ramps' hinge ----
  g.push(slab(-half, half, EDGE[0], deck, end, HINGE[1], 0.05, P.oliveDark, 'chequer'));
  for (const s of [-1, 1]) g.push(slab(s * (half - 0.07), s * half, EDGE[0], deck + 0.09, end, HINGE[1] + 0.09, 0.3, P.olive, 'army'));
  // Its end: a cross tube the ramps hinge on, lamps, a towing jaw.
  g.push(drum('x', 0.045, half * 2, [0, HINGE[1] - 0.05, end], P.iron, 8, 'bare'));
  g.push(span(-half, half, HINGE[1] - 0.34, HINGE[1] - 0.1, end - 0.1, end - 0.02, P.chassis, 'chassis'));
  for (const s of [-1, 1]) {
    g.push(drum('z', 0.05, 0.03, [s * 1.05, HINGE[1] - 0.22, end - 0.01], P.lampRed, 8));
    g.push(drum('z', 0.04, 0.03, [s * 0.92, HINGE[1] - 0.22, end - 0.01], P.lampAmber, 8));
  }
  g.push(span(-0.09, 0.09, 0.72, 0.86, end - 0.04, end + 0.06, P.iron, 'machinery'));
  // ---- the headboard behind the cab ----
  const hb = 0.36;
  const top = 2.5;
  // (It comes off whole: the part `headboard`. Change set 300.)
  const hd = g.length;
  for (const s of [-1, 1]) g.push(span(s * (half - 0.08), s * half, deck, top, hb - 0.04, hb + 0.04, P.olive, 'army'));
  g.push(span(-half, half, top - 0.08, top, hb - 0.04, hb + 0.04, P.olive, 'army'));
  g.push(span(-half + 0.08, half - 0.08, deck, deck + 0.75, hb - 0.02, hb + 0.02, P.oliveDark, 'army'));
  for (const x of [-0.6, -0.2, 0.2, 0.6]) g.push(rod([x, deck + 0.75, hb], [x, top - 0.08, hb], 0.02, P.chassis, 5, 'chassis'));
  panelSince(g, hd, 'headboard');
  // ---- the deck winch: drum across her at the headboard's foot, cheeks, a roller fairlead ----
  const W = CONFIG.vehicles.carrier.winch.fairlead;
  g.push(drum('x', 0.17, 0.6, [0, W[1], hb + 0.28], P.iron, 12, 'machinery'));
  for (const s of [-1, 1]) g.push(span(s * 0.32 - 0.02, s * 0.32 + 0.02, deck, W[1] + 0.24, hb + 0.06, hb + 0.5, P.chassis, 'chassis'));
  g.push(span(-0.3, 0.3, deck, deck + 0.05, hb + 0.06, hb + 0.5, P.chassis, 'chassis'));
  for (const s of [-1, 1]) g.push(drum('y', 0.025, 0.22, [s * 0.09, W[1], W[2]], P.steel, 6, 'bare'));
  // ---- a long guard over each pair of the bogie's wheels is the deck itself; mud flaps behind them ----
  for (const s of [-1, 1]) g.push(panel(s > 0 ? 'flapR' : 'flapL', span(s * 0.74, s * 1.18, 0.5, deck - 0.05, EDGE[0] + 0.52, EDGE[0] + 0.54, P.rubber, 'rubber')));
  return g;
}

/**
 * Her two ramps, in the hinge's own frame (origin on the hinge line at her middle, x along
 * it), FOLDED UP: each a ladder of two rails and rungs. Let down they turn `rampUpDeg` about
 * the hinge and lie from the tail's end to the ground. `handles`: where a hand takes one.
 */
export function carrierRamps(): { parts: G[]; hinge: [number, number, number]; open: number; handles: THREE.Vector3[] } {
  const len = len2(FOOT[0] - HINGE[0], FOOT[1] - HINGE[1]);
  const down = Math.atan2(HINGE[1] - FOOT[1], FOOT[0] - HINGE[0]);
  const open = (D.rampUpDeg * Math.PI) / 180;
  const parts: G[] = [];
  const track = CONFIG.truck.axles.rear.halfTrack;
  for (const s of [-1, 1]) {
    for (const e of [-1, 1]) parts.push(part(new THREE.BoxGeometry(0.05, 0.09, len).translate(s * track + e * 0.27, -0.045, len / 2), P.oliveDark, 'army'));
    for (let z = 0.12; z < len; z += 0.2) parts.push(part(new THREE.BoxGeometry(0.5, 0.035, 0.07).translate(s * track, -0.02, z), P.steel, 'bare'));
  }
  // (Folded up: turned back from lying down the slope.)
  for (const p of parts) p.rotateX(down - open);
  const handles = [-1, 1].map((s) => new THREE.Vector3(s * track, 0, len * 0.75).applyAxisAngle(new THREE.Vector3(1, 0, 0), down - open));
  return { parts, hinge: [0, HINGE[1], HINGE[0]], open, handles };
}
