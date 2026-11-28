import * as THREE from 'three';
import { CONFIG } from '../../config';
import { part } from '../geometry';
import { CAB, CABIN, DASH, PAINT, STEERING } from './layout';
import { ball, bothSides, drum, frontShape, pipe, plate, rod, sideShape, span, tilted, turned, type G, type V3, panel } from './shapes';
import { len2 } from '../../core/math';

/**
 * The cab: a plain steel army cab with a split windscreen, a flat roof with an observer's
 * hatch, two doors, and inside it the seats, the dash, the pedals and the console the
 * levers stand in. Returns the painted parts and, separately, the glass.
 */
const P = PAINT;
const C = CABIN;
const W = C.halfWidth;
/** The windscreen's lean: its foot and its head (y, z). */
const SCREEN = { y0: C.screenFoot, z0: C.front + 0.01, y1: 2.61, z1: C.front + 0.1 };
const screenZ = (y: number) => SCREEN.z0 + ((y - SCREEN.y0) / (SCREEN.y1 - SCREEN.y0)) * (SCREEN.z1 - SCREEN.z0);
const SCREEN_TILT = Math.atan2(SCREEN.z1 - SCREEN.z0, SCREEN.y1 - SCREEN.y0);
const SCREEN_LEN = len2(SCREEN.z1 - SCREEN.z0, SCREEN.y1 - SCREEN.y0);

/**
 * The door mirror's head (her right one; the left is its mirror image): where it turns, and how
 * far it is turned in toward the cab about the upright through its middle (CONFIG.mirrors.toeDeg).
 */
const MIRROR = { x: W + 0.31, z: C.front - 0.035, y: 2.27 };
const toe = () => -(CONFIG.mirrors.toeDeg * Math.PI) / 180;
const toed = (g: G): G => g.translate(-MIRROR.x, 0, -MIRROR.z).rotateY(toe()).translate(MIRROR.x, 0, MIRROR.z);

/**
 * Her right door mirror's glass (design frame), for the working mirror (view/mirror.ts): its
 * middle on its face, the way its face looks (back toward the driver), and its width and height.
 */
export function mirrorGlass(): { centre: V3; normal: V3; w: number; h: number } {
  const a = toe();
  const dz = C.front - 0.021 - MIRROR.z;
  // (A point (0, dz) from the head's middle, turned by `a` about y: x' = dz sin a, z' = dz cos a.)
  return { centre: [MIRROR.x + dz * Math.sin(a), MIRROR.y, MIRROR.z + dz * Math.cos(a)], normal: [Math.sin(a), 0, Math.cos(a)], w: 0.16, h: 0.28 };
}

/** A point on the dash's face (x across, u up it, out from it), in the design frame. */
export function dashPoint(x: number, u: number, out = 0.004): V3 {
  const c = Math.cos(DASH.tilt);
  const s = Math.sin(DASH.tilt);
  return [x, DASH.y + u * c - out * s, DASH.z + u * s + out * c];
}

/**
 * `door`: the right-hand door's parts (mirror them for the left); `doorGlass`: each door's
 * window; `doorHinge`: a point on the right-hand door's hinge line (at its front edge, upright);
 * `doorHandles`: where a hand opens the right-hand door, inside and outside.
 */
