import * as THREE from 'three';
import { ENGINE_EYES } from '../../sim/parts';
import { part } from '../geometry';
import { BONNET, CABIN, ENGINE, HALF_TRACK, PAINT, WHEELBASE_FRONT, WING } from './layout';
import { ball, band, bothSides, drum, frontShape, liftEye, loft, panel, panelSince, pipe, rod, sideShape, span, tilted, turned, type G, type V3 } from './shapes';

/**
 * Everything ahead of the cab: the radiator and its shell, the bonnet's fixed top, the two
 * lift-up side panels (their own parts: the view hinges them), the front wings and lamps,
 * and the engine itself with the parts the player will come to work on.
 */
const P = PAINT;
const B = BONNET;
const E = ENGINE;
const v3 = (p: readonly number[]): V3 => [p[0], p[1], p[2]];

/** The bonnet's half-width and shoulder height at z (it narrows toward the radiator). */
function bonnetAt(z: number): { half: number; shoulder: number; crown: number; crownHalf: number } {
  const t = (z - B.front) / (B.rear - B.front);
  const mix = (a: number, b: number) => a + (b - a) * t;
  return { half: mix(B.halfFront, B.halfRear), shoulder: mix(B.shoulderFront, B.shoulderRear), crown: mix(B.crownFront, B.crownRear), crownHalf: mix(B.crownHalfFront, B.crownHalfRear) };
}

