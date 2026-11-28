import * as THREE from 'three';
import { CONFIG } from '../config';
import { groundHeight, groundNormal } from '../sim/terrain';
import { REGION } from '../world/region';

/**
 * DARKER GROUND UNDER THE ROCKS (docs/GROUND_LOOK_PLAN.md, stage G6): a dark disc lying on the
 * ground under each rock, a little wider than the rock, so it sits on the ground and does not
 * float on it. (A tree's foot is darkened by the ground's own shader, from the shade the map
 * already holds: view/terrainView.ts.) One instanced mesh: one draw call for every rock on the
 * estate. Black and see-through, so it darkens whatever the ground is there, by day or night.
 */
export function contactShade(): THREE.Object3D {
  const C = CONFIG.terrain.contact;
  const group = new THREE.Group();
  group.name = 'contactShade';
  const rocks = REGION.rocks;
  if (!C.on || !rocks.length || (typeof location !== 'undefined' && new URLSearchParams(location.search).get('contact') === 'off')) return group;
  const disc = new THREE.CircleGeometry(1, 10).rotateX(-Math.PI / 2);
  const mat = new THREE.MeshBasicMaterial({ color: 0x000000, transparent: true, opacity: C.rocks, depthWrite: false, polygonOffset: true, polygonOffsetFactor: -2, polygonOffsetUnits: -2 });
  const mesh = new THREE.InstancedMesh(disc, mat, rocks.length);
  const m = new THREE.Matrix4();
  const q = new THREE.Quaternion();
  const up = new THREE.Vector3(0, 1, 0);
  const lie = new THREE.Vector3();
  const n: [number, number, number] = [0, 1, 0];
  rocks.forEach(([x, z, r], i) => {
    // (Lying as the ground lies there, just clear of it.)
    groundNormal(x, z, n);
    q.setFromUnitVectors(up, lie.set(n[0], n[1], n[2]));
    const w = r * C.spread;
    m.compose(new THREE.Vector3(x, groundHeight(x, z) + 0.05, z), q, new THREE.Vector3(w, 1, w));
    mesh.setMatrixAt(i, m);
  });
  mesh.instanceMatrix.needsUpdate = true;
  mesh.frustumCulled = false;
  mesh.renderOrder = 1;
  mesh.userData.noInk = true;
  group.add(mesh);
  return group;
}
