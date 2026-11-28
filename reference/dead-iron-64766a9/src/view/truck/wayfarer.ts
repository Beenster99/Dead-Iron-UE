import * as THREE from 'three';
import { ENGINE_EYES, GEARBOX_EYES } from '../../sim/parts';
import { part } from '../geometry';
import { PAINT } from './layout';
import { ball, bothSides, drum, frontShape, type G, liftEye, loft, panel, panelSince, pipe, plate, rod, span, tilted, turned, type V3 } from './shapes';
import { dashPointOf, worksOf } from './works';
import { len2 } from '../../core/math';

/**
 * THE KINTAIL WAYFARER (an original design; CONFIG.vehicles.wayfarer): a big square four-door
 * station wagon 4x4 with a V8, of the kind of the early 1980s Japanese wagons the owner named,
 * drawn in REAL METRES on her own layout (design frame: x right, y up from the ground,
 * forward -z, origin midway between her axles). No maker's name, badge, lettering or exact
 * panels; what is taken from her kind is its character and proportions:
 *
 *   - a long, flat bonnet between flat-topped front wings, the wings carrying small
 *     wheel-arch flares; a wide grille right across the nose of horizontal bars, with a
 *     round headlamp in a square bezel at each end and the indicators under them;
 *   - a wrap-round bright bumper; a raked one-piece screen; a tall square glasshouse,
 *     tucked in a little from the body (tumblehome), with four doors and a long window
 *     behind the rear door each side; a rain gutter right along; a flat roof;
 *   - a split tailgate: a window that lifts, over a door that drops; tall tail lamps at the
 *     corners; the spare wheel slung under her tail;
 *   - plain pale steel wheels with hub caps.
 *
 * Her measurements: 2.73 wheelbase, 1.47 track, 0.80 tyres; 4.74 bumper to bumper, 1.80 wide,
 * 1.82 high; bonnet 1.14, waist 1.22, screen 1.24 to 1.69. Front axle at z = -1.365: the nose
 * 0.72 ahead of it, the bulkhead 0.85 behind.
 *
 * Her ENGINE (`wayfarerEngineParts`) is her own: a V8 diesel, two banks of four with their
 * rocker covers, the inlet manifold in the vee under a round air cleaner, an exhaust
 * manifold down each side, the injection pump low on her left with a pipe to each of the
 * left bank's injectors and the right bank's over the top.
 */
const P = PAINT;
/** Her paint: a faded red, a darker shade for inner panels; pale for the wheels; bright bare metal; dark seats. */
const RED = 0x8c3b2e;
const RED_DARK = 0x5f2a22;
const PALE = 0xd3d4ce;
const BRIGHT = 0xa7abac;
const VINYL = 0x2b2a27;

const K = worksOf('wayfarer');
/** Her body's main lines (design frame, m). */
export const WAYFARER = { half: 0.9, top: 0.85, bumper: -2.13, nose: -2.08, bulk: -0.515, doorF: -0.47, doorB: 0.47, door2: 1.12, tail: 2.62, sill: 0.62, floor: 0.74, wing: 1.12, bonnet: 1.14, waist: 1.22, screenFoot: 1.24, screenHead: 1.69, eave: 1.76, roof: 1.82, axle: 1.365, wheel: 0.4, arch: 0.98 } as const;
const B = WAYFARER;