/** The radiator's shell and grille, the bonnet's fixed top with its centre hinge, the wings and the lamps. */
export function bonnetParts(): G[] {
  const g: G[] = [];
  // ---- the radiator shell: a frame with chamfered shoulders, the core behind upright bars ----
  // (The shell, its bars and the valance are one part that comes off, `grille`: sim/parts.ts.)
  const f = bonnetAt(B.front);
  const outline: [number, number][] = [[-f.half, 0.98], [f.half, 0.98], [f.half, f.shoulder], [f.crownHalf + 0.06, f.crown + 0.01], [-f.crownHalf - 0.06, f.crown + 0.01], [-f.half, f.shoulder]];
  g.push(frontShape(outline, B.front - 0.13, B.front, P.olive, 'army'));
  g.push(span(-f.half + 0.07, f.half - 0.07, 1.07, f.shoulder + 0.03, B.front - 0.136, B.front - 0.13, P.black, 'core'));
  for (let i = 0; i < 8; i++) {
    const x = -f.half + 0.07 + ((i + 0.5) * (2 * f.half - 0.14)) / 8;
    g.push(span(x - 0.014, x + 0.014, 1.06, f.shoulder + 0.04, B.front - 0.16, B.front - 0.13, P.oliveDark, 'army'));
  }
  g.push(span(-f.half + 0.05, f.half - 0.05, 1.04, 1.075, B.front - 0.165, B.front - 0.13, P.olive, 'army'));
  g.push(span(-f.half + 0.05, f.half - 0.05, f.shoulder + 0.03, f.shoulder + 0.065, B.front - 0.165, B.front - 0.13, P.olive, 'army'));
  // The header tank's filler cap on top, and the crank handle's hole below.
  // (The filler cap itself is a live part: view/truck/liveParts.ts.)
  g.push(drum('z', 0.04, 0.02, [0, 1.01, B.front - 0.135], P.black, 8));
  // The valance under it, between the frame horns.
  g.push(span(-0.46, 0.46, 0.72, 0.98, B.front - 0.1, B.front - 0.06, P.oliveDark, 'army'));
  panel('grille', g.slice(0), true);

  // ---- the bonnet's top: a crowned strip from the radiator to the scuttle, 2.5 cm thick ----
  const top = (z: number): { z: number; pts: [number, number][] } => {
    const s = bonnetAt(z);
    return { z, pts: [[-s.half, s.shoulder], [-s.crownHalf, s.crown], [s.crownHalf, s.crown], [s.half, s.shoulder], [s.half, s.shoulder - 0.025], [s.crownHalf, s.crown - 0.025], [-s.crownHalf, s.crown - 0.025], [-s.half, s.shoulder - 0.025]] };
  };
  const topParts = g.length;
  g.push(loft([top(B.front), top(B.rear)], P.olive, 'army', { caps: true }));
  // The centre hinge, and the rubber buffers the side panels shut against.
  g.push(rod([0, B.crownFront + 0.008, B.front], [0, B.crownRear + 0.008, B.rear], 0.012, P.oliveDark, 5, 'army'));
  for (const z of [B.front + 0.25, (B.front + B.rear) / 2, B.rear - 0.25]) {
    g.push(span(-0.05, 0.05, bonnetAt(z).crown, bonnetAt(z).crown + 0.012, z - 0.03, z + 0.03, P.oliveDark, 'army'));
  }

  panel('bonnetTop', g.slice(topParts), true);

  // ---- front wings: an angular guard over each wheel, running back into the cab's step ----
  /** Where the engine bay's side walls stand (x): just outside the frame's rails, inside a front tyre's sweep on full lock. */
  const BAY_WALL = 0.47;
  const wheel = WHEELBASE_FRONT;
  // (Their tops well clear of the tyres: at 1.37 a tyre on a closing spring came up through them.)
  const wingTop = WING.front;
  const profile: [number, number][] = [[wheel - 0.92, 0.98], [wheel - 0.82, 1.3], [wheel - 0.54, wingTop], [wheel + 0.44, wingTop], [wheel + 0.64, wingTop - 0.2], [CABIN.front + 0.06, 0.82], [CABIN.front + 0.3, 0.76]];
  const x0 = HALF_TRACK - 0.25;
  const x1 = HALF_TRACK + 0.27;
  // The headlamps stand level with the radiator, between it and the wings' noses.
  const lampX = x0 + 0.08;
  const lampY = 1.52;
  const lampZ = B.front + 0.01;
  g.push(
    ...bothSides([
      panel('wingR', sideShape(band(profile, 0.03), x0, x1, P.olive, 'army'), true),
      // A rolled edge along the outside: it stands a little proud of the wing, above and outside it
      // (flush with it, its top and outer faces lay in the wing's own and the two flickered).
      panel('wingR', sideShape(band(profile.map(([z, y]) => [z, y + 0.007] as [number, number]), 0.062), x1 - 0.022, x1 + 0.012, P.oliveDark, 'army'), true),
      // The engine bay's side wall under the bonnet's side panel, close by the frame (where the
      // bonnet widens it stays in: following the bonnet out, it stood where a tyre on full lock
      // sweeps), and the shelf from its top, under the panel's foot, out to the wing.
      // (The wall and its two shelves are one part, the inner wing, `innerWingR`.)
      ...panel('innerWingR', [
      span(BAY_WALL - 0.012, BAY_WALL + 0.012, 0.98, B.skirt, B.front, B.rear, P.oliveDark, 'army'),
      loft(
        [B.front, B.rear].map((z) => ({ z, pts: [[BAY_WALL - 0.012, B.skirt - 0.025], [bonnetAt(z).half + 0.012, B.skirt - 0.025], [bonnetAt(z).half + 0.012, B.skirt], [BAY_WALL - 0.012, B.skirt]] as [number, number][] })),
        P.oliveDark,
        'army',
        { caps: true },
      ),
      loft(
        [wheel - 0.54, wheel + 0.44].map((z) => ({ z, pts: [[BAY_WALL, B.skirt - 0.025], [x0 + 0.01, wingTop - 0.025], [x0 + 0.01, wingTop], [BAY_WALL, B.skirt]] as [number, number][] })),
        P.oliveDark,
        'army',
        { caps: true },
      ),
      ], true),
      // A stay from the wing's nose to the frame.
      panel('wingR', rod([x0 + 0.1, 1.0, wheel - 0.88], [0.46, 0.9, -3.1], 0.014, P.chassis, 4, 'chassis')),
      // The headlamp: a bowl on a stalk, its lens, and a guard of three bars.
      panel('lampR', turned('z', [[-0.1, 0.1], [-0.1, 0.12], [-0.06, 0.125], [0.02, 0.1], [0.08, 0.045], [0.085, 0.001]], [lampX, lampY, lampZ], P.olive, 10, 'army')),
      panel('lampR', turned('z', [[-0.103, 0.001], [-0.103, 0.106], [-0.098, 0.106]], [lampX, lampY, lampZ], P.lamp, 10)),
      panel('lampR', rod([lampX, 1.3, lampZ + 0.12], [lampX, lampY - 0.1, lampZ + 0.02], 0.022, P.oliveDark, 5, 'army')),
      panel('lampR', rod([bonnetAt(B.front).half - 0.02, lampY, lampZ + 0.03], [lampX - 0.08, lampY, lampZ + 0.03], 0.018, P.oliveDark, 5, 'army')),
      ...panel('lampR', [-0.055, 0, 0.055].map((dy) => span(lampX - 0.12, lampX + 0.12, lampY + dy - 0.006, lampY + dy + 0.006, lampZ - 0.125, lampZ - 0.11, P.chassis, 'chassis'))),
      ...panel('lampR', [-0.12, 0.12].map((dx) => rod([lampX + dx, lampY - 0.065, lampZ - 0.118], [lampX + dx, lampY + 0.065, lampZ - 0.118], 0.006, P.chassis, 4, 'chassis'))),
      ...panel('lampR', [-0.12, 0.12].map((dx) => rod([lampX + dx, lampY, lampZ - 0.118], [lampX + dx * 0.95, lampY, lampZ - 0.04], 0.006, P.chassis, 4, 'chassis'))),
      // A small side lamp on the wing's top, out by the edge.
      panel('wingR', drum('z', 0.04, 0.07, [x1 - 0.1, wingTop + 0.05, wheel - 0.4], P.olive, 8, 'army')),
      panel('wingR', drum('z', 0.03, 0.01, [x1 - 0.1, wingTop + 0.05, wheel - 0.44], P.lampAmber, 8)),
      panel('wingR', span(x1 - 0.115, x1 - 0.085, wingTop - 0.01, wingTop + 0.03, wheel - 0.42, wheel - 0.38, P.oliveDark, 'army')),
    ]),
  );
  return g;
}

