import * as THREE from 'three';
import { CONFIG } from '../../config';
import { ENGINE_EYES, GEARBOX_EYES } from '../../sim/parts';
import { part } from '../geometry';
import { PAINT as P } from './layout';
import { bothSides, drum, liftEye, panel, panelSince, pipe, plate, rod, span, type G, type V3 } from './shapes';
import { worksOf } from './works';

/**
 * THE STRATHMORE COLOSSUS (CONFIG.vehicles.colossus; run 4, H3): a heavy ballast tractor, drawn
 * for her. An original design of the kind of the big six-wheeled tractors that drew tank
 * transporter trailers in the 1950s: no real maker's shape, name or badge.
 *
 * Design frame: x right, y up from the ground, forward -z, the origin on the ground between
 * her front axle and her bogie. A deep frame; a long square BONNET over a straight eight (one
 * lid, hinged at the scuttle: `lid`); flat wings over the front wheels with a lamp on each; a
 * tall square CAB with a door each side; behind it a steel BALLAST BOX over the bogie, which
 * is what gives her the grip to draw seventy tons; a tow hook at her tail.
 */
const W = worksOf('colossus');
const T = CONFIG.vehicles.colossus;
/** Her body's main lines (m). */
export const COLOSSUS = { rail: [0.95, 1.15] as [number, number], nose: -3.7, scuttle: -1.2, cabBack: 0.8, half: 1.25, floor: 1.5, waist: 2.25, roof: 3.05, bonnet: { half: 0.6, top: 2.1, foot: 1.3 }, box: { z0: 1.0, z1: 4.1, top: 2.3, half: 1.4 } } as const;
const B = COLOSSUS;

