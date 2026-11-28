import * as THREE from 'three';
import { ENGINE_EYES, GEARBOX_EYES } from '../../sim/parts';
import { CONFIG } from '../../config';
import { part } from '../geometry';
import { PAINT } from './layout';
import { ball, band, bothSides, drum, frontShape, type G, liftEye, panel, panelSince, pipe, rod, sideShape, span, turned } from './shapes';
import { worksOf } from './works';

/**
 * THE WETHERBY DROVER (an original design; CONFIG.vehicles.drover): a six-wheeled forward-
 * control wrecker of the kind of the army's medium and heavy recovery lorries of the 1960s to
 * 80s, drawn for her in REAL METRES on her own layout (design frame: x right, y up from the
 * ground, forward -z). Nothing here is another vehicle's: this file is her frame, her
 * engine, her body and her crane; her cab is view/truck/droverCab.ts.
 *
 * Her measurements: front axle at z = -1.95, the bogie's axles at 2.15 and 3.55 (4.8 m to
 * its middle); 1.28 m tyres on a 2.0 m track; bumper at -3.42, tail at 4.85 (8.3 m); 2.5 m
 * wide; deck at 1.5; cab roof at 3.12.
 *
 * From the cab back: a deep ladder frame; behind the cab the spare wheel, the air cleaner
 * and the exhaust stack; a chequer-plate deck with a locker body each side and the hoist's
 * drum between them; the crane on its slewing ring over the bogie, with a cradle behind the
 * cab that the jib rests in when it is stowed; a stabiliser leg each side by the crane; at
 * the tail a heavy cross member with the towing jaw, two earth spades folded up, and the
 * crane's button box. Under the deck: the fuel tank on her left, the battery box and two
 * air tanks on her right.
 */
const P = PAINT;
const W = worksOf('drover');
const C = CONFIG.vehicles.drover.crane;
const DECK = 1.5;
const HALF = 1.25;
const TAIL = 4.85;
const CAB_BACK = -1.45;
/** Where along her the stabiliser legs stand (design frame z: CONFIG crane.legs.at). */
const LEG_Z = C.legs.at[2];

/**
 * Where the crane's button box is (design frame): the middle of its face, which looks out to
 * her LEFT, on her side behind the bogie, under the deck's edge: from there you see the jib
 * over her tail and her left leg. (Until 18 Nov 2026 it was on her tail, behind the folded
 * earth spade, which hid it: the owner's report. On 21 Nov 2026 it moved forward along her side
 * to 3.95, over the second axle's tyre, to make room for her left leg, which moved behind the bogie.)
 */
export const PENDANT = { x: -HALF - 0.035, y: 1.28, z: 3.95 } as const;
/** The box's face: across it (along her, aft to the right as you face it) and up. */
const BOX = { w: 0.68, below: 0.16, above: 0.2 } as const;
/** The cab-tilt button: on the face of the tilt pump's box, on the frame behind the cab on her left (it faces out). */
export const TILT_BUTTON = [-1.26, 1.22, -0.86] as const;
/** The jib's ram: its foot on the crane's head (from the pivot, in the frame that slews), and where its rod end is on the jib (along it, below its middle). */
export const RAM = { foot: [0, -0.8, 0.42], along: 1.4, drop: 0.2 } as const;

/**
 * The crane's eight buttons: what each sends while it is held, what it says, where it is on
 * the box's face (x across, as you face it, y up, from the box's middle), its colour. Four
 * columns, 16 cm apart: slew, jib, hoist, legs.
 */
export const CRANE_BUTTONS = [
  { channel: 'jibLeft', label: 'Crane: slew to her left (hold)', x: -0.24, y: 0.07, color: 0xc9a227 },
  { channel: 'jibRight', label: 'Crane: slew to her right (hold)', x: -0.24, y: -0.07, color: 0xc9a227 },
  { channel: 'jibUp', label: 'Crane: raise the jib (hold)', x: -0.08, y: 0.07, color: 0x2f5f9a },
  { channel: 'jibDown', label: 'Crane: lower the jib (hold)', x: -0.08, y: -0.07, color: 0x2f5f9a },
  { channel: 'hoistIn', label: 'Crane: hoist, wind in (hold)', x: 0.08, y: 0.07, color: 0x2f6b34 },
  { channel: 'hoistOut', label: 'Crane: hoist, let down (hold)', x: 0.08, y: -0.07, color: 0x8e2b22 },
  { channel: 'legsOut', label: 'Legs: out and down (hold)', x: 0.24, y: 0.07, color: 0xb8b2a2 },
  { channel: 'legsIn', label: 'Legs: up and in (hold)', x: 0.24, y: -0.07, color: 0x5a5a52 },
] as const;
/** The words over each column of the crane's box (x across its face). */
export const CRANE_WORDS: [string, number][] = [['SLEW', -0.24], ['JIB', -0.08], ['HOIST', 0.08], ['LEGS', 0.24]];