/**
 * One half of the bonnet's top (`side` -1 left, +1 right), from the centre hinge out to the
 * shoulder, in place and shut: drawn on its own only while a half is folded up about the centre
 * hinge (owner, 21 Nov 2026: "it should, upon a second click, hinge up to the center hinge, right
 * down the center line of the bonnet ... a double hinged bonnet"; view/truckView.ts). Shut, the
 * top is part of her body (`bonnetTop`). Also returns the centre hinge's line.
 */
export function bonnetTopHalf(side: -1 | 1): { parts: G[]; axisFront: V3; axisRear: V3 } {
  const half = (z: number): { z: number; pts: [number, number][] } => {
    const s = bonnetAt(z);
    const pts: [number, number][] =
      side < 0
        ? [[-s.half, s.shoulder], [-s.crownHalf, s.crown], [0, s.crown], [0, s.crown - 0.025], [-s.crownHalf, s.crown - 0.025], [-s.half, s.shoulder - 0.025]]
        : [[0, s.crown], [s.crownHalf, s.crown], [s.half, s.shoulder], [s.half, s.shoulder - 0.025], [s.crownHalf, s.crown - 0.025], [0, s.crown - 0.025]];
    return { z, pts };
  };
  const parts: G[] = [loft([half(B.front), half(B.rear)], P.olive, 'army', { caps: true })];
  // (The hinge's pin goes up with the left half: it turns on its own line.)
  if (side < 0) parts.push(rod([0, B.crownFront + 0.008, B.front], [0, B.crownRear + 0.008, B.rear], 0.012, P.oliveDark, 5, 'army'));
  return { parts, axisFront: [0, B.crownFront + 0.008, B.front], axisRear: [0, B.crownRear + 0.008, B.rear] };
}

/**
 * One of the bonnet's two side panels, in place and shut (the right-hand one; the view
 * mirrors it for the left and hinges each along its top edge): a flat sheet from the
 * bonnet's shoulder down to its skirt, with two rows of louvres, a lifting handle and two
 * catches. Also returns where its hinge runs.
 */