export function colossusParts(): { body: G[]; glass: G[]; door: G[]; doorGlass: { left: G; right: G }; doorHinge: V3; doorHandles: V3[]; lid: { parts: G[]; hinge: V3; handles: V3[] } } {
  const g: G[] = [];
  const glass: G[] = [];
  const H = B.half;
  // ---- the frame, its cross members, the bumper and the tow hook at her tail ----
  for (const s of [-1, 1]) g.push(span(s * 0.45 - 0.05, s * 0.45 + 0.05, B.rail[0], B.rail[1], B.nose, B.box.z1, P.chassis, 'chassis'));
  for (const z of [-3.5, -1.4, 0.4, 2.6, 4.0]) g.push(span(-0.5, 0.5, B.rail[0] + 0.02, B.rail[1] - 0.02, z - 0.05, z + 0.05, P.chassis, 'chassis'));
  g.push(panel('bumper', span(-1.4, 1.4, 0.85, 1.1, -3.9, -3.8, P.oliveDark, 'army')));
  // A towing eye each side under the bumper (where another truck's hook goes on her: CONFIG towPoints.front), clear of the winch's fairlead.
  for (const s of [-1, 1]) {
    g.push(span(s * 0.7 - 0.05, s * 0.7 + 0.05, 0.74, 0.86, -3.9, -3.7, P.chassis, 'chassis'));
    g.push(part(new THREE.TorusGeometry(0.06, 0.018, 5, 8).rotateX(Math.PI / 2).translate(s * 0.7, 0.8, -3.95), P.iron, 'bare'));
  }
  for (const s of [-1, 1]) g.push(span(s * 0.45 - 0.05, s * 0.45 + 0.05, 0.9, 1.05, -3.8, B.nose, P.chassis, 'chassis'));
  g.push(span(-0.1, 0.1, 0.85, 1.05, B.box.z1, B.box.z1 + 0.1, P.iron, 'machinery'));
  // ---- the nose: the radiator's shell and its grille bars ----
  // (One part, `grille`: change set 269.)
  g.push(panel('grille', span(-B.bonnet.half, B.bonnet.half, B.rail[1], B.bonnet.top, B.nose - 0.02, B.nose, P.olive, 'army'), true));
  for (let i = 0; i < 6; i++) g.push(panel('grille', span(-0.42 + i * 0.168 - 0.02, -0.42 + i * 0.168 + 0.02, 1.3, 1.98, B.nose - 0.035, B.nose - 0.02, P.oliveDark, 'army')));
  // ---- the wings over the front wheels, a lamp on each, the steps under the doors ----
  const [lx, ly, lz] = W.lenses[0];
  const side: G[] = [
    ...panel('wingR', [span(0.75, 1.45, 1.75, 1.8, -3.5, -1.7, P.olive, 'army'), span(0.75, 1.45, 1.3, 1.8, -3.5, -3.45, P.olive, 'army'), span(0.75, 1.45, 1.4, 1.8, -1.75, -1.7, P.olive, 'army')], true),
    ...panel('lampR', [drum('z', 0.13, 0.14, [lx, ly, lz + 0.075], P.oliveDark, 12, 'army'), span(lx - 0.03, lx + 0.03, 1.8, ly - 0.12, lz + 0.04, lz + 0.1, P.oliveDark, 'army')]),
    // (The engine bay's wall inside the wing, and the step.)
    panel('innerWingR', span(B.bonnet.half - 0.02, B.bonnet.half, B.rail[1], B.bonnet.foot, B.nose, B.scuttle, P.oliveDark, 'army'), true),
    span(0.9, 1.4, 0.98, 1.02, -1.0, 0.1, P.chassis, 'chequer'),
    rod([0.5, 1.0, -0.9], [1.3, 1.0, -0.9], 0.02, P.chassis, 4, 'chassis'),
    rod([0.5, 1.0, 0.0], [1.3, 1.0, 0.0], 0.02, P.chassis, 4, 'chassis'),
    // ---- the cab's side: the quarter behind the door, the sill, the screen pillar, the mirror on an arm off it (one part, `cabSideR`) ----
    ...panel('cabSideR', [
      span(H - 0.02, H, B.floor, B.roof - 0.05, 0.2, B.cabBack, P.olive, 'army'),
      span(H - 0.03, H, B.floor - 0.1, B.floor, B.scuttle, B.cabBack, P.oliveDark, 'army'),
      span(H - 0.03, H, B.waist, B.roof - 0.05, B.scuttle - 0.02, B.scuttle + 0.06, P.olive, 'army'),
      rod([H, 2.5, B.scuttle], [H + 0.3, 2.6, B.scuttle - 0.03], 0.012, P.chassis, 4, 'chassis'),
      span(H + 0.2, H + 0.4, 2.5, 2.8, B.scuttle - 0.05, B.scuttle - 0.03, P.chassis, 'chassis'),
    ], true),
    // (The tail lamps on the ballast box.)
    drum('z', 0.05, 0.03, [1.2, 1.7, B.box.z1 + 0.012], P.lampRed, 8),
  ];
  g.push(...bothSides(side));
  // ---- the cab: scuttle, floor, back wall, roof, the seats ----
  g.push(span(-H, H, B.floor, B.waist, B.scuttle - 0.02, B.scuttle, P.olive, 'army'));
  g.push(span(-H, H, B.floor - 0.04, B.floor, B.scuttle, B.cabBack, P.chassis, 'chequer'));
  // (Her back wall, `cabBack`; her roof, `roof`; the windscreen's middle post with its two panes, `screen`: parts. Change set 269.)
  g.push(...panel('cabBack', [span(-H, H, B.floor, B.waist + 0.15, B.cabBack - 0.02, B.cabBack, P.olive, 'army'), span(-H, H, B.roof - 0.25, B.roof - 0.05, B.cabBack - 0.02, B.cabBack, P.olive, 'army')], true));
  g.push(panel('roof', span(-H - 0.02, H + 0.02, B.roof - 0.05, B.roof, B.scuttle - 0.16, B.cabBack + 0.02, P.olive, 'army'), true));
  g.push(panel('screen', span(-0.03, 0.03, B.waist, B.roof - 0.05, B.scuttle - 0.02, B.scuttle, P.olive, 'army')));
  for (const s of [-1, 1]) g.push(span(s * 0.55 - 0.3, s * 0.55 + 0.3, B.floor, B.floor + 0.42, 0.0, 0.55, P.canvasDark, 'canvas'), span(s * 0.55 - 0.3, s * 0.55 + 0.3, B.floor + 0.42, B.floor + 1.05, 0.5, 0.6, P.canvasDark, 'canvas'));
  // The dash: a steel panel across her under the screen (the dials' rims are the view's).
  const D = W.cab.dash;
  g.push(part(new THREE.BoxGeometry(2.3, 0.34, 0.03).rotateX(D.tilt).translate(0, D.y, D.z - 0.02), P.oliveDark, 'army'));
  // The windscreen, in two panes, and the window in the back wall.
  for (const s of [-1, 1]) glass.push(panel('screen', plate([s * 0.04, B.waist, B.scuttle - 0.01], [s * (H - 0.03), B.waist, B.scuttle - 0.01], [s * (H - 0.03), B.roof - 0.06, B.scuttle - 0.01], [s * 0.04, B.roof - 0.06, B.scuttle - 0.01], P.glass)));
  glass.push(panel('cabBack', plate([-0.7, B.waist + 0.15, B.cabBack - 0.01], [0.7, B.waist + 0.15, B.cabBack - 0.01], [0.7, B.roof - 0.25, B.cabBack - 0.01], [-0.7, B.roof - 0.25, B.cabBack - 0.01], P.glass)));
  // ---- the ballast box over the bogie, with a rave along its top, and the exhaust stack behind the cab ----
  const X = B.box;
  g.push(span(-X.half, X.half, B.floor, X.top, X.z0, X.z1, P.olive, 'army'));
  g.push(span(-X.half - 0.02, X.half + 0.02, X.top, X.top + 0.06, X.z0 - 0.02, X.z1 + 0.02, P.oliveDark, 'army'));
  // (Under it, inside the bogie's tyres, a wall down to the frame each side: the box's own floor is the tyres' guard.
  // Drawn as a solid block out to the box's sides, the tyres stood inside it.)
  for (const s of [-1, 1]) g.push(span(Math.min(s * 0.5, s * 0.54), Math.max(s * 0.5, s * 0.54), B.rail[1], B.floor, X.z0 + 0.2, X.z1 - 0.2, P.oliveDark, 'army'));
  g.push(...pipe([[0.5, 1.4, -1.4], [1.0, 1.3, 0.6], [T.exhaust[0], 1.4, T.exhaust[2]], [T.exhaust[0], T.exhaust[1], T.exhaust[2]]], 0.05, P.exhaust, 6, 'rust'));
  // The fuel tank under her left side (its filler's neck; the cap is a live part).
  g.push(drum('z', 0.3, 1.1, [-0.95, 1.15, -0.4], P.chassis, 12, 'chassis'), drum('y', 0.05, 0.08, [W.filler[0], W.filler[1] - 0.04, W.filler[2]], P.chassis, 8, 'chassis'));

  // ---- a door (her right one; the left is its mirror): a panel below, a frame round the glass above ----
  const dz0 = B.scuttle + 0.1;
  const dz1 = 0.2;
  const door: G[] = [
    span(H - 0.02, H, B.floor, B.waist, dz0, dz1, P.olive, 'army'),
    span(H - 0.02, H, B.roof - 0.1, B.roof - 0.05, dz0, dz1, P.olive, 'army'),
    span(H - 0.02, H, B.waist, B.roof - 0.1, dz0, dz0 + 0.06, P.olive, 'army'),
    span(H - 0.02, H, B.waist, B.roof - 0.1, dz1 - 0.06, dz1, P.olive, 'army'),
    span(H, H + 0.03, 2.08, 2.12, dz1 - 0.2, dz1 - 0.06, P.steel, 'bare'),
  ];
  const pane = (s: number): G => plate([s * (H - 0.01), B.waist, dz0 + 0.06], [s * (H - 0.01), B.waist, dz1 - 0.06], [s * (H - 0.01), B.roof - 0.1, dz1 - 0.06], [s * (H - 0.01), B.roof - 0.1, dz0 + 0.06], P.glass);

  // ---- the bonnet: one square lid over the engine, hinged across her at the scuttle ----
  const N = B.bonnet;
  const lid: G[] = [span(-N.half, N.half, N.top, N.top + 0.04, B.nose, B.scuttle - 0.02, P.olive, 'army')];
  for (const s of [-1, 1]) {
    lid.push(span(Math.min(s * N.half, s * (N.half - 0.02)), Math.max(s * N.half, s * (N.half - 0.02)), N.foot, N.top, B.nose, B.scuttle - 0.02, P.olive, 'army'));
    for (let i = 0; i < 7; i++) lid.push(span(Math.min(s * N.half, s * (N.half + 0.012)), Math.max(s * N.half, s * (N.half + 0.012)), 1.5, 1.95, -3.4 + i * 0.3, -3.34 + i * 0.3, P.oliveDark, 'army'));
  }
  return {
    body: g,
    glass,
    door,
    doorGlass: { left: pane(-1), right: pane(1) },
    doorHinge: [H, B.floor, dz0],
    doorHandles: [[H - 0.05, 2.1, dz1 - 0.13], [H + 0.03, 2.1, dz1 - 0.13]],
    lid: { parts: lid, hinge: [0, N.top + 0.02, B.scuttle - 0.02], handles: [[0, N.top + 0.04, B.nose + 0.1], [-N.half, 1.7, -2.5], [N.half, 1.7, -2.5]] },
  };
}

