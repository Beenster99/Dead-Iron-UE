/**
 * REAL HOOKS AND EYES for the exported vehicles (the person, 0.5.0: "Make the hooks on the trucks
 * into actual hooks", "make the lifting eyes into actual steel eyes").
 *
 * Dead Iron draws an engine's or gearbox's lifting eye as a solid ten-sided disc on a pad, its
 * towing eyes as five-by-eight-sided rings, and the towing hook at a tail as three-fifths of such
 * a ring (or, on the Colossus, a plain block). Those were cheap shapes for the Quest. Here they are
 * drawn as the forged steel they stand for:
 *   steelEye   a ring with a real hole (a crane's hook goes through it) standing on a welded pad;
 *   towHook    a forged towing hook: a round shank out of its bracket, the bight, and a tapered
 *              tip turned up, open to take a rope's eye or another truck's hook;
 *   ring       a towing or lashing eye, round and smooth.
 * Same places, same size, same colours and finish ('bare'), so the game's points (the crane's eye,
 * the tow points) are unchanged. transform.ts swaps these in for Dead Iron's shapes as its code is
 * loaded; nothing in the Dead Iron checkout is changed.
 *
 * Frame: Dead Iron's design frame (x right, y up, forward -z, metres).
 */
import * as THREE from 'three';

type V3 = [number, number, number];
type Part = (geo: THREE.BufferGeometry, color: number, paint?: string) => THREE.BufferGeometry;

/** Steel as Dead Iron draws bare fittings (its liftEye's colour). */
const STEEL = 0x8a8d8f;

/**
 * A tube along a path with its own radius at each point (a forged bar that tapers), closed at both
 * ends. `sides` round, the path's points as given (no smoothing: the caller gives enough).
 */
export function taperedTube(path: THREE.Vector3[], radii: number[], sides: number): THREE.BufferGeometry {
  const pos: number[] = [];
  const idx: number[] = [];
  const n = path.length;
  // Frames along the path that do not twist (each ring's "up" carried from the last one).
  let up = new THREE.Vector3(1, 0, 0);
  const t0 = path[1].clone().sub(path[0]).normalize();
  if (Math.abs(up.dot(t0)) > 0.9) up = new THREE.Vector3(0, 1, 0);
  for (let i = 0; i < n; i++) {
    const t = (i === 0 ? path[1].clone().sub(path[0]) : i === n - 1 ? path[n - 1].clone().sub(path[n - 2]) : path[i + 1].clone().sub(path[i - 1])).normalize();
    const side = new THREE.Vector3().crossVectors(t, up).normalize();
    up = new THREE.Vector3().crossVectors(side, t).normalize();
    for (let k = 0; k < sides; k++) {
      const a = (k / sides) * Math.PI * 2;
      const p = path[i].clone().addScaledVector(side, Math.cos(a) * radii[i]).addScaledVector(up, Math.sin(a) * radii[i]);
      pos.push(p.x, p.y, p.z);
    }
  }
  for (let i = 0; i < n - 1; i++)
    for (let k = 0; k < sides; k++) {
      const a = i * sides + k, b = i * sides + ((k + 1) % sides), c = (i + 1) * sides + k, d = (i + 1) * sides + ((k + 1) % sides);
      idx.push(a, c, b, b, c, d);
    }
  // The two ends closed by a fan from their middles.
  const start = pos.length / 3;
  pos.push(path[0].x, path[0].y, path[0].z);
  const end = start + 1;
  pos.push(path[n - 1].x, path[n - 1].y, path[n - 1].z);
  for (let k = 0; k < sides; k++) {
    idx.push(start, k, (k + 1) % sides);
    idx.push(end, (n - 1) * sides + ((k + 1) % sides), (n - 1) * sides + k);
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
  g.setIndex(idx);
  return g;
}

/**
 * A lifting eye: a steel ring across her (its hole along x, as Dead Iron's disc faced), its middle
 * at `at`, standing on a welded pad (Dead Iron's pad, where it was). The ring is 7.3 cm across
 * outside with a 3.9 cm hole: a crane hook's 1.7 cm bar goes through.
 */
export function steelEye(at: V3, part: Part, color = STEEL): THREE.BufferGeometry[] {
  const [x, y, z] = at;
  const pad = new THREE.BoxGeometry(0.06, 0.015, 0.08).translate(x, y - 0.0425, z);
  // (The ring's foot sinks 1.5 mm into the pad: welded, not resting on it, so no faces lie flush.)
  const ring = new THREE.TorusGeometry(0.0275, 0.0085, 10, 24).rotateY(Math.PI / 2).translate(x, y, z);
  // The weld bead round its foot: a short fat bar along the ring's foot, into the pad.
  const bead = new THREE.CylinderGeometry(0.006, 0.006, 0.026, 8).rotateZ(Math.PI / 2).translate(x, y - 0.034, z);
  return [part(pad, color, 'bare'), part(ring, color, 'bare'), part(bead, color, 'bare')];
}

/**
 * A forged towing hook at the tail, its bight's middle at `at` (where the tow point is), coming
 * back (+z) out of its bracket on a round shank and turning up behind, its tip open toward the
 * top. `scale` 1 is the Ranger's (a 5 cm bight, a 4 cm bar).
 */
export function towHook(at: V3, scale: number, part: Part, color: number): THREE.BufferGeometry[] {
  const [x, y, z] = at;
  const r = 0.05 * scale;    // the bight's radius to the bar's middle
  const bar = 0.02 * scale;  // the bar's radius at the bight
  const tip = 0.011 * scale; // and at the tip
  const path: THREE.Vector3[] = [];
  const radii: number[] = [];
  // The shank: straight back from inside the bracket to the bottom of the bight.
  for (let i = 0; i <= 3; i++) {
    path.push(new THREE.Vector3(x, y - r, z - 0.085 * scale + (i / 3) * 0.085 * scale));
    radii.push(bar * 1.05);
  }
  // The bight: from its bottom round the back and up, 155 degrees, tapering to the tip.
  const steps = 14;
  for (let i = 1; i <= steps; i++) {
    const f = i / steps;
    const phi = f * (155 / 180) * Math.PI;
    path.push(new THREE.Vector3(x, y - r * Math.cos(phi), z + r * Math.sin(phi)));
    radii.push(bar + (tip - bar) * Math.pow(f, 1.6));
  }
  // The point, turned a little forward (in, over the bight) as a forged hook's is.
  const last = path[path.length - 1];
  path.push(new THREE.Vector3(x, last.y + 0.012 * scale, last.z - 0.008 * scale));
  radii.push(tip * 0.8);
  return [part(taperedTube(path, radii, 12), color, 'bare')];
}

/** A towing or lashing eye: Dead Iron's ring made round (24 segments about, 10 around the bar). */
export function ringSegments(): [number, number] {
  return [10, 24];
}
