import * as THREE from 'three';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';
import { paintIndex, withPixelPaint, type PaintName } from './pixelPaint';

/**
 * Helpers for flat-shaded, vertex-coloured static geometry that merges into one draw call
 * (the pattern from Workboat World): collect parts with `part()`, then `mergeParts()`.
 */
/** A part of a merged model: the geometry, painted one colour, wearing a pixel-paint tile if given (view/pixelPaint.ts). */
export function part(geo: THREE.BufferGeometry, color: number | THREE.Color, paint?: PaintName): THREE.BufferGeometry {
  const g = geo.index ? geo.toNonIndexed() : geo;
  // Only positions, colours and the paint go in: normals are recomputed after merging, so
  // every part has the same attributes (mergeGeometries refuses otherwise).
  g.deleteAttribute('uv');
  g.deleteAttribute('normal');
  if (!g.attributes.position) return g;
  const c = color instanceof THREE.Color ? color : new THREE.Color(color);
  const n = g.attributes.position.count;
  const colors = new Float32Array(n * 3);
  for (let i = 0; i < n; i++) colors.set([c.r, c.g, c.b], i * 3);
  g.setAttribute('color', new THREE.BufferAttribute(colors, 3));
  g.setAttribute('paint', new THREE.BufferAttribute(new Float32Array(n).fill(paintIndex(paint)), 1));
  return g;
}

/**
 * Merge parts and recompute per-face normals (non-indexed: flat shading). Each face also
 * gets where it falls on its pixel paint (`paintUv`): its corners in metres along the face,
 * seen square-on from the axis it faces most (x, y or z), so a tile's pixels are the same
 * size on every panel. (From Workboat World's render/geometryUtils.)
 */
export function mergeParts(parts: THREE.BufferGeometry[]): THREE.BufferGeometry {
  parts = parts.filter((g) => g.attributes.position && g.attributes.position.count > 0);
  if (!parts.length) return new THREE.BufferGeometry();
  for (const g of parts) {
    const n = g.attributes.position.count;
    if (!g.attributes.paint) g.setAttribute('paint', new THREE.BufferAttribute(new Float32Array(n), 1));
    if (!g.attributes.paintUv) g.setAttribute('paintUv', new THREE.BufferAttribute(paintUvs(g), 2));
    if (!g.attributes.rustBox) g.setAttribute('rustBox', new THREE.BufferAttribute(rustBoxes(g), 4));
  }
  const merged = mergeGeometries(parts);
  merged.computeVertexNormals();
  return merged;
}

/**
 * Where on its own piece each point is (change set 297; sim/rustField.ts `rustProne`, where rust
 * starts): its distances to the piece's edges along the piece's two largest ways, A and B (its
 * thinnest way is the sheet's thickness). A is up when up is one of them: then `lo` along A is the
 * height above the piece's lower lip. A lying piece (thinnest up) has 100 added to `lo` along B.
 * Distances from the piece's own box, so they are the same wherever the piece is moved after.
 * A shape with none reads all 0: unknown (only her height counts there).
 */
export function rustBoxes(g: THREE.BufferGeometry): Float32Array {
  const pos = g.attributes.position;
  const out = new Float32Array(pos.count * 4);
  g.computeBoundingBox();
  const bb = g.boundingBox!;
  const lo = [bb.min.x, bb.min.y, bb.min.z];
  const hi = [bb.max.x, bb.max.y, bb.max.z];
  const size = [hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]];
  const thin = size[0] <= size[1] && size[0] <= size[2] ? 0 : size[1] <= size[2] ? 1 : 2;
  const lying = thin === 1;
  const [a, b] = lying ? [0, 2] : [1, thin === 0 ? 2 : 0];
  for (let i = 0; i < pos.count; i++) {
    const v = [pos.getX(i), pos.getY(i), pos.getZ(i)];
    out[i * 4] = v[a] - lo[a];
    out[i * 4 + 1] = hi[a] - v[a];
    out[i * 4 + 2] = v[b] - lo[b] + (lying ? 100 : 0);
    out[i * 4 + 3] = hi[b] - v[b];
  }
  return out;
}

/**
 * Sets a painted part's paint coordinates now, in its own frame, before it is moved and
 * turned into place (a board set at an angle still gets its planks along it). `swap` turns
 * the picture a quarter turn.
 */
export function paintLocal(g: THREE.BufferGeometry, swap = false): THREE.BufferGeometry {
  g.setAttribute('paintUv', new THREE.BufferAttribute(paintUvs(g, swap), 2));
  return g;
}

/** A non-indexed geometry's paint coordinates, face by face: metres along the face, seen square-on from the axis the face looks along most. */
function paintUvs(g: THREE.BufferGeometry, swap = false): Float32Array {
  const pos = g.attributes.position;
  const paint = g.attributes.paint;
  const uv = new Float32Array(pos.count * 2);
  const a = new THREE.Vector3();
  const b = new THREE.Vector3();
  const c = new THREE.Vector3();
  for (let i = 0; i + 2 < pos.count; i += 3) {
    if (!paint?.getX(i)) continue;
    a.fromBufferAttribute(pos, i);
    b.fromBufferAttribute(pos, i + 1);
    c.fromBufferAttribute(pos, i + 2);
    const nrm = c.clone().sub(b).cross(a.clone().sub(b));
    const ax = Math.abs(nrm.x);
    const ay = Math.abs(nrm.y);
    const az = Math.abs(nrm.z);
    for (let k = 0; k < 3; k++) {
      const v = k === 0 ? a : k === 1 ? b : c;
      // Facing sideways (x): along her (z) and up (y). Facing up (y): along (z) and across (x). Facing fore or aft (z): across and up.
      let [u, w] = ax >= ay && ax >= az ? [v.z, v.y] : ay >= az ? [v.z, v.x] : [v.x, v.y];
      if (swap) [u, w] = [w, u];
      uv[(i + k) * 2] = u;
      uv[(i + k) * 2 + 1] = w;
    }
  }
  return uv;
}

/**
 * Marks a shape's army-painted faces as sheet metal that may rust through (view/pixelPaint.ts):
 * their paint number is given a quarter more, which the paint ignores and the holes look for.
 */
export function holey(g: THREE.BufferGeometry): THREE.BufferGeometry {
  const paint = g.attributes.paint as THREE.BufferAttribute | undefined;
  if (paint) for (let i = 0; i < paint.count; i++) if (Math.round(paint.getX(i)) === paintIndex('army')) paint.setX(i, paintIndex('army') + 0.25);
  return g;
}

/** One material for everything merged: vertex colours, flat shading, no shadows (cheap on the Quest). */
export const flatMaterial = (extra: THREE.MeshLambertMaterialParameters = {}): THREE.MeshLambertMaterial => new THREE.MeshLambertMaterial({ vertexColors: true, flatShading: true, ...extra });

/** The same, drawing the pixel paint its parts wear, weathering and mud (view/pixelPaint.ts). `mud`: how mud climbs it. */
export const paintedMaterial = (mud: 'height' | 'radial' = 'height', extra: THREE.MeshLambertMaterialParameters = {}) => withPixelPaint(new THREE.MeshLambertMaterial({ vertexColors: true, flatShading: true, ...extra }), mud);

/** A box, `w` x `h` x `d`, centred at (x, y, z), painted. */
export const box = (w: number, h: number, d: number, x: number, y: number, z: number, color: number, paint?: PaintName): THREE.BufferGeometry => part(new THREE.BoxGeometry(w, h, d).translate(x, y, z), color, paint);
