import * as THREE from 'three';
import { CONFIG } from '../config';
import type { WorldState } from '../sim/world';

/**
 * The laser pointer, seen (sim/tags.ts has the rules; CONFIG.tags): each tag a pin standing on
 * the place, in its player's colour, a ring on the ground round its foot and a diamond at its
 * head turning slowly, drawn through anything so it is found from across the estate; it fades
 * in its last ten seconds. And your own beam while you aim (VR): a thin line from the hand to
 * where it points, with a dot there. A pool of meshes, made once; nothing drawn when unused.
 */
const POOL = 24;

export class TagView {
  readonly group = new THREE.Group();
  private readonly pins: { root: THREE.Group; mat: THREE.MeshBasicMaterial }[] = [];
  private readonly beam: THREE.Mesh;
  private readonly dot: THREE.Mesh;

  constructor() {
    this.group.name = 'tags';
    const T = CONFIG.tags;
    const stem = new THREE.CylinderGeometry(0.018, 0.018, T.pin, 6).translate(0, T.pin / 2, 0);
    const head = new THREE.OctahedronGeometry(0.16, 0).scale(1, 1.5, 1).translate(0, T.pin + 0.22, 0);
    const ring = new THREE.TorusGeometry(0.45, 0.035, 5, 24).rotateX(Math.PI / 2).translate(0, 0.05, 0);
    for (let k = 0; k < POOL; k++) {
      const mat = new THREE.MeshBasicMaterial({ color: 0xffffff, transparent: true, depthTest: false, depthWrite: false });
      const root = new THREE.Group();
      for (const g of [stem, head, ring]) {
        const m = new THREE.Mesh(g, mat);
        m.renderOrder = 6;
        m.frustumCulled = false;
        m.userData.noInk = true;
        root.add(m);
      }
      root.visible = false;
      this.group.add(root);
      this.pins.push({ root, mat });
    }
    const beamMat = new THREE.MeshBasicMaterial({ color: 0xff3b2a, transparent: true, opacity: 0.75, depthWrite: false });
    this.beam = new THREE.Mesh(new THREE.CylinderGeometry(0.004, 0.004, 1, 5).translate(0, 0.5, 0), beamMat);
    this.dot = new THREE.Mesh(new THREE.SphereGeometry(0.05, 8, 6), new THREE.MeshBasicMaterial({ color: 0xff3b2a, depthTest: false, depthWrite: false, transparent: true }));
    for (const m of [this.beam, this.dot]) {
      m.visible = false;
      m.frustumCulled = false;
      m.renderOrder = 6;
      m.userData.noInk = true;
      this.group.add(m);
    }
  }

  /** Each frame: every tag in the world, drawn; `now` the world's time (s) for their fading, `clock` the page's for their turning. */
  update(s: WorldState, clock: number): void {
    const T = CONFIG.tags;
    const tags = s.tags ?? [];
    const order = Object.keys(s.players);
    this.pins.forEach((p, k) => {
      const g = tags[k];
      p.root.visible = !!g;
      if (!g) return;
      p.root.position.set(g.at[0], g.at[1], g.at[2]);
      p.root.rotation.y = clock * 1.2;
      const who = Math.max(0, order.indexOf(g.by));
      p.mat.color.setHex(T.colours[who % T.colours.length]);
      const left = T.life - (s.time - g.time);
      p.mat.opacity = 0.9 * Math.max(0, Math.min(1, left / 10));
    });
  }

  /** Your beam while you aim: from `from` to `to` (null: none, or `to` null: out to its range along `dir`). */
  aim(from: THREE.Vector3 | null, dir: THREE.Vector3 | null, to: THREE.Vector3 | null): void {
    this.beam.visible = !!(from && dir);
    this.dot.visible = !!(from && to);
    if (!from || !dir) return;
    const end = to ?? from.clone().addScaledVector(dir, CONFIG.tags.range);
    const run = end.clone().sub(from);
    this.beam.position.copy(from);
    this.beam.scale.set(1, run.length(), 1);
    this.beam.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), run.normalize());
    if (to) this.dot.position.copy(to);
  }
}
