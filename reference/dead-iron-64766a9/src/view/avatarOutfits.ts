import * as THREE from 'three';
import { CONFIG } from '../config';
import type { HandPose } from '../player/handGesture';
import { handShape } from '../player/handShapes';
import { mergeParts, part } from './geometry';

/**
 * Players' looks (Workboat World's avatar system, in a yard mechanic's working clothes). Each
 * player has a `look` number (PlayerState.look); everyone builds the same figure from it: an
 * outfit, a skin tone, a beard or not. The player's own colour (name tag) shows as an accent
 * on the hat or collar, so people stay easy to tell apart.
 *
 * Built from boxes and cylinders with vertex colours (one shared material for everyone), in
 * five rigid parts per figure: head (with hat), torso, upper arms, forearms, hands.
 * Original designs: generic working gear, no brand marks.
 */
export interface Outfit {
  name: string;
  /** Jacket / shirt body and sleeves. */
  jacket: number;
  /** A second colour on the torso: bib, braces, vest, reflective bands, shoulder yoke or collar. */
  trim: number;
  trimKind: 'bib' | 'braces' | 'vest' | 'bands' | 'yoke' | 'collar';
  gloves: number;
  hat: 'beret' | 'beanie' | 'cap' | 'hardhat' | 'flatcap';
  hatColor: number;
  /** Trousers and boots (the legs, shown on desktop players); left out: trousers a darker shade of the jacket, brown boots. */
  trousers?: number;
  boots?: number;
}

export const OUTFITS: Outfit[] = [
  { name: 'Olive boiler suit and flat cap', jacket: 0x5a5f3a, trim: 0x44482c, trimKind: 'collar', gloves: 0xb08a4a, hat: 'flatcap', hatColor: 0x6a5a40 },
  { name: 'Blue bib-and-brace over a check shirt, beanie', jacket: 0x9a3a2e, trim: 0x2c4a78, trimKind: 'bib', gloves: 0xb08a4a, hat: 'beanie', hatColor: 0x2a3a4a },
  { name: 'Green waxed jacket and cap', jacket: 0x3a4a2a, trim: 0x5a4a32, trimKind: 'collar', gloves: 0x5a4a3a, hat: 'cap', hatColor: 0x3a3e32 },
  { name: 'Grey wool jumper and a dark beret', jacket: 0x6a6e72, trim: 0x55595d, trimKind: 'yoke', gloves: 0x3a3e44, hat: 'beret', hatColor: 0x23272e },
  { name: 'Tan dust coat and flat cap', jacket: 0xa08a62, trim: 0x7a6846, trimKind: 'collar', gloves: 0x5a4a3a, hat: 'flatcap', hatColor: 0x4a4038 },
  { name: 'Hi-vis vest over a navy fleece, beanie', jacket: 0x22304a, trim: 0xd8f020, trimKind: 'vest', gloves: 0x3a3e44, hat: 'beanie', hatColor: 0xe07a18 },
];

const SKINS = [0xf0c8a8, 0xe0aa84, 0xc68a62, 0x9a6440, 0x6e4630];
const BEARDS = [0x6a4a2a, 0x3a2a1e, 0xb8b0a4, 0xa0522d];

/** Everything the figure is built from, decoded from the look number. */
export interface Look {
  outfit: Outfit;
  skin: number;
  /** Beard colour, or null for none. */
  beard: number | null;
}

export function decodeLook(look: number): Look {
  const n = Math.abs(Math.floor(look));
  const outfit = OUTFITS[n % OUTFITS.length];
  const skin = SKINS[Math.floor(n / OUTFITS.length) % SKINS.length];
  const b = Math.floor(n / (OUTFITS.length * SKINS.length)) % (BEARDS.length * 2);
  return { outfit, skin, beard: b < BEARDS.length ? BEARDS[b] : null };
}

/** A look for a player with none: from their id, so it stays put. */
export function lookFromId(id: string): number {
  let h = 7;
  for (const c of id) h = (h * 31 + c.charCodeAt(0)) >>> 0;
  return h;
}

/** A fresh random look. */
export function randomLook(): number {
  return Math.floor(Math.random() * 1e6);
}

/**
 * The head: face toward -z (the way they look), centred on the head's position. A face of
 * skin with eyes and a nose (so you see which way they're looking), maybe a beard, and the
 * hat, with the player's colour as a band or bobble.
 */
