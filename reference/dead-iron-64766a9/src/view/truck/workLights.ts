import * as THREE from 'three';
import { CONFIG } from '../../config';
import { SPECS } from '../../sim/specs';
import { part } from '../geometry';
import { panel, rod, type G, type V3 } from './shapes';

/**
 * HER WORK LIGHTS, drawn (CONFIG.truck.workLights, each big kind's own; owner, 24 Nov 2026):
 * for each lamp a bracket from where it stands on her body to the lamp, a black square housing
 * turned to look where it is aimed, and its glass on the front. The housings are part of her
 * body (so they are in her far shape); the glass lit is a mesh of its own (`workLightGlow`),
 * shown while WORK and her master switch are on. Design frame.
 */
const BLACK = 0x26282b;
const GLASS = 0xcfc8a4;

/** How a lamp is turned: its local -z looks from `at` to `aim`, its local y as near up as that allows. */
function facing(at: V3, aim: V3): THREE.Matrix4 {
  const m = new THREE.Matrix4().lookAt(new THREE.Vector3(...at), new THREE.Vector3(...aim), new THREE.Vector3(0, 1, 0));
  return m.setPosition(at[0], at[1], at[2]);
}

function lampsOf(kind: string): { mount: V3; at: V3; aim: V3; on?: string }[] {
  const W = SPECS[kind]?.workLights;
  if (!W) return [];
  return W.lamps.map((l) => ({ mount: l.mount as V3, at: l.at as V3, aim: l.aim as V3, on: l.on }));
}

/**
 * Whether her work lights put her headlamps out: on the light tier (the Quest: `workLights.ownLight`
 * false) the game has only the one extra light, so while WORK is on (and the master switch) the
 * work lights have it and the headlamps go dark (owner, 24 Nov 2026: "when you turn the work light
 * on, the headlights go off ... just for Quest"). Drawing only: her `lights` switch stays as it was,
 * and with WORK off again the headlamps come back. On the PC they shine together.
 */
export function workTakesHeadlamps(t: { workLights?: boolean; master: boolean; spec: string }): boolean {
  return !CONFIG.workLights.ownLight && !!t.workLights && t.master && lampsOf(t.spec).length > 0;
}

/** A kind's work lamps, as pieces of her body (none for a kind that has none). */
export function workLightParts(kind: string): G[] {
  const L = CONFIG.workLights;
  const [w, h, d] = L.size;
  const out: G[] = [];
  // (On a part of hers that comes off, they are named as it: they go with it. Change set 269.)
  const on = SPECS[kind]?.workLights?.on;
  for (const { mount, at, aim, on: own } of lampsOf(kind)) {
    const from = out.length;
    const m = facing(at, aim);
    // The housing, a little deeper at the back than the glass's rim.
    out.push(part(new THREE.BoxGeometry(w, h, d).applyMatrix4(m), BLACK));
    // A rim standing proud round the glass, so the lamp reads as one from behind and from the side.
    const rim = new THREE.RingGeometry(L.lens, L.lens + 0.012, 16).rotateY(Math.PI).translate(0, 0, -d / 2 - 0.004);
    out.push(part(rim.applyMatrix4(m), 0x9a9890));
    // The glass, a hair in front of the housing's face (a different plane, so nothing flickers).
    const glass = new THREE.CircleGeometry(L.lens, 16).rotateY(Math.PI).translate(0, 0, -d / 2 - 0.003);
    out.push(part(glass.applyMatrix4(m), GLASS));
    // Its bracket: a short bar from her body into the housing's back.
    const back = new THREE.Vector3(0, 0, d / 2 - 0.01).applyMatrix4(m);
    out.push(rod(mount, [back.x, back.y, back.z], 0.016, BLACK, 6));
    // (A lamp on a part of its own: the Drover's, one on each locker body. Change set 300.)
    if (own) panel(own, out.slice(from));
  }
  if (on) panel(on, out);
  return out;
}

/** The lit glass of a kind's work lamps: one disc each, just in front of the glass (null: none). */
export function workLightGlow(kind: string): THREE.BufferGeometry | null {
  const lamps = lampsOf(kind);
  if (!lamps.length) return null;
  const L = CONFIG.workLights;
  const geos = lamps.map(({ at, aim }) => new THREE.CircleGeometry(L.lens, 16).rotateY(Math.PI).translate(0, 0, -L.size[2] / 2 - 0.006).applyMatrix4(facing(at, aim)));
  const merged = geos.length === 1 ? geos[0] : mergeAll(geos);
  return merged;
}

/** Where the flood they make together starts (the middle of the lamps) and where it is aimed (the middle of their aims), design frame (null: none). */
export function workLightBeam(kind: string): { from: V3; to: V3 } | null {
  const lamps = lampsOf(kind);
  if (!lamps.length) return null;
  const mean = (k: 'at' | 'aim'): V3 => [0, 1, 2].map((i) => lamps.reduce((s, l) => s + l[k][i], 0) / lamps.length) as V3;
  return { from: mean('at'), to: mean('aim') };
}

function mergeAll(geos: THREE.BufferGeometry[]): THREE.BufferGeometry {
  const pos: number[] = [];
  for (const g of geos) {
    const gi = g.index ? g.toNonIndexed() : g;
    pos.push(...(gi.attributes.position.array as Float32Array));
  }
  const out = new THREE.BufferGeometry();
  out.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
  return out;
}
