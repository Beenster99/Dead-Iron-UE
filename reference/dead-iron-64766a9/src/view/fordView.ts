import * as THREE from 'three';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';
import { CONFIG } from '../config';
import { groundHeight } from '../sim/terrain';
import { REGION } from '../world/region';

/**
 * DEPTH POSTS at the fords (W2): a white post either side of each ford, painted with a black
 * band every `post.band` m from the ford's bed, as roads in flood country have them, so you can
 * see how deep the water stands over the ford before you drive in, and watch it rise in rain.
 * Every post on the estate is one mesh: one draw call.
 */
export function fordPosts(): THREE.Mesh | null {
  const P = CONFIG.made.water.post;
  const parts: THREE.BufferGeometry[] = [];
  const white = new THREE.Color(0xe8e6dc);
  const black = new THREE.Color(0x1d1d1b);
  const band = (geo: THREE.BufferGeometry, c: THREE.Color): THREE.BufferGeometry => {
    const n = geo.attributes.position.count;
    const col = new Float32Array(n * 3);
    for (let i = 0; i < n; i++) col.set([c.r, c.g, c.b], i * 3);
    geo.setAttribute('color', new THREE.BufferAttribute(col, 3));
    return geo;
  };
  for (const f of REGION.fords ?? []) {
    // (Its foot at the ford's own level: the track's middle, where the depth is read.)
    const bed = groundHeight(f.x, f.z);
    for (const side of [-1, 1]) {
      // Beside the track, across it from its middle.
      const ax = Math.cos(f.yaw) * side * P.out;
      const az = -Math.sin(f.yaw) * side * P.out;
      const x = f.x + ax;
      const z = f.z + az;
      const foot = Math.min(bed, groundHeight(x, z));
      const top = bed + P.height;
      const bands = Math.round(P.height / P.band);
      for (let k = 0; k < bands; k++) {
        const y0 = k === 0 ? foot - 0.3 : bed + k * P.band;
        const y1 = bed + (k + 1) * P.band;
        const g = new THREE.BoxGeometry(P.width, y1 - y0, P.width);
        g.translate(x, (y0 + y1) / 2, z);
        parts.push(band(g, k % 2 ? black : white));
      }
      // (A cap, so the top band shows from above.)
      const cap = new THREE.BoxGeometry(P.width * 1.3, 0.04, P.width * 1.3);
      cap.translate(x, top + 0.02, z);
      parts.push(band(cap, black));
    }
  }
  if (!parts.length) return null;
  const mesh = new THREE.Mesh(mergeGeometries(parts.map((g) => g.toNonIndexed())), new THREE.MeshLambertMaterial({ vertexColors: true }));
  mesh.name = 'fordPosts';
  return mesh;
}