export function headGeometry(l: Look, accent: number): THREE.BufferGeometry {
  const parts = [
    part(new THREE.BoxGeometry(0.17, 0.21, 0.2), l.skin),
    part(new THREE.BoxGeometry(0.03, 0.045, 0.03).translate(0, -0.005, -0.112), l.skin), // nose
    ...[-1, 1].map((s) => part(new THREE.BoxGeometry(0.02, 0.013, 0.01).translate(s * 0.04, 0.03, -0.101), 0x1a1d22)), // eyes
    ...[-1, 1].map((s) => part(new THREE.BoxGeometry(0.02, 0.045, 0.04).translate(s * 0.092, 0.0, 0.0), l.skin)), // ears
  ];
  if (l.beard !== null) {
    parts.push(part(new THREE.BoxGeometry(0.175, 0.08, 0.06).translate(0, -0.075, -0.08), l.beard));
    parts.push(part(new THREE.BoxGeometry(0.06, 0.016, 0.012).translate(0, -0.035, -0.105), l.beard)); // moustache
  }
  const hc = l.outfit.hatColor;
  switch (l.outfit.hat) {
    case 'beret':
      // A soft beret: a flat crown pulled over to one side, a band round the head.
      parts.push(part(new THREE.SphereGeometry(1, 10, 6).scale(0.125, 0.035, 0.125).rotateZ(-0.22).translate(0.02, 0.125, 0), hc));
      parts.push(part(new THREE.CylinderGeometry(0.096, 0.098, 0.03, 10).translate(0, 0.1, 0), hc));
      parts.push(part(new THREE.BoxGeometry(0.03, 0.03, 0.01).translate(-0.045, 0.118, -0.1), accent)); // a cloth flash
      break;
    case 'beanie':
      parts.push(part(new THREE.CylinderGeometry(0.075, 0.098, 0.1, 10).translate(0, 0.13, 0), hc));
      parts.push(part(new THREE.CylinderGeometry(0.1, 0.1, 0.035, 10).translate(0, 0.09, 0), accent)); // turn-up
      parts.push(part(new THREE.SphereGeometry(0.03, 6, 4).translate(0, 0.19, 0), accent)); // bobble
      break;
    case 'cap':
      parts.push(part(new THREE.CylinderGeometry(0.085, 0.097, 0.07, 10).translate(0, 0.125, 0), hc));
      parts.push(part(new THREE.BoxGeometry(0.15, 0.012, 0.09).translate(0, 0.095, -0.13), accent)); // peak
      break;
    case 'hardhat':
      parts.push(part(new THREE.SphereGeometry(0.11, 10, 6, 0, Math.PI * 2, 0, Math.PI / 2).translate(0, 0.09, 0), hc));
      parts.push(part(new THREE.CylinderGeometry(0.125, 0.125, 0.012, 12).translate(0, 0.09, -0.01), hc));
      parts.push(part(new THREE.BoxGeometry(0.03, 0.03, 0.2).translate(0, 0.19, 0), accent)); // ridge stripe
      break;
    case 'flatcap':
      parts.push(part(new THREE.CylinderGeometry(0.1, 0.1, 0.045, 10).scale(1, 1, 1.15).rotateX(0.12).translate(0, 0.12, -0.01), hc));
      parts.push(part(new THREE.BoxGeometry(0.14, 0.01, 0.06).translate(0, 0.1, -0.12), hc));
      parts.push(part(new THREE.BoxGeometry(0.2, 0.01, 0.01).translate(0, 0.104, -0.095), accent)); // a coloured seam
      break;
  }
  return mergeParts(parts);
}

/**
 * The torso: hangs from the neck (the origin) down -y for `torsoLength`, front toward -z.
 * Upper body only (as in Workboat World): it ends at the waist. A collar of the player's colour.
 */
export function torsoGeometry(l: Look, accent: number): THREE.BufferGeometry {
  const o = l.outfit;
  const L = CONFIG.avatar.torsoLength;
  const sw = CONFIG.avatar.shoulderHalf * 2 + 0.06;
  const parts = [
    part(new THREE.BoxGeometry(sw, 0.16, 0.22).translate(0, -0.1, 0), o.jacket), // shoulders and chest
    part(new THREE.BoxGeometry(sw - 0.08, L - 0.16, 0.2).translate(0, -0.18 - (L - 0.16) / 2 + 0.02, 0), o.jacket), // waist
    part(new THREE.CylinderGeometry(0.06, 0.07, 0.05, 8).translate(0, -0.015, 0), l.skin), // neck
    part(new THREE.CylinderGeometry(0.085, 0.09, 0.04, 8).translate(0, -0.035, 0), accent), // collar
  ];
  switch (o.trimKind) {
    case 'bib': // bib-and-brace overalls: the bib on the front, braces over the shoulders
      parts.push(part(new THREE.BoxGeometry(0.22, L - 0.2, 0.02).translate(0, -0.2 - (L - 0.2) / 2 + 0.05, -0.105), o.trim));
      for (const s of [-1, 1]) parts.push(part(new THREE.BoxGeometry(0.04, 0.02, 0.24).translate(s * 0.08, -0.025, 0), o.trim));
      break;
    case 'braces': // braces over the shoulders, front and back
      for (const s of [-1, 1]) {
        parts.push(part(new THREE.BoxGeometry(0.04, L - 0.06, 0.012).translate(s * 0.08, -0.03 - (L - 0.06) / 2, -0.106), o.trim));
        parts.push(part(new THREE.BoxGeometry(0.04, L - 0.06, 0.012).translate(s * 0.08, -0.03 - (L - 0.06) / 2, 0.106), o.trim));
        parts.push(part(new THREE.BoxGeometry(0.04, 0.02, 0.24).translate(s * 0.08, -0.025, 0), o.trim));
      }
      break;
    case 'vest': // hi-vis vest with a silver band round it
      parts.push(part(new THREE.BoxGeometry(sw - 0.06, L - 0.14, 0.215).translate(0, -0.12 - (L - 0.14) / 2 + 0.02, 0), o.trim));
      parts.push(part(new THREE.BoxGeometry(sw - 0.05, 0.03, 0.225).translate(0, -L + 0.12, 0), 0xc8ccd0));
      break;
    case 'bands': // reflective bands round the chest and waist
      for (const y of [-0.16, -L + 0.1]) parts.push(part(new THREE.BoxGeometry(sw - (y < -0.2 ? 0.07 : 0), 0.03, 0.225).translate(0, y, 0), o.trim));
      break;
    case 'yoke': // a jumper's ribbed yoke across the shoulders
      parts.push(part(new THREE.BoxGeometry(sw + 0.005, 0.06, 0.225).translate(0, -0.06, 0), o.trim));
      break;
    case 'collar': // a big dark collar and zip
      parts.push(part(new THREE.BoxGeometry(0.2, 0.06, 0.23).translate(0, -0.05, 0), o.trim));
      parts.push(part(new THREE.BoxGeometry(0.015, L - 0.1, 0.01).translate(0, -0.08 - (L - 0.1) / 2, -0.105), o.trim));
      break;
  }
  return mergeParts(parts);
}

