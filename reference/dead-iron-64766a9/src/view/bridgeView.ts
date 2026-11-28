import * as THREE from 'three';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';
import { CONFIG } from '../config';
import { BRIDGES } from '../sim/bridges';
import { groundHeight } from '../sim/terrain';
import type { WorldState } from '../sim/world';
import { makeLabels } from './labels';
import { len2 } from '../core/math';

/**
 * The BRIDGES (W3; sim/bridges.ts): each a timber deck on two steel girders from bank to bank,
 * a rail each side on posts, stone abutments at the ends, and at each end a white plate with
 * its weight limit in tonnes. A bridge is one mesh (so a fallen one can be hidden and its
 * wreck shown); its plates are lettering in one draw call for the estate. A failed bridge's
 * deck lies broken in the river, tipped down from one bank.
 */
export class BridgeView {
  readonly group = new THREE.Group();
  private readonly standing = new Map<string, THREE.Mesh>();
  private readonly fallen = new Map<string, THREE.Mesh>();

  // (W6: every bridge's stone and posts are one mesh; each deck one more, coloured by its points, not by materials.)
  constructor() {
    const mat = new THREE.MeshLambertMaterial({ vertexColors: true });
    const TIMBER = new THREE.Color(0x6b5236);
    const STEEL = new THREE.Color(0x3e4244);
    const STONE = new THREE.Color(0x8d8a80);
    const statics: THREE.BufferGeometry[] = [];
    const plates: Parameters<typeof makeLabels>[0] = [];
    for (const b of BRIDGES) {
      const dx = b.x1 - b.x0;
      const dz = b.z1 - b.z0;
      const len = len2(dx, dz);
      const yaw = Math.atan2(dx, dz);
      const rise = Math.atan2(b.y1 - b.y0, len);
      const mid = new THREE.Vector3((b.x0 + b.x1) / 2, (b.y0 + b.y1) / 2, (b.z0 + b.z1) / 2);
      // In the bridge's own frame: along +z, across x, its deck top at y 0.
      const parts: THREE.BufferGeometry[] = [];
      const box = (w: number, h: number, d: number, x: number, y: number, z: number, c: THREE.Color): void => void parts.push(coloured(new THREE.BoxGeometry(w, h, d).translate(x, y, z), c));
      const hw = b.width / 2;
      box(b.width, 0.12, len + 0.6, 0, -0.06, 0, TIMBER); // deck planks
      for (const s of [-1, 1]) {
        box(0.22, 0.55, len + 0.6, s * (hw - 0.6), -0.4, 0, STEEL); // girders
        box(0.1, 0.1, len + 0.6, s * (hw - 0.05), 0.95, 0, TIMBER); // rail
        const posts = Math.max(2, Math.round(len / 2));
        for (let k = 0; k <= posts; k++) box(0.12, 1.0, 0.12, s * (hw - 0.05), 0.45, -len / 2 - 0.3 + ((len + 0.6) * k) / posts, TIMBER);
      }
      const deck = new THREE.Mesh(mergeGeometries(parts), mat);
      deck.position.copy(mid);
      deck.rotation.set(-rise, yaw, 0, 'YXZ');
      this.group.add(deck);
      this.standing.set(b.id, deck);
      // Fallen: the same deck tipped down from its first bank into the river.
      const down = deck.clone();
      down.position.set(b.x0 + dx * 0.45, Math.min(b.y0, b.y1) - 1.6, b.z0 + dz * 0.45);
      down.rotation.set(-rise + 0.22, yaw, 0.12, 'YXZ');
      down.visible = false;
      this.group.add(down);
      this.fallen.set(b.id, down);
      // Abutments: a block of stone under each end, down into the bank.
      for (const [x, y, z] of [[b.x0, b.y0, b.z0], [b.x1, b.y1, b.z1]] as const) {
        const foot = Math.min(groundHeight(x, z), y) - 2.2;
        statics.push(coloured(new THREE.BoxGeometry(b.width + 0.8, y - 0.12 - foot, 1.4).rotateY(yaw).translate(x, (y - 0.12 + foot) / 2, z), STONE));
      }
      // The plates, at each end on the left as you drive on, facing the oncoming driver.
      for (const [end, face] of b.ruined ? [] : ([[0, 1], [1, -1]] as const)) {
        const ex = end ? b.x1 : b.x0;
        const ez = end ? b.z1 : b.z0;
        const ey = end ? b.y1 : b.y0;
        const ux = dx / len;
        const uz = dz / len;
        // (Before the deck, on the driver's left: her left is (-uz, ux) facing along +u.)
        const side = face;
        const px = ex - ux * face * 1.6 - uz * side * (hw + 0.5);
        const pz = ez - uz * face * 1.6 + ux * side * (hw + 0.5);
        plates.push({ text: `${b.limit} t`, pos: [px, ey + 1.5, pz], rot: [0, yaw + (face > 0 ? Math.PI : 0), 0], w: 0.7, h: 0.5, ink: '#111', board: '#f2f0e8' });
        // Its post.
        statics.push(coloured(new THREE.BoxGeometry(0.08, 1.3, 0.08).translate(px, ey + 0.6, pz), STEEL));
      }
    }
    if (statics.length) this.group.add(new THREE.Mesh(mergeGeometries(statics), mat));
    if (plates.length) this.group.add(makeLabels(plates));
    this.group.name = 'bridges';
  }

  /**
   * Each frame: a fallen bridge's deck shown in the river instead of across it; and (W6) a deck
   * farther from the eyes than `scenery.smallRange` m not drawn at all (a tier setting).
   */
  update(s: WorldState, eye?: THREE.Vector3): void {
    const far = CONFIG.scenery.smallRange;
    for (const b of BRIDGES) {
      const down = !!b.ruined || !!s.bridges?.[b.id]?.down;
      const near = !eye || len2((b.x0 + b.x1) / 2 - eye.x, (b.z0 + b.z1) / 2 - eye.z) < far;
      this.standing.get(b.id)!.visible = !down && near;
      this.fallen.get(b.id)!.visible = down && near;
    }
  }
}

/** A box's points all one colour (for the one vertex-coloured material), and no index: ready to merge. */
function coloured(g: THREE.BufferGeometry, c: THREE.Color): THREE.BufferGeometry {
  const out = g.toNonIndexed();
  const n = out.attributes.position.count;
  const col = new Float32Array(n * 3);
  for (let i = 0; i < n; i++) col.set([c.r, c.g, c.b], i * 3);
  out.setAttribute('color', new THREE.BufferAttribute(col, 3));
  return out;
}
