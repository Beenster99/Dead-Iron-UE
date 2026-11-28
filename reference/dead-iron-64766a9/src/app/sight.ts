import * as THREE from 'three';
import { CONFIG } from '../config';

/**
 * WHAT YOU CAN SEE (owner, 22 Nov 2026: "selecting things is always tricky with selecting
 * things behind what I want to pick always being possible. ideally it would pick the thing you
 * are looking at and can see").
 *
 * On desktop everything is picked by where you look: the nearest thing to the middle of the view
 * within reach. Without this, a screw behind a panel, or a can at the back of a shelf, could be
 * nearer the middle than the thing in front of it, and be picked through it. So each frame one
 * ray goes from your eyes along your look (App.updateSight) and finds the first solid surface:
 * the trucks near you, the things lying about, the shelves' stock, the kit. Anything further
 * than that surface, by more than `CONFIG.interaction.seenTol` (a cap stands proud of the engine
 * it is on), is behind it and cannot be picked. One ray a frame, whatever the pickers ask.
 *
 * In VR, and whenever there is no look (in a seat, flying the drone), everything is "seen": the
 * hands reach things there, not a look.
 */
export const sight = {
  /** Your eyes this frame (world). */
  eye: new THREE.Vector3(),
  /** How far the first solid thing is along your look (m), or Infinity: none within reach, or no look. */
  depth: Infinity,
  /** Whether a point could be what you are looking at: not behind the surface your look meets. */
  seen(p: THREE.Vector3): boolean {
    return this.seenAt(p.distanceTo(this.eye));
  },
  /** Where your look meets that surface (world); meaningful only while `depth` is finite. */
  point: new THREE.Vector3(),
  /**
   * Whether a point ON a truck or tucked under her could be what you are looking at: seen, or within
   * `tol` m of where your look meets her (a tailpipe under her bumper, a tow eye behind her bumper's
   * lip, a hose's end under her: owner, 23 Nov 2026, the bag's hose and the Scout's exhaust).
   */
  near(p: THREE.Vector3, tol: number): boolean {
    return this.seen(p) || this.point.distanceTo(p) <= tol;
  },
  /** The same, for something your look's own line meets `d` m from your eyes. */
  seenAt(d: number): boolean {
    return this.depth === Infinity || d <= this.depth + CONFIG.interaction.seenTol;
  },
};

const ray = new THREE.Raycaster();
const hits: THREE.Intersection[] = [];

/** Whether an object is drawn and solid: visible all the way up, and a material that shows (not a hidden grab shape or a depth-clearing twin). */
function solid(o: THREE.Object3D): boolean {
  for (let p: THREE.Object3D | null = o; p; p = p.parent) if (!p.visible) return false;
  const m = (o as THREE.Mesh).material as THREE.Material | THREE.Material[] | undefined;
  const mat = Array.isArray(m) ? m[0] : m;
  if (!mat || !mat.visible || mat.colorWrite === false) return false;
  return !(mat.transparent && mat.opacity < 0.3);
}

/** Whether `o` hangs from `root` (a thing carried on the camera: the tool in your desktop hand, the map held up). */
function under(o: THREE.Object3D, root: THREE.Object3D): boolean {
  for (let p: THREE.Object3D | null = o; p; p = p.parent) if (p === root) return true;
  return false;
}

/**
 * Each frame (App): look from `eye` along `look` at `objects` (the near trucks' drawings and the
 * world's loose things), up to `reach` m; or `null` for no look (everything seen). Anything
 * hung from `camera`, or in `carried` (a plank or a part in your hands, drawn in the world in
 * front of you), is looked through.
 */
export function updateSight(eye: THREE.Vector3, look: THREE.Vector3 | null, objects: THREE.Object3D[], reach: number, camera?: THREE.Object3D, carried: THREE.Object3D[] = []): void {
  sight.eye.copy(eye);
  sight.depth = Infinity;
  if (!look || !objects.length) return;
  ray.set(eye, look);
  ray.far = reach;
  hits.length = 0;
  ray.intersectObjects(objects, true, hits);
  for (const h of hits) {
    if (h.object.userData.noSight || !solid(h.object) || (camera && under(h.object, camera)) || carried.some((c) => under(h.object, c))) continue;
    sight.depth = h.distance;
    sight.point.copy(h.point);
    return;
  }
}