/** Everything of her that is fixed to the frame, from the bumper to the tail (not the cab, the engine or the crane's moving parts). */
export function droverParts(): G[] {
  const g: G[] = [];
  const A = CONFIG.vehicles.drover.axles;
  const R = CONFIG.vehicles.drover.wheel.radius;

  // ---- the frame: two deep rails, cross members, the front bumper with its towing jaw ----
  for (const s of [-1, 1]) g.push(span(s * 0.43 - 0.05, s * 0.43 + 0.05, 0.8, 1.1, -3.3, TAIL - 0.1, P.chassis, 'chassis'));
  for (const z of [-3.2, -1.3, 0.1, 1.3, 2.85, 4.4]) g.push(span(-0.48, 0.48, 0.84, 1.04, z - 0.04, z + 0.04, P.chassis, 'chassis'));
  g.push(panel('bumper', span(-1.22, 1.22, 0.82, 1.12, -3.42, -3.3, P.oliveDark, 'army')));
  g.push(span(-0.1, 0.1, 0.9, 1.06, -3.5, -3.42, P.iron, 'machinery'), drum('y', 0.03, 0.22, [0, 0.98, -3.47], P.iron, 6, 'bare'));
  for (const s of [-1, 1]) g.push(part(new THREE.TorusGeometry(0.06, 0.018, 5, 8).rotateX(Math.PI / 2).translate(s * 0.75, 1.12, -3.38), P.iron, 'bare'));

  // ---- a mudguard over each front wheel (the cab stands on it), and the steps up to each door ahead of it ----
  const arch: [number, number][] = [[A.front.z - 0.84, 1.02], [A.front.z - 0.72, 1.38], [A.front.z - 0.46, 1.5], [A.front.z + 0.46, 1.5], [A.front.z + 0.72, 1.38], [A.front.z + 0.84, 1.02]];
  const side: G[] = [
    // (The mudguard and its two stays: a part that comes off, `wingR`. Change set 269.)
    ...panel('wingR', [sideShape(band(arch, 0.03), 0.74, HALF + 0.02, P.olive, 'army'), ...[A.front.z - 0.5, A.front.z + 0.5].map((z) => rod([0.48, 1.0, z], [0.9, 1.44, z], 0.02, P.chassis, 4, 'chassis'))], true),
    // Two steps and their hangers, ahead of the wheel.
    ...[0.62, 1.08].map((y) => span(0.98, HALF + 0.02, y, y + 0.035, -3.14, -2.84, P.chassis, 'chequer')),
    ...[-3.14, -2.84].map((z) => rod([HALF, 0.62, z], [HALF, 1.5, z], 0.016, P.chassis, 4, 'chassis')),
    // The cab's rear bearer and its rubber block, on the frame.
    // (Kept in from the front tyres' sweep on full lock.)
    span(0.36, 0.57, 1.1, 1.52, CAB_BACK - 0.16, CAB_BACK - 0.04, P.chassis, 'chassis'),

    // ---- the deck's edge, a locker body on the deck, the mud flap behind the bogie ----
    // (Cut where her leg's jack stands through it: their outer faces lay together and flickered.)
    span(HALF - 0.03, HALF, DECK - 0.2, DECK, CAB_BACK + 0.1, LEG_Z - 0.1, P.olive, 'army'),
    span(HALF - 0.03, HALF, DECK - 0.2, DECK, LEG_Z + 0.1, TAIL, P.olive, 'army'),
    // (Hollow, three lockers along it: an inner wall, top, ends, the partitions between them and the
    // frame round their doorways. The doors are the view's, on their hinges: CONFIG drover.lockers.)
    // (The locker body comes off whole, its doors with it: `lockersR`, mirrored `lockersL`. Change set 300.)
    ...panel('lockersR', [
      span(0.7, 0.73, DECK, 2.15, 0.05, 2.35, P.olive, 'army'),
      span(0.7, HALF, 2.12, 2.15, 0.05, 2.35, P.olive, 'army'),
      ...[[0.05, 0.11], [0.77, 0.87], [1.53, 1.63], [2.29, 2.35]].map(([a, b]) => span(0.7, HALF, DECK, 2.15, a, b, P.olive, 'army')),
      span(HALF - 0.03, HALF, DECK, 1.53, 0.05, 2.35, P.olive, 'army'),
      span(0.68, HALF + 0.02, 2.15, 2.19, 0.03, 2.37, P.oliveDark, 'army'),
    ]),
    panel('flapR', span(0.74, HALF - 0.02, 0.5, DECK - 0.05, A.rear2.z + R + 0.12, A.rear2.z + R + 0.14, P.rubber, 'rubber')),
    // (Her stabiliser legs move: droverLeg, drawn by view/truckView.ts. Here only the box their beams slide in, under the deck.)
    span(HALF - 0.18, HALF - 0.02, 1.12, 1.36, LEG_Z - 0.13, LEG_Z + 0.13, P.chassis, 'chassis'),
    // An earth spade folded up against the tail, on its two arms; tail lamps.
    span(0.3, 1.12, 1.25, 1.95, TAIL + 0.02, TAIL + 0.07, P.oliveDark, 'army'),
    ...[0.4, 1.0].map((x) => span(x - 0.04, x + 0.04, 1.0, 1.3, TAIL, TAIL + 0.06, P.chassis, 'chassis')),
    drum('z', 0.05, 0.03, [1.12, 1.05, TAIL + 0.015], P.lampRed, 8),
    drum('z', 0.04, 0.03, [0.98, 1.05, TAIL + 0.015], P.lampAmber, 8),
  ];
  g.push(...bothSides(side));

  // ---- behind the cab: the spare wheel in its carrier, the air cleaner, the exhaust stack ----
  g.push(drum('z', R, 0.4, [-0.58, DECK + R + 0.03, -1.18], P.rubber, 16, 'rubber'), drum('z', 0.3, 0.41, [-0.58, DECK + R + 0.03, -1.18], P.olive, 12, 'army'));
  for (const x of [-1.1, -0.06]) g.push(span(x - 0.03, x + 0.03, DECK, DECK + 0.8, -1.42, -0.94, P.chassis, 'chassis'));
  g.push(turned('y', [[DECK, 0.001], [DECK, 0.2], [DECK + 0.05, 0.24], [DECK + 0.6, 0.24], [DECK + 0.68, 0.16], [DECK + 0.74, 0.08], [DECK + 0.74, 0.001]], [0.5, 0, -1.05], P.olive, 12, 'army'));
  g.push(...pipe([[0.5, DECK + 0.74, -1.05], [0.5, DECK + 0.9, -1.05], [0.36, DECK + 0.9, -1.3], [0.2, 1.42, -1.5]], 0.05, P.rubber, 6, 'rubber'));
  const [ex, ey, ez] = CONFIG.vehicles.drover.exhaust;
  g.push(...pipe([[0.3, 1.2, -1.5], [0.9, 1.3, -1.25], [ex, DECK + 0.1, ez]], 0.045, P.exhaust, 6, 'rust'));
  g.push(drum('y', 0.045, ey - DECK - 0.1, [ex, (ey + DECK + 0.1) / 2, ez], P.exhaust, 8, 'rust'), drum('y', 0.11, 0.8, [ex, 2.2, ez], P.exhaust, 10, 'rust'));
  g.push(span(ex - 0.16, ex + 0.16, 1.7, 2.7, ez + 0.13, ez + 0.15, P.chassis, 'chassis'));
  // The cab-tilt pump's box on the frame, her left (its button is a control: view/truckView.ts).
  g.push(span(TILT_BUTTON[0] + 0.01, -1.0, 1.02, 1.4, -1.06, -0.66, P.oliveDark, 'army'), rod([-1.05, 1.02, -0.86], [-0.48, 1.0, -0.86], 0.03, P.chassis, 4, 'chassis'));

  // ---- the deck: bearers on the frame, chequer plate from behind the cab to the tail ----
  // (Over the bogie's tyres they stop inside them: full width, the tyres came up through them.)
  const overTyres = (z: number): boolean => [A.rear, A.rear2].some((a) => Math.abs(z - a.z) < R + 0.12);
  for (let z = -1.2; z < TAIL; z += 0.85) {
    const w = overTyres(z) ? 0.76 : HALF - 0.03;
    g.push(span(-w, w, 1.1, DECK - 0.05, z - 0.05, z + 0.05, P.chassis, 'chassis'));
  }
  g.push(span(-HALF, HALF, DECK - 0.05, DECK, CAB_BACK + 0.06, TAIL, P.oliveDark, 'chequer'));
  // The hoist's drum between the lockers, wound with cable, in its cheeks.
  g.push(drum('x', 0.22, 0.7, [0, DECK + 0.3, 1.25], P.iron, 12, 'machinery'), span(-0.46, 0.46, DECK, DECK + 0.06, 0.9, 1.6, P.chassis, 'chassis'));
  for (const s of [-1, 1]) g.push(drum('x', 0.33, 0.04, [s * 0.37, DECK + 0.3, 1.25], P.chassis, 12, 'chassis'));
  // The cradle the stowed jib lies in, behind the spare wheel.
  for (const s of [-1, 1]) g.push(rod([s * 0.5, DECK, -0.55], [s * 0.2, 2.98, -0.55], 0.035, P.oliveDark, 5, 'army'));
  g.push(span(-0.24, 0.24, 2.94, 3.0, -0.6, -0.5, P.chassis, 'chassis'));
  // The crane's slewing ring on the deck.
  g.push(drum('y', 0.6, 0.12, [C.pivot[0], DECK + 0.06, C.pivot[2]], P.chassis, 18, 'chassis'), drum('y', 0.5, 0.14, [C.pivot[0], DECK + 0.19, C.pivot[2]], P.oliveDark, 18, 'army'));

  // ---- the tail: the cross member, the towing jaw ----
  g.push(span(-HALF, HALF, 0.85, 1.22, TAIL - 0.1, TAIL, P.oliveDark, 'army'));
  g.push(span(-0.1, 0.1, 0.92, 1.08, TAIL, TAIL + 0.12, P.iron, 'machinery'), drum('y', 0.03, 0.22, [0, 1.0, TAIL + 0.08], P.iron, 6, 'bare'));
  // ---- the crane's button box on her left side, under the deck's edge over the bogie, and its hood ----
  g.push(span(PENDANT.x, -HALF + 0.02, PENDANT.y - BOX.below, PENDANT.y + BOX.above - 0.03, PENDANT.z - BOX.w / 2, PENDANT.z + BOX.w / 2, P.chassis, 'chassis'));
  g.push(span(PENDANT.x - 0.07, -HALF + 0.02, PENDANT.y + BOX.above - 0.03, PENDANT.y + BOX.above, PENDANT.z - BOX.w / 2 - 0.02, PENDANT.z + BOX.w / 2 + 0.02, P.oliveDark, 'army'));

  // ---- under the deck: the fuel tank on her left (its cap is a live part), the battery box and two air tanks on her right ----
  const F = W.filler;
  g.push(span(-1.22, -0.62, 0.3, F[1] - 0.02, 0.05, 1.45, P.oliveDark, 'army'));
  for (const z of [0.3, 1.2]) g.push(span(-1.24, -0.6, 0.28, F[1], z - 0.03, z + 0.03, P.chassis, 'chassis'));
  const L = W.locker;
  g.push(span(L.x0, L.x1, L.y0, L.y1 - L.lid, L.z0, L.z1, P.olive, 'army'));
  // (Ending ahead of the bogie's front tyres: centred at 1.3 they ran into them.)
  for (const x of [0.72, 1.02]) g.push(drum('z', 0.13, 0.55, [x, 0.52, 1.2], P.chassis, 10, 'chassis'));
  return g;
}