export function sidePanelParts(): { parts: G[]; hingeFront: V3; hingeRear: V3 } {
  const front = bonnetAt(B.front);
  const rear = bonnetAt(B.rear);
  // The sheet stands on the plane through the hinge line and straight down: built as a
  // sheared slab, front edge to rear edge.
  const slab = (z: number) => {
    const s = bonnetAt(z);
    return { z, pts: [[s.half, s.shoulder - 0.004], [s.half + 0.022, s.shoulder - 0.004], [s.half + 0.022, B.skirt], [s.half, B.skirt]] as [number, number][] };
  };
  const parts: G[] = [loft([slab(B.front + 0.012), slab(B.rear - 0.012)], P.oliveLight, 'army', { caps: true })];
  // Louvres: two rows of pressed slots, each a little hood standing out of the sheet.
  for (const zc of [B.front + 0.52, B.rear - 0.5]) {
    for (let i = 0; i < 6; i++) {
      const z = zc;
      const y = 1.4 + i * 0.045;
      const x = bonnetAt(z).half + 0.022;
      parts.push(part(new THREE.BoxGeometry(0.018, 0.022, 0.5).rotateZ(0.5).rotateY(-0.083).translate(x + 0.004, y, z), P.olive, 'army'));
      parts.push(part(new THREE.BoxGeometry(0.004, 0.012, 0.46).rotateY(-0.083).translate(x + 0.003, y - 0.016, z), P.black));
    }
  }
  // The lifting handle at the bottom middle, and a catch near each end.
  const zm = (B.front + B.rear) / 2;
  const xm = bonnetAt(zm).half + 0.022;
  parts.push(...pipe([[xm, B.skirt + 0.07, zm - 0.09], [xm + 0.04, B.skirt + 0.07, zm - 0.07], [xm + 0.04, B.skirt + 0.07, zm + 0.07], [xm, B.skirt + 0.07, zm + 0.09]], 0.01, P.chassis, 5, 'chassis'));
  for (const z of [B.front + 0.16, B.rear - 0.16]) {
    const x = bonnetAt(z).half + 0.022;
    parts.push(span(x, x + 0.016, B.skirt + 0.01, B.skirt + 0.09, z - 0.02, z + 0.02, P.chassis, 'chassis'));
  }
  return { parts, hingeFront: [front.half + 0.011, front.shoulder, B.front], hingeRear: [rear.half + 0.011, rear.shoulder, B.rear] };
}

/**
 * The engine: an in-line six-cylinder diesel, its fuel system down her left side (the
 * driver's), exhaust and electrics down her right, radiator and fan in front. An original,
 * generic engine: no maker's layout copied. The parts the player will work on at build
 * step 6 are where `ENGINE` (layout.ts) says.
 */
