import * as THREE from 'three';
import { ENGINE_EYES, GEARBOX_EYES } from '../../sim/parts';
import { part } from '../geometry';
import { PAINT } from './layout';
import { ball, bothSides, drum, frontShape, type G, liftEye, loft, panel, panelSince, pipe, plate, rod, sideShape, span, tilted, turned, type V3 } from './shapes';
import { dashPointOf, worksOf } from './works';
import { len2 } from '../../core/math';

/**
 * THE LOCHABER SCOUT (an original design; CONFIG.vehicles.scout): a short-wheelbase utility
 * 4x4, drawn for her in REAL METRES on her own layout (design frame: x right, y up from the
 * ground, forward -z, origin midway between her axles). Restyled (owner, 27 Nov 2026: "should
 * look much more like a series 2") in the character of the British utility 4x4s of the early
 * 1960s: flat panels, flat wings, a flat bonnet, a split screen, barrel sides. No maker's name,
 * badge or lettering, and not a copy of any one vehicle's panels:
 *
 *   - FLAT-TOPPED front WINGS, a flat outer face with a squared arch, a flat front face
 *     carrying a small side lamp and indicator; the bonnet stands a hand's width above them;
 *   - a flat FRONT PANEL between the wings with a keystone mesh grille in its middle and the
 *     two headlamps RECESSED in it either side, each in a bright ring; a painted channel bumper;
 *   - a FLAT BONNET, square in plan; the spare wheel on the tail door, or lying on the bonnet
 *     (`works.spare`, or `?spare=bonnet`: it hides the ground ahead of the driver);
 *   - a SPLIT, upright, flat windscreen: two panes and a middle bar, the wipers hung from its
 *     head; two flap vents in the scuttle under it;
 *   - BARREL SIDES: below the waist her sides and doors bow out (widest about the door's
 *     middle) and tuck in at the sill (`BARREL`); a squared rear arch with rounded corners;
 *   - plain doors on outside hinges, their tops two sliding panes; a hard top with a pale
 *     roof and side windows; a tail door;
 *   - tyres that stand out beyond the body, on plain pale steel wheels.
 *
 * Her measurements: 2.28 wheelbase, 1.42 track, 0.80 tyres; 3.80 bumper to spare, 1.60 over
 * the body (1.68 over the wings and barrel), 1.95 high; bonnet 1.17, wings 1.00, waist 1.24, screen
 * 1.30 to 1.78. Front axle at z = -1.14: the nose 0.58 ahead of it, the bulkhead 0.64 behind.
 *
 * Her ENGINE is her own too (`scoutEngineParts`): a four-cylinder diesel under the bonnet,
 * with its working parts where her works say (view/truck/works.ts).
 */
const P = PAINT;
/** Her paint: sand, a darker shade for inner panels, the pale of her roof, surround and wheels; bright bare metal; dark seats. */
const SAND = 0xbcae8a;
const SAND_DARK = 0x8f8468;
const PALE = 0xe2ddcb;
const BRIGHT = 0xa4a9aa;
const VINYL = 0x2c2f2a;

const W = worksOf('scout');
/** Where her spare rides: her works' choice, or `?spare=bonnet` / `?spare=tail` in the address (to compare the two). */
const SPARE: 'bonnet' | 'tail' = ((): 'bonnet' | 'tail' => {
  const asked = typeof location === 'undefined' ? null : new URLSearchParams(location.search).get('spare');
  return asked === 'bonnet' || asked === 'tail' ? asked : (W.spare ?? 'tail');
})();
/** Her body's main lines (design frame, m). */
export const SCOUT = { half: 0.8, wing: 0.84, nose: -1.72, bulk: -0.5, doorF: -0.46, doorB: 0.42, rear: 1.8, sill: 0.6, floor: 0.66, wingTop: 1.0, waist: 1.24, screenFoot: 1.3, screenHead: 1.78, eave: 1.8, roof: 1.95, axle: 1.14, wheel: 0.4 } as const;
const B = SCOUT;
/** Her front wheel's arch: the axle's z, how far either side of it a tyre on full lock sweeps, and the height a tyre on a closing spring stays under. */
const ARCH = { front: -1.14, reach: 0.48, over: 0.92 } as const;
/** The bonnet's half-width and its top, at the nose and at the bulkhead (square in plan, nearly flat), and the height of its lower edge (the front panel's top; the inner wings' too). */
const BONNET = { front: { half: 0.485, top: 1.15 }, rear: { half: 0.485, top: 1.17 }, foot: 1.08 };
/**
 * Her BARREL SIDE, as (height, outer x) from the sill to the waist: the side bows out about the
 * door's middle and tucks in at the sill. Its inside is flat at `inner` (or `skin` inside the
 * outer face where that is nearer): where her tail door and floor meet it.
 */
const BARREL = { pts: [[0.6, 0.776], [0.68, 0.808], [0.78, 0.826], [0.9, 0.834], [1.02, 0.83], [1.13, 0.818], [1.235, 0.8]] as [number, number][], inner: 0.79, skin: 0.012, n: 7 };
/** The barrel's outer x at height y. */
function barrelX(y: number): number {
  const p = BARREL.pts;
  if (y <= p[0][0]) return p[0][1];
  for (let i = 1; i < p.length; i++) {
    if (y <= p[i][0]) {
      const t = (y - p[i - 1][0]) / (p[i][0] - p[i - 1][0]);
      return p[i - 1][1] + t * (p[i][1] - p[i - 1][1]);
    }
  }
  return p[p.length - 1][1];
}
/** Her barrel side's cross-section (x, y) from y0 up to y1 (right side; `out` moves it outboard): the outer face up, the flat inside back down. Always the same number of points, for `loft`. */
function barrelSection(y0: number, y1: number, out = 0): [number, number][] {
  const outer: [number, number][] = [];
  for (let i = 0; i < BARREL.n; i++) {
    const y = y0 + ((y1 - y0) * i) / (BARREL.n - 1);
    outer.push([barrelX(y) + out, y]);
  }
  const inner = outer.map(([x, y]) => [Math.min(BARREL.inner + out, x - BARREL.skin), y] as [number, number]).reverse();
  return [...outer, ...inner];
}
/** A stretch of barrel side from z0 to z1, between heights y0 and y1. */
const barrel = (y0: number, y1: number, z0: number, z1: number, color: number, out = 0): G => frontShape(barrelSection(y0, y1, out), z0, z1, color, 'army');