/**
 * Her engine: a big slow six, drawn for her. Three separate heads in a row, each with its
 * own rocker cover; a shallow sump over the front axle and a deep one behind; a long
 * in-line injection pump on her left with six pipes, the lift pump under it and twin fuel
 * filters at the back; on her right a two-part exhaust manifold, an air compressor, the
 * dynamo and a big starter. The radiator stands at her nose under the cab's floor, the fan
 * behind it; the gearbox runs back under the cab's rear.
 */
/** Her engine's lifting eye (design frame): on top of her middle rocker cover (sim/parts.ts). */
const DROVER_EYE = ENGINE_EYES.drover as [number, number, number];

export function droverEngineParts(): G[] {
  const g: G[] = [];
  const E = W.engine;
  const z0 = -2.75;
  const z1 = -1.42;
  const half = 0.21;
  const [sump, deck, head, top] = [0.92, 1.3, 1.4, 1.48];
  // (Her engine comes off whole, by crane, as far as her gearbox: run 2, P7.)
  let e0 = g.length;
  g.push(span(-0.14, 0.14, 0.84, sump, z0 + 0.06, -1.7, P.engine, 'machinery'), span(-0.17, 0.17, 0.6, sump, -1.66, z1, P.engine, 'machinery'));
  g.push(span(-half, half, sump, deck, z0, z1, P.engine, 'machinery'));
  for (let i = 0; i < 3; i++) {
    const a = z0 + 0.03 + i * 0.435;
    g.push(span(-half + 0.02, half - 0.02, deck, head, a, a + 0.4, P.engine, 'machinery'));
    g.push(frontShape([[-0.13, head], [0.13, head], [0.13, top - 0.03], [0.09, top], [-0.09, top], [-0.13, top - 0.03]], a + 0.02, a + 0.38, P.oliveDark, 'machinery'));
    for (const s of [-1, 1]) g.push(drum('x', 0.03, 0.012, [s * (half + 0.004), 1.12, a + 0.2], P.brass, 6, 'bare'));
  }
  g.push(span(-0.25, 0.25, 0.86, deck - 0.02, z0 - 0.06, z0, P.engine, 'machinery'));
  g.push(drum('z', 0.3, 0.12, [0, 1.02, z1 + 0.05], P.engine, 12, 'machinery'));
  g.push(...liftEye(DROVER_EYE));
  panelSince(g, e0, 'engine');
  // Her gearbox behind it, under the cab's rear: a part of its own, out once the engine is (run 2, P8).
  const gb = g.length;
  g.push(span(-0.17, 0.17, 0.72, 1.12, z1 + 0.1, -0.5, P.engine, 'machinery'), ...liftEye(GEARBOX_EYES.drover as [number, number, number]));
  panelSince(g, gb, 'gearbox');
  // Cooling: the fan's hub and pulleys, two big hoses forward to the radiator (the radiator itself stands with the front panel: droverCab.ts).
  const [fx, fy, fz] = E.fan;
  g.push(drum('z', 0.06, 0.12, [fx, fy, fz + 0.08], P.engine, 8, 'machinery'), drum('z', 0.13, 0.035, [0, 0.98, z0 - 0.09], P.chassis, 10, 'chassis'));
  g.push(...pipe([[0.06, head, z0], [0.12, 1.42, z0 - 0.14], [0.18, 1.42, -3.02]], 0.04, P.rubber, 6, 'rubber'), ...pipe([[-0.16, 1.0, z0 - 0.04], [-0.3, 0.86, z0 - 0.2], [-0.3, 0.8, -3.02]], 0.04, P.rubber, 6, 'rubber'));
  // Her left side: the injection pump with its six pipes, the lift pump, the twin filters, the dipstick.
  const [px, py, pz] = [-0.34, 1.12, -2.1];
  e0 = g.length;
  g.push(span(px - 0.07, px + 0.07, py - 0.12, py + 0.08, pz - 0.28, pz + 0.24, P.engine, 'machinery'), ball(0.09, [px, py, pz + 0.3], P.engine, [0.9, 1, 1], 'machinery'));
  for (let i = 0; i < 6; i++) {
    const uz = pz - 0.24 + i * 0.088;
    const iz = z0 + 0.13 + i * 0.2145;
    g.push(...pipe([[px, py + 0.09, uz], [px + 0.02, head + 0.04, uz], [-half - 0.02, head + 0.05, iz], [-half + 0.05, deck + 0.06, iz]], 0.007, P.steel, 4, 'bare'));
    g.push(drum('y', 0.02, 0.1, [-half + 0.06, deck + 0.07, iz], P.steel, 6, 'bare'));
  }
  panelSince(g, e0, 'engine');
  g.push(ball(0.065, [E.primer[0] + 0.04, E.primer[1], E.primer[2]], P.engine, [0.9, 1, 1], 'machinery'));
  const [bx, by, bz] = E.bleedScrew;
  for (const dz of [0, 0.15]) g.push(turned('y', [[by - 0.24, 0.001], [by - 0.24, 0.045], [by - 0.21, 0.056], [by - 0.05, 0.056]], [bx, 0, bz + dz], P.steel, 10, 'bare'));
  g.push(span(bx - 0.07, bx + 0.07, by - 0.05, by - 0.012, bz - 0.07, bz + 0.22, P.engine, 'machinery'), span(bx + 0.07, -half, by - 0.06, by - 0.02, bz - 0.03, bz + 0.18, P.chassis, 'chassis'));
  g.push(...pipe([[-0.9, 0.7, 0.2], [-0.5, 0.9, -1.3], [E.primer[0] + 0.04, E.primer[1] - 0.05, E.primer[2] + 0.04]], 0.01, P.brass, 4, 'bare'));
  g.push(...pipe([[E.primer[0] + 0.04, E.primer[1] + 0.07, E.primer[2]], [bx + 0.03, by - 0.1, bz - 0.1]], 0.01, P.brass, 4, 'bare'), ...pipe([[bx - 0.02, by - 0.03, bz - 0.06], [px - 0.03, py + 0.12, pz + 0.26]], 0.01, P.brass, 4, 'bare'));
  g.push(rod([E.dipstick[0] + 0.03, 0.94, E.dipstick[2]], [E.dipstick[0], E.dipstick[1], E.dipstick[2]], 0.008, P.steel, 4, 'bare'));
  // Her right side: the exhaust manifold in two parts, the inlet above it, the compressor, the dynamo, the starter.
  e0 = g.length;
  for (const a of [z0 + 0.34, z0 + 0.99]) g.push(drum('z', 0.06, 0.58, [0.31, 1.24, a], P.exhaust, 7, 'rust'));
  for (let i = 0; i < 6; i++) g.push(rod([half - 0.02, deck + 0.04, z0 + 0.13 + i * 0.2145], [0.31, 1.24, z0 + 0.13 + i * 0.2145], 0.035, P.exhaust, 5, 'rust'));
  g.push(...pipe([[0.31, 1.24, -1.75], [0.32, 1.2, -1.52]], 0.05, P.exhaust, 6, 'rust'));
  g.push(drum('z', 0.05, 1.1, [0.3, 1.44, (z0 + z1) / 2], P.engine, 7, 'machinery'));
  g.push(span(0.24, 0.44, 1.0, 1.2, z0 + 0.05, z0 + 0.3, P.engine, 'machinery'), drum('y', 0.07, 0.16, [0.34, 1.28, z0 + 0.17], P.engine, 8, 'machinery'));
  panelSince(g, e0, 'engine');
  g.push(drum('z', 0.08, 0.26, [0.36, 0.98, z0 + 0.5], P.chassis, 8, 'machinery'), panel('starter', drum('z', 0.09, 0.4, [0.33, 0.86, -1.72], P.chassis, 8, 'machinery')));
  g.push(turned('y', [[0.86, 0.001], [0.86, 0.055], [0.9, 0.07], [1.1, 0.07], [1.1, 0.001]], [0.36, 0, -2.1], P.lampAmber, 8, 'machinery'));
  return g;
}

