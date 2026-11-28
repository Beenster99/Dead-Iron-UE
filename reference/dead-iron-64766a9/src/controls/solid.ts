/**
 * A control's pieces drawn as ONE mesh (change set 273, the owner: "we need to get on top of
 * these draw calls"). Each piece of a control used to be a mesh of its own, with its own
 * material so the hover glow could light it: a steering wheel was seven draw calls, a lever
 * two or three, and a cab's controls about half her draw calls. Now every piece that moves
 * together is one geometry, its colours carried in the vertices, under one material; the
 * glow lights that material as before.
 *
 * Only pieces that move together can be one: a switch's plate and its bat, a button's housing
 * and its cap, are still two (one stands, one moves).
 */
import * as THREE from 'three';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';

/** A piece: its shape (already placed in the part's own frame) and its colour. */
export type Piece = readonly [geometry: THREE.BufferGeometry, colour: number];

const tint = new THREE.Color();

/**
 * The pieces as one geometry with a `color` attribute: only their places and facings are kept
 * (the controls are flat shaded and wear no picture), so any of three.js's shapes merge.
 */
export function solidGeometry(pieces: readonly Piece[]): THREE.BufferGeometry {
  const parts = pieces.map(([g, colour]) => {
    const flat = g.index ? g.toNonIndexed() : g.clone();
    for (const name of Object.keys(flat.attributes)) if (name !== 'position' && name !== 'normal') flat.deleteAttribute(name);
    if (!flat.attributes.normal) flat.computeVertexNormals();
    // (Three.js keeps colours linear inside: a hex given as sRGB is turned so here, as a material's colour is.)
    tint.setHex(colour);
    const n = flat.attributes.position.count;
    const c = new Float32Array(n * 3);
    for (let i = 0; i < n; i++) {
      c[i * 3] = tint.r;
      c[i * 3 + 1] = tint.g;
      c[i * 3 + 2] = tint.b;
    }
    flat.setAttribute('color', new THREE.BufferAttribute(c, 3));
    flat.clearGroups();
    g.dispose();
    return flat;
  });
  const merged = parts.length === 1 ? parts[0] : mergeGeometries(parts, false);
  if (!merged) throw new Error('solidGeometry: the pieces would not merge');
  if (merged !== parts[0]) for (const p of parts) p.dispose();
  return merged;
}

/** The material a solid control's pieces are drawn with: their own colours, flat shaded. */
export function solidMaterial(): THREE.MeshLambertMaterial {
  return new THREE.MeshLambertMaterial({ color: 0xffffff, vertexColors: true, flatShading: true });
}