export function engineParts(): G[] {
  const g: G[] = [];
  const mid = (E.front + E.rear) / 2;
  const len = E.rear - E.front;
  // ---- the engine itself: sump, block, head, rocker cover, timing case, flywheel housing ----
  // (The engine comes off whole, by crane (run 2, P7): what is hers is named `engine`, `panelSince`.)
  let e0 = g.length;
  g.push(frontShape([[-0.13, 0.8], [0.13, 0.8], [0.17, E.sump], [-0.17, E.sump]], E.front + 0.1, E.rear, P.engine, 'machinery'));
  g.push(span(-E.half, E.half, E.sump, E.deck, E.front, E.rear, P.engine, 'machinery'));
  g.push(span(-E.half + 0.015, E.half - 0.015, E.deck, E.cover, E.front + 0.02, E.rear - 0.02, P.engine, 'machinery'));
  g.push(frontShape([[-0.11, E.cover], [0.11, E.cover], [0.11, E.top - 0.03], [0.08, E.top], [-0.08, E.top], [-0.11, E.top - 0.03]], E.front + 0.04, E.rear - 0.04, P.engine, 'machinery'));
  g.push(span(-0.2, 0.2, 0.92, E.deck - 0.02, E.front - 0.05, E.front, P.engine, 'machinery'));
  g.push(drum('z', 0.24, 0.1, [0, 1.04, E.rear + 0.04], P.engine, 10, 'machinery'));
  // Core plugs along the block, rocker cover nuts, the oil filler cap and the breather.
  for (let i = 0; i < 3; i++) {
    for (const s of [-1, 1]) g.push(drum('x', 0.025, 0.012, [s * (E.half + 0.004), 1.2, E.front + 0.25 + i * 0.36], P.brass, 6, 'bare'));
    g.push(drum('y', 0.014, 0.014, [0, E.top + 0.006, E.front + 0.2 + i * 0.39], P.steel, 6, 'bare'));
  }
  // (The oil filler's cap is a live part: view/truck/liveParts.ts.)
  g.push(...pipe([[0.06, E.top, E.rear - 0.16], [0.06, E.top + 0.05, E.rear - 0.16], [0.2, E.top + 0.02, E.rear - 0.12], [0.26, E.cover - 0.1, E.rear - 0.1]], 0.016, P.rubber, 5, 'rubber'));
  g.push(...liftEye(ENGINE_EYE));
  panelSince(g, e0, 'engine');

  // ---- cooling: radiator, fan and its belt, water pump, the two hoses ----
  const rz = B.front - 0.05;
  // (The radiator: its core, tanks, side frames and filler neck are a part that comes off, `radiator`.)
  g.push(...panel('radiator', [
    span(-0.41, 0.41, 1.06, 1.68, rz - 0.035, rz + 0.035, P.black, 'core'),
    span(-0.43, 0.43, 1.66, 1.78, rz - 0.05, rz + 0.05, P.chassis, 'machinery'),
    span(-0.43, 0.43, 1.0, 1.08, rz - 0.05, rz + 0.05, P.chassis, 'machinery'),
    ...[-1, 1].map((s) => span(s * 0.41, s * 0.44, 1.06, 1.68, rz - 0.045, rz + 0.045, P.chassis, 'machinery')),
    drum('y', 0.03, 0.08, [E.radiatorCap[0], 1.8, E.radiatorCap[2]], P.chassis, 6, 'machinery'),
  ]));
  // (The fan itself, its blades and boss, turns: it is its own part, `fanParts`.)
  const [fx, fy, fz] = E.fan;
  g.push(drum('z', 0.045, 0.09, [fx, fy, fz + 0.06], P.engine, 8, 'machinery'));
  g.push(drum('z', 0.085, 0.03, [fx, fy, fz + 0.12], P.chassis, 10, 'chassis'));
  g.push(drum('z', 0.11, 0.03, [0, 1.02, E.front - 0.07], P.chassis, 10, 'chassis'));
  // The belt: fan pulley, crank pulley, generator.
  const gen = v3(E.generator);
  g.push(...pipe([[fx - 0.07, fy + 0.04, fz + 0.12], [-0.1, 1.04, E.front - 0.07]], 0.008, P.rubber, 4), ...pipe([[0.09, 1.0, E.front - 0.07], [gen[0] + 0.03, gen[1] - 0.05, fz + 0.12], [fx + 0.06, fy + 0.06, fz + 0.12]], 0.008, P.rubber, 4));
  g.push(...pipe([[0.04, E.cover - 0.04, E.front], [0.08, E.cover + 0.04, E.front - 0.08], [0.14, 1.72, rz + 0.05]], 0.03, P.rubber, 6, 'rubber'));
  g.push(...pipe([[-0.12, 1.14, E.front - 0.05], [-0.2, 1.08, E.front - 0.12], [-0.22, 1.06, rz + 0.05]], 0.03, P.rubber, 6, 'rubber'));
  for (const p of [[0.08, E.cover + 0.04, E.front - 0.08], [-0.2, 1.08, E.front - 0.12]] as V3[]) g.push(drum('z', 0.034, 0.012, p, P.steel, 6, 'bare'));

  // ---- her left side: the fuel system ----
  // The injection pump: an in-line pump with six delivery unions, its governor at the back,
  // and a pipe from each union up to its injector in the head.
  const [px, py, pz] = E.injectionPump;
  e0 = g.length;
  g.push(span(px - 0.06, px + 0.06, py - 0.1, py + 0.08, pz - 0.2, pz + 0.2, P.engine, 'machinery'));
  g.push(ball(0.085, [px, py - 0.01, pz + 0.24], P.engine, [0.9, 1, 1], 'machinery'));
  g.push(span(px + 0.06, -E.half, py - 0.08, py - 0.02, pz - 0.12, pz + 0.12, P.engine, 'machinery'));
  for (let i = 0; i < 6; i++) {
    const uz = pz - 0.165 + i * 0.066;
    const iz = E.front + 0.12 + i * ((len - 0.24) / 5);
    g.push(drum('y', 0.014, 0.035, [px, py + 0.095, uz], P.brass, 6, 'bare'));
    g.push(...pipe([[px, py + 0.11, uz], [px + 0.02, E.cover + 0.03, uz], [-E.half - 0.03, E.cover + 0.04, iz], [-E.half + 0.03, E.cover - 0.02, iz]], 0.006, P.steel, 4, 'bare'));
    g.push(drum('y', 0.018, 0.09, [-E.half + 0.04, E.cover - 0.02, iz], P.steel, 6, 'bare'));
  }
  panelSince(g, e0, 'engine');
  // The stop lever on the governor (the cab's stop knob pulls it by a cable back to the firewall).
  const stop = v3(E.stopLever);
  // (The lever itself is a live part: view/truck/liveParts.ts.)
  g.push(...pipe([stop, [stop[0] - 0.02, stop[1] + 0.12, -1.75], [-0.42, 1.62, CABIN.front - 0.02]], 0.006, P.black, 4));
  // The fuel filter on the firewall end of the block, with its bleed screw on top.
  const [flx, fly, flz] = E.fuelFilter;
  g.push(span(flx - 0.07, flx + 0.07, fly + 0.06, fly + 0.1, flz - 0.07, flz + 0.07, P.engine, 'machinery'));
  g.push(turned('y', [[fly - 0.12, 0.001], [fly - 0.12, 0.05], [fly - 0.09, 0.062], [fly + 0.06, 0.062]], [flx, 0, flz], P.steel, 10, 'bare'));
  g.push(span(flx + 0.07, -E.half + 0.02, fly + 0.04, fly + 0.08, flz - 0.03, flz + 0.03, P.chassis, 'chassis'));
  // The lift pump low on the block, with its hand priming lever.
  const [lx, ly, lz] = E.liftPump;
  g.push(ball(0.06, [lx, ly, lz], P.engine, [0.9, 1, 1], 'machinery'), drum('y', 0.04, 0.04, [lx, ly + 0.06, lz], P.steel, 8, 'bare'));
  // Fuel lines: up from the tank, lift pump to filter, filter to injection pump.
  g.push(...pipe([[-0.42, 0.95, -1.5], [lx - 0.02, ly - 0.02, lz + 0.1], [lx, ly - 0.04, lz + 0.03]], 0.008, P.brass, 4, 'bare'));
  g.push(...pipe([[lx, ly + 0.08, lz], [flx + 0.02, fly + 0.02, flz - 0.12], [flx + 0.05, fly + 0.08, flz - 0.06]], 0.008, P.brass, 4, 'bare'));
  g.push(...pipe([[flx - 0.05, fly + 0.08, flz - 0.06], [px - 0.03, py + 0.14, pz + 0.3], [px - 0.03, py + 0.07, pz + 0.18]], 0.008, P.brass, 4, 'bare'));
  // The dipstick, with a ring to pull it by.
  const dip = v3(E.dipstick);
  g.push(rod([dip[0], 1.1, dip[2]], dip, 0.007, P.steel, 4, 'bare'));

  // ---- her right side: exhaust, air, electrics ----
  // Exhaust manifold: a log along the head with a stub to each port, the downpipe at its back.
  e0 = g.length;
  g.push(drum('z', 0.05, len - 0.3, [0.25, 1.42, mid], P.exhaust, 7, 'rust'));
  for (let i = 0; i < 6; i++) g.push(rod([E.half - 0.02, E.deck + 0.05, E.front + 0.14 + i * ((len - 0.28) / 5)], [0.25, 1.43, E.front + 0.14 + i * ((len - 0.28) / 5)], 0.03, P.exhaust, 5, 'rust'));
  // Inlet manifold above it, fed from the oil-bath air cleaner by the firewall.
  g.push(drum('z', 0.04, len - 0.4, [0.24, E.cover + 0.02, mid], P.engine, 7, 'machinery'));
  for (let i = 0; i < 3; i++) g.push(rod([E.half - 0.03, E.cover - 0.03, E.front + 0.3 + i * 0.3], [0.24, E.cover + 0.02, E.front + 0.3 + i * 0.3], 0.026, P.engine, 5, 'machinery'));
  panelSince(g, e0, 'engine');
  const [ax, ay, az] = E.airCleaner;
  g.push(turned('y', [[ay - 0.16, 0.001], [ay - 0.16, 0.1], [ay - 0.13, 0.115], [ay + 0.1, 0.115], [ay + 0.13, 0.09], [ay + 0.17, 0.05], [ay + 0.17, 0.001]], [ax, 0, az], P.olive, 10, 'army'));
  g.push(drum('y', 0.122, 0.02, [ax, ay - 0.03, az], P.chassis, 10, 'chassis'));
  g.push(...pipe([[ax - 0.08, ay + 0.1, az - 0.06], [0.28, E.cover + 0.08, az - 0.2], [0.24, E.cover + 0.03, E.rear - 0.4]], 0.035, P.rubber, 6, 'rubber'));
  g.push(span(ax - 0.02, ax + 0.02, ay - 0.1, ay + 0.06, az + 0.1, CABIN.front - 0.02, P.chassis, 'chassis'));
  // Generator at the front (belt-driven), starter motor low at the back with its solenoid, oil filter between.
  e0 = g.length;
  g.push(drum('z', 0.065, 0.22, [gen[0], gen[1], gen[2]], P.chassis, 8, 'machinery'), drum('z', 0.045, 0.03, [gen[0], gen[1], fz + 0.12], P.chassis, 8, 'chassis'));
  g.push(rod([gen[0], gen[1] + 0.06, gen[2]], [E.half, 1.34, gen[2] + 0.04], 0.014, P.chassis, 4, 'chassis'));
  panelSince(g, e0, 'engine');
  const st = v3(E.starter);
  // (The starter comes off: a slot of the parts catalogue, sim/parts.ts `starter`.)
  g.push(...panel('starter', [drum('z', 0.07, 0.3, st, P.chassis, 8, 'machinery'), drum('z', 0.035, 0.16, [st[0] + 0.02, st[1] + 0.09, st[2] + 0.02], P.chassis, 6, 'machinery')]));
  const of = v3(E.oilFilter);
  e0 = g.length;
  g.push(turned('y', [[of[1] - 0.13, 0.001], [of[1] - 0.13, 0.045], [of[1] - 0.1, 0.058], [of[1] + 0.07, 0.058], [of[1] + 0.07, 0.001]], [of[0], 0, of[2]], P.lampAmber, 8, 'machinery'));
  g.push(span(E.half - 0.01, of[0] + 0.04, of[1] + 0.07, of[1] + 0.11, of[2] - 0.05, of[2] + 0.05, P.engine, 'machinery'));
  panelSince(g, e0, 'engine');

  // ---- on the firewall: the wiring loom, a regulator box, and the engine's two mountings ----
  g.push(span(0.1, 0.3, 1.66, 1.8, CABIN.front - 0.07, CABIN.front - 0.02, P.black, 'crackle'));
  g.push(...pipe([[0.2, 1.66, CABIN.front - 0.05], [0.3, 1.5, CABIN.front - 0.06], [gen[0] + 0.02, gen[1] + 0.08, gen[2] + 0.1]], 0.009, P.black, 4));
  g.push(...pipe([[0.22, 1.66, CABIN.front - 0.05], [0.42, 1.2, -1.45], [st[0] + 0.03, st[1] + 0.13, st[2]]], 0.012, P.black, 4));
  for (const s of [-1, 1]) g.push(tilted(0.06, 0.05, 0.14, 0, [s * 0.3, 1.02, E.front + 0.22], P.chassis, 'chassis'), tilted(0.06, 0.05, 0.14, 0, [s * 0.3, 1.02, E.rear - 0.2], P.chassis, 'chassis'));
  return g;
}

/** The Ranger's engine's lifting eye (design frame): on top of her rocker cover, over the block's middle (sim/parts.ts). */
const ENGINE_EYE = ENGINE_EYES.ranger as [number, number, number];

/**
 * The cooling fan: four blades on a boss, about its own shaft (the origin, turning about z).
 * The view puts it at `ENGINE.fan` and turns it with the engine.
 */
export function fanParts(): G[] {
  const g: G[] = [drum('z', 0.07, 0.05, [0, 0, 0.01], P.engine, 8, 'machinery')];
  for (let i = 0; i < 4; i++) g.push(part(new THREE.BoxGeometry(0.1, 0.24, 0.012).translate(0, 0.14, 0).rotateY(0.35).rotateZ((i / 4) * Math.PI * 2 + 0.4), P.chassis, 'chassis'));
  return g;
}