/** Her fan: six broad blades on a boss, about its own shaft (the origin, turning about z). */
export function droverFan(): G[] {
  const r = W.engine.fanRadius;
  const g: G[] = [drum('z', 0.09, 0.06, [0, 0, 0.01], P.engine, 8, 'machinery')];
  for (let i = 0; i < 6; i++) g.push(part(new THREE.BoxGeometry(0.13, r - 0.06, 0.012).translate(0, (r + 0.06) / 2, 0).rotateY(0.4).rotateZ((i / 6) * Math.PI * 2 + 0.3), P.chassis, 'chassis'));
  return g;
}

/**
 * The crane's head: what turns on the slewing ring (its own frame: the jib's pivot at the
 * origin, the jib's side +z). The king post down to the ring, two cheeks the jib pivots
 * between, the oil tank at its back, and the ram's foot.
 */
export function droverCraneHead(): G[] {
  const g: G[] = [];
  const foot = DECK + 0.26 - C.pivot[1];
  g.push(span(-0.24, 0.24, foot, -0.12, -0.26, 0.26, P.olive, 'army'));
  for (const s of [-1, 1]) g.push(span(s * 0.2, s * 0.25, -0.4, 0.24, -0.3, 0.34, P.oliveDark, 'army'), drum('x', 0.1, 0.05, [s * 0.27, 0, 0], P.iron, 8, 'bare'));
  g.push(span(-0.3, 0.3, foot + 0.05, -0.35, -0.72, -0.26, P.oliveDark, 'army'));
  g.push(span(-0.1, 0.1, RAM.foot[1] - 0.08, RAM.foot[1] + 0.08, 0.26, RAM.foot[2] + 0.08, P.chassis, 'chassis'));
  return g;
}

