import * as THREE from 'three';
import { part } from '../geometry';
import { PAINT } from './layout';
import { ball, bothSides, drum, frontShape, panel, pipe, plate, rod, span, tilted, turned, type G, type V3 } from './shapes';
import { dashPointOf, worksOf } from './works';
import { len2 } from '../../core/math';

/**
 * THE WETHERBY DROVER'S CAB (an original design, drawn for her; CONFIG.vehicles.drover), in
 * REAL METRES in her design frame. A forward-control cab of the kind the army's recovery
 * lorries had: a wide steel box over the engine and the front axle, its floor 1.6 m up.
 *
 *   - the FIXED front (it stays on the frame when the cab tips): a panel right across her
 *     from the bumper up to the cab's foot, the radiator's grille let into its middle with
 *     the radiator behind it (its filler cap, a live part, on top), a headlamp each side;
 *   - the cab's own front panel above that, plain, with two pressed lines, a vent flap each
 *     side and the wipers' spindles; a deep two-pane windscreen, raked a little, under a
 *     peaked brim; a fixed quarter light each side between the screen's pillar and the door;
 *   - a tall door each side over the front wheel, with a drop window; a mirror on a long
 *     loop; a grab rail up the door's back edge;
 *   - a roof with a raised crown, an observer's hatch over the passenger and a beacon; a
 *     back wall with a window, to see the crane and the casualty from the seat;
 *   - inside: a flat floor over the engine with a low console down the middle that the gear
 *     and drive levers come up through; two sprung seats on pedestals; a crackle-black dash
 *     with the dials in a binnacle to the right of a big flat wheel; pedals on the floor.
 *
 * The whole cab TIPS forward about a hinge across its foot at the front (CONFIG.truck.cabTilt)
 * to open the engine: everything of it is above and behind that hinge, so it swings clear.
 *
 * Returns the painted parts that tip (`body`) and those that stay (`fixed`), the glass, the
 * right-hand door's parts, each door's window, a point on the right door's hinge line, and
 * where a hand opens it (inside, outside).
 */
const P = PAINT;
const K = worksOf('drover');

/** The cab's box (design frame): half-width, front and back, its foot (the hinge line's height), floor, window sill, screen's foot and head, roof; the door's edges. */
export const DROVER_CAB = { half: 1.22, front: -3.2, back: -1.45, foot: 1.56, floor: 1.6, belt: 2.4, screenFoot: 2.5, screenHead: 3.02, roof: 3.12, doorFront: -3.02, doorBack: -1.92 } as const;
const C = DROVER_CAB;
const W = C.half;
const RAKE = 0.12;
const TILT = Math.atan2(RAKE, C.screenHead - C.screenFoot);
const SCREEN_LEN = len2(RAKE, C.screenHead - C.screenFoot);
const screenZ = (y: number): number => C.front + ((y - C.screenFoot) / (C.screenHead - C.screenFoot)) * RAKE;

