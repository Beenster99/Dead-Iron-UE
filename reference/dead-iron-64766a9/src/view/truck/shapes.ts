import * as THREE from 'three';
import { part } from '../geometry';
import type { PaintName } from '../pixelPaint';
import { len2 } from '../../core/math';

/**
 * Shapes the truck is built from. Everything is in her design frame (x right, y up from the
 * ground, forward -z) unless a part says it is centred on something else (a wheel on its hub).
 * Each helper returns a painted part ready to merge (view/geometry.ts).
 *
 * The style is Workboat World's: chunky, flat-faced, low-poly. Curves are a few flat facets;
 * edges are softened with a chamfer where a real pressing would be rounded.
 */
export type V3 = [number, number, number];
export type G = THREE.BufferGeometry;

/** A box by its extents (either order). */
export function span(x0: number, x1: number, y0: number, y1: number, z0: number, z1: number, color: number, paint?: PaintName): G {
  return part(new THREE.BoxGeometry(Math.abs(x1 - x0), Math.abs(y1 - y0), Math.abs(z1 - z0)).translate((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), color, paint);
}

/** A round bar between two points. */
export function rod(a: V3, b: V3, radius: number, color: number, sides = 6, paint?: PaintName): G {
  const va = new THREE.Vector3(...a);
  const dir = new THREE.Vector3(...b).sub(va);
  const len = dir.length();
  const g = new THREE.CylinderGeometry(radius, radius, len, sides, 1, false);
  g.applyQuaternion(new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0, 1, 0), dir.normalize()));
  g.translate((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2);
  return part(g, color, paint);
}

/** A bar bent through several points (a pipe, a rail, a hoop): rods end to end, with a ball at each bend. */
export function pipe(points: V3[], radius: number, color: number, sides = 6, paint?: PaintName): G[] {
  const out: G[] = [];
  for (let i = 1; i < points.length; i++) {
    out.push(rod(points[i - 1], points[i], radius, color, sides, paint));
    if (i < points.length - 1) out.push(part(new THREE.SphereGeometry(radius * 1.02, sides, 4).translate(...points[i]), color, paint));
  }
  return out;
}

/** A cylinder along an axis, centred at `at`. */
export function drum(axis: 'x' | 'y' | 'z', radius: number, length: number, at: V3, color: number, sides = 10, paint?: PaintName, radius2 = radius): G {
  const g = new THREE.CylinderGeometry(radius2, radius, length, sides);
  if (axis === 'x') g.rotateZ(Math.PI / 2);
  if (axis === 'z') g.rotateX(Math.PI / 2);
  return part(g.translate(...at), color, paint);
}

/** A ball, squashed if asked. */
export function ball(radius: number, at: V3, color: number, scale: V3 = [1, 1, 1], paint?: PaintName): G {
  return part(new THREE.SphereGeometry(radius, 8, 6).scale(...scale).translate(...at), color, paint);
}

/**
 * A flat shape drawn in side view and given width: `pts` are (z, y) points round its edge,
 * extruded across her from x0 to x1. For anything with a profile: a wing over a wheel, the
 * cab's side, a bracket.
 */
export function sideShape(pts: [number, number][], x0: number, x1: number, color: number, paint?: PaintName): G {
  const shape = new THREE.Shape(pts.map(([z, y]) => new THREE.Vector2(z, y)));
  const g = new THREE.ExtrudeGeometry(shape, { depth: Math.abs(x1 - x0), bevelEnabled: false }).rotateY(-Math.PI / 2).translate(Math.max(x0, x1), 0, 0);
  return part(g, color, paint);
}

/** A flat shape drawn from in front and given length: `pts` are (x, y) points, extruded from z0 to z1. */
export function frontShape(pts: [number, number][], z0: number, z1: number, color: number, paint?: PaintName): G {
  const shape = new THREE.Shape(pts.map(([x, y]) => new THREE.Vector2(x, y)));
  const g = new THREE.ExtrudeGeometry(shape, { depth: Math.abs(z1 - z0), bevelEnabled: false }).translate(0, 0, Math.min(z0, z1));
  return part(g, color, paint);
}

/** A flat shape drawn in plan and given height: `pts` are (x, z) points, extruded from y0 up to y1. */
export function planShape(pts: [number, number][], y0: number, y1: number, color: number, paint?: PaintName): G {
  const shape = new THREE.Shape(pts.map(([x, z]) => new THREE.Vector2(x, -z)));
  const g = new THREE.ExtrudeGeometry(shape, { depth: Math.abs(y1 - y0), bevelEnabled: false }).rotateX(-Math.PI / 2).translate(0, Math.min(y0, y1), 0);
  return part(g, color, paint);
}

/**
 * A skin stretched over cross-sections along her length: each section is its z and the
 * (x, y) points of its outline, the same number in every section, going the same way round.
 * Closed with a flat cap at each end if asked. For the bonnet, which narrows to the radiator.
 * `open`: the outline is a strip, not a loop (no skin between its last point and its first).
 */