export function wayfarerParts(): { body: G[]; glass: G[]; door: G[]; doorGlass: { left: G; right: G }; doorHinge: V3; doorHandles: V3[]; lid: { parts: G[]; hinge: V3; handles: V3[] } } {
  const g: G[] = [];
  const glass: G[] = [];
  const H = B.half;
  const T = B.top;
  const a0 = B.wheel + 0.1;

  // ---- the frame, and what hangs under her ----
  for (const s of [-1, 1]) g.push(span(s * 0.38 - 0.04, s * 0.38 + 0.04, 0.44, 0.58, -2.05, 2.55, P.chassis, 'chassis'));
  for (const z of [-1.9, -0.6, 0.6, 1.8, 2.5]) g.push(span(-0.42, 0.42, 0.46, 0.54, z - 0.03, z + 0.03, P.chassis, 'chassis'));
  // The tank under her left side behind the rear wheel (its filler is a live part, through the quarter panel), the battery box under her right (its flap is).
  g.push(span(-0.82, -0.44, 0.34, 0.56, 1.85, 2.4, P.chassis, 'chassis'));
  g.push(rod([-0.8, 0.56, 2.0], [K.filler[0] + 0.03, K.filler[1] - 0.04, K.filler[2]], 0.035, P.chassis, 6, 'chassis'));
  const L = K.locker;
  g.push(span(L.x0, L.x1, L.y0, L.y1 - L.lid, L.z0, L.z1, P.chassis, 'chassis'));
  // Twin exhausts from the two banks, joined under the floor, out at her right rear corner.
  for (const s of [-1, 1]) g.push(...pipe([[s * 0.34, 0.76, -1.1], [s * 0.3, 0.46, -0.6], [0.3, 0.42, 0.2]], 0.026, P.exhaust, 6));
  g.push(drum('z', 0.08, 0.6, [0.42, 0.42, 0.7], P.exhaust, 8), ...pipe([[0.42, 0.42, 1.0], [0.56, 0.42, 1.9], [0.62, 0.42, 2.64]], 0.026, P.exhaust, 6));
  // The spare wheel slung under her tail, in its cradle.
  g.push(drum('y', B.wheel, 0.21, [0, 0.38, 2.22], P.rubber, 16, 'rubber'), drum('y', 0.2, 0.215, [0, 0.38, 2.22], PALE, 12));
  g.push(span(-0.3, 0.3, 0.26, 0.28, 2.0, 2.44, P.chassis, 'chassis'));
  // The roof rack: two rails on the gutters, four bars across (the planks lie on them). It comes off with her roof.
  const rack = g.length;
  for (const s of [-1, 1]) g.push(rod([s * 0.76, 1.86, -0.25], [s * 0.76, 1.86, 2.5], 0.014, P.chassis, 5, 'chassis'));
  for (const z of [-0.2, 0.65, 1.5, 2.45]) {
    g.push(rod([-0.76, 1.86, z], [0.76, 1.86, z], 0.014, P.chassis, 5, 'chassis'));
    for (const s of [-1, 1]) g.push(rod([s * 0.76, 1.86, z], [s * (T - 0.01), B.eave, z], 0.012, P.chassis, 4, 'chassis'));
  }
  panelSince(g, rack, 'roof');

  // ---- the nose: the grille right across, a round lamp in a square bezel at each end, the bumper ----
  // (The nose panel, the grille and the lamps' bezels: one part, `grille`; the headlamps on it are parts of their own.)
  const N = B.nose;
  const nose = g.length;
  g.push(span(-H + 0.02, H - 0.02, 0.62, B.wing, N, N + 0.02, RED, 'army'));
  g.push(span(-0.5, 0.5, 0.8, 1.06, N - 0.012, N, PALE));
  g.push(span(-0.48, 0.48, 0.82, 1.04, N - 0.016, N - 0.012, P.black, 'core'));
  for (let i = 0; i < 6; i++) g.push(span(-0.48, 0.48, 0.835 + i * 0.038, 0.85 + i * 0.038, N - 0.024, N - 0.012, BRIGHT, 'bare'));
  for (const s of [-1, 1]) {
    const [lx, ly] = [s * K.lenses[0][0], K.lenses[0][1]];
    g.push(span(lx - 0.12, lx + 0.12, ly - 0.12, ly + 0.12, N - 0.014, N, PALE));
    // (The headlamp's bright rim and lens: a part that comes off, `lampL` / `lampR`.)
    g.push(...panel(s < 0 ? 'lampL' : 'lampR', [drum('z', 0.1, 0.018, [lx, ly, N - 0.02], BRIGHT, 14, 'bare'), drum('z', K.lensRadius, 0.012, [lx, ly, N - 0.024], P.lamp, 14)]));
    g.push(span(lx - 0.1, lx + 0.1, 0.69, 0.75, N - 0.016, N, P.lampAmber));
  }
  for (const k of g.slice(nose)) if (!k.userData.panel) panel('grille', k, true);
  // The bumper wraps round the corners.
  g.push(...panel('bumper', [
    span(-H - 0.02, H + 0.02, 0.48, 0.64, B.bumper, B.bumper + 0.06, BRIGHT, 'bare'),
    ...[-1, 1].map((s) => span(s * (H - 0.06), s * (H + 0.02), 0.48, 0.64, B.bumper + 0.06, B.bumper + 0.3, BRIGHT, 'bare')),
    span(-0.24, 0.24, 0.5, 0.62, B.bumper - 0.008, B.bumper, P.black),
  ]));
  // A towing eye each side under the bumper (where another truck's hook goes on her: CONFIG towPoints.front).
  for (const s of [-1, 1]) {
    g.push(span(s * 0.42 - 0.03, s * 0.42 + 0.03, 0.42, 0.5, B.bumper + 0.02, B.bumper + 0.2, P.chassis, 'chassis'));
    g.push(part(new THREE.TorusGeometry(0.035, 0.01, 5, 8).rotateX(Math.PI / 2).translate(s * 0.42, 0.45, B.bumper - 0.04), P.iron, 'bare'));
  }

  // ---- the front wings: flat-topped, the bonnet between them, a flare round each arch ----
  const front = -B.axle;
  const back = B.axle;
  const flare = (z0: number, z1: number): G[] => [
    span(H - 0.01, H + 0.035, B.arch - 0.03, B.arch, z0 - 0.03, z1 + 0.03, RED_DARK, 'army'),
    span(H - 0.01, H + 0.035, B.sill + 0.02, B.arch, z0 - 0.035, z0, RED_DARK, 'army'),
    span(H - 0.01, H + 0.035, B.sill + 0.02, B.arch, z1, z1 + 0.035, RED_DARK, 'army'),
  ];
  const side: G[] = [
    // (The front wing, ahead of the door: a part that comes off, `wingR` / `wingL`.)
    ...panel('wingR', [
      span(0.8, H, B.wing - 0.025, B.wing, N, B.bulk, RED, 'army'),
      span(H - 0.02, H, B.arch, B.wing, N, B.bulk, RED, 'army'),
      span(H - 0.02, H, B.sill + 0.02, B.arch, N, front - a0, RED, 'army'),
      span(H - 0.02, H, B.sill, B.arch, front + a0, B.bulk, RED, 'army'),
      span(0.8, H - 0.02, B.arch, B.arch + 0.015, front - a0, front + a0, RED_DARK, 'army'),
      ...flare(front - a0, front + a0),
    ], true),
    // (The engine bay's wall inside it: dark, as an inner wing is, so a wing that has come off shows.
    // Over the wheel it stands above the arch: run down to the sill it passed through the tyre.)
    // (A part of its own, the inner wing: `innerWingR`.)
    ...panel('innerWingR', [
      span(0.78, 0.8, 0.62, B.wing, N, front - a0, P.chassis, 'chassis'),
      span(0.78, 0.8, B.arch, B.wing, front - a0, front + a0, P.chassis, 'chassis'),
      span(0.78, 0.8, 0.62, B.wing, front + a0, B.bulk, P.chassis, 'chassis'),
    ]),
    // A mirror on the wing, well forward, on a stalk.
    ...panel('mirrorR', [
      rod([0.86, B.wing, -1.15], [0.9, 1.34, -1.13], 0.01, P.chassis, 4, 'chassis'),
      span(0.84, 0.96, 1.33, 1.43, -1.135, -1.12, P.chassis, 'chassis'),
      span(0.85, 0.95, 1.34, 1.42, -1.12, -1.117, 0x93a6b0),
    ]),

    // ---- the body's side: sill, the panels between the arches, behind the rear arch ----
    // (Her side from the front door's post to the tail, with the rear door, the glasshouse and the
    // tail lamps: one part, `sideR`. The wheel box inside stays with her floor.)
    ...panel('sideR', [
    span(H - 0.04, H, 0.55, B.sill, B.bulk - 0.25, B.tail - 0.05, RED_DARK, 'army'),
    span(H - 0.02, H, B.sill, B.waist, B.bulk, B.doorF, RED, 'army'),
    span(H - 0.02, H, B.sill, B.waist, B.door2, back - a0, RED, 'army'),
    span(H - 0.02, H, B.arch, B.waist, back - a0, back + a0, RED, 'army'),
    span(H - 0.02, H, B.sill, B.waist, back + a0, B.tail, RED, 'army'),
    ...flare(back - a0, back + a0),
    ], true),
    // (The wheel box inside: its inner wall, top and ends, open under and outboard where the
    // wheel is; drawn solid, the wheel stood inside it.)
    span(0.56, 0.59, B.floor, 1.0, back - 0.44, back + 0.44, RED_DARK, 'army'),
    span(0.56, H - 0.02, 0.97, 1.0, back - 0.44, back + 0.44, RED_DARK, 'army'),
    ...[back - 0.44, back + 0.42].map((z) => span(0.56, H - 0.02, B.floor, 0.97, z, z + 0.02, RED_DARK, 'army')),
    // The rear door: a fixed panel with its seams, a handle, its window frame.
    ...panel('sideR', [
    span(H - 0.01, H + 0.004, B.sill + 0.01, B.waist, B.doorB + 0.01, B.door2 - 0.01, RED, 'army'),
    span(H + 0.004, H + 0.012, B.sill + 0.01, B.waist, B.doorB - 0.006, B.doorB + 0.006, RED_DARK, 'army'),
    span(H + 0.004, H + 0.012, B.sill + 0.01, B.waist, B.door2 - 0.006, B.door2 + 0.006, RED_DARK, 'army'),
    span(H + 0.004, H + 0.025, 1.12, 1.145, B.door2 - 0.16, B.door2 - 0.05, BRIGHT, 'bare'),
    // A pressed line along her side at the lamps' height.
    // (From behind the front door, which carries its own: over it, the two lay together and flickered.)
    span(H, H + 0.006, 0.9, 0.92, B.doorB - 0.04, B.tail - 0.03, RED_DARK, 'army'),
    // The glasshouse: pillars, the rail over the windows, the gutter.
    span(T - 0.02, T, B.waist, B.eave, B.doorB - 0.04, B.doorB + 0.04, RED, 'army'),
    span(T - 0.02, T, B.waist, B.eave, B.door2 - 0.03, B.door2 + 0.09, RED, 'army'),
    span(T - 0.02, T, B.waist, B.eave, B.tail - 0.1, B.tail, RED, 'army'),
    span(T - 0.02, T, B.eave - 0.06, B.eave, B.doorF, B.tail, RED, 'army'),
    span(T - 0.01, T + 0.025, B.eave - 0.01, B.eave + 0.01, -0.3, B.tail, RED_DARK, 'army'),
    // (The glasshouse's foot, tucked in from the body; the front door carries its own.)
    span(T, H, B.waist - 0.01, B.waist, B.doorB - 0.045, B.tail, RED, 'army'),
    // Tall tail lamps at the corners.
    span(0.7, 0.86, 0.72, 1.12, B.tail, B.tail + 0.012, P.lampRed),
    span(0.7, 0.86, 0.94, 1.0, B.tail + 0.012, B.tail + 0.016, P.lampAmber),
    ], true),
    // The rear bumper's corner.
    span(H - 0.06, H + 0.02, 0.46, 0.6, B.tail - 0.2, B.tail + 0.06, BRIGHT, 'bare'),
  ];
  g.push(...bothSides(side));
  for (const s of [-1, 1]) {
    const x = s * (T - 0.012);
    const sd = s > 0 ? 'sideR' : 'sideL';
    glass.push(panel(sd, plate([x, B.waist + 0.02, B.doorB + 0.05], [x, B.waist + 0.02, B.door2 - 0.04], [x, B.eave - 0.06, B.door2 - 0.04], [x, B.eave - 0.06, B.doorB + 0.05], P.glass)));
    glass.push(panel(sd, plate([x, B.waist + 0.02, B.door2 + 0.1], [x, B.waist + 0.02, B.tail - 0.11], [x, B.eave - 0.06, B.tail - 0.11], [x, B.eave - 0.06, B.door2 + 0.1], P.glass)));
  }
  g.push(span(-H, H, 0.46, 0.6, B.tail, B.tail + 0.06, BRIGHT, 'bare'));

  // ---- the bulkhead and the cowl under the screen ----
  g.push(span(-H, H, B.floor - 0.04, B.waist, B.bulk - 0.02, B.bulk, RED, 'army'));
  // (The cowl and its vent: the scuttle, a part. The bulkhead under it stays.)
  g.push(panel('scuttle', span(-H + 0.02, H - 0.02, B.wing, B.screenFoot, B.bulk - 0.2, B.bulk, RED, 'army'), true));
  g.push(panel('scuttle', span(-0.7, 0.7, B.wing + 0.03, B.wing + 0.05, B.bulk - 0.18, B.bulk - 0.05, P.black)));

  // ---- the bonnet: a long flat lid, hinged at the cowl (a part of its own: it lifts) ----
  const sec = (z: number): { z: number; pts: [number, number][] } => ({ z, pts: [[-0.79, B.bonnet - 0.03], [-0.6, B.bonnet], [0.6, B.bonnet], [0.79, B.bonnet - 0.03], [0.79, B.wing - 0.04], [-0.79, B.wing - 0.04]] });
  const lid: G[] = [
    loft([sec(N + 0.01), sec(B.bulk - 0.2)], RED, 'army', { caps: true }),
    span(-0.79, 0.79, B.bonnet - 0.09, B.bonnet - 0.03, N - 0.005, N + 0.01, RED, 'army'),
    ...[-1, 1].map((s) => span(s * 0.3 - 0.04, s * 0.3 + 0.04, B.bonnet, B.bonnet + 0.006, N + 0.15, B.bulk - 0.35, RED_DARK, 'army')),
  ];

  // ---- the windscreen: one raked pane in its frame, the wipers at its foot ----
  const zf = B.bulk - 0.16;
  const zh = B.bulk + 0.18;
  const sz = (y: number): number => zf + ((y - B.screenFoot) / (B.screenHead - B.screenFoot)) * (zh - zf);
  const tilt = Math.atan2(zh - zf, B.screenHead - B.screenFoot);
  const len = len2(zh - zf, B.screenHead - B.screenFoot);
  // (Its frame, pillars and wipers: `screenFrame`, a part; the pane in it another, `screen`.)
  const frame = g.length;
  for (const s of [-1, 1]) g.push(tilted(0.07, len + 0.04, 0.05, tilt, [s * (T - 0.035), (B.screenFoot + B.screenHead) / 2, (zf + zh) / 2], RED, 'army'));
  g.push(span(-T, T, B.screenHead - 0.02, B.eave, zh - 0.03, zh + 0.05, RED, 'army'));
  glass.push(panel('screen', plate([-(T - 0.07), B.screenFoot + 0.03, sz(B.screenFoot + 0.03)], [T - 0.07, B.screenFoot + 0.03, sz(B.screenFoot + 0.03)], [T - 0.07, B.screenHead - 0.03, sz(B.screenHead - 0.03)], [-(T - 0.07), B.screenHead - 0.03, sz(B.screenHead - 0.03)], P.glass)));
  for (const x of [-0.5, 0.05]) g.push(rod([x, B.screenFoot + 0.01, zf - 0.03], [x + 0.36, B.screenFoot + 0.1, sz(B.screenFoot + 0.1) - 0.02], 0.006, P.chassis, 4, 'chassis'));
  panel('screenFrame', g.slice(frame));

  // ---- the roof: flat, its edges rounded down to the gutter ----
  g.push(panel('roof', frontShape([[-T, B.eave], [-T + 0.01, B.roof - 0.02], [-T + 0.06, B.roof], [T - 0.06, B.roof], [T - 0.01, B.roof - 0.02], [T, B.eave]], zh - 0.02, B.tail + 0.005, RED), true));

  // ---- the tail: the drop door below, the lifting window above ----
  // (The drop door and its handle: a part that comes off, `tailgate`.)
  g.push(panel('tailgate', span(-H, H, B.sill, B.waist, B.tail - 0.02, B.tail, RED, 'army'), true));
  g.push(panel('tailgate', span(-0.42, 0.42, 1.0, 1.04, B.tail, B.tail + 0.008, BRIGHT, 'bare')));
  // (The window over the drop door, in its frame: a part, `tailWindow`.)
  const tw = g.length;
  g.push(span(-T + 0.005, T - 0.005, B.waist, B.waist + 0.06, B.tail - 0.02, B.tail, RED, 'army'), span(-T + 0.005, T - 0.005, B.eave - 0.06, B.eave, B.tail - 0.02, B.tail, RED, 'army'));
  for (const s of [-1, 1]) g.push(span(s * 0.72, s * (T - 0.005), B.waist + 0.06, B.eave - 0.06, B.tail - 0.02, B.tail, RED, 'army'));
  panel('tailWindow', g.slice(tw), true);
  glass.push(panel('tailWindow', plate([-0.72, B.waist + 0.06, B.tail - 0.01], [0.72, B.waist + 0.06, B.tail - 0.01], [0.72, B.eave - 0.06, B.tail - 0.01], [-0.72, B.eave - 0.06, B.tail - 0.01], P.glass)));

  // ---- the right-hand front door (the left is its mirror): a plain skin, its window frame, a handle ----
  const d0 = B.doorF + 0.008;
  const d1 = B.doorB - 0.045;
  const dTop = B.eave - 0.06;
  const door: G[] = [
    span(H - 0.025, H + 0.004, B.sill + 0.01, B.waist, d0, d1, RED, 'army'),
    span(H + 0.004, H + 0.01, 0.9, 0.92, d0 + 0.02, d1 - 0.02, RED_DARK, 'army'),
    span(T - 0.02, T + 0.004, B.waist, dTop, d0 + 0.06, d0 + 0.1, RED, 'army'),
    span(T - 0.02, T + 0.004, B.waist, dTop, d1 - 0.035, d1, RED, 'army'),
    span(T - 0.02, T + 0.004, dTop - 0.035, dTop, d0 + 0.06, d1, RED, 'army'),
    span(T, H, B.waist - 0.01, B.waist, d0, d1, RED, 'army'),
    span(H + 0.004, H + 0.025, 1.12, 1.145, d1 - 0.16, d1 - 0.05, BRIGHT, 'bare'),
    // Two hinges at the front edge, each a leaf held by two bolts (sim/parts.ts).
    ...[0.78, 1.06].map((y) => span(H + 0.004, H + 0.012, y, y + 0.06, d0 - 0.03, d0 + 0.07, RED_DARK, 'army')),
    span(H - 0.035, H - 0.025, B.floor + 0.06, B.waist - 0.06, d0 + 0.05, d1 - 0.05, VINYL, 'canvas'),
    ...pipe([[H - 0.035, 1.1, d0 + 0.3], [H - 0.07, 1.1, d0 + 0.32], [H - 0.07, 1.1, d0 + 0.55], [H - 0.035, 1.1, d0 + 0.57]], 0.009, P.chassis, 4, 'chassis'),
  ];
  const pane = (x: number, y1: number): G => plate([x, B.waist + 0.01, d0 + 0.1], [x, B.waist + 0.01, d1 - 0.035], [x, y1, d1 - 0.035], [x, y1, d0 + 0.1], P.glass);
  const doorGlass = { right: pane(T - 0.012, dTop - 0.035), left: pane(-T + 0.012, B.waist + 0.22) };

  // ---- inside: floor and toe board, the tunnel, two front seats and a bench behind ----
  const C = K.cab;
  // (Between the wheel boxes it is narrower: the floor stops at their walls over the rear wheels.)
  g.push(span(-0.56, 0.56, B.floor - 0.04, B.floor, B.bulk, B.tail - 0.02, P.chassis, 'mat'));
  for (const s of [-1, 1]) {
    for (const [z0, z1] of [[B.bulk, B.axle - 0.44], [B.axle + 0.44, B.tail - 0.02]]) g.push(span(s > 0 ? 0.56 : -H + 0.02, s > 0 ? H - 0.02 : -0.56, B.floor - 0.04, B.floor, z0, z1, P.chassis, 'mat'));
  }
  g.push(tilted(2 * H - 0.1, 0.016, 0.26, Math.PI / 4, [0, B.floor + 0.09, B.bulk + 0.1], P.chassis, 'mat'));
  g.push(frontShape([[-0.14, B.floor], [0.34, B.floor], [0.34, 0.77], [0.29, 0.8], [-0.09, 0.8], [-0.14, 0.77]], B.bulk, 0.5, RED_DARK, 'army'));
  for (const x of [-0.42, 0.42]) {
    g.push(span(x - 0.24, x + 0.24, B.floor, 1.0, 0.12, 0.6, VINYL, 'canvas'));
    g.push(part(new THREE.BoxGeometry(0.48, 0.58, 0.1).rotateX(0.16).translate(x, 1.3, 0.66), VINYL, 'canvas'));
    g.push(part(new THREE.BoxGeometry(0.28, 0.14, 0.08).rotateX(0.16).translate(x, 1.66, 0.71), VINYL, 'canvas'));
  }
  // (The bench's base between the wheel boxes, its cushion out over them.)
  g.push(span(-0.54, 0.54, B.floor, 1.0, 0.95, 1.45, VINYL, 'canvas'), ...[-1, 1].map((s) => span(s > 0 ? 0.54 : -0.82, s > 0 ? 0.82 : -0.54, 1.0, 1.05, 0.95, 1.45, VINYL, 'canvas')), part(new THREE.BoxGeometry(1.64, 0.55, 0.1).rotateX(0.14).translate(0, 1.29, 1.5), VINYL, 'canvas'));

  // ---- the dash: a padded top, a hooded binnacle in front of the driver, the dark panel, a glovebox ----
  const D = C.dash;
  const onDash = (x: number, u: number, out = 0.004): V3 => dashPointOf(D, x, u, out);
  g.push(part(new THREE.BoxGeometry(2 * H - 0.08, 0.26, 0.03).rotateX(D.tilt).translate(...onDash(0, 0, -0.016)), P.dash, 'crackle'));
  // (The padded top, from the screen's foot back to the dash's top edge.)
  const topEdge = onDash(0, 0.13, 0);
  g.push(span(-H + 0.03, H - 0.03, topEdge[1] - 0.04, topEdge[1], zf + 0.02, topEdge[2], VINYL, 'canvas'));
  g.push(part(new THREE.BoxGeometry(0.5, 0.05, 0.12).rotateX(D.tilt).translate(...onDash(-0.3, 0.115, 0.05)), VINYL, 'canvas'));
  g.push(part(new THREE.BoxGeometry(0.36, 0.13, 0.006).rotateX(D.tilt).translate(...onDash(0.66, 0.0, -0.001)), 0x3a3a36, 'crackle'));
  const wheel = C.steering.centre;
  g.push(rod([wheel[0], wheel[1], wheel[2]], [wheel[0], 0.9, B.bulk + 0.02], 0.017, P.chassis, 6, 'chassis'));
  for (const x of [-0.56, -0.42]) g.push(tilted(0.07, 0.012, 0.06, 0.9, [x, 0.92, B.bulk + 0.14], P.rubber, 'mat'), rod([x, 0.91, B.bulk + 0.13], [x, 0.78, B.bulk + 0.05], 0.009, P.chassis, 4, 'chassis'));
  g.push(tilted(0.055, 0.012, 0.15, 0.62, [-0.27, 0.86, B.bulk + 0.14], P.rubber, 'mat'));
  g.push(turned('y', [[0.8, 0.055], [0.84, 0.045], [0.89, 0.02]], [C.gear.pivot[0], 0, C.gear.pivot[2]], P.rubber, 8, 'rubber'));
  g.push(span(C.range.pivot[0] - 0.05, C.diffLock.pivot[0] + 0.05, 0.8, 0.8 + 0.005, C.range.pivot[2] - 0.05, C.range.pivot[2] + 0.05, BRIGHT, 'bare'));
  // The shelf the hand throttle and the winch lever stand on, hung from the dash's lower edge on two straps (the cab study:
  // right of the wheel's rim and of the gear knob's swing).
  const sh = C.handThrottle.pivot;
  const lip = onDash(0, -0.13, 0);
  g.push(span(sh[0] - 0.07, C.winch.pivot[0] + 0.07, sh[1] - 0.03, sh[1], sh[2] - 0.08, sh[2] + 0.06, P.dash, 'crackle'));
  for (const x of [sh[0] - 0.06, C.winch.pivot[0] + 0.06]) g.push(span(x - 0.008, x + 0.008, sh[1] - 0.03, lip[1], sh[2] - 0.08, sh[2] - 0.065, P.chassis, 'chassis'));
  g.push(drum('y', 0.04, 0.22, [0.74, 0.86, B.bulk + 0.08], P.lampRed, 8), ball(0.03, [0.74, 0.98, B.bulk + 0.08], P.chassis));

  return {
    body: g,
    glass,
    door,
    doorGlass,
    doorHinge: [H + 0.012, 0, d0 - 0.002],
    doorHandles: [
      [H - 0.06, 1.1, d0 + 0.43],
      [H + 0.03, 1.13, d1 - 0.1],
    ],
    lid: { parts: lid, hinge: [0, B.bonnet - 0.01, B.bulk - 0.2], handles: [[0, B.bonnet, N + 0.1], [-0.79, 1.1, -1.6], [0.79, 1.1, -1.6]] },
  };
}