/**
 * Her jib, in its own frame: the pivot at the origin, the jib lying along +z, `length` m to
 * the sheave at its head. A box-section jib in two parts, the outer one the deeper, with the
 * ram's lug under it and the hoist's cable along its top.
 */
export function droverJib(): G[] {
  const g: G[] = [];
  const L = C.length;
  g.push(span(-0.15, 0.15, -0.17, 0.17, -0.3, 2.4, P.olive, 'army'));
  g.push(span(-0.16, 0.16, -0.18, 0.18, 2.3, 2.42, P.oliveDark, 'army'));
  g.push(span(-0.11, 0.11, -0.13, 0.13, 2.4, L - 0.12, P.olive, 'army'));
  g.push(span(-0.07, 0.07, -RAM.drop - 0.07, -0.17, RAM.along - 0.09, RAM.along + 0.09, P.chassis, 'chassis'));
  // The sheave at the head, in its cheeks; the cable along the top.
  g.push(drum('x', 0.15, 0.07, [0, 0, L], P.iron, 10, 'machinery'));
  for (const s of [-1, 1]) g.push(span(s * 0.05 - 0.012, s * 0.05 + 0.012, -0.19, 0.19, L - 0.24, L + 0.18, P.chassis, 'chassis'));
  g.push(rod([0, 0.2, -0.2], [0, 0.16, L - 0.05], 0.011, P.chassis, 4, 'chassis'));
  return g;
}