export function droverCabParts(): { body: G[]; fixed: G[]; glass: G[]; door: G[]; doorGlass: { left: G; right: G }; doorHinge: V3; doorHandles: V3[] } {
  const g: G[] = [];
  const fixed: G[] = [];
  const glass: G[] = [];
  const F = C.front;
  const cab = K.cab;
  const onDash = (x: number, u: number, out = 0.004): V3 => dashPointOf(cab.dash, x, u, out);

  // ---- the FIXED front: the panel from the bumper up to the cab's foot, the grille, the radiator, the lamps ----
  const gx = 0.52;
  const [g0, g1] = [1.0, 1.46];
  fixed.push(span(-W, W, g1, C.foot - 0.02, F - 0.04, F, P.olive, 'army'), span(-W, W, 0.94, g0, F - 0.04, F, P.oliveDark, 'army'));
  for (const s of [-1, 1]) {
    fixed.push(span(s * gx, s * W, g0, g1, F - 0.04, F, P.olive, 'army'));
    fixed.push(span(s * gx - 0.025, s * gx + 0.025, g0, g1, F - 0.055, F - 0.04, P.oliveDark, 'army'));
    // The headlamp in a round bezel, an indicator outboard of it, a marker lamp above.
    // (The headlamp in its bezel: a part that comes off, `lampL` / `lampR`.)
    fixed.push(...panel(s < 0 ? 'lampL' : 'lampR', [drum('z', 0.135, 0.04, [s * K.lenses[0][0], K.lenses[0][1], F - 0.045], P.oliveDark, 12, 'army'), drum('z', K.lensRadius + 0.003, 0.012, [s * K.lenses[0][0], K.lenses[0][1], F - 0.056], P.lamp, 12)]));
    fixed.push(drum('z', 0.045, 0.03, [s * 1.1, 1.12, F - 0.05], P.lampAmber, 8), drum('z', 0.035, 0.03, [s * 1.1, 1.3, F - 0.05], P.lamp, 8));
    // The panel's return down the side to the mudguard's nose.
    fixed.push(span(s * (W - 0.035), s * W, 1.0, C.foot - 0.02, F, F + 0.36, P.olive, 'army'));
  }
  for (let i = 0; i < 6; i++) {
    const y = g0 + 0.05 + i * 0.074;
    fixed.push(span(-gx + 0.02, gx - 0.02, y - 0.014, y + 0.014, F - 0.052, F - 0.03, P.oliveDark, 'army'));
  }
  fixed.push(span(-0.03, 0.03, g0, g1, F - 0.056, F - 0.032, P.oliveDark, 'army'));
  // (The fixed front but its headlamps is one part, `grille`: sim/parts.ts. Change set 269.)
  for (const k of fixed) if (!k.userData.panel) panel('grille', k, true);
  fixed.push(...panel('radiator', [
    span(-0.5, 0.5, 0.7, 1.4, -3.14, -3.06, P.black, 'core'),
    span(-0.52, 0.52, 1.4, 1.5, -3.16, -3.0, P.oliveDark, 'army'),
    span(-0.52, 0.52, 0.64, 0.7, -3.16, -3.02, P.chassis, 'machinery'),
    drum('y', 0.03, 0.03, [K.engine.radiatorCap[0], 1.505, K.engine.radiatorCap[2]], P.chassis, 6, 'machinery'),
  ]));

  // ---- the cab's floor and its own front panel ----
  g.push(span(-W + 0.03, W - 0.03, C.foot, C.floor, F + 0.02, C.back, P.oliveDark, 'chequer'));
  // (The cab's front panel under the screen, with its pressed bands, vents, marker lamps and the wipers' spindles: `cabFront`.)
  const front = g.length;
  g.push(span(-W, W, C.foot, C.screenFoot, F - 0.02, F + 0.02, P.olive, 'army'));
  g.push(span(-W, W, 1.78, 1.83, F - 0.03, F - 0.02, P.oliveLight, 'army'), span(-W, W, 2.2, 2.25, F - 0.03, F - 0.02, P.oliveLight, 'army'));
  for (const s of [-1, 1]) {
    g.push(span(s * 0.5, s * 1.02, 1.9, 2.1, F - 0.032, F - 0.02, P.oliveDark, 'army'));
    g.push(drum('z', 0.02, 0.04, [s * 0.5, C.screenFoot - 0.04, F - 0.03], P.chassis, 6, 'chassis'));
    g.push(drum('z', 0.04, 0.03, [s * (W - 0.1), 2.34, F - 0.03], P.lampAmber, 8));
  }
  panel('cabFront', g.slice(front), true);
  for (const x of [-0.72, 0.78]) g.push(span(x - 0.36, x + 0.36, C.floor, C.floor + 0.008, F + 0.06, -1.7, P.rubber, 'mat'));

  // ---- the windscreen: two deep panes in a raked frame, wipers parked across their feet ----
  const midY = (C.screenFoot + C.screenHead) / 2;
  // (Its frame, pillars, wipers and the peak over it: `screenFrame`.)
  const frame = g.length;
  const pillar = (x: number, w: number): G => tilted(w, SCREEN_LEN + 0.04, 0.06, TILT, [x, midY, F + RAKE / 2], P.olive, 'army');
  g.push(pillar(-W + 0.05, 0.1), pillar(W - 0.05, 0.1), pillar(0, 0.07));
  g.push(span(-W, W, C.screenHead - 0.02, C.screenHead + 0.05, F + RAKE - 0.03, F + RAKE + 0.03, P.olive, 'army'));
  for (const s of [-1, 1]) {
    const x0 = s * 0.035;
    const x1 = s * (W - 0.1);
    const yb = C.screenFoot + 0.02;
    const yt = C.screenHead - 0.02;
    glass.push(panel(s < 0 ? 'screenL' : 'screenR', plate([x0, yb, screenZ(yb)], [x1, yb, screenZ(yb)], [x1, yt, screenZ(yt)], [x0, yt, screenZ(yt)], P.glass)));
    g.push(rod([s * 0.5, C.screenFoot - 0.02, F - 0.03], [s * 0.5 - 0.42, C.screenFoot + 0.07, screenZ(C.screenFoot + 0.07) - 0.02], 0.008, P.chassis, 4, 'chassis'));
  }
  g.push(span(-W - 0.02, W + 0.02, C.screenHead + 0.04, C.screenHead + 0.07, F - 0.13, F + RAKE + 0.03, P.olive, 'army'));
  panel('screenFrame', g.slice(frame));

  // ---- the roof: a sheet with a raised crown, the observer's hatch, the beacon (one part, `roof`, with the sun visors and dome lamp under it) ----
  const roof = g.length;
  g.push(span(-W - 0.02, W + 0.02, C.screenHead + 0.04, C.roof - 0.04, F + RAKE - 0.03, C.back + 0.02, P.olive, 'army'));
  g.push(span(-W + 0.16, W - 0.16, C.roof - 0.04, C.roof, F + RAKE + 0.14, C.back - 0.12, P.olive, 'army'));
  g.push(drum('y', 0.31, 0.05, [0.58, C.roof + 0.025, -2.25], P.oliveDark, 14, 'army'), drum('y', 0.27, 0.03, [0.58, C.roof + 0.06, -2.25], P.olive, 14, 'army'));
  g.push(span(0.5, 0.66, C.roof + 0.075, C.roof + 0.1, -2.29, -2.21, P.chassis, 'chassis'));
  g.push(drum('y', 0.09, 0.03, [-0.5, C.roof + 0.015, -1.75], P.chassis, 10, 'chassis'), drum('y', 0.065, 0.11, [-0.5, C.roof + 0.085, -1.75], P.lampAmber, 10), drum('y', 0.07, 0.015, [-0.5, C.roof + 0.147, -1.75], P.chassis, 10, 'chassis'));
  for (const x of [-0.58, 0.58]) g.push(tilted(0.52, 0.012, 0.14, -0.2, [x, C.screenHead - 0.03, F + RAKE + 0.14], P.dash, 'crackle'));
  g.push(drum('y', 0.045, 0.02, [0, C.screenHead + 0.03, -2.2], P.lamp, 8));
  panel('roof', g.slice(roof), true);

  // ---- the sides: the corner post and quarter light ahead of the door, the panel behind it ----
  const top = C.screenHead + 0.04;
  // (Her side's panels and the grab rail: one part, `cabSideR`.)
  const side: G[] = [
    span(W - 0.035, W, C.foot, C.belt, F, C.doorFront, P.olive, 'army'),
    span(W - 0.035, W, C.belt, top, C.doorFront - 0.06, C.doorFront, P.olive, 'army'),
    span(W - 0.035, W, C.screenHead - 0.02, top, F + RAKE, C.back, P.olive, 'army'),
    span(W - 0.03, W + 0.008, C.foot - 0.02, C.foot + 0.03, F, C.back, P.oliveDark, 'army'),
    span(W - 0.035, W, C.foot, top, C.doorBack, C.back, P.olive, 'army'),
    span(W, W + 0.008, 2.06, 2.11, C.doorBack + 0.03, C.back - 0.03, P.oliveLight, 'army'),
    ...pipe([[W, 1.9, C.doorBack + 0.07], [W + 0.06, 1.9, C.doorBack + 0.07], [W + 0.06, 2.8, C.doorBack + 0.07], [W, 2.8, C.doorBack + 0.07]], 0.013, P.steel, 4, 'bare'),
  ];
  panel('cabSideR', side, true);
  side.push(
    // The mirror, on a long loop off the corner post.
    ...panel('mirrorR', [
      ...pipe([[W, 2.9, F + 0.1], [W + 0.34, 2.86, F + 0.02], [W + 0.34, 2.3, F + 0.02], [W, 2.26, F + 0.08]], 0.012, P.chassis, 4, 'chassis'),
      span(W + 0.25, W + 0.44, 2.4, 2.78, F - 0.005, F + 0.02, P.chassis, 'chassis'),
      span(W + 0.26, W + 0.43, 2.41, 2.77, F + 0.02, F + 0.024, 0x93a6b0),
    ]),
  );
  g.push(...bothSides(side));
  for (const s of [-1, 1]) {
    const x = s * (W - 0.014);
    glass.push(panel(s > 0 ? 'cabSideR' : 'cabSideL', plate([x, C.belt + 0.02, screenZ(C.belt) + 0.07], [x, C.belt + 0.02, C.doorFront - 0.07], [x, C.screenHead - 0.03, C.doorFront - 0.07], [x, C.screenHead - 0.03, screenZ(C.screenHead) + 0.04], P.glass)));
  }

  // ---- the back wall, with its window ----
  // (One part, `cabBack`, its glass with it.)
  const [wy0, wy1, wx] = [C.belt + 0.05, C.screenHead - 0.12, 0.66];
  const back = g.length;
  g.push(span(-W, W, C.foot, wy0, C.back - 0.035, C.back, P.olive, 'army'), span(-W, W, wy1, top, C.back - 0.035, C.back, P.olive, 'army'));
  for (const s of [-1, 1]) g.push(span(s * wx, s * W, wy0, wy1, C.back - 0.035, C.back, P.olive, 'army'));
  panel('cabBack', g.slice(back), true);
  glass.push(panel('cabBack', plate([-wx, wy0, C.back - 0.018], [wx, wy0, C.back - 0.018], [wx, wy1, C.back - 0.018], [-wx, wy1, C.back - 0.018], P.glass)));

  // ---- the right-hand door: a tall pressed panel, a framed drop window, its handles ----
  const d0 = C.doorFront + 0.008;
  const d1 = C.doorBack - 0.008;
  const dTop = C.screenHead - 0.03;
  const door: G[] = [
    span(W - 0.03, W, C.foot + 0.03, C.belt, d0, d1, P.olive, 'army'),
    span(W - 0.03, W, C.belt, dTop, d0, d0 + 0.05, P.olive, 'army'),
    span(W - 0.03, W, C.belt, dTop, d1 - 0.05, d1, P.olive, 'army'),
    span(W - 0.03, W, dTop - 0.05, dTop, d0, d1, P.olive, 'army'),
    span(W - 0.032, W + 0.004, C.belt - 0.03, C.belt + 0.02, d0, d1, P.oliveDark, 'army'),
    span(W, W + 0.008, 2.06, 2.11, d0 + 0.08, d1 - 0.08, P.oliveLight, 'army'),
    span(W, W + 0.008, 1.76, 1.8, d0 + 0.08, d1 - 0.08, P.oliveLight, 'army'),
    span(W, W + 0.035, 2.24, 2.275, d1 - 0.22, d1 - 0.07, P.steel, 'bare'),
    // Two hinges at the front edge, each a leaf held by two bolts (sim/parts.ts).
    ...[1.8, 2.25].map((y) => span(W, W + 0.012, y, y + 0.08, d0 - 0.004, d0 + 0.1, P.oliveDark, 'army')),
    span(W - 0.038, W - 0.03, C.floor + 0.08, C.belt - 0.08, d0 + 0.07, d1 - 0.07, P.canvasDark, 'canvas'),
    ...pipe([[W - 0.04, 2.16, d0 + 0.25], [W - 0.085, 2.16, d0 + 0.27], [W - 0.085, 2.16, d0 + 0.55], [W - 0.04, 2.16, d0 + 0.57]], 0.011, P.chassis, 4, 'chassis'),
    drum('x', 0.025, 0.02, [W - 0.045, 2.02, d1 - 0.3], P.steel, 6, 'bare'),
  ];
  // The passenger's window is up; the driver's is wound down, its top edge showing.
  const pane = (x: number, y1: number): G => plate([x, C.belt + 0.02, d0 + 0.05], [x, C.belt + 0.02, d1 - 0.05], [x, y1, d1 - 0.05], [x, y1, d0 + 0.05], P.glass);
  const doorGlass = { right: pane(W - 0.012, dTop - 0.05), left: pane(-W + 0.012, C.belt + 0.07) };

  // ---- the dash: a leaning crackle-black board, the dials' binnacle, a shelf to the screen, a cubby and rail for the passenger ----
  g.push(part(new THREE.BoxGeometry(2 * W - 0.1, 0.38, 0.03).rotateX(cab.dash.tilt).translate(...onDash(0, 0, -0.02)), P.dash, 'crackle'));
  g.push(part(new THREE.BoxGeometry(0.72, 0.24, 0.02).rotateX(cab.dash.tilt).translate(...onDash(0.09, 0.07, -0.008)), 0x3a3d38, 'crackle'));
  g.push(part(new THREE.BoxGeometry(0.4, 0.2, 0.008).rotateX(cab.dash.tilt).translate(...onDash(0.92, -0.04, -0.002)), P.black));
  g.push(span(-W + 0.035, W - 0.035, C.screenFoot - 0.05, C.screenFoot - 0.01, F + 0.02, cab.dash.z - 0.03, P.oliveDark, 'army'));
  g.push(...pipe([onDash(0.74, 0.12, 0), onDash(0.74, 0.13, 0.06), onDash(1.1, 0.13, 0.06), onDash(1.1, 0.12, 0)], 0.011, P.chassis, 4, 'chassis'));
  // The shelf under it that the hand throttle and the hoist's lever stand on.
  const sh = cab.handThrottle.pivot;
  g.push(span(sh[0] - 0.14, cab.winch.pivot[0] + 0.15, sh[1] - 0.04, sh[1], sh[2] - 0.1, sh[2] + 0.07, P.dash, 'crackle'));

  // ---- the steering column down to the floor, and the three pedals ----
  const wheel = cab.steering.centre;
  const foot: V3 = [wheel[0], C.floor + 0.02, F + 0.1];
  g.push(rod([wheel[0], wheel[1], wheel[2]], foot, 0.024, P.chassis, 6, 'chassis'));
  const sleeve = new THREE.Vector3(...wheel).lerp(new THREE.Vector3(...foot), 0.45);
  g.push(rod([wheel[0], wheel[1], wheel[2]], [sleeve.x, sleeve.y, sleeve.z], 0.038, P.dash, 8, 'crackle'));
  for (const x of [-0.8, -0.62]) g.push(tilted(0.1, 0.014, 0.09, 0.9, [x, C.floor + 0.2, F + 0.24], P.rubber, 'mat'), rod([x, C.floor + 0.18, F + 0.23], [x, C.floor + 0.02, F + 0.14], 0.012, P.chassis, 4, 'chassis'));
  g.push(tilted(0.075, 0.014, 0.2, 0.62, [-0.34, C.floor + 0.11, F + 0.25], P.rubber, 'mat'));

  // ---- the console down the middle (the levers come up through it), and two sprung seats on pedestals ----
  const top0 = C.floor + 0.12;
  g.push(frontShape([[-0.28, C.floor], [0.38, C.floor], [0.38, top0 - 0.04], [0.33, top0], [-0.23, top0], [-0.28, top0 - 0.04]], F + 0.2, C.back - 0.04, P.oliveDark, 'army'));
  g.push(turned('y', [[top0, 0.075], [top0 + 0.05, 0.06], [top0 + 0.13, 0.025]], [cab.gear.pivot[0], 0, cab.gear.pivot[2]], P.rubber, 8, 'rubber'));
  g.push(span(cab.fourWD.pivot[0] - 0.16, cab.fourWD.pivot[0] + 0.16, top0, top0 + 0.006, cab.fourWD.pivot[2] - 0.06, cab.fourWD.pivot[2] + 0.06, P.steel, 'bare'));
  const hb = cab.handbrake.pivot;
  g.push(span(hb[0] + 0.02, hb[0] + 0.028, top0, top0 + 0.14, hb[2] - 0.16, hb[2] + 0.14, P.steel, 'bare'));
  for (const x of [-0.55, 0.6]) {
    const z = -2.15;
    g.push(span(x - 0.17, x + 0.17, C.floor, C.floor + 0.3, z - 0.16, z + 0.16, P.chassis, 'chassis'));
    g.push(span(x - 0.25, x + 0.25, C.floor + 0.3, C.floor + 0.35, z - 0.25, z + 0.23, P.chassis, 'chassis'));
    g.push(frontShape([[x - 0.26, C.floor + 0.35], [x + 0.26, C.floor + 0.35], [x + 0.26, C.floor + 0.45], [x + 0.21, C.floor + 0.49], [x - 0.21, C.floor + 0.49], [x - 0.26, C.floor + 0.45]], z - 0.26, z + 0.24, P.canvas, 'canvas'));
    g.push(part(new THREE.BoxGeometry(0.52, 0.62, 0.09).rotateX(0.14).translate(x, C.floor + 0.8, z + 0.31), P.canvas, 'canvas'));
    g.push(part(new THREE.BoxGeometry(0.3, 0.16, 0.08).rotateX(0.14).translate(x, C.floor + 1.2, z + 0.36), P.canvasDark, 'canvas'));
  }

  // ---- odds and ends: sun visors, the dome lamp, a fire extinguisher by the passenger's door ----
  g.push(drum('y', 0.055, 0.3, [W - 0.12, C.floor + 0.19, F + 0.24], P.lampRed, 8), ball(0.04, [W - 0.12, C.floor + 0.35, F + 0.24], P.chassis));

  return {
    body: g,
    fixed,
    glass,
    door,
    doorGlass,
    doorHinge: [W + 0.014, 0, d0 - 0.004],
    doorHandles: [
      [W - 0.05, 2.02, d1 - 0.3],
      [W + 0.035, 2.26, d1 - 0.145],
    ],
  };
}