/**
 * Her rear wheel's arch as (z, height of the barrel's foot) along her, from 0.4 ahead of the
 * rear axle to 0.4 behind: square, its top at 0.94 (a tyre on a closing spring stays under it,
 * as under the old chamfered arch), its two upper corners rounded.
 */
function rearArch(axle: number): [number, number][] {
  const [half, top, r] = [0.4, 0.94, 0.1];
  const out: [number, number][] = [];
  for (let i = 0; i <= 4; i++) {
    const a = (Math.PI / 2) * (i / 4);
    out.push([axle - half + r - r * Math.cos(a), top - r + r * Math.sin(a)]);
  }
  for (let i = 4; i >= 0; i--) {
    const a = (Math.PI / 2) * (i / 4);
    out.push([axle + half - r + r * Math.cos(a), top - r + r * Math.sin(a)]);
  }
  return out;
}

export function scoutParts(): { body: G[]; glass: G[]; tailGlass?: G; tailHinge?: V3; tailHandle?: V3; door: G[]; doorGlass: { left: G; right: G }; doorHinge: V3; doorHandles: V3[]; lid: { parts: G[]; hinge: V3; handles: V3[]; open?: number } } {
  const g: G[] = [];
  const glass: G[] = [];
  const H = B.half;
  const back = B.axle;

  // ---- the frame, bumper and what hangs under her ----
  for (const s of [-1, 1]) {
    g.push(span(s * 0.3 - 0.035, s * 0.3 + 0.035, 0.42, 0.54, -1.84, 1.76, P.chassis, 'chassis'));
    g.push(span(s * 0.46 - 0.02, s * 0.46 + 0.02, 0.5, 0.58, -1.86, -1.76, P.chassis, 'chassis'));
  }
  for (const z of [-1.6, -0.4, 0.75, 1.7]) g.push(span(-0.34, 0.34, 0.44, 0.52, z - 0.03, z + 0.03, P.chassis, 'chassis'));
  // (A plain channel, painted: no bright metal on her front but the lamp rings.)
  g.push(panel('bumper', span(-0.86, 0.86, 0.5, 0.6, -1.9, -1.855, P.chassis, 'chassis')));
  for (const s of [-1, 1]) g.push(part(new THREE.TorusGeometry(0.035, 0.01, 5, 8).rotateX(Math.PI / 2).translate(s * 0.34, 0.6, -1.88), P.iron, 'bare'));
  // A small drum winch behind the bumper, its fairlead in the bumper's middle.
  g.push(drum('x', 0.07, 0.26, [0, 0.6, -1.8], P.iron, 8, 'machinery'), span(-0.06, 0.06, 0.55, 0.65, -1.915, -1.9, P.iron, 'bare'));
  // The fuel tank under her left side, its filler spout out through the body behind the door (the cap is a live part).
  // (Ending ahead of the rear tyre: to z 1.0 it ran into it.)
  g.push(span(-0.72, -0.4, 0.32, 0.56, 0.3, 0.72, P.chassis, 'chassis'));
  g.push(rod([-0.7, 0.56, 0.62], [W.filler[0], W.filler[1] - 0.02, W.filler[2]], 0.035, P.chassis, 6, 'chassis'));
  // The battery box under her right side (its flap and the batteries are live parts).
  const L = W.locker;
  g.push(span(L.x0, L.x1, L.y0, L.y1 - L.lid, L.z0, L.z1, P.chassis, 'chassis'));
  // The exhaust: down from the manifold, a silencer under the floor, out at her right rear corner.
  // (Inboard of the rear wheel, by the frame: under the wheel box the silencer stood in the tyre.)
  g.push(...pipe([[0.22, 0.6, -0.8], [0.42, 0.42, 0.0], [0.42, 0.4, 1.6], [0.6, 0.4, 1.86]], 0.024, P.exhaust, 6));
  g.push(drum('z', 0.07, 0.45, [0.43, 0.41, 0.95], P.exhaust, 8));
  // Two bars across the roof for the planks (on her roof: they come off with it, `roof`).
  const bars = g.length;
  for (const z of [0.0, 1.25]) {
    g.push(rod([-0.82, 1.985, z], [0.82, 1.985, z], 0.014, P.chassis, 5, 'chassis'));
    for (const s of [-1, 1]) g.push(rod([s * 0.8, 1.985, z], [s * 0.79, 1.8, z], 0.012, P.chassis, 4, 'chassis'));
  }
  panel('roof', g.slice(bars));

  // ---- the front wings: flat-topped boxes over the wheels, the bonnet standing above them ----
  // (Their outer face is flat with a squared arch: as far fore and aft of the axle as a tyre on full
  // lock sweeps, `ARCH.reach`, and as high as a tyre on a closing spring reaches, `ARCH.over`.)
  const WT = B.wingTop;
  const [a0, a1] = [ARCH.front - ARCH.reach, ARCH.front + ARCH.reach];
  const wingFace: [number, number][] = [[B.nose, 0.62], [a0, 0.62], [a0, ARCH.over - 0.08], [a0 + 0.03, ARCH.over - 0.02], [a0 + 0.08, ARCH.over], [a1 - 0.08, ARCH.over], [a1 - 0.03, ARCH.over - 0.02], [a1, ARCH.over - 0.08], [a1, B.sill], [B.bulk, B.sill], [B.bulk, WT - 0.004], [B.nose, WT - 0.004]];
  const side: G[] = [
    ...panel('wingR', [
      // Its flat top, its outer face and its flat front.
      span(0.5, B.wing, WT - 0.025, WT, B.nose + 0.003, B.bulk, SAND, 'army'),
      sideShape(wingFace, B.wing - 0.02, B.wing, SAND, 'army'),
      span(0.5, B.wing - 0.003, 0.62, WT - 0.004, B.nose, B.nose + 0.02, SAND, 'army'),
      // A beading along the top's outer edge.
      span(B.wing - 0.006, B.wing + 0.008, WT - 0.012, WT + 0.006, B.nose + 0.01, B.bulk - 0.01, SAND, 'army'),
      // The side lamp and the indicator on the wing's front, each on a bright base.
      drum('z', 0.042, 0.014, [0.67, 0.9, B.nose - 0.007], BRIGHT, 10, 'bare'),
      drum('z', 0.033, 0.02, [0.67, 0.9, B.nose - 0.018], P.lamp, 10),
      drum('z', 0.042, 0.014, [0.67, 0.78, B.nose - 0.007], BRIGHT, 10, 'bare'),
      drum('z', 0.033, 0.02, [0.67, 0.78, B.nose - 0.018], P.lampAmber, 10),
    ], true),
    // The engine bay's wall inside the wing: over the wheel it stops above the tyre (a tyre on
    // full lock sweeps in nearly to the frame, and came through it).
    // (A part of its own, the inner wing: `innerWingR`.)
    ...panel('innerWingR', [
      // (Up to the bonnet's foot: above the wing's top it is the step the bonnet stands on.)
      span(0.47, 0.5, 0.6, BONNET.foot - 0.005, B.nose + 0.02, ARCH.front - ARCH.reach, SAND_DARK, 'army'),
      span(0.47, 0.5, ARCH.over, BONNET.foot - 0.005, ARCH.front - ARCH.reach, ARCH.front + ARCH.reach, SAND_DARK, 'army'),
      span(0.47, 0.5, 0.6, BONNET.foot - 0.005, ARCH.front + ARCH.reach, B.bulk, SAND_DARK, 'army'),
    ], true),
    // The step under the door, on two hangers, joining the wing's foot.
    span(0.7, 0.9, 0.5, 0.53, B.bulk - 0.06, B.doorB, P.chassis, 'chequer'),
    ...[-0.3, 0.3].map((z) => rod([0.34, 0.5, z], [0.86, 0.51, z], 0.014, P.chassis, 4, 'chassis')),
    // The mirror, on an arm off the door's hinge post.
    ...panel('mirrorR', [
      rod([H, 1.32, B.doorF + 0.02], [H + 0.2, 1.4, B.doorF - 0.02], 0.01, P.chassis, 4, 'chassis'),
      span(H + 0.13, H + 0.29, 1.33, 1.5, B.doorF - 0.04, B.doorF - 0.02, P.chassis, 'chassis'),
      span(H + 0.14, H + 0.28, 1.34, 1.49, B.doorF - 0.02, B.doorF - 0.016, 0x93a6b0),
    ]),

    // ---- the body's side: the cowl ahead of the door, the sill, the barrel side with its squared rear arch ----
    // (Her side from the cowl to the tail, with the upper side, its window, gutter and lamps: one part,
    // `sideR`. The wheel box and bench inside stay with her floor.)
    ...panel('sideR', [
    barrel(B.sill, BARREL.pts[BARREL.pts.length - 1][0], B.bulk, B.doorF, SAND),
    span(H - 0.02, H, BARREL.pts[BARREL.pts.length - 1][0], B.screenFoot, B.bulk, B.doorF, SAND, 'army'),
    // (The sill stops at the rear wheel's arch: run on through, it passed through the tyre.)
    span(H - 0.075, H - 0.025, 0.555, B.sill, B.bulk - 0.2, back - 0.4, SAND_DARK, 'army'),
    span(H - 0.075, H - 0.025, 0.555, B.sill, back + 0.4, B.rear - 0.003, SAND_DARK, 'army'),
    // (The barrel ahead of and behind the arch; over the arch, a loft whose foot follows the arch's
    // rounded corners. Its back end stops 3 mm short of her tail: the tail door's face is there.)
    barrel(B.sill, BARREL.pts[BARREL.pts.length - 1][0], B.doorB, back - 0.4, SAND),
    barrel(B.sill, BARREL.pts[BARREL.pts.length - 1][0], back + 0.4, B.rear - 0.003, SAND),
    loft(rearArch(back).map(([z, y]) => ({ z, pts: barrelSection(y, BARREL.pts[BARREL.pts.length - 1][0]) })), SAND, 'army', { caps: true }),
    ], true),
    // (The wheel box inside, and a bench along it. Hollow: its inner wall, its top and its two
    // ends, open under and outboard where the wheel is; drawn solid, the wheel stood inside it.)
    span(0.46, 0.49, B.floor, 0.97, back - 0.42, back + 0.42, SAND_DARK, 'army'),
    span(0.46, H - 0.02, 0.94, 0.97, back - 0.42, back + 0.42, SAND_DARK, 'army'),
    ...[back - 0.42, back + 0.4].map((z) => span(0.46, H - 0.02, B.floor, 0.94, z, z + 0.02, SAND_DARK, 'army')),
    span(0.46, H - 0.03, 0.97, 1.02, B.doorB + 0.1, B.rear - 0.06, VINYL, 'canvas'),
    // The upper side: the posts, the rail over the window, a pressed line along the waist.
    ...panel('sideR', [
    span(H - 0.03, H - 0.01, B.waist, B.eave, B.doorB, B.doorB + 0.08, SAND, 'army'),
    span(H - 0.03, H - 0.01, B.waist, B.eave, B.rear - 0.12, B.rear, SAND, 'army'),
    span(H - 0.03, H - 0.01, B.waist, B.waist + 0.07, B.doorB, B.rear, SAND, 'army'),
    span(H - 0.03, H - 0.01, B.eave - 0.08, B.eave, B.bulk, B.rear, SAND, 'army'),
    // The capping along the barrel's top.
    span(H - 0.025, H + 0.012, B.waist - 0.012, B.waist + 0.012, B.doorB, B.rear - 0.003, SAND, 'army'),
    // The gutter under the roof's edge.
    span(H - 0.01, H + 0.025, B.eave - 0.012, B.eave + 0.008, B.bulk + 0.02, B.rear + 0.01, PALE),
    // Tail lamps at the corner.
    drum('z', 0.036, 0.03, [0.7, 0.98, B.rear + 0.012], P.lampRed, 8),
    drum('z', 0.036, 0.03, [0.7, 1.08, B.rear + 0.012], P.lampAmber, 8),
    ], true),
    // A short bumper bar at each rear corner.
    span(0.36, 0.82, 0.48, 0.57, B.rear, B.rear + 0.05, BRIGHT, 'bare'),
  ];
  g.push(...bothSides(side));
  for (const s of [-1, 1]) {
    const x = s * (H - 0.02);
    glass.push(panel(s > 0 ? 'sideR' : 'sideL', plate([x, B.waist + 0.07, B.doorB + 0.08], [x, B.waist + 0.07, B.rear - 0.12], [x, B.eave - 0.08, B.rear - 0.12], [x, B.eave - 0.08, B.doorB + 0.08], P.glass)));
  }

  // ---- the nose: a flat front panel between the wings, a keystone mesh grille, the headlamps recessed either side ----
  // (All one part but her headlamps, which are on it: `grille`.)
  const nz = B.nose;
  const nose = g.length;
  g.push(span(-0.5, 0.5, 0.62, BONNET.foot, nz, nz + 0.02, SAND, 'army'));
  // The grille: a keystone of dark mesh, wider at its head, in a raised painted frame, with three upright bars.
  const key: [number, number][] = [[-0.17, 0.68], [0.17, 0.68], [0.21, 1.03], [-0.21, 1.03]];
  g.push(frontShape(key, nz - 0.006, nz, P.black, 'core'));
  g.push(frontShape([[-0.2, 0.66], [0.2, 0.66], [0.245, 1.05], [-0.245, 1.05], [-0.245, 1.03], [0.21, 1.03], [0.17, 0.68], [-0.17, 0.68], [-0.21, 1.03], [-0.245, 1.03]], nz - 0.014, nz, SAND, 'army'));
  for (const x of [-0.09, 0, 0.09]) g.push(span(x - 0.008, x + 0.008, 0.68, 1.03, nz - 0.012, nz - 0.006, SAND, 'army'));
  for (const s of [-1, 1]) {
    const [lx, ly] = [s * W.lenses[0][0], W.lenses[0][1]];
    // (Each headlamp sunk in the panel: a dark well, the lens a little inside it, a bright ring round its mouth;
    // the lens and ring are a part that comes off, `lampL` / `lampR`.)
    g.push(drum('z', 0.112, 0.004, [lx, ly, nz - 0.004], P.black, 16));
    g.push(...panel(s < 0 ? 'lampL' : 'lampR', [
      part(new THREE.TorusGeometry(0.1, 0.011, 6, 18).translate(lx, ly, nz - 0.026), BRIGHT, 'bare'),
      drum('z', W.lensRadius, 0.012, [lx, ly, nz - 0.012], P.lamp, 14),
    ]));
  }
  // The starting-handle hole low in the middle.
  g.push(drum('z', 0.022, 0.004, [0, 0.64, nz - 0.003], P.black, 8));
  for (const k of g.slice(nose)) if (!k.userData.panel) panel('grille', k, true);

  // ---- the bonnet: a flat lid, square in plan, hinged across the bulkhead (a part of its own: it lifts), the spare on it ----
  const section = (z: number, o: { half: number; top: number }): { z: number; pts: [number, number][] } => ({
    z,
    pts: [[-o.half, BONNET.foot], [o.half, BONNET.foot], [o.half, o.top - 0.015], [o.half - 0.015, o.top], [-(o.half - 0.015), o.top], [-o.half, o.top - 0.015]],
  });
  const lid: G[] = [
    loft([section(nz + 0.02, BONNET.front), section(B.bulk - 0.02, BONNET.rear)], SAND, 'army', { caps: true }),
    // Two bright hinges at the back, a catch each side at the front; a pressed rib down each side of the top.
    ...[-1, 1].map((s) => span(s * 0.35 - 0.03, s * 0.35 + 0.03, BONNET.rear.top, BONNET.rear.top + 0.012, B.bulk - 0.1, B.bulk - 0.02, BRIGHT, 'bare')),
    ...[-1, 1].map((s) => span(s * (BONNET.front.half + 0.004), s * (BONNET.front.half + 0.02), 1.09, 1.13, nz + 0.14, nz + 0.19, P.rubber, 'rubber')),
    ...[-1, 1].map((s) => rod([s * 0.43, BONNET.front.top + 0.002, nz + 0.06], [s * 0.43, BONNET.rear.top + 0.002, B.bulk - 0.12], 0.009, SAND, 5, 'army')),
  ];
  if (SPARE === 'bonnet') {
    // The spare wheel lying flat on the bonnet, clamped through its middle.
    const [sy, sz] = [BONNET.front.top + 0.135, -1.12];
    lid.push(drum('y', B.wheel, 0.24, [0, sy, sz], P.rubber, 16, 'rubber'));
    lid.push(drum('y', 0.21, 0.245, [0, sy, sz], W.wheel.colour, 12));
    lid.push(drum('y', 0.05, 0.03, [0, sy + 0.13, sz], BRIGHT, 8, 'bare'));
    lid.push(span(-0.03, 0.03, sy + 0.13, sy + 0.15, sz - 0.25, sz + 0.25, P.chassis, 'chassis'));
  }

  // ---- the bulkhead and cowl: the vent under the screen ----
  g.push(span(-H, H, B.floor - 0.04, B.waist, B.bulk - 0.02, B.bulk, SAND, 'army'));
  // (The cowl's top and its vent: the scuttle, a part. The bulkhead under it stays.)
  // (Down to just above the bonnet's back edge, which goes in under it.)
  g.push(panel('scuttle', span(-H, H, BONNET.rear.top + 0.02, B.screenFoot - 0.02, B.bulk - 0.06, B.bulk + 0.06, SAND, 'army'), true));
  // Two flap vents in its face, each a dark slot with its flap propped open.
  for (const x of [-0.3, 0.3]) {
    g.push(panel('scuttle', span(x - 0.18, x + 0.18, 1.205, 1.26, B.bulk - 0.064, B.bulk - 0.06, P.black)));
    g.push(panel('scuttle', tilted(0.37, 0.06, 0.008, 0.5, [x, 1.247, B.bulk - 0.08], SAND, 'army')));
  }

  // ---- the windscreen: two flat panes either side of a middle bar in an upright frame, the wipers hung from its head ----
  const rake = 0.05;
  const sz = (y: number): number => B.bulk + ((y - B.screenFoot) / (B.screenHead - B.screenFoot)) * rake;
  const tilt = Math.atan2(rake, B.screenHead - B.screenFoot);
  const len = len2(rake, B.screenHead - B.screenFoot);
  const midY = (B.screenFoot + B.screenHead) / 2;
  // (The frame, its pillars, middle bar and wipers: `screenFrame`, a part; the panes in it another, `screen`.)
  const frame = g.length;
  for (const s of [-1, 1]) g.push(tilted(0.06, len + 0.04, 0.045, tilt, [s * (H - 0.05), midY, B.bulk + rake / 2], SAND, 'army'));
  g.push(tilted(0.05, len, 0.04, tilt, [0, midY, B.bulk + rake / 2], SAND, 'army'));
  g.push(span(-H + 0.02, H - 0.02, B.screenFoot - 0.03, B.screenFoot + 0.03, B.bulk - 0.022, B.bulk + 0.022, SAND, 'army'));
  g.push(span(-H + 0.02, H - 0.02, B.screenHead - 0.03, B.screenHead + 0.02, B.bulk + rake - 0.022, B.bulk + rake + 0.022, SAND, 'army'));
  const ys = [B.screenFoot + 0.03, B.screenHead - 0.03];
  for (const [x0, x1] of [[-(H - 0.08), -0.025], [0.025, H - 0.08]]) {
    glass.push(panel('screen', plate([x0, ys[0], sz(ys[0])], [x1, ys[0], sz(ys[0])], [x1, ys[1], sz(ys[1])], [x0, ys[1], sz(ys[1])], P.glass)));
  }
  // The wipers: a small motor on the frame's head at each pane's outer corner, its arm parked hanging down
  // by the pillar (parked in the middle of the pane, the driver's stood straight in front of her eyes).
  for (const s of [-1, 1]) {
    const x = s * 0.62;
    g.push(span(x - 0.04, x + 0.04, B.screenHead + 0.02, B.screenHead + 0.06, B.bulk + rake - 0.03, B.bulk + rake + 0.02, P.chassis, 'chassis'));
    g.push(rod([x, B.screenHead - 0.04, sz(B.screenHead - 0.04) - 0.02], [x + s * 0.04, B.screenFoot + 0.14, sz(B.screenFoot + 0.14) - 0.02], 0.006, P.chassis, 4, 'chassis'));
  }
  panel('screenFrame', g.slice(frame));

  // ---- the roof: a pale rounded cap from the screen's head to the tail ----
  g.push(panel('roof', frontShape([[-H, B.eave], [-H + 0.012, B.eave + 0.07], [-H + 0.08, B.roof - 0.025], [-H + 0.2, B.roof], [H - 0.2, B.roof], [H - 0.08, B.roof - 0.025], [H - 0.012, B.eave + 0.07], [H, B.eave]], B.bulk - 0.03, B.rear + 0.01, PALE), true));

  // ---- the tail: a tail door with its window, the spare wheel on it (the door's lower skin and the wheel: a part that comes off, `tailgate`) ----
  const gate = g.length;
  // (A few millimetres inside her sides: the door is a mesh of its own, and flush with them its edges flickered.)
  g.push(span(-H + 0.004, H - 0.004, B.sill, B.waist, B.rear - 0.02, B.rear, SAND, 'army'));
  g.push(span(-H + 0.014, H - 0.014, B.eave - 0.08, B.eave, B.rear - 0.02, B.rear, SAND, 'army'), span(-H + 0.014, H - 0.014, B.waist, B.waist + 0.07, B.rear - 0.02, B.rear, SAND, 'army'));
  for (const s of [-1, 1]) g.push(span(s * 0.56, s * (H - 0.014), B.waist + 0.07, B.eave - 0.08, B.rear - 0.02, B.rear, SAND, 'army'));
  // (Its window opens with it: TruckView hangs it on the door. Owner, 21 Nov 2026: "you should be able to open the boot".)
  const tailGlass = plate([-0.56, B.waist + 0.07, B.rear - 0.01], [0.56, B.waist + 0.07, B.rear - 0.01], [0.56, B.eave - 0.08, B.rear - 0.01], [-0.56, B.eave - 0.08, B.rear - 0.01], P.glass);
  g.push(span(-0.012, 0.012, B.sill, B.waist, B.rear, B.rear + 0.008, SAND_DARK, 'army'));
  if (SPARE !== 'bonnet') {
    g.push(drum('z', B.wheel, 0.26, [0.3, 1.0, B.rear + 0.17], P.rubber, 16, 'rubber'));
    g.push(drum('z', 0.21, 0.265, [0.3, 1.0, B.rear + 0.17], W.wheel.colour, 12));
    g.push(drum('z', 0.05, 0.03, [0.3, 1.0, B.rear + 0.305], BRIGHT, 8, 'bare'));
    g.push(span(0.26, 0.34, 0.66, 1.0, B.rear, B.rear + 0.04, P.chassis, 'chassis'));
  }
  panel('tailgate', g.slice(gate), true);

  // ---- the right-hand door (the left is its mirror): a pressed skin, a fixed window frame, outside hinges ----
  const d0 = B.doorF + 0.008;
  const d1 = B.doorB - 0.008;
  const dTop = B.eave - 0.085;
  const top = BARREL.pts[BARREL.pts.length - 1][0];
  const door: G[] = [
    // (Its lower half the barrel side's own section; its top a frame of two sliding panes with a bar between.)
    barrel(B.sill + 0.01, top, d0, d1, SAND),
    span(H - 0.025, H + 0.01, top - 0.005, B.waist + 0.012, d0, d1, SAND, 'army'),
    span(H - 0.03, H - 0.005, B.waist, dTop, d0, d0 + 0.04, SAND, 'army'),
    span(H - 0.03, H - 0.005, B.waist, dTop, d1 - 0.04, d1, SAND, 'army'),
    span(H - 0.03, H - 0.005, B.waist, dTop, (d0 + d1) / 2 - 0.015, (d0 + d1) / 2 + 0.015, SAND, 'army'),
    span(H - 0.03, H - 0.005, dTop - 0.04, dTop, d0, d1, SAND, 'army'),
    // Outside hinges on the barrel's face, and a small bright handle.
    ...[0.84, 1.12].map((y) => span(barrelX(y + 0.03), barrelX(y + 0.03) + 0.015, y, y + 0.06, d0 - 0.04, d0 + 0.05, BRIGHT, 'bare')),
    span(barrelX(1.13), barrelX(1.13) + 0.022, 1.1, 1.13, d1 - 0.16, d1 - 0.05, BRIGHT, 'bare'),
    span(H - 0.035, H - 0.025, B.floor + 0.06, B.waist - 0.06, d0 + 0.05, d1 - 0.05, VINYL, 'canvas'),
    ...pipe([[H - 0.035, 1.1, d0 + 0.3], [H - 0.07, 1.1, d0 + 0.32], [H - 0.07, 1.1, d0 + 0.55], [H - 0.035, 1.1, d0 + 0.57]], 0.009, P.chassis, 4, 'chassis'),
  ];
  // (Two sliding panes: the passenger's both shut; the driver's front pane slid back behind the rear one, the front half open.)
  const pane = (x: number, z0: number): G => plate([x, B.waist, z0], [x, B.waist, d1 - 0.04], [x, dTop - 0.04, d1 - 0.04], [x, dTop - 0.04, z0], P.glass);
  const doorGlass = { right: pane(H - 0.016, d0 + 0.04), left: pane(-H + 0.016, (d0 + d1) / 2) };

  // ---- inside: the floor and toe board, the tunnel with the levers, two seats ----
  const C = W.cab;
  // (Between the wheel boxes it is narrower: the floor stops at their walls over the rear wheels.)
  g.push(span(-0.46, 0.46, B.floor - 0.04, B.floor, B.bulk, B.rear - 0.02, SAND_DARK, 'chequer'));
  for (const s of [-1, 1]) {
    for (const [z0, z1] of [[B.bulk, B.axle - 0.42], [B.axle + 0.42, B.rear - 0.02]]) g.push(span(s > 0 ? 0.46 : -H + 0.02, s > 0 ? H - 0.02 : -0.46, B.floor - 0.04, B.floor, z0, z1, SAND_DARK, 'chequer'));
  }
  g.push(tilted(2 * H - 0.1, 0.016, 0.26, Math.PI / 4, [0, B.floor + 0.09, B.bulk + 0.1], SAND_DARK, 'chequer'));
  g.push(frontShape([[-0.13, B.floor], [0.32, B.floor], [0.32, 0.7], [0.27, 0.74], [-0.08, 0.74], [-0.13, 0.7]], B.bulk, 0.5, SAND_DARK, 'army'));
  for (const x of [-0.38, 0.5]) {
    // A low square seat on a steel box, with a short back.
    g.push(span(x - 0.21, x + 0.21, B.floor, 0.94, 0.12, 0.58, SAND_DARK, 'army'));
    g.push(span(x - 0.21, x + 0.21, 0.94, 1.04, 0.1, 0.58, VINYL, 'canvas'));
    g.push(part(new THREE.BoxGeometry(0.42, 0.46, 0.08).rotateX(0.14).translate(x, 1.28, 0.63), VINYL, 'canvas'));
  }
  for (const x of [-0.58, 0.58]) g.push(span(x - 0.17, x + 0.17, B.floor, B.floor + 0.006, B.bulk + 0.2, 0.08, P.rubber, 'mat'));

  // ---- the dash: a painted steel panel, a dark instrument plate in its middle, a grab handle ----
  const D = C.dash;
  const onDash = (x: number, u: number, out = 0.004): V3 => dashPointOf(D, x, u, out);
  g.push(part(new THREE.BoxGeometry(2 * H - 0.08, 0.26, 0.02).rotateX(D.tilt).translate(...onDash(0, 0, -0.012)), SAND, 'army'));
  g.push(part(new THREE.BoxGeometry(0.6, 0.17, 0.006).rotateX(D.tilt).translate(...onDash(0.175, 0.02, -0.002)), P.dash, 'crackle'));
  g.push(span(-H + 0.03, H - 0.03, 0.98, 1.0, B.bulk + 0.01, B.bulk + 0.2, SAND_DARK, 'army'));
  g.push(...pipe([onDash(0.52, 0.09, 0), onDash(0.52, 0.1, 0.05), onDash(0.72, 0.1, 0.05), onDash(0.72, 0.09, 0)], 0.009, P.chassis, 4, 'chassis'));
  // The steering column, the three pedals, the gear lever's gaiter and the drive levers' plate.
  const wheel = C.steering.centre;
  g.push(rod([wheel[0], wheel[1], wheel[2]], [wheel[0], 0.86, B.bulk + 0.02], 0.016, P.chassis, 6, 'chassis'));
  for (const x of [-0.52, -0.38]) g.push(tilted(0.07, 0.012, 0.06, 0.9, [x, 0.86, B.bulk + 0.14], P.rubber, 'mat'), rod([x, 0.85, B.bulk + 0.13], [x, 0.72, B.bulk + 0.05], 0.009, P.chassis, 4, 'chassis'));
  g.push(tilted(0.055, 0.012, 0.15, 0.62, [-0.24, 0.8, B.bulk + 0.14], P.rubber, 'mat'));
  g.push(turned('y', [[0.74, 0.055], [0.78, 0.045], [0.83, 0.02]], [C.gear.pivot[0], 0, C.gear.pivot[2]], P.rubber, 8, 'rubber'));
  // The handbrake's console on the tunnel between the seats, its lever's slot along its top (a car's: change set 285).
  const hb = C.handbrake.pivot;
  g.push(span(hb[0] - 0.045, hb[0] + 0.045, 0.735, hb[1] - 0.015, hb[2] - 0.31, hb[2] + 0.03, P.dash, 'crackle'));
  g.push(span(hb[0] - 0.016, hb[0] + 0.016, hb[1] - 0.018, hb[1] - 0.013, hb[2] - 0.3, hb[2] + 0.015, P.rubber, 'rubber'));
  g.push(span(C.range.pivot[0] - 0.05, C.diffLock.pivot[0] + 0.05, 0.74, 0.74 + 0.005, C.range.pivot[2] - 0.05, C.range.pivot[2] + 0.05, BRIGHT, 'bare'));
  // The shelf the hand throttle and the winch lever stand on, hung from the dash's lower edge on two straps (the cab study:
  // right of the wheel's rim and of the gear knob's swing).
  const sh = C.handThrottle.pivot;
  const lip = onDash(0, -0.13, 0);
  g.push(span(sh[0] - 0.07, C.winch.pivot[0] + 0.07, sh[1] - 0.03, sh[1], sh[2] - 0.08, sh[2] + 0.06, P.dash, 'crackle'));
  for (const x of [sh[0] - 0.06, C.winch.pivot[0] + 0.06]) g.push(span(x - 0.008, x + 0.008, sh[1] - 0.03, lip[1], sh[2] - 0.08, sh[2] - 0.065, P.chassis, 'chassis'));
  g.push(drum('y', 0.04, 0.22, [0.7, 0.82, B.bulk + 0.08], P.lampRed, 8), ball(0.03, [0.7, 0.94, B.bulk + 0.08], P.chassis));

  return {
    body: g,
    glass,
    tailGlass,
    // (The tail door hangs on two hinges down her left rear corner, as its bolts do: sim/parts.ts; its handle on the right.)
    tailHinge: [-H, 0, B.rear],
    tailHandle: [0.6, 1.1, B.rear + 0.02],
    door,
    doorGlass,
    // (Outboard of the barrel's widest, so the door swings clear of the cowl.)
    doorHinge: [barrelX(0.9) + 0.012, 0, d0 - 0.002],
    doorHandles: [
      [H - 0.06, 1.1, d0 + 0.43],
      [barrelX(1.13) + 0.025, 1.115, d1 - 0.1],
    ],
    // (With the spare on it, the lid lifts less far: at the usual angle the wheel met the windscreen.)
    lid: { parts: lid, hinge: [0, BONNET.rear.top - 0.01, B.bulk - 0.02], handles: [[0, BONNET.front.top, nz + 0.1], [-BONNET.front.half, 1.12, -1.3], [BONNET.front.half, 1.12, -1.3]], open: SPARE === 'bonnet' ? 0.85 : undefined },
  };
}