/**
 * One stabiliser leg (her right one: the view mirrors it for her left), in two moving parts,
 * each about the foot's stowed place (CONFIG crane.legs.at) as the origin:
 *   `beam`: the box beam that slides out sideways from under the deck, and the jack's barrel
 *     on its end (moved out by the beam's travel);
 *   `ram`: the jack's inner leg and its foot plate (moved out with the beam, and down).
 */
export function droverLeg(): { beam: G[]; ram: G[] } {
  const ay = C.legs.at[1];
  const top = DECK + 0.25 - ay;
  const beam: G[] = [
    // The beam: inward far enough to stay in its box under the deck when run right out.
    span(-1.0, 0, 1.15 - ay, 1.33 - ay, -0.07, 0.07, P.oliveDark, 'army'),
    // The jack's barrel, from over the deck's edge down to just above the foot.
    span(-0.08, 0.08, 0.07, top, -0.08, 0.08, P.oliveDark, 'army'),
    span(-0.09, 0.09, top - 0.04, top, -0.09, 0.09, P.chassis, 'chassis'),
  ];
  const ram: G[] = [
    // The inner leg: drawn long enough to stay in the barrel at full drop.
    span(-0.055, 0.055, 0.03, 0.03 + C.legs.drop + 0.1, -0.055, 0.055, P.steel, 'bare'),
    // The foot: a plate on a ball, wide for soft ground.
    span(-0.17, 0.17, -0.03, 0.0, -0.17, 0.17, P.chassis, 'chassis'),
    ball(0.05, [0, 0.02, 0], P.iron, [1, 0.6, 1], 'bare'),
  ];
  return { beam, ram };
}