export function cabParts(): { body: G[]; glass: G[]; door: G[]; doorGlass: { left: G; right: G }; doorHinge: V3; doorHandles: V3[] } {
  const g: G[] = [];
  const glass: G[] = [];

  // ---- floor, firewall, toe board, the hump over the gearbox ----
  g.push(span(-W + 0.02, W - 0.02, C.floor - 0.04, C.floor, C.front, C.back - 0.02, P.oliveDark, 'chequer'));
  g.push(span(-W, W, C.floor - 0.03, C.screenFoot - 0.02, C.front - 0.02, C.front + 0.02, P.olive, 'army'));
  g.push(tilted(2 * W - 0.1, 0.02, 0.34, Math.PI / 4, [0, C.floor + 0.115, C.front + 0.135], P.oliveDark, 'chequer'));
  g.push(frontShape([[-0.25, C.floor], [0.27, C.floor], [0.2, C.floor + 0.3], [-0.18, C.floor + 0.3]], C.front + 0.02, -0.93, P.oliveDark, 'army'));
  for (const x of [-0.6, 0.72]) g.push(span(x - 0.3, x + 0.3, C.floor, C.floor + 0.008, -1.1, -0.1, P.rubber, 'mat'));

  // ---- the scuttle (between bonnet and windscreen) and the vents either side of the bonnet ----
  // (The scuttle and its vents are one part that comes off, `scuttle`: sim/parts.ts. The firewall under them stays with her frame.)
  const scuttle = g.length;
  g.push(sideShape([[C.front - 0.07, C.screenFoot - 0.06], [C.front - 0.04, C.screenFoot - 0.005], [C.front + 0.17, C.screenFoot], [C.front + 0.17, C.screenFoot - 0.05], [C.front + 0.02, C.screenFoot - 0.06]], -W, W, P.olive, 'army'));
  for (const s of [-1, 1]) {
    g.push(span(s * 0.72, s * 1.0, 1.62, 1.86, C.front - 0.032, C.front - 0.02, P.oliveLight, 'army'));
    g.push(span(s * 0.84, s * 0.88, 1.6, 1.63, C.front - 0.04, C.front - 0.02, P.chassis, 'chassis'));
  }
  panel('scuttle', g.slice(scuttle), true);
  g.push(span(-0.67, 0.67, 1.72, 1.95, C.front - 0.035, C.front - 0.02, P.rubber, 'rubber'));

  // ---- windscreen: two panes in a leaning frame, with wipers hung from the header ----
  // (The frame, its pillars and the wipers on it are one part, `screenFrame`; the two panes are parts of their own, in it.)
  const frame = g.length;
  const pillar = (x: number, w: number) => tilted(w, SCREEN_LEN + 0.04, 0.06, SCREEN_TILT, [x, (SCREEN.y0 + SCREEN.y1) / 2, (SCREEN.z0 + SCREEN.z1) / 2], P.olive, 'army');
  g.push(pillar(-W + 0.045, 0.09), pillar(W - 0.045, 0.09), pillar(0, 0.06));
  g.push(span(-W, W, SCREEN.y0 - 0.02, SCREEN.y0 + 0.045, SCREEN.z0 - 0.03, SCREEN.z0 + 0.03, P.olive, 'army'));
  g.push(span(-W, W, SCREEN.y1 - 0.03, SCREEN.y1 + 0.03, SCREEN.z1 - 0.03, SCREEN.z1 + 0.03, P.olive, 'army'));
  for (const s of [-1, 1]) {
    const x0 = s * 0.03;
    const x1 = s * (W - 0.09);
    const yb = SCREEN.y0 + 0.045;
    const yt = SCREEN.y1 - 0.03;
    glass.push(panel(s > 0 ? 'screenR' : 'screenL', plate([x0, yb, screenZ(yb)], [x1, yb, screenZ(yb)], [x1, yt, screenZ(yt)], [x0, yt, screenZ(yt)], P.glass)));
    // The opening frame round the pane (the screens hinge out at the top on a real one).
    for (const y of [yb + 0.012, yt - 0.012]) g.push(span(x0, x1, y - 0.012, y + 0.012, screenZ(y) - 0.022, screenZ(y) - 0.008, P.oliveDark, 'army'));
    // The wiper, parked along the foot of the pane: its spindle through the frame, the arm, the blade.
    const yw = yb + 0.03;
    g.push(drum('z', 0.022, 0.05, [s * 0.16, yb - 0.01, screenZ(yb) - 0.03], P.chassis, 6, 'chassis'));
    g.push(rod([s * 0.16, yb, screenZ(yb) - 0.035], [s * 0.6, yw + 0.01, screenZ(yw) - 0.03], 0.006, P.chassis, 4, 'chassis'));
    g.push(rod([s * 0.38, yw - 0.004, screenZ(yw) - 0.022], [s * 0.86, yw + 0.03, screenZ(yw + 0.03) - 0.022], 0.009, P.black, 4));
  }
  panel('screenFrame', g.slice(frame));

  // ---- roof: a flat panel, rounded at its front and back edges, with stiffening ribs,
  // gutters, and a round observer's hatch over the passenger (all one part, `roof`, with the sun visor and dome lamp under it) ----
  const roof = g.length;
  g.push(sideShape([[C.front - 0.03, 2.62], [C.front + 0.01, 2.685], [C.front + 0.14, 2.72], [C.back - 0.08, 2.72], [C.back + 0.03, 2.685], [C.back + 0.04, 2.62]], -W, W, P.olive, 'army'));
  for (const s of [-1, 1]) g.push(span(s * W, s * (W + 0.03), 2.6, 2.64, C.front - 0.02, C.back + 0.03, P.oliveDark, 'army'));
  for (const x of [-0.72, -0.24, 0.9]) g.push(span(x - 0.03, x + 0.03, 2.72, 2.732, C.front + 0.2, C.back - 0.12, P.olive, 'army'));
  g.push(drum('y', 0.3, 0.035, [0.4, 2.737, -0.62], P.oliveLight, 14, 'army'));
  g.push(part(new THREE.TorusGeometry(0.31, 0.018, 4, 14).rotateX(Math.PI / 2).translate(0.4, 2.725, -0.62), P.oliveDark, 'army'));
  g.push(...pipe([[0.32, 2.755, -0.5], [0.32, 2.79, -0.5], [0.48, 2.79, -0.5], [0.48, 2.755, -0.5]], 0.01, P.chassis, 4, 'chassis'));
  g.push(span(0.3, 0.5, 2.737, 2.76, -0.34, -0.3, P.oliveDark, 'army'));
  g.push(tilted(0.5, 0.012, 0.13, -0.12, [-0.5, 2.6, C.front + 0.21], P.dash, 'crackle'));
  g.push(drum('y', 0.04, 0.02, [0, 2.61, -0.6], P.lamp, 8));
  panel('roof', g.slice(roof), true);

  // ---- back wall with its window (one part, `cabBack`, its glass with it) ----
  const back = g.length;
  g.push(span(-W, W, C.floor - 0.03, 2.05, C.back - 0.035, C.back, P.olive, 'army'));
  g.push(span(-W, W, 2.45, 2.63, C.back - 0.035, C.back, P.olive, 'army'));
  for (const s of [-1, 1]) g.push(span(s * 0.46, s * W, 2.05, 2.45, C.back - 0.035, C.back, P.olive, 'army'));
  glass.push(panel('cabBack', plate([-0.46, 2.05, C.back - 0.018], [0.46, 2.05, C.back - 0.018], [0.46, 2.45, C.back - 0.018], [-0.46, 2.45, C.back - 0.018], P.glass)));
  g.push(span(-0.5, 0.5, 2.03, 2.055, C.back - 0.045, C.back + 0.008, P.rubber), span(-0.5, 0.5, 2.445, 2.47, C.back - 0.045, C.back + 0.008, P.rubber));
  panel('cabBack', g.slice(back), true);

  // ---- the door (her right-hand one; the left is its mirror): its own piece, since it opens (view/truckView.ts) ----
  const door: G[] = [
    // The door: a slab a little proud of the posts, a pressed rib along it, its window frame.
    span(W - 0.03, W + 0.012, C.floor - 0.02, C.belt, C.doorFront + 0.008, C.doorBack - 0.008, P.oliveLight, 'army'),
    span(W + 0.012, W + 0.02, 1.56, 1.61, C.doorFront + 0.05, C.doorBack - 0.05, P.olive, 'army'),
    span(W - 0.03, W + 0.012, C.belt, 2.56, C.doorFront + 0.008, C.doorFront + 0.045, P.oliveLight, 'army'),
    span(W - 0.03, W + 0.012, C.belt, 2.56, C.doorBack - 0.045, C.doorBack - 0.008, P.oliveLight, 'army'),
    span(W - 0.03, W + 0.012, 2.52, 2.56, C.doorFront + 0.008, C.doorBack - 0.008, P.oliveLight, 'army'),
    span(W - 0.02, W + 0.016, C.belt - 0.02, C.belt + 0.012, C.doorFront + 0.008, C.doorBack - 0.008, P.oliveDark, 'army'),
    // Hinges, the handle, and inside: a dark trim panel, a pull and the window's winder.
    ...[1.36, 1.84].map((y) => drum('y', 0.016, 0.09, [W + 0.014, y, C.doorFront + 0.004], P.oliveDark, 6, 'army')),
    // (Each hinge's leaf on the door's skin behind its knuckle: the two bolts through it hold the door on, sim/parts.ts.)
    ...[1.36, 1.84].map((y) => span(W, W + 0.006, y - 0.04, y + 0.04, C.doorFront + 0.012, C.doorFront + 0.1, P.oliveDark, 'army')),
    span(W + 0.012, W + 0.04, 1.8, 1.83, C.doorBack - 0.2, C.doorBack - 0.07, P.steel, 'bare'),
    span(W - 0.038, W - 0.03, C.floor + 0.08, C.belt - 0.08, C.doorFront + 0.07, C.doorBack - 0.07, P.canvasDark, 'canvas'),
    ...pipe([[W - 0.04, 1.7, C.doorFront + 0.25], [W - 0.08, 1.7, C.doorFront + 0.27], [W - 0.08, 1.7, C.doorFront + 0.5], [W - 0.04, 1.7, C.doorFront + 0.52]], 0.01, P.chassis, 4, 'chassis'),
    drum('x', 0.025, 0.02, [W - 0.045, 1.55, C.doorBack - 0.3], P.steel, 6, 'bare'),
    rod([W - 0.055, 1.55, C.doorBack - 0.3], [W - 0.06, 1.5, C.doorBack - 0.24], 0.008, P.steel, 4, 'bare'),
  ];

  // ---- sides: the quarter panel behind the windscreen, the door, the post behind it ----
  // (Her side's sheet, the post behind the door, the rail over it, the sill and the grab handle are one part, `cabSideR`; the step stays on her frame.)
  const side: G[] = [
    sideShape([[C.front - 0.02, C.floor - 0.03], [C.doorFront, C.floor - 0.03], [C.doorFront, 2.62], [SCREEN.z1 - 0.03, 2.62], [SCREEN.z0 - 0.03, C.screenFoot], [C.front - 0.02, C.screenFoot - 0.06]], W - 0.035, W, P.olive, 'army'),
    span(W - 0.035, W, C.floor - 0.03, 2.62, C.doorBack, C.back, P.olive, 'army'),
    span(W - 0.035, W, 2.56, 2.62, C.doorFront, C.doorBack, P.olive, 'army'),
    span(W - 0.03, W + 0.005, C.floor - 0.06, C.floor - 0.02, C.doorFront, C.doorBack, P.oliveDark, 'army'),
    ...pipe([[W, 2.18, C.front + 0.05], [W + 0.05, 2.18, C.front + 0.05], [W + 0.05, 2.48, C.front + 0.1], [W, 2.48, C.front + 0.1]], 0.011, P.chassis, 4, 'chassis'),
  ];
  panel('cabSideR', side, true);
  side.push(
    // The step under the door, its two hangers, and the stirrup below it.
    span(W + 0.01, W + 0.3, 0.725, 0.755, -1.02, -0.18, P.oliveDark, 'chequer'),
    ...[-0.9, -0.3].map((z) => rod([0.46, 0.95, z], [W + 0.25, 0.73, z], 0.016, P.chassis, 4, 'chassis')),
    ...pipe([[W + 0.2, 0.725, -0.82], [W + 0.2, 0.42, -0.82], [W + 0.2, 0.42, -0.38], [W + 0.2, 0.725, -0.38]], 0.014, P.chassis, 5, 'chassis'),
    span(W + 0.12, W + 0.28, 0.41, 0.43, -0.8, -0.4, P.oliveDark, 'chequer'),
    // The mirror on its loop.
    // (Its head is turned in toward the cab by `CONFIG.mirrors.toeDeg`, as a real one is set,
    // so the driver sees back down her side in it: view/mirror.ts draws what it shows.)
    ...panel('mirrorR', [
      // (The loop's upright stands behind the head, as a real one's does: until the head was turned in it ran across the glass.)
      ...pipe([[W, 2.52, C.front + 0.06], [W + 0.3, 2.5, C.front - 0.075], [W + 0.3, 2.04, C.front - 0.075], [W, 2.02, C.front + 0.02]], 0.011, P.chassis, 4, 'chassis'),
      // (And a short stalk from it to the head's back.)
      rod([W + 0.3, 2.27, C.front - 0.075], [MIRROR.x, 2.27, MIRROR.z - 0.01], 0.012, P.chassis, 4, 'chassis'),
      toed(span(W + 0.22, W + 0.4, 2.12, 2.42, C.front - 0.05, C.front - 0.025, P.chassis, 'chassis')),
      toed(span(W + 0.23, W + 0.39, 2.13, 2.41, C.front - 0.025, C.front - 0.021, 0x93a6b0)),
    ]),
  );
  g.push(...bothSides(side));
  // Door glass: the passenger's window is up; the driver's is wound down, its top edge showing.
  // (Each goes with its door.)
  const doorGlass = {
    right: plate([W - 0.012, C.belt, C.doorFront + 0.045], [W - 0.012, C.belt, C.doorBack - 0.045], [W - 0.012, 2.52, C.doorBack - 0.045], [W - 0.012, 2.52, C.doorFront + 0.045], P.glass),
    left: plate([-W + 0.012, C.belt, C.doorFront + 0.045], [-W + 0.012, C.belt, C.doorBack - 0.045], [-W + 0.012, C.belt + 0.06, C.doorBack - 0.045], [-W + 0.012, C.belt + 0.06, C.doorFront + 0.045], P.glass),
  };

  // ---- the dash: a leaning board in crackle black, its top, the instrument plate, the
  // open cubby and grab rail on the passenger's side, and the shelf under it for two levers ----
  g.push(part(new THREE.BoxGeometry(2 * W - 0.1, 0.36, 0.03).rotateX(DASH.tilt).translate(0, DASH.y, DASH.z - 0.02), P.dash, 'crackle'));
  g.push(span(-W + 0.035, W - 0.035, C.screenFoot - 0.06, C.screenFoot - 0.02, C.front + 0.02, DASH.z - 0.04, P.oliveDark, 'army'));
  g.push(part(new THREE.BoxGeometry(0.66, 0.2, 0.008).rotateX(DASH.tilt).translate(...dashPoint(0.14, 0.04, -0.002)), 0x3a3d38, 'crackle'));
  g.push(part(new THREE.BoxGeometry(0.44, 0.2, 0.008).rotateX(DASH.tilt).translate(...dashPoint(0.82, 0.02, -0.002)), P.black));
  g.push(...pipe([dashPoint(0.6, 0.15, 0), dashPoint(0.6, 0.16, 0.06), dashPoint(1.02, 0.16, 0.06), dashPoint(1.02, 0.15, 0)], 0.011, P.chassis, 4, 'chassis'));
  g.push(drum('x', 0.02, 2 * W - 0.12, dashPoint(0, -0.18, -0.01), P.dash, 6, 'crackle'));
  g.push(span(-0.29, 0.35, 1.52, 1.56, -1.14, -0.98, P.dash, 'crackle'));
  for (const x of [-0.27, 0.33]) g.push(span(x - 0.015, x + 0.015, 1.54, 1.72, -1.16, -1.13, P.dash, 'crackle'));

  // ---- the steering column and its bracket, the pedals ----
  const col: V3 = [STEERING.centre[0], 1.36, C.front + 0.03];
  g.push(rod(STEERING.centre, col, 0.022, P.chassis, 6, 'chassis'));
  const up = new THREE.Vector3(...STEERING.centre).lerp(new THREE.Vector3(...col), 0.42);
  g.push(rod(STEERING.centre, [up.x, up.y, up.z], 0.034, P.dash, 8, 'crackle'));
  g.push(span(col[0] - 0.05, col[0] + 0.05, 1.66, 1.72, -1.18, -1.1, P.chassis, 'chassis'));
  g.push(tilted(0.1, 0.014, 0.09, 0.9, [-0.52, 1.36, -1.2], P.rubber, 'mat'), rod([-0.52, 1.34, -1.21], [-0.52, 1.2, -1.3], 0.012, P.chassis, 4, 'chassis'));
  g.push(tilted(0.075, 0.014, 0.2, 0.62, [-0.31, 1.27, -1.19], P.rubber, 'mat'));

  // ---- the console between the seats: the gear lever's gaiter in front, the three drive
  // levers' slotted plate behind it, the handbrake's ratchet ----
  g.push(frontShape([[-0.27, C.floor], [0.31, C.floor], [0.31, 1.2], [0.25, 1.25], [-0.21, 1.25], [-0.27, 1.2]], -0.93, -0.07, P.oliveDark, 'army'));
  const gear = CAB.gear.pivot;
  g.push(turned('y', [[1.25, 0.075], [1.3, 0.06], [1.38, 0.025]], [gear[0], 0, gear[2]], P.rubber, 8, 'rubber'));
  g.push(span(-0.03, 0.29, 1.25, 1.256, -0.5, -0.38, P.steel, 'bare'));
  const hz = CAB.handbrake.pivot[2] + 0.2;
  g.push(sideShape([[hz - 0.36, 1.25], [hz - 0.06, 1.25], [hz - 0.1, 1.36], [hz - 0.22, 1.4], [hz - 0.32, 1.36]], CAB.handbrake.pivot[0] + 0.02, CAB.handbrake.pivot[0] + 0.028, P.steel, 'bare'));

  // ---- seats: a tube frame, a canvas cushion and back ----
  for (const x of [-0.5, 0.58]) {
    for (const sx of [-0.21, 0.21]) for (const sz of [-0.5, -0.14]) g.push(rod([x + sx, C.floor, sz], [x + sx, 1.5, sz], 0.014, P.chassis, 4, 'chassis'));
    g.push(span(x - 0.24, x + 0.24, 1.48, 1.52, -0.54, -0.1, P.chassis, 'chassis'));
    g.push(frontShape([[x - 0.25, 1.52], [x + 0.25, 1.52], [x + 0.25, 1.61], [x + 0.21, 1.645], [x - 0.21, 1.645], [x - 0.25, 1.61]], -0.56, -0.09, P.canvas, 'canvas'));
    g.push(part(new THREE.BoxGeometry(0.5, 0.56, 0.08).rotateX(0.13).translate(x, 1.93, -0.02), P.canvas, 'canvas'));
    g.push(...pipe([[x - 0.25, 1.52, -0.08], [x - 0.25, 2.2, 0.02], [x + 0.25, 2.2, 0.02], [x + 0.25, 1.52, -0.08]], 0.014, P.chassis, 4, 'chassis'));
  }

  // ---- odds and ends: a fire extinguisher by the passenger's feet (the sun visor and dome lamp are on her roof, above) ----
  g.push(drum('y', 0.055, 0.3, [0.98, 1.34, -1.2], P.lampRed, 8), ball(0.04, [0.98, 1.5, -1.2], P.chassis), rod([0.98, 1.5, -1.2], [0.94, 1.54, -1.16], 0.008, P.black, 4));
  return { body: g, glass, door, doorGlass, doorHinge: [W + 0.014, 0, C.doorFront + 0.004], doorHandles: [[W - 0.05, 1.55, C.doorBack - 0.3], [W + 0.03, 1.81, C.doorBack - 0.135]] };
}
