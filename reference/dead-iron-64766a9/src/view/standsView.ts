import * as THREE from 'three';
import { stands } from '../sim/stands';
import { box, mergeParts, part } from './geometry';

/**
 * THE WORK STANDS, drawn (sim/stands.ts): a steel stand for each, a foot, a post, an arm and a
 * clamp on a spindle that points out toward where you work; the part held at the clamp. One mesh.
 */

/** A part's turn on a stand (world): the stand's heading, then tipped about its spindle, then turned round its own upright. */
export function standQuat(standYaw: number, yaw: number, roll: number): THREE.Quaternion {
  const up = new THREE.Vector3(0, 1, 0);
  return new THREE.Quaternion()
    .setFromAxisAngle(up, standYaw)
    .multiply(new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 0, 1), roll))
    .multiply(new THREE.Quaternion().setFromAxisAngle(up, yaw));
}

export function standsMesh(): THREE.Mesh {
  const parts: THREE.BufferGeometry[] = [];
  const steel = 0x3d5a6b;
  const bright = 0x9aa0a4;
  for (const st of stands()) {
    const g: THREE.BufferGeometry[] = [];
    // (In the stand's own frame: its middle, the clamp, at the origin's x and z; the post behind it, +z, as its spindle points out along -z.)
    const back = 0.75;
    g.push(box(0.9, 0.06, 0.12, 0, 0.03, back, steel, 'chassis'), box(0.12, 0.06, 0.7, 0, 0.03, back, steel, 'chassis'));
    g.push(box(0.09, 1.1, 0.09, 0, 0.6, back, steel, 'chassis'));
    // The spindle out from the post's top, and the clamp's plate and jaws at its end.
    g.push(part(new THREE.CylinderGeometry(0.035, 0.035, back - 0.18, 10).rotateX(Math.PI / 2).translate(0, 1.15, back / 2 + 0.09), bright, 'bare'));
    g.push(part(new THREE.CylinderGeometry(0.11, 0.11, 0.03, 16).rotateX(Math.PI / 2).translate(0, 1.15, 0.2), bright, 'bare'));
    for (const s of [-1, 1]) g.push(box(0.04, 0.32, 0.04, s * 0.09, 1.15, 0.16, steel, 'chassis'));
    // A handwheel on the post's side, the one that tips it.
    g.push(part(new THREE.TorusGeometry(0.1, 0.012, 6, 16).rotateY(Math.PI / 2).translate(0.09, 1.15, back), 0xb5281c));
    const m = new THREE.Matrix4().makeRotationY(st.yaw).setPosition(st.x, st.y - 1.15, st.z);
    for (const p of g) parts.push(p.applyMatrix4(m));
  }
  // (Plain painted steel: not the trucks' weathering paint.)
  const mesh = new THREE.Mesh(mergeParts(parts), new THREE.MeshLambertMaterial({ vertexColors: true }));
  mesh.name = 'stands';
  return mesh;
}