/** An arm segment: from the origin down -y for `length` (sleeve colour), with a cuff on the forearm. */
export function armGeometry(l: Look, length: number, cuff: boolean): THREE.BufferGeometry {
  const parts = [part(new THREE.CylinderGeometry(0.045, cuff ? 0.04 : 0.045, length, 7).translate(0, -length / 2, 0), l.outfit.jacket)];
  if (cuff) parts.push(part(new THREE.CylinderGeometry(0.043, 0.043, 0.03, 7).translate(0, -length + 0.02, 0), l.outfit.trimKind === 'yoke' ? l.outfit.trim : 0x2a2e33));
  return mergeParts(parts);
}

/**
 * A leg segment (Workboat World's, 3 Nov 2026: desktop players have legs): from the origin down
 * -y for `length`, in the outfit's trousers; the shin (`boot`) ends in a boot, its toe forward
 * (-z), its sole at `length` below the knee.
 */
export function legGeometry(l: Look, length: number, boot: boolean): THREE.BufferGeometry {
  const trousers = l.outfit.trousers ?? new THREE.Color(l.outfit.trimKind === 'bib' || l.outfit.trimKind === 'braces' ? l.outfit.trim : l.outfit.jacket).multiplyScalar(0.75).getHex();
  const boots = l.outfit.boots ?? 0x2b241d;
  const parts = [part(new THREE.CylinderGeometry(boot ? 0.055 : 0.07, boot ? 0.05 : 0.06, length, 7).translate(0, -length / 2, 0), trousers)];
  if (boot) {
    parts.push(part(new THREE.CylinderGeometry(0.058, 0.058, 0.2, 7).translate(0, -length + 0.12, 0), boots));
    parts.push(part(new THREE.BoxGeometry(0.11, 0.07, 0.24).translate(0, -length + 0.035, -0.05), boots));
  }
  return mergeParts(parts);
}

/**
 * The hand in each gesture pose (player/handGesture.ts): Workboat World's chunky faceted hands
 * with real fingers (player/handShapes.ts), in the outfit's glove colour, the cuff a shade
 * darker. `rest` is the hand at ease, `fist` closed, `point` the index out, `rude` the middle
 * finger. Turned onto the controller by handGeometries below.
 */
export function handGeometry(l: Look, side: -1 | 1, pose: HandPose): THREE.BufferGeometry {
  const g = l.outfit.gloves;
  return handShape(g, new THREE.Color(g).multiplyScalar(0.7).getHex(), side, pose);
}

/** Every pose's hand for a look and side, built once and shared (own hands and others'). */
const handCache = new Map<string, Record<HandPose, THREE.BufferGeometry>>();

export function handGeometries(look: number, side: -1 | 1): Record<HandPose, THREE.BufferGeometry> {
  const key = `${look}:${side}`;
  let set = handCache.get(key);
  if (!set) {
    const l = decodeLook(look);
    // Turned to sit on the controller (CONFIG.avatar.handTurn): pitched forward about x, then
    // rolled about z, then yawed about y.
    const t = CONFIG.avatar.handTurn;
    const D = Math.PI / 180;
    const turn = new THREE.Matrix4()
      .makeRotationY(t.yawDeg * D)
      .multiply(new THREE.Matrix4().makeRotationZ(t.rollDeg * D))
      .multiply(new THREE.Matrix4().makeRotationX(-t.pitchDeg * D));
    const hand = (pose: HandPose) => handGeometry(l, side, pose).applyMatrix4(turn);
    set = { rest: hand('rest'), fist: hand('fist'), point: hand('point'), rude: hand('rude') };
    handCache.set(key, set);
  }
  return set;
}