/**
 * Her engine: a four-cylinder diesel (as she was first drawn; a petrol four from run 2, P4 to
 * change set 187), drawn for her (not the Ranger's six made small): a shallow sump over the front
 * axle and a deep one behind it, a one-piece head and rocker cover, a ROTARY injection pump on
 * her left with a pipe to each of four injectors, the lift pump below it, the fuel filter on the
 * bulkhead; on her right the exhaust and inlet, an oil-bath air cleaner, the dynamo and the
 * starter. The radiator stands behind the grille.
 */
/** Her engine's lifting eye (design frame): on her rocker cover (sim/parts.ts). */
const SCOUT_EYE = ENGINE_EYES.scout as [number, number, number];

export function scoutEngineParts(): G[] {
  const g: G[] = [];
  const E = W.engine;
  const z0 = -1.42;
  const z1 = -0.74;
  const half = 0.13;
  const [sump, deck, head, top] = [0.64, 0.9, 0.98, 1.04];
  // The engine: sumps, block, head, rocker cover, timing case, flywheel housing and the gearbox behind it.
  // (It comes off whole, by crane: run 2, P7.)
  const e0 = g.length;
  g.push(span(-0.09, 0.09, 0.56, sump, z0 + 0.04, -1.0, P.engine, 'machinery'), span(-0.11, 0.11, 0.46, sump, -1.0, z1, P.engine, 'machinery'));
  g.push(span(-half, half, sump, deck, z0, z1, P.engine, 'machinery'));
  g.push(span(-half + 0.01, half - 0.01, deck, head, z0 + 0.01, z1 - 0.01, P.engine, 'machinery'));
  g.push(frontShape([[-0.09, head], [0.09, head], [0.09, top - 0.02], [0.06, top], [-0.06, top], [-0.09, top - 0.02]], z0 + 0.03, z1 - 0.03, P.oliveDark, 'machinery'));
  g.push(span(-0.15, 0.15, 0.6, deck - 0.02, z0 - 0.04, z0, P.engine, 'machinery'));
  g.push(drum('z', 0.19, 0.08, [0, 0.72, z1 + 0.03], P.engine, 10, 'machinery'));
  for (let i = 0; i < 2; i++) g.push(drum('y', 0.012, 0.012, [0, top + 0.005, z0 + 0.14 + i * 0.4], P.steel, 6, 'bare'));
  g.push(...liftEye(SCOUT_EYE));
  panelSince(g, e0, 'engine');
  // Her gearbox behind it: a part of its own, out once the engine is (run 2, P8).
  const gb = g.length;
  g.push(span(-0.1, 0.1, 0.52, 0.76, z1 + 0.06, -0.3, P.engine, 'machinery'), ...liftEye(GEARBOX_EYES.scout as [number, number, number]));
  panelSince(g, gb, 'gearbox');
  // Cooling: the radiator, its header and filler neck (the cap is a live part), the fan's pulley, two hoses.
  const rz = -1.63;
  g.push(...panel('radiator', [
    span(-0.3, 0.3, 0.6, 1.0, rz - 0.03, rz + 0.03, P.black, 'core'),
    // (Its header's foot a little into the core: level with the bonnet lid's edge, the two flickered seen from below.)
    span(-0.32, 0.32, 0.997, 1.045, rz - 0.045, rz + 0.045, P.chassis, 'machinery'),
    span(-0.32, 0.32, 0.56, 0.6, rz - 0.045, rz + 0.045, P.chassis, 'machinery'),
    drum('y', 0.026, 0.03, [E.radiatorCap[0], 1.05, E.radiatorCap[2]], P.chassis, 6, 'machinery'),
  ]));
  const [fx, fy, fz] = E.fan;
  g.push(drum('z', 0.035, 0.06, [fx, fy, fz + 0.04], P.engine, 8, 'machinery'), drum('z', 0.07, 0.022, [0, 0.66, z0 - 0.06], P.chassis, 10, 'chassis'));
  g.push(...pipe([[0.03, head, z0], [0.08, 1.02, rz + 0.05]], 0.022, P.rubber, 6, 'rubber'), ...pipe([[-0.1, 0.7, z0 - 0.02], [-0.2, 0.62, rz + 0.05]], 0.022, P.rubber, 6, 'rubber'));
  // Her left side: the rotary pump, a pipe to each injector, the lift pump, the filter on the bulkhead.
  g.push(drum('z', 0.065, 0.18, [-0.22, 0.8, -1.2], P.engine, 8, 'machinery'), drum('z', 0.045, 0.06, [-0.22, 0.8, -1.07], P.steel, 8, 'bare'));
  for (let i = 0; i < 4; i++) {
    const iz = z0 + 0.1 + i * 0.16;
    g.push(...pipe([[-0.22, 0.86, -1.12 + i * 0.012], [-0.2, 0.99, iz], [-half + 0.03, 0.97, iz]], 0.005, P.steel, 4, 'bare'));
    g.push(drum('y', 0.014, 0.07, [-half + 0.035, 0.97, iz], P.steel, 6, 'bare'));
  }
  g.push(ball(0.045, [-0.18, E.primer[1], E.primer[2]], P.engine, [0.9, 1, 1], 'machinery'));
  const [bx, by, bz] = E.bleedScrew;
  g.push(turned('y', [[by - 0.2, 0.001], [by - 0.2, 0.04], [by - 0.17, 0.05], [by - 0.05, 0.05]], [bx, 0, bz], P.steel, 10, 'bare'));
  g.push(span(bx - 0.06, bx + 0.06, by - 0.05, by - 0.012, bz - 0.06, -0.5, P.engine, 'machinery'));
  g.push(...pipe([[-0.5, 0.56, 0.3], [-0.2, 0.66, -0.9], [-0.18, E.primer[1] - 0.03, E.primer[2] + 0.02]], 0.007, P.brass, 4, 'bare'));
  g.push(...pipe([[-0.18, E.primer[1] + 0.05, E.primer[2]], [bx + 0.03, by - 0.08, bz - 0.08]], 0.007, P.brass, 4, 'bare'), ...pipe([[bx - 0.03, by - 0.03, bz - 0.05], [-0.26, 0.9, -1.08]], 0.007, P.brass, 4, 'bare'));
  g.push(rod([E.dipstick[0] + 0.03, 0.66, E.dipstick[2]], [E.dipstick[0], E.dipstick[1], E.dipstick[2]], 0.006, P.steel, 4, 'bare'));
  // Her right side: exhaust and inlet manifolds, the air cleaner, the dynamo and the starter.
  g.push(drum('z', 0.04, 0.5, [0.2, 0.88, -1.08], P.exhaust, 7, 'rust'));
  for (let i = 0; i < 4; i++) g.push(rod([half - 0.02, 0.93, z0 + 0.1 + i * 0.16], [0.2, 0.88, z0 + 0.1 + i * 0.16], 0.024, P.exhaust, 5, 'rust'));
  g.push(...pipe([[0.2, 0.88, -0.84], [0.22, 0.7, -0.8]], 0.03, P.exhaust, 6, 'rust'));
  g.push(drum('z', 0.03, 0.44, [0.19, 0.99, -1.08], P.engine, 7, 'machinery'));
  g.push(turned('y', [[0.8, 0.001], [0.8, 0.085], [0.83, 0.1], [1.0, 0.1], [1.03, 0.07], [1.05, 0.04], [1.05, 0.001]], [0.32, 0, -0.66], SAND_DARK, 10, 'army'));
  g.push(...pipe([[0.26, 1.0, -0.72], [0.2, 1.02, -0.9], [0.19, 0.99, -1.0]], 0.028, P.rubber, 6, 'rubber'));
  g.push(drum('z', 0.055, 0.17, [0.22, 0.84, -1.36], P.chassis, 8, 'machinery'), panel('starter', drum('z', 0.055, 0.24, [0.2, 0.66, -0.84], P.chassis, 8, 'machinery')));
  return g;
}

/** Her fan: four blades on a boss, about its own shaft (the origin, turning about z). */
export function scoutFan(): G[] {
  const g: G[] = [drum('z', 0.045, 0.04, [0, 0, 0.01], P.engine, 8, 'machinery')];
  for (let i = 0; i < 4; i++) g.push(part(new THREE.BoxGeometry(0.07, W.engine.fanRadius - 0.03, 0.01).translate(0, (W.engine.fanRadius + 0.03) / 2, 0).rotateY(0.35).rotateZ((i / 4) * Math.PI * 2 + 0.4), P.chassis, 'chassis'));
  return g;
}