export function loft(sections: { z: number; pts: [number, number][] }[], color: number, paint?: PaintName, o: { caps?: boolean; open?: boolean; inside?: boolean } = {}): G {
  const v: number[] = [];
  const n = sections[0].pts.length;
  const tri = (a: V3, b: V3, c: V3) => (o.inside ? v.push(...a, ...c, ...b) : v.push(...a, ...b, ...c));
  const at = (s: { z: number; pts: [number, number][] }, i: number): V3 => [s.pts[i % n][0], s.pts[i % n][1], s.z];
  for (let k = 1; k < sections.length; k++) {
    const p = sections[k - 1];
    const q = sections[k];
    for (let i = 0; i < (o.open ? n - 1 : n); i++) {
      tri(at(p, i), at(q, i), at(q, i + 1));
      tri(at(p, i), at(q, i + 1), at(p, i + 1));
    }
  }
  if (o.caps) {
    // Each end cut into triangles that cover the outline once (ear clipping: a fan from the first
    // point overlapped itself on a hollowed outline, the bonnet top's, and the overlap flickered),
    // each turned the way the outline goes round.
    const first = sections[0];
    const last = sections[sections.length - 1];
    const pts = first.pts.map(([x, y]) => new THREE.Vector2(x, y));
    const way = Math.sign(THREE.ShapeUtils.area(pts));
    for (const [a, b, c] of THREE.ShapeUtils.triangulateShape(pts, [])) {
      const turn = Math.sign((pts[b].x - pts[a].x) * (pts[c].y - pts[a].y) - (pts[b].y - pts[a].y) * (pts[c].x - pts[a].x));
      const [i, j] = turn === way ? [b, c] : [c, b];
      tri(at(first, a), at(first, i), at(first, j));
      tri(at(last, a), at(last, j), at(last, i));
    }
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(v, 3));
  // Both faces drawn the right way whichever way round the outline was given.
  return part(fixWinding(g), color, paint);
}

/** Turns a closed skin's faces outward if they were built inside out (its volume comes out negative). */
function fixWinding(g: G): G {
  const p = g.attributes.position;
  let vol = 0;
  const a = new THREE.Vector3();
  const b = new THREE.Vector3();
  const c = new THREE.Vector3();
  for (let i = 0; i < p.count; i += 3) {
    a.fromBufferAttribute(p, i);
    b.fromBufferAttribute(p, i + 1);
    c.fromBufferAttribute(p, i + 2);
    vol += a.dot(b.clone().cross(c));
  }
  if (vol < 0) {
    for (let i = 0; i < p.count; i += 3) {
      b.fromBufferAttribute(p, i + 1);
      c.fromBufferAttribute(p, i + 2);
      p.setXYZ(i + 1, c.x, c.y, c.z);
      p.setXYZ(i + 2, b.x, b.y, b.z);
    }
  }
  return g;
}

/**
 * A turned shape (a tyre, a lamp, a tank): `profile` is (distance along the axis, radius)
 * pairs, spun round the axis through `at`.
 *
 * Which side of the skin is the OUTSIDE is set by the order of the points, and nothing else:
 * drawing the profile with the axis running to the right and the radius up, the outside is
 * on the LEFT as you go along it. So an outer skin is listed from its back end to its front
 * end (along the axis); an end face on the far end from its rim in to the centre; an end
 * face on the near end from the centre out to its rim. A closed solid goes: centre of the
 * near end, out, along, and in to the centre of the far end. (An earlier version guessed
 * the outside from the shape's volume, and guessed a dished wheel inside out.)
 */
export function turned(axis: 'x' | 'y' | 'z', profile: [number, number][], at: V3, color: number, sides = 12, paint?: PaintName): G {
  const v: number[] = [];
  // A point at (along, radius) turned to `angle`, with the axis along x; turned to the asked axis at the end.
  const point = (along: number, r: number, angle: number): V3 => [along, Math.cos(angle) * r, Math.sin(angle) * r];
  const a3 = new THREE.Vector3();
  const b3 = new THREE.Vector3();
  const c3 = new THREE.Vector3();
  const want = new THREE.Vector3();
  const tri = (a: V3, b: V3, c: V3, out: THREE.Vector3) => {
    a3.set(...a);
    b3.set(...b);
    c3.set(...c);
    const n = b3.clone().sub(a3).cross(c3.clone().sub(a3));
    if (n.lengthSq() < 1e-14) return; // a sliver at the axis
    if (n.dot(out) >= 0) v.push(...a, ...b, ...c);
    else v.push(...a, ...c, ...b);
  };
  for (let k = 1; k < profile.length; k++) {
    const [x0, r0] = profile[k - 1];
    const [x1, r1] = profile[k];
    for (let i = 0; i < sides; i++) {
      const t0 = (i / sides) * Math.PI * 2;
      const t1 = ((i + 1) / sides) * Math.PI * 2;
      const tm = (t0 + t1) / 2;
      // The outside: to the left of the way along the profile, (-dr, dx) in (along, radius).
      want.set(-(r1 - r0), (x1 - x0) * Math.cos(tm), (x1 - x0) * Math.sin(tm));
      const A = point(x0, r0, t0);
      const B = point(x1, r1, t0);
      const C = point(x1, r1, t1);
      const D = point(x0, r0, t1);
      tri(A, B, C, want);
      tri(A, C, D, want);
    }
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(v, 3));
  // Built with the axis along x: turn it to the one asked for (a turn keeps faces the right way out).
  if (axis === 'y') g.rotateZ(Math.PI / 2);
  if (axis === 'z') g.rotateY(-Math.PI / 2);
  return part(g.translate(...at), color, paint);
}