/** Her V8: two banks of four at a vee, under the bonnet; its worked parts where her works say. */
/** Her engine's lifting eye (design frame): on her inlet manifold, in the vee, ahead of the air cleaner (sim/parts.ts). */
const WAYFARER_EYE = ENGINE_EYES.wayfarer as [number, number, number];

export function wayfarerEngineParts(): G[] {
  const g: G[] = [];
  const E = K.engine;
  const z0 = -1.72;
  const z1 = -0.95;
  const vee = 0.55;
  // The block: a deep crankcase and sump, the two banks leaning out, each with its head and rocker cover.
  // (Her engine comes off whole, by crane, as far as her gearbox: run 2, P7.)
  const e0 = g.length;
  g.push(span(-0.2, 0.2, 0.5, 0.82, z0 + 0.04, z1, P.engine, 'machinery'), span(-0.14, 0.14, 0.42, 0.52, -1.5, z1, P.engine, 'machinery'));
  for (const s of [-1, 1]) {
    const parts = [
      new THREE.BoxGeometry(0.2, 0.26, z1 - z0 - 0.04).translate(0, 0.13, 0),
      new THREE.BoxGeometry(0.19, 0.06, z1 - z0 - 0.08).translate(0, 0.29, 0),
    ];
    for (const [i, geo] of parts.entries()) {
      geo.rotateZ(-s * vee).translate(s * 0.16, 0.8, (z0 + z1) / 2);
      g.push(part(geo, i === 1 ? RED_DARK : P.engine, 'machinery'));
    }
    // Four injectors along the bank's top edge, the exhaust manifold down its outside.
    for (let k = 0; k < 4; k++) {
      const z = z0 + 0.12 + k * 0.17;
      g.push(drum('y', 0.014, 0.06, [s * 0.27, 1.02, z], P.steel, 6, 'bare'));
      g.push(rod([s * 0.32, 0.82, z], [s * 0.36, 0.76, z], 0.022, P.exhaust, 5, 'rust'));
    }
    g.push(drum('z', 0.035, z1 - z0 - 0.1, [s * 0.36, 0.76, (z0 + z1) / 2], P.exhaust, 7, 'rust'));
  }
  // The inlet manifold in the vee, the round air cleaner on top of it.
  g.push(span(-0.08, 0.08, 0.9, 1.0, z0 + 0.06, z1 - 0.06, P.engine, 'machinery'));
  g.push(turned('y', [[1.0, 0.001], [1.0, 0.17], [1.02, 0.19], [1.09, 0.19], [1.1, 0.17], [1.1, 0.001]], [0, 0, -1.3], P.black));
  g.push(drum('y', 0.03, 0.03, [0, 1.11, -1.3], BRIGHT, 8, 'bare'));
  // The timing case, the fan's hub and the crank's pulley, the bellhousing and gearbox behind.
  g.push(span(-0.22, 0.22, 0.56, 0.98, z0 - 0.05, z0, P.engine, 'machinery'));
  const [fx, fy, fz] = E.fan;
  g.push(drum('z', 0.04, 0.08, [fx, fy, fz + 0.05], P.engine, 8, 'machinery'), drum('z', 0.08, 0.025, [0, 0.66, z0 - 0.07], P.chassis, 10, 'chassis'));
  g.push(drum('z', 0.22, 0.12, [0, 0.66, z1 + 0.03], P.engine, 12, 'machinery'));
  g.push(...liftEye(WAYFARER_EYE));
  panelSince(g, e0, 'engine');
  // Her gearbox behind it: a part of its own, out once the engine is (run 2, P8).
  const gb = g.length;
  g.push(span(-0.12, 0.12, 0.52, 0.78, z1 + 0.09, -0.2, P.engine, 'machinery'), ...liftEye(GEARBOX_EYES.wayfarer as [number, number, number]));
  panelSince(g, gb, 'gearbox');
  // Cooling: the radiator behind the grille, its header (the cap is a live part), two hoses.
  const rz = -1.97;
  g.push(...panel('radiator', [
    span(-0.42, 0.42, 0.6, 1.06, rz - 0.03, rz + 0.03, P.black, 'core'),
    span(-0.44, 0.44, 1.06, 1.1, rz - 0.04, rz + 0.04, P.chassis, 'machinery'),
    span(-0.44, 0.44, 0.56, 0.6, rz - 0.04, rz + 0.04, P.chassis, 'machinery'),
    drum('y', 0.026, 0.02, [E.radiatorCap[0], 1.1, E.radiatorCap[2]], P.chassis, 6, 'machinery'),
  ]));
  g.push(...pipe([[0.06, 0.98, z0], [0.14, 1.04, rz + 0.04]], 0.024, P.rubber, 6, 'rubber'), ...pipe([[-0.14, 0.62, z0 - 0.02], [-0.26, 0.64, rz + 0.04]], 0.024, P.rubber, 6, 'rubber'));
  // Her left side: the injection pump low on the block, its pipes up to the injectors, the lift pump, the filter on the cowl.
  g.push(span(-0.4, -0.3, 0.76, 0.94, -1.42, -1.04, P.engine, 'machinery'), ball(0.06, [-0.35, 0.86, -0.98], P.engine, [0.9, 1, 1], 'machinery'));
  for (let k = 0; k < 8; k++) {
    const s = k < 4 ? -1 : 1;
    const z = z0 + 0.12 + (k % 4) * 0.17;
    g.push(...pipe([[-0.35, 0.95, -1.38 + k * 0.045], [s < 0 ? -0.32 : -0.05, 1.08, z], [s * 0.27, 1.05, z]], 0.005, P.steel, 4, 'bare'));
  }
  g.push(ball(0.045, [E.primer[0] + 0.04, E.primer[1], E.primer[2]], P.engine, [0.9, 1, 1], 'machinery'));
  const [bx, by, bz] = E.bleedScrew;
  g.push(turned('y', [[by - 0.2, 0.001], [by - 0.2, 0.042], [by - 0.17, 0.052], [by - 0.05, 0.052]], [bx, 0, bz], P.steel, 10, 'bare'));
  g.push(span(bx - 0.06, bx + 0.06, by - 0.05, by - 0.012, bz - 0.06, bz + 0.06, P.engine, 'machinery'));
  g.push(...pipe([[-0.6, 0.56, 1.9], [-0.42, 0.6, -0.5], [E.primer[0] + 0.04, E.primer[1] - 0.03, E.primer[2] + 0.03]], 0.007, P.brass, 4, 'bare'));
  g.push(...pipe([[E.primer[0] + 0.04, E.primer[1] + 0.05, E.primer[2]], [bx + 0.03, by - 0.08, bz - 0.08]], 0.007, P.brass, 4, 'bare'), ...pipe([[bx - 0.03, by - 0.03, bz - 0.05], [-0.36, 0.95, -1.06]], 0.007, P.brass, 4, 'bare'));
  g.push(rod([E.dipstick[0] + 0.04, 0.6, E.dipstick[2]], [E.dipstick[0], E.dipstick[1], E.dipstick[2]], 0.006, P.steel, 4, 'bare'));
  // Her right side: the alternator, the starter low behind.
  g.push(drum('z', 0.06, 0.15, [0.28, 0.74, -1.66], P.chassis, 8, 'machinery'), panel('starter', drum('z', 0.06, 0.24, [0.24, 0.56, -0.92], P.chassis, 8, 'machinery')));
  return g;
}

/** Her fan: seven blades on a boss, about its own shaft (the origin, turning about z). */
export function wayfarerFan(): G[] {
  const r = K.engine.fanRadius;
  const g: G[] = [drum('z', 0.05, 0.04, [0, 0, 0.01], P.engine, 8, 'machinery')];
  for (let i = 0; i < 7; i++) g.push(part(new THREE.BoxGeometry(0.075, r - 0.035, 0.01).translate(0, (r + 0.035) / 2, 0).rotateY(0.35).rotateZ((i / 7) * Math.PI * 2 + 0.2), P.chassis, 'chassis'));
  return g;
}
