import * as THREE from 'three';
import { DAY } from './skyView';

/**
 * A small picture of a model, rendered off screen once (the shop's truck thumbnails, change set
 * 101; the inventory's pictures of the things you carry, change set 167). The objects are lit
 * by a sky and a sun, framed by their size from `from` (a direction, from the object's middle),
 * and drawn into a canvas the right way up. `background` null: a clear background (for the
 * inventory's tiles). Not while in VR: the headset owns the drawing then.
 */
export function picture(renderer: THREE.WebGLRenderer, objects: THREE.Object3D[], w: number, h: number, from: THREE.Vector3, opts: { background?: number | null; fov?: number; fill?: number; frame?: THREE.Object3D } = {}): HTMLCanvasElement {
  const scene = new THREE.Scene();
  if (opts.background !== null) scene.background = new THREE.Color(opts.background ?? 0x3a4a3c);
  scene.add(new THREE.HemisphereLight(0xdfe8ef, 0x4a4330, 1.6), ...objects);
  const sun = new THREE.DirectionalLight(0xfff2dc, 2.2);
  sun.position.set(-4, 7, -5);
  scene.add(sun);
  // (Framed by `frame` if given, else by all of them.)
  const box = new THREE.Box3();
  for (const o of opts.frame ? [opts.frame] : objects) box.expandByObject(o);
  const size = box.getSize(new THREE.Vector3());
  const mid = box.getCenter(new THREE.Vector3());
  const cam = new THREE.PerspectiveCamera(opts.fov ?? 30, w / h, 0.01, 200);
  const far = Math.max(size.x, size.y, size.z) * (opts.fill ?? 1.55) + 0.02;
  cam.position.copy(mid).add(from.clone().normalize().multiplyScalar(far));
  cam.lookAt(mid);
  // (Encoded as the screen is, or the picture reads back dark: the light's sums are linear until written out.)
  const target = new THREE.WebGLRenderTarget(w, h, { samples: 4, colorSpace: THREE.SRGBColorSpace });
  const day = DAY.value;
  DAY.value = 1;
  const clear = renderer.getClearAlpha();
  renderer.setClearAlpha(0);
  renderer.setRenderTarget(target);
  renderer.clear();
  renderer.render(scene, cam);
  const px = new Uint8Array(w * h * 4);
  renderer.readRenderTargetPixels(target, 0, 0, w, h, px);
  renderer.setRenderTarget(null);
  renderer.setClearAlpha(clear);
  DAY.value = day;
  target.dispose();
  for (const o of objects) scene.remove(o);
  // (The picture comes up the other way: rows from the bottom.)
  const canvas = document.createElement('canvas');
  canvas.width = w;
  canvas.height = h;
  const g = canvas.getContext('2d')!;
  const img = g.createImageData(w, h);
  for (let y = 0; y < h; y++) img.data.set(px.subarray((h - 1 - y) * w * 4, (h - y) * w * 4), y * w * 4);
  g.putImageData(img, 0, 0);
  return canvas;
}