/** A flat four-cornered plate (one face each side), for thin sheet: corners in order round it. */
export function plate(a: V3, b: V3, c: V3, d: V3, color: number, paint?: PaintName): G {
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute([...a, ...b, ...c, ...a, ...c, ...d, ...a, ...c, ...b, ...a, ...d, ...c], 3));
  return part(g, color, paint);
}

/** A box turned about x by `tilt` (rad) round its own middle, then put at (x, y, z). */
export function tilted(w: number, h: number, d: number, tilt: number, at: V3, color: number, paint?: PaintName): G {
  return part(new THREE.BoxGeometry(w, h, d).rotateX(tilt).translate(...at), color, paint);
}

/** The same part again, mirrored left to right (x -> -x), with its faces turned back the right way. */
export function mirrored(g: G): G {
  const m = g.clone();
  // (A named panel of her right side is, mirrored, the one of her left: `wingR` becomes `wingL`.)
  const name = g.userData.panel as string | undefined;
  m.userData = { ...g.userData, ...(name?.endsWith('R') ? { panel: `${name.slice(0, -1)}L` } : {}) };
  m.scale(-1, 1, 1);
  const p = m.attributes.position;
  const others = Object.entries(m.attributes).filter(([k]) => k !== 'position');
  // Swap the second and third corner of every triangle (a mirror turns a face inside out).
  for (let i = 0; i < p.count; i += 3) {
    const bx = p.getX(i + 1);
    const by = p.getY(i + 1);
    const bz = p.getZ(i + 1);
    p.setXYZ(i + 1, p.getX(i + 2), p.getY(i + 2), p.getZ(i + 2));
    p.setXYZ(i + 2, bx, by, bz);
    for (const [, attr] of others) {
      const a = attr as THREE.BufferAttribute;
      for (let k = 0; k < a.itemSize; k++) {
        const t = a.array[(i + 1) * a.itemSize + k];
        a.array[(i + 1) * a.itemSize + k] = a.array[(i + 2) * a.itemSize + k];
        a.array[(i + 2) * a.itemSize + k] = t;
      }
    }
  }
  return m;
}

/** Each part, and its mirror image on the other side. */
export const bothSides = (parts: G[]): G[] => [...parts, ...parts.map(mirrored)];

/**
 * A line of points given thickness on its right-hand side (going along it): the outline of
 * a bent sheet seen edge-on, ready for sideShape / frontShape. For wings and brackets.
 */
export function band(pts: [number, number][], thick: number): [number, number][] {
  const inner: [number, number][] = pts.map((p, i) => {
    const a = pts[Math.max(0, i - 1)];
    const b = pts[Math.min(pts.length - 1, i + 1)];
    const dx = b[0] - a[0];
    const dy = b[1] - a[1];
    const l = len2(dx, dy) || 1;
    return [p[0] + (dy / l) * thick, p[1] - (dx / l) * thick];
  });
  return [...pts, ...inner.reverse()];
}

/**
 * Names parts as a panel or fitting that a wreck may have lost (sim/decay.ts: `Decay.missing.parts`;
 * the view leaves a missing panel's parts out when it puts her body together). `holes`: a large
 * sheet-metal panel, which on an old wreck may be rusted through (view/pixelPaint.ts). A panel
 * of one side is named for her right (`wingR`): its mirror becomes the left one.
 */
export function panel<T extends G | G[]>(name: string, parts: T, holes = false): T {
  for (const g of Array.isArray(parts) ? parts : [parts]) {
    g.userData = { ...g.userData, panel: name, holes };
  }
  return parts;
}

/** Names every piece pushed onto `g` since index `from` as the part `name` (see `panel`): a stretch of a drawing that comes off whole. */
export function panelSince(g: G[], from: number, name: string): void {
  panel(name, g.slice(from));
}

/**
 * An engine's lifting eye (run 2, P7): a steel ring standing on a small pad on top of her engine,
 * across her, for a crane's hook. `at`: the ring's middle (sim/parts.ts `engineOf`'s `eye`).
 */
export function liftEye(at: [number, number, number]): G[] {
  return [span(at[0] - 0.03, at[0] + 0.03, at[1] - 0.05, at[1] - 0.035, at[2] - 0.04, at[2] + 0.04, 0x8a8d8f, 'bare'), drum('x', 0.035, 0.014, at, 0x8a8d8f, 10, 'bare')];
}
