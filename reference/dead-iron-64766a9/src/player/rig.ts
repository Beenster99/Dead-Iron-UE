import * as THREE from 'three';

/**
 * The scene-graph representation of the player (from Workboat World):
 *
 *   scene
 *     └─ carrier   <- at the player's feet on the ground
 *          └─ root <- the player's yaw (snap turns); WebXR's floor origin
 *               ├─ head     <- riding: the eyes' float against the truck (player/rideComfort.ts)
 *               │    └─ camera   <- headset pose (WebXR) or the desktop eye
 *               └─ controller grips and hands (they stay with the truck)
 */
export class PlayerRig {
  readonly carrier = new THREE.Group();
  readonly root = new THREE.Group();
  readonly head = new THREE.Group();

  constructor(readonly camera: THREE.PerspectiveCamera) {
    this.carrier.name = 'rig';
    this.root.name = 'rigYaw';
    this.head.name = 'rigHead';
    this.carrier.add(this.root);
    this.root.add(this.head);
    this.head.add(camera);
  }
}
