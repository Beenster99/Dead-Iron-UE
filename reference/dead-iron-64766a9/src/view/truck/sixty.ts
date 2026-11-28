import * as THREE from 'three';
import { CONFIG } from '../../config';
import { part } from '../geometry';
import { PAINT as P } from './layout';
import { drum, rod, span, type G, type V3 } from './shapes';
import { len2 } from '../../core/math';

/**
 * THE CROMARTY SIXTY (CONFIG.vehicles.sixty; run 4, H3): a sixty-ton drawbar low trailer, drawn
 * for her. An original design of the kind tank transporters towed in the 1940s and 50s.
 *
 * Design frame: x right, y up from the ground, forward -z. A flat chequer-plate DECK 1.15 m up
 * and 3.4 m wide on two deep frame rails; a steering front axle on a turntable under her head;
 * a two-axle bogie at the back (twin wheels, drawn by the view from her own numbers); a
 * headboard with her WINCH behind it; side kerbs to keep tracks on; and at her tail two wide
 * RAMPS that fold up (`sixtyRamps`). Her DRAWBAR (`sixtyBar`) swings on the turntable.
 */
const T = CONFIG.vehicles.sixty;
const D = T.deck;
/** Her deck's top, half width, head and tail (m). */
export const SIXTY = { deck: D.rail[1][1], half: 1.7, head: -4.7, tail: D.rail[1][0] } as const;

export function sixtyParts(): { body: G[]; glass: G[]; door: G[]; doorGlass: { left: G; right: G }; doorHinge: V3; doorHandles: V3[]; lid: { parts: G[]; hinge: V3; handles: V3[] } } {
  const g: G[] = [];
  const S = SIXTY;
  // The deck, its kerbs, and the two frame rails under it.
  g.push(span(-S.half, S.half, S.deck - 0.06, S.deck, S.head, S.tail, P.oliveDark, 'chequer'));
  for (const s of [-1, 1]) {
    g.push(span(Math.min(s * S.half, s * (S.half - 0.08)), Math.max(s * S.half, s * (S.half - 0.08)), S.deck, S.deck + 0.1, S.head + 0.4, S.tail, P.olive, 'army'));
    g.push(span(s * 0.55 - 0.06, s * 0.55 + 0.06, S.deck - 0.45, S.deck - 0.06, S.head + 0.2, S.tail - 0.1, P.chassis, 'chassis'));
  }
  for (const z of [-4.2, -2.4, -0.6, 1.2, 4.7]) g.push(span(-S.half + 0.05, S.half - 0.05, S.deck - 0.2, S.deck - 0.06, z - 0.06, z + 0.06, P.chassis, 'chassis'));
  // The headboard, and the winch behind it: a drum across her between two cheeks, a roller fairlead.
  g.push(span(-S.half, S.half, S.deck, S.deck + 0.7, S.head, S.head + 0.06, P.olive, 'army'));
  const W = T.winch.fairlead;
  g.push(drum('x', 0.2, 0.8, [0, W[1], S.head + 0.3], P.iron, 12, 'machinery'));
  for (const s of [-1, 1]) g.push(span(s * 0.44 - 0.03, s * 0.44 + 0.03, S.deck, W[1] + 0.28, S.head + 0.06, S.head + 0.56, P.chassis, 'chassis'));
  for (const s of [-1, 1]) g.push(drum('y', 0.03, 0.26, [s * 0.1, W[1], W[2]], P.steel, 6, 'bare'));
  // The turntable under her head (the front axle turns on it).
  g.push(drum('y', 0.6, 0.12, [0, S.deck - 0.2, T.axles.front.z], P.chassis, 14, 'chassis'));
  // Mudguards over the bogie's wheels are the deck itself; flaps behind them, and a tail board with lamps and a tow eye.
  for (const s of [-1, 1]) g.push(span(Math.min(s * 0.8, s * 1.65), Math.max(s * 0.8, s * 1.65), 0.45, S.deck - 0.06, S.tail - 0.04, S.tail - 0.02, P.rubber, 'rubber'));
  g.push(span(-0.1, 0.1, 0.75, 0.95, S.tail - 0.02, S.tail + 0.08, P.iron, 'machinery'));
  // Chain rings along each kerb, for lashing a load down.
  for (const s of [-1, 1]) for (const z of [-3.2, -1.4, 0.4, 2.2, 4.0]) g.push(drum('x', 0.06, 0.03, [s * (S.half + 0.02), S.deck - 0.03, z], P.steel, 8, 'bare'));
  // Her "glass": the two red reflectors on her tail.
  const glass = [-1, 1].map((s) => part(new THREE.CircleGeometry(0.06, 10).translate(s * 1.4, S.deck - 0.2, S.tail + 0.005), 0xb02a20));
  const none = new THREE.BufferGeometry();
  return { body: g, glass, door: [], doorGlass: { left: none, right: none }, doorHinge: [0, 0, 0], doorHandles: [], lid: { parts: [], hinge: [0, 0, 0], handles: [] } };
}

/**
 * Her drawbar, about its pin on the turntable (the origin; it reaches forward, -z, `trailer.bar`
 * m to its eye): an A-frame of two tubes to a towing eye.
 */
export function sixtyBar(): G[] {
  const L = T.trailer.bar;
  return [rod([-0.45, 0, 0], [0, 0, -L + 0.12], 0.05, P.chassis, 6, 'chassis'), rod([0.45, 0, 0], [0, 0, -L + 0.12], 0.05, P.chassis, 6, 'chassis'), rod([-0.3, 0, -L * 0.35], [0.3, 0, -L * 0.35], 0.035, P.chassis, 6, 'chassis'), drum('y', 0.09, 0.05, [0, 0, -L], P.steel, 10, 'bare')];
}

/**
 * Her two ramps, in the hinge's own frame (origin on the hinge line at her middle), FOLDED UP:
 * each a wide plate of chequer steel with side rails, as wide as a tank's track. Let down they
 * turn `rampUpDeg` about the hinge and lie from her tail to the ground.
 */
export function sixtyRamps(): { parts: G[]; hinge: [number, number, number]; open: number; handles: THREE.Vector3[] } {
  const foot = D.rail[0];
  const top = D.rail[1];
  const len = len2(foot[0] - top[0], foot[1] - top[1]);
  const down = Math.atan2(top[1] - foot[1], foot[0] - top[0]);
  const open = (D.rampUpDeg * Math.PI) / 180;
  const parts: G[] = [];
  for (const s of [-1, 1]) {
    parts.push(part(new THREE.BoxGeometry(0.9, 0.06, len).translate(s * 1.2, -0.03, len / 2), P.oliveDark, 'chequer'));
    for (const e of [-1, 1]) parts.push(part(new THREE.BoxGeometry(0.05, 0.12, len).translate(s * 1.2 + e * 0.45, -0.06, len / 2), P.chassis, 'chassis'));
  }
  for (const p of parts) p.rotateX(down - open);
  const handles = [-1, 1].map((s) => new THREE.Vector3(s * 1.2, 0, len * 0.75).applyAxisAngle(new THREE.Vector3(1, 0, 0), down - open));
  return { parts, hinge: [0, top[1], top[0]], open, handles };
}

/** Where her two hand buttons are, on the left of her headboard (design frame): the drawbar's coupling and her parking brake. */
export const SIXTY_BUTTONS = { hitch: [-1.72, 1.5, -4.45] as V3, brake: [-1.72, 1.5, -4.2] as V3 };
