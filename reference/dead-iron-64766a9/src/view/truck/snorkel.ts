import { SPECS } from '../../sim/specs';
import { ball, drum, panel, pipe, rod, span, type G, type V3 } from './shapes';
import { len3 } from '../../core/math';

/**
 * HER SNORKEL, drawn (CONFIG.truck.snorkel, and each kind's own: an add-on part the shop sells;
 * sim/parts.ts `addon`). A pipe from where it leaves her body up to its head, in black, with its
 * head: a car's RAM head facing forward (the air scooped in as she goes) or a lorry's MUSHROOM
 * pre-cleaner (a cap with a grille round under it). Held to her by clamp blocks, each strapped
 * to the pipe, a bolt in its outer face (sim/parts.ts `snorkelBolts`: the register's bolts). One part
 * (`panel('snorkel', ...)`), so it comes off and goes on whole. Design frame.
 */
const BLACK = 0x23252a;
const GRILLE = 0x111214;

/** The nearest point of the pipe's line to `c`. */
function nearest(points: V3[], c: V3): V3 {
  let best: V3 = points[0];
  let d = Infinity;
  for (let i = 1; i < points.length; i++) {
    const a = points[i - 1];
    const b = points[i];
    const ab = [b[0] - a[0], b[1] - a[1], b[2] - a[2]];
    const len2 = ab[0] ** 2 + ab[1] ** 2 + ab[2] ** 2 || 1;
    const t = Math.max(0, Math.min(1, ((c[0] - a[0]) * ab[0] + (c[1] - a[1]) * ab[1] + (c[2] - a[2]) * ab[2]) / len2));
    const p: V3 = [a[0] + ab[0] * t, a[1] + ab[1] * t, a[2] + ab[2] * t];
    const dd = len3(p[0] - c[0], p[1] - c[1], p[2] - c[2]);
    if (dd < d) [d, best] = [dd, p];
  }
  return best;
}

/** A kind's snorkel, as pieces of her drawing (none for a kind that has none). */
export function snorkelParts(kind: string): G[] {
  const S = SPECS[kind]?.snorkel;
  if (!S) return [];
  const pts = S.pipe.map((p) => [p[0], p[1], p[2]] as V3);
  const r = S.radius;
  const top = pts[pts.length - 1];
  const H = S.head as V3;
  const g: G[] = [...pipe(pts, r, BLACK, 8)];
  // Where it leaves her body: a flange round its foot.
  const foot = pts[0];
  const along = [pts[1][0] - foot[0], pts[1][1] - foot[1], pts[1][2] - foot[2]];
  const axis = Math.abs(along[0]) >= Math.abs(along[1]) && Math.abs(along[0]) >= Math.abs(along[2]) ? 'x' : Math.abs(along[1]) >= Math.abs(along[2]) ? 'y' : 'z';
  g.push(drum(axis, r * 1.45, 0.02, foot, BLACK, 10));
  if (S.cap === 'ram') {
    // A ram head: a short hood turned forward from the top of the pipe, its mouth (a grille) facing ahead.
    g.push(ball(r * 1.05, top, BLACK, [1, 1, 1]));
    g.push(rod(top, [H[0], H[1], H[2] + 0.05], r, BLACK, 8));
    g.push(drum('z', r * 1.3, 0.17, [H[0], H[1], H[2] + 0.045], BLACK, 10, undefined, r * 1.15));
    g.push(drum('z', r * 1.12, 0.012, [H[0], H[1], H[2] - 0.042], GRILLE, 10));
  } else {
    // A mushroom: a grille round its neck under a domed cap. (The air comes in under the cap: `head`.)
    g.push(drum('y', r * 1.3, 0.07, H, GRILLE, 12));
    const neck = H[1] - 0.035;
    if (neck > top[1] + 0.005) g.push(drum('y', r * 1.15, neck - top[1], [top[0], (top[1] + neck) / 2, top[2]], BLACK, 10));
    g.push(drum('y', r * 2, 0.04, [H[0], H[1] + 0.055, H[2]], BLACK, 12));
    g.push(drum('y', r * 2, 0.05, [H[0], H[1] + 0.1, H[2]], BLACK, 12, undefined, r * 0.9));
  }
  // The clamps: a block against her body, strapped to the pipe.
  for (const c of S.clamps as V3[]) {
    g.push(span(c[0] - 0.025, c[0] + 0.025, c[1] - 0.025, c[1] + 0.025, c[2] - 0.025, c[2] + 0.025, BLACK));
    const n = nearest(pts, c);
    if (len3(n[0] - c[0], n[1] - c[1], n[2] - c[2]) > r) g.push(rod(c, n, 0.012, BLACK, 4));
  }
  return panel('snorkel', g);
}
