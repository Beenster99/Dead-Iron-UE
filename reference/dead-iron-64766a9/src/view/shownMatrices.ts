import * as THREE from 'three';

/**
 * THE SCENE'S PLACES, WORKED OUT ONLY FOR WHAT IS SHOWN (the judder when turning, owner,
 * 27 Nov 2026). three.js works out every object's place in the world (its `matrixWorld`) twice a
 * frame here: once in `App.frame`, so the hands and pickers see this frame's places, and again
 * when the picture is drawn. It does it for every object in the scene, shown or not: some 3,900,
 * of which about 470 are shown (a far truck is one baked shape with her 250 parts hidden; the
 * tools, kit and boards not out are hidden). Measured in headless Chromium, the two passes were
 * the game's largest piece of its own work each frame: 7,900 objects, several milliseconds, and
 * the Quest's processor is a few times slower.
 *
 * So the scene's passes skip a hidden object and everything under it (`updateShown`), and the
 * renderer's own pass is switched off (`scene.matrixWorldAutoUpdate = false` in `App`); `App.draw`
 * runs one just before the picture. A skipped object is marked to be worked out again
 * (`matrixWorldNeedsUpdate`), so the frame it is shown again it is put in its place from its
 * parent's, whatever moved while it was hidden. Anything that reads a HIDDEN object's place must
 * ask for it (`getWorldPosition`, `updateWorldMatrix(true, ...)`, as the far bake and the merge do);
 * an explicit `updateMatrixWorld` on a part of the scene still does the whole of it.
 */
/** `?matrices=all` in the address: every object worked out, shown or not, as before (to compare in the headset). */
export const SHOWN_ONLY = typeof location === 'undefined' || new URLSearchParams(location.search).get('matrices') !== 'all';

const base = THREE.Object3D.prototype.updateMatrixWorld;
let shownOnly = false;

THREE.Object3D.prototype.updateMatrixWorld = function (this: THREE.Object3D, force?: boolean): void {
  if (shownOnly && !this.visible) {
    this.matrixWorldNeedsUpdate = true;
    return;
  }
  base.call(this, force);
};

/** Every SHOWN object's place in the world, from `root` down (hidden ones and what is under them are left for when they are shown). */
export function updateShown(root: THREE.Object3D, force = false): void {
  shownOnly = SHOWN_ONLY;
  try {
    root.updateMatrixWorld(force);
  } finally {
    shownOnly = false;
  }
}