/**
 * Her engine: a long straight eight diesel, drawn for her: block, head and rocker cover, eight
 * injectors along the top, the radiator behind the grille, the fuel filter (bleed screw and
 * glass bowl), lift pump and injection pump down her left side, the starter low on her right,
 * and behind it the gearbox under the cab's floor. Engine and gearbox each have a lifting eye.
 */
export function colossusEngineParts(): G[] {
  const g: G[] = [];
  const E = W.engine;
  const e0 = g.length;
  g.push(span(-0.3, 0.3, 1.15, 1.75, -3.3, -1.5, P.engine, 'machinery'));
  g.push(span(-0.27, 0.27, 1.75, 1.9, -3.28, -1.52, P.engine, 'machinery'), span(-0.2, 0.2, 1.9, 1.95, -3.25, -1.55, P.oliveDark, 'machinery'));
  for (const [x, y, z] of E.injectors) g.push(drum('y', 0.016, 0.05, [x, y - 0.025, z], P.steel, 6, 'bare'));
  g.push(drum('z', 0.3, 0.1, [0, 1.45, -1.48], P.engine, 12, 'machinery'));
  g.push(...liftEye(ENGINE_EYES.colossus as [number, number, number]));
  panelSince(g, e0, 'engine');
  const gb = g.length;
  // (0.215 wide each side: at 0.22 its sides lay in the prop shaft's flange and flickered.)
  g.push(span(-0.215, 0.215, 1.0, 1.42, -1.42, -0.5, P.engine, 'machinery'), ...liftEye(GEARBOX_EYES.colossus as [number, number, number]));
  panelSince(g, gb, 'gearbox');
  // Cooling: the radiator, its header and filler neck (the cap is a live part), two hoses.
  g.push(...panel('radiator', [span(-0.5, 0.5, 1.2, 2.0, -3.62, -3.52, P.black, 'core'), span(-0.52, 0.52, 2.0, 2.05, -3.64, -3.5, P.chassis, 'machinery'), drum('y', 0.03, 0.03, [E.radiatorCap[0], 2.055, E.radiatorCap[2]], P.chassis, 6, 'machinery')]));
  g.push(...pipe([[0.1, 1.85, -3.3], [0.15, 1.95, -3.5]], 0.035, P.rubber, 6, 'rubber'), ...pipe([[-0.2, 1.3, -3.3], [-0.3, 1.25, -3.5]], 0.035, P.rubber, 6, 'rubber'));
  // Her left side: the lift pump, the filter, the injection pump.
  g.push(span(-0.5, -0.3, 1.25, 1.55, -2.9, -2.0, P.engine, 'machinery'));
  const [bx, by, bz] = E.bleedScrew;
  g.push(drum('y', 0.055, 0.14, [bx, by - 0.09, bz], P.steel, 10, 'bare'), span(bx, -0.3, by - 0.1, by - 0.06, bz - 0.02, bz + 0.02, P.chassis, 'chassis'));
  g.push(rod([E.dipstick[0], 1.2, E.dipstick[2]], [E.dipstick[0], E.dipstick[1], E.dipstick[2]], 0.007, P.steel, 4, 'bare'));
  g.push(drum('y', 0.03, 0.04, [E.oilFiller[0], E.oilFiller[1] - 0.02, E.oilFiller[2]], P.chassis, 8, 'machinery'));
  g.push(drum('x', 0.12, 0.4, [E.intake[0] + 0.02, E.intake[1] - 0.14, E.intake[2]], P.oliveDark, 10, 'army'));
  // Her right side: the exhaust manifold and the starter.
  g.push(drum('z', 0.05, 1.5, [0.36, 1.7, -2.4], P.exhaust, 7, 'rust'));
  g.push(panel('starter', drum('z', 0.07, 0.3, [0.4, 1.3, -1.75], P.chassis, 8, 'machinery')));
  return g;
}

/** Her fan: six blades on a boss, about its own shaft (the origin, turning about z). */
export function colossusFan(): G[] {
  const r = W.engine.fanRadius;
  const g: G[] = [drum('z', 0.05, 0.05, [0, 0, 0.01], P.engine, 8, 'machinery')];
  for (let i = 0; i < 6; i++) g.push(part(new THREE.BoxGeometry(0.09, r - 0.04, 0.012).translate(0, (r + 0.04) / 2, 0).rotateY(0.35).rotateZ((i / 6) * Math.PI * 2), P.oliveDark, 'machinery'));
  return g;
}
