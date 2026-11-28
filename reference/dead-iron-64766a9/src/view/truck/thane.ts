import * as THREE from 'three';
import { CONFIG } from '../../config';
import { part } from '../geometry';
import { PAINT as P } from './layout';
import { ball, drum, frontShape, loft, mirrored, panel, pipe, rod, sideShape, span, tilted, turned, type G, type V3 } from './shapes';
import { worksOf } from './works';

/**
 * THE TORRIDON THANE (CONFIG.vehicles.thane; run 4): a heavy main battle tank, drawn for her.
 * An original design of the kind of the British heavy tanks of the 1960s and 70s: no real
 * maker's shape, name or badge.
 *
 * How she is laid out (design frame: x right, y up from the ground, forward -z, the origin on
 * the ground midway along her road wheels):
 *  - a TUB between the tracks (x within 1.02), her belly 0.5 m up, with a long sloped glacis
 *    at the bow;
 *  - SPONSONS out over the tracks (to x 1.72): 1.55 m high beside the turret, stepping down
 *    to the ENGINE DECK (1.42) behind it;
 *  - the DRIVER sits in the middle of the bow in an open well, his head out of the hatch,
 *    with a steering bar, a gear lever to his right, and a small panel of dials on the glacis
 *    in front of him (view/truck/works.ts THANE);
 *  - the TURRET, a rounded casting with a long gun and a bustle that overhangs the engine
 *    deck; the commander's cupola on its right (the second seat: head out);
 *  - the ENGINE under a louvred deck lid that lifts at its tail (her "bonnet"): what is worked
 *    by hand is along the top of the engine and down its sides, reached from behind her or
 *    from her deck;
 *  - SKIRT plates down each side over the top of the tracks, stowage bins beside the turret,
 *    the batteries in a locker in the right sponson, the fuel filler on the left rear sponson.
 *
 * Her road wheels and tracks are drawn by view/truck/tracks.ts from `thaneWheel` and `THANE_RUN`.
 */
const W = worksOf('thane');
const T = CONFIG.vehicles.thane;

/** The main lines of her hull (m). */
export const THANE = { tub: 1.02, out: 1.72, belly: 0.5, shelf: 1.12, roof: 1.55, deck: 1.42, nose: -3.75, bow: -2.9, wellBack: -1.95, well: 0.45, step: 1.5, tail: 3.56, skirt: [0.62, 1.14] as [number, number] } as const;

/**
 * Her tracks' run, for view/truck/tracks.ts: the idler at the bow and the sprocket at the tail
 * (z, y of each one's middle, and the radius the plates' middle line goes round it at), the
 * height of the top run, and the plates (how long, how thick, how many to a side).
 */
export const THANE_RUN = { idler: { z: -3.3, y: 0.7, r: 0.35 }, sprocket: { z: 3.25, y: 0.72, r: 0.37 }, top: 1.05, plate: { long: 0.15, thick: 0.04, bar: 0.03 }, pitch: 0.165 } as const;

/** Her nose in side view (z, y): the lower bow plate, the nose, and the glacis up to the roof. */
const glacisY = (z: number): number => 1.08 + ((z - THANE.nose) / (THANE.bow - THANE.nose)) * (THANE.roof - 1.08);

export function thaneParts(): { body: G[]; glass: G[]; door: G[]; doorGlass: { left: G; right: G }; doorHinge: V3; doorHandles: V3[]; lid: { parts: G[]; hinge: V3; handles: V3[]; open: number } } {
  const g: G[] = [];
  const H = THANE;
  const L = W.locker;
  // ---- the tub between the tracks, and the bow ----
  g.push(span(-H.tub, H.tub, H.belly, H.shelf, -3.2, 3.5, P.oliveDark, 'army'));
  const bow = (back: number): [number, number][] => [[-3.2, H.belly], [H.nose, 1.0], [H.nose, 1.08], [H.bow, H.roof], [back, H.roof], [back, H.belly]];
  // (Either side of the driver's well the bow runs back to the turret; in the middle it stops at the well.)
  g.push(sideShape(bow(H.wellBack), H.well, H.tub, P.olive, 'army'), sideShape(bow(H.wellBack), -H.tub, -H.well, P.olive, 'army'));
  g.push(sideShape(bow(H.bow + 0.04), -H.well, H.well, P.olive, 'army'));
  // The well: its floor and back wall dark, a seat back, and the hatch's lid swung open onto the roof beside it.
  g.push(span(-H.well, H.well, H.shelf, H.shelf + 0.02, H.bow, H.wellBack, P.chassis, 'chassis'));
  g.push(span(-0.22, 0.22, H.shelf + 0.02, 1.5, H.wellBack - 0.1, H.wellBack - 0.03, P.canvasDark, 'canvas'));
  g.push(span(-0.5, -0.47, H.roof, H.roof + 0.05, H.bow + 0.05, H.wellBack - 0.05, P.oliveDark, 'army'), span(-1.0, -0.5, H.roof, H.roof + 0.04, H.bow + 0.08, H.wellBack - 0.08, P.olive, 'army'));
  // The dials' panel on the glacis in front of him.
  const D = W.cab.dash;
  g.push(tilted(1.3, 0.24, 0.05, D.tilt, [0, D.y + 0.012, D.z - 0.03], P.oliveDark, 'army'));
  // ---- under the turret, and the sponsons over the tracks ----
  g.push(span(-H.tub, H.tub, H.shelf, H.roof, H.wellBack, H.step, P.olive, 'army'));
  g.push(span(-H.out, -H.tub, H.shelf, H.roof, H.bow, H.step, P.olive, 'army'));
  // (Her right sponson leaves a recess for the battery locker: view/truck/liveParts.ts draws what is in it.)
  g.push(span(H.tub, H.out, H.shelf, H.roof, H.bow, L.z0, P.olive, 'army'), span(H.tub, L.x0, H.shelf, H.roof, L.z0, L.z1, P.olive, 'army'), span(L.x0, H.out, H.shelf, L.y1 - L.lid, L.z0, L.z1, P.olive, 'army'), span(H.tub, H.out, H.shelf, H.roof, L.z1, H.step, P.olive, 'army'));
  // The engine compartment: its sponsons, the bulkhead's step, the tail plate, the deck's frame round the lid.
  for (const s of [-1, 1]) g.push(span(Math.min(s * H.tub, s * H.out), Math.max(s * H.tub, s * H.out), H.shelf, H.deck, H.step, 3.6, P.olive, 'army'));
  g.push(span(-H.tub, H.tub, H.belly, H.deck, 3.5, H.tail, P.oliveDark, 'army'));
  g.push(span(-H.tub, H.tub, H.deck - 0.04, H.deck, H.step, 1.56, P.oliveDark, 'army'), span(-H.tub, H.tub, H.deck - 0.04, H.deck, 3.44, 3.5, P.oliveDark, 'army'));
  // The front mudguards over the idlers (they come off), and the skirt plates down each side.
  const guard = panel('guardR', [span(1.04, H.out, H.shelf, H.shelf + 0.035, -3.62, H.bow, P.olive, 'army'), span(1.04, H.out, 0.98, H.shelf + 0.035, -3.66, -3.62, P.olive, 'army')], true);
  const skirt = panel('skirtR', [span(H.out, H.out + 0.03, H.skirt[0], H.skirt[1], -2.85, 3.3, P.olive, 'army')], true);
  const bin = panel('binR', [span(1.3, 1.62, H.roof, 1.9, -0.5, 0.7, P.olive, 'army'), span(1.3, 1.64, 1.9, 1.925, -0.52, 0.72, P.oliveDark, 'army')]);
  // Headlamps on the glacis (the lit lens is the view's): a housing and a guard bar each.
  const [lx, ly, lz] = W.lenses[0];
  const lamp = panel('lampR', [drum('z', 0.11, 0.12, [lx, ly, lz + 0.065], P.oliveDark, 10, 'army'), span(lx - 0.02, lx + 0.02, glacisY(lz + 0.06), ly - 0.1, lz + 0.03, lz + 0.1, P.oliveDark, 'army')]);
  for (const side of [guard, skirt, bin, lamp]) g.push(...side, ...side.map(mirrored));
  // Tow eyes at bow and tail, the two exhaust pipes out of the tail plate, the fuel filler's neck.
  for (const x of [-0.6, 0.6]) {
    g.push(span(x - 0.04, x + 0.04, 0.86, 1.02, H.nose - 0.07, H.nose + 0.02, P.iron, 'chassis'), span(x - 0.04, x + 0.04, 0.86, 1.02, H.tail, H.tail + 0.1, P.iron, 'chassis'));
    g.push(drum('z', 0.07, 0.3, [x, T.exhaust[1], H.tail + 0.12], P.exhaust, 8, 'rust'));
  }
  g.push(drum('y', 0.05, 0.05, [W.filler[0], H.deck + 0.012, W.filler[2]], P.oliveDark, 8, 'army'));
  // The idlers and the sprockets (the tracks go round them: view/truck/tracks.ts).
  const R = THANE_RUN;
  for (const s of [-1, 1]) {
    const x = s * T.track.halfTrack;
    g.push(drum('x', R.idler.r - 0.03, 0.42, [x, R.idler.y, R.idler.z], P.oliveDark, 14, 'army'), drum('x', R.sprocket.r - 0.03, 0.42, [x, R.sprocket.y, R.sprocket.z], P.iron, 14, 'chassis'));
    g.push(drum('x', 0.12, 0.5, [x, R.sprocket.y, R.sprocket.z], P.oliveDark, 8, 'army'));
    // (The axle's stub from the tub to each, and the track's return rollers under the skirt.)
    g.push(span(Math.min(s * H.tub, x), Math.max(s * H.tub, x), R.idler.y - 0.06, R.idler.y + 0.06, R.idler.z - 0.06, R.idler.z + 0.06, P.chassis, 'chassis'));
    for (const z of [-1.9, -0.2, 1.5]) g.push(drum('x', 0.11, 0.3, [x, R.top - 0.13, z], P.oliveDark, 8, 'army'));
  }

  // ---- the turret: a rounded casting, widest at its middle, with a bustle over the engine deck ----
  const ring = (half: number, y0: number, y1: number, z: number): { z: number; pts: [number, number][] } => {
    const c = Math.min(half * 0.45, (y1 - y0) * 0.45);
    return { z, pts: [[-half, y0 + c * 0.5], [-half, y1 - c], [-half + c, y1], [half - c, y1], [half, y1 - c], [half, y0 + c * 0.5], [half - c * 0.5, y0], [-half + c * 0.5, y0]] };
  };
  g.push(loft([ring(0.48, 1.72, 2.4, -1.78), ring(1.0, 1.6, 2.56, -1.3), ring(1.28, H.roof, 2.68, -0.45), ring(1.3, H.roof, 2.7, 0.3), ring(1.22, 1.62, 2.66, 1.05), ring(1.0, 1.98, 2.52, 1.95)], P.olive, 'army', { caps: true }));
  // The gun: its mantlet, a long barrel with a sleeve half way, and the muzzle.
  g.push(span(-0.3, 0.3, 1.9, 2.36, -1.95, -1.7, P.oliveDark, 'army'));
  g.push(drum('z', 0.085, 4.5, [0, 2.14, -4.1], P.olive, 10, 'army'), drum('z', 0.125, 0.75, [0, 2.14, -4.3], P.oliveDark, 10, 'army'), drum('z', 0.1, 0.12, [0, 2.14, -6.33], P.oliveDark, 10, 'army'));
  // The commander's cupola on her right, its hatch standing open behind it; the loader's hatch shut on her left.
  const [cx, , cz] = T.passengerEye;
  g.push(drum('y', 0.36, 0.2, [cx, 2.78, cz], P.oliveDark, 12, 'army'), tilted(0.6, 0.6, 0.035, -1.2, [cx, 3.02, cz + 0.5], P.olive, 'army'));
  g.push(drum('y', 0.3, 0.05, [-0.55, 2.71, 0.4], P.oliveDark, 12, 'army'));
  // A rail round the bustle, and an aerial's base.
  g.push(...pipe([[-0.98, 2.2, 1.98], [-0.98, 2.2, 2.12], [0.98, 2.2, 2.12], [0.98, 2.2, 1.98]], 0.014, P.oliveDark, 5, 'army'), drum('y', 0.03, 0.14, [-0.9, 2.7, 1.3], P.iron, 6, 'chassis'));

  // ---- the engine deck's lid: a louvred plate over the engine, hinged across her at its front edge ----
  const lid: G[] = [span(-0.99, 0.99, H.deck, H.deck + 0.035, 1.56, 3.44, P.olive, 'army')];
  for (let i = 0; i < 9; i++) lid.push(span(-0.8, 0.8, H.deck + 0.035, H.deck + 0.055, 1.75 + i * 0.19, 1.86 + i * 0.19, P.oliveDark, 'army'));
  lid.push(span(-0.1, 0.1, H.deck + 0.035, H.deck + 0.075, 3.36, 3.4, P.steel, 'bare'));

  // The driver's periscope block in the hatch's front edge is her only glass.
  const glass = [span(-0.14, 0.14, D.y + 0.125, D.y + 0.19, D.z - 0.1, D.z - 0.06, P.glass)];
  const none = new THREE.BufferGeometry();
  return {
    body: g,
    glass,
    // (No doors: her crew climb in over her side.)
    door: [],
    doorGlass: { left: none, right: none },
    doorHinge: [0, 0, 0],
    doorHandles: [],
    lid: { parts: lid, hinge: [0, H.deck + 0.02, 1.56], handles: [[0, H.deck + 0.06, 3.38], [-0.99, H.deck + 0.03, 2.6], [0.99, H.deck + 0.03, 2.6]], open: -1.0 },
  };
}

/**
 * Her engine, as it is seen with the deck lid up: the top of a long flat six (its rocker
 * cover and six injectors), the air cleaner at its front, the fuel filter with its bleed screw
 * and glass bowl, the lift pump and the injection pump down its left side, a radiator standing
 * along its right with the filler neck, the starter at its tail, the oil filler and dipstick.
 */
export function thaneEngineParts(): G[] {
  const g: G[] = [];
  const E = W.engine;
  const H = THANE;
  const top = 1.27;
  g.push(span(-0.42, 0.42, H.shelf, top - 0.03, 1.72, 3.05, P.engine, 'machinery'));
  g.push(frontShape([[-0.3, top - 0.03], [0.3, top - 0.03], [0.3, top], [0.24, top + 0.025], [-0.24, top + 0.025], [-0.3, top]], 1.8, 3.0, P.oliveDark, 'machinery'));
  for (const [x, y, z] of E.injectors) g.push(drum('y', 0.016, 0.05, [x, y - 0.025, z], P.steel, 6, 'bare'));
  // The air cleaner (the starting spray goes in at its mouth), and the gearbox's top behind the engine.
  g.push(drum('x', 0.11, 0.5, [E.intake[0] + 0.25, E.intake[1] - 0.06, E.intake[2]], P.oliveDark, 10, 'army'), drum('x', 0.05, 0.06, [E.intake[0], E.intake[1], E.intake[2]], P.chassis, 8, 'chassis'));
  g.push(span(-0.5, 0.5, H.shelf, 1.24, 3.1, 3.46, P.engine, 'machinery'));
  // Cooling: the radiator along her right, its header and filler neck (the cap is a live part), two hoses to the engine.
  g.push(...panel('radiator', [span(0.52, 0.9, H.shelf + 0.03, 1.33, 2.2, 3.3, P.black, 'core'), span(0.5, 0.92, 1.33, 1.36, 2.18, 3.32, P.chassis, 'machinery'), drum('y', 0.028, 0.03, [E.radiatorCap[0], 1.37, E.radiatorCap[2]], P.chassis, 6, 'machinery')]));
  g.push(...pipe([[0.42, 1.2, 2.0], [0.6, 1.25, 2.1], [0.7, 1.3, 2.2]], 0.03, P.rubber, 6, 'rubber'), ...pipe([[0.42, 1.16, 2.9], [0.5, 1.16, 3.0]], 0.03, P.rubber, 6, 'rubber'));
  // Her left side: the lift pump (its primer is a live part), the filter with its bleed screw, the injection pump and its stop lever.
  g.push(ball(0.05, [E.primer[0] + 0.05, E.primer[1], E.primer[2]], P.engine, [0.9, 1, 1], 'machinery'));
  const [bx, by, bz] = E.bleedScrew;
  g.push(turned('y', [[by - 0.17, 0.001], [by - 0.17, 0.045], [by - 0.14, 0.055], [by - 0.04, 0.055]], [bx, 0, bz], P.steel, 10, 'bare'));
  g.push(span(bx - 0.06, bx + 0.06, by - 0.04, by - 0.012, bz - 0.06, bz + 0.06, P.engine, 'machinery'), span(bx + 0.06, -0.42, by - 0.1, by - 0.06, bz - 0.02, bz + 0.02, P.chassis, 'chassis'));
  g.push(span(-0.56, -0.42, H.shelf + 0.02, 1.26, 2.7, 3.02, P.engine, 'machinery'));
  g.push(...pipe([[bx + 0.03, by - 0.08, bz + 0.05], [E.primer[0] + 0.05, E.primer[1] + 0.05, E.primer[2]]], 0.008, P.brass, 4, 'bare'), ...pipe([[E.primer[0] + 0.05, E.primer[1] - 0.04, E.primer[2]], [-0.5, 1.2, 2.72]], 0.008, P.brass, 4, 'bare'));
  g.push(rod([E.dipstick[0], H.shelf + 0.02, E.dipstick[2]], [E.dipstick[0], E.dipstick[1], E.dipstick[2]], 0.007, P.steel, 4, 'bare'));
  g.push(drum('y', 0.03, 0.04, [E.oilFiller[0], E.oilFiller[1] - 0.02, E.oilFiller[2]], P.chassis, 8, 'machinery'));
  // The starter, at the engine's tail on her right.
  g.push(panel('starter', drum('z', 0.06, 0.3, [0.27, 1.2, 3.22], P.chassis, 8, 'machinery')));
  return g;
}

/** Her cooling fan: six blades on a boss, about its own shaft (the origin, turning about z), at the tail of the engine bay. */
export function thaneFan(): G[] {
  const r = W.engine.fanRadius;
  const g: G[] = [drum('z', 0.035, 0.04, [0, 0, 0.01], P.engine, 8, 'machinery')];
  for (let i = 0; i < 6; i++) g.push(part(new THREE.BoxGeometry(0.05, r - 0.03, 0.008).translate(0, (r + 0.03) / 2, 0).rotateY(0.35).rotateZ((i / 6) * Math.PI * 2), P.oliveDark, 'machinery'));
  return g;
}

/**
 * One of her road wheels, about its own axle (the origin; its outer face is +x): a pair of
 * dished steel discs with solid rubber rims, the track's guide horns running between them.
 * Drawn a plate's thickness smaller than the model's wheel, which rolls on the track.
 */
export function thaneWheel(): G[] {
  const r = T.wheel.radius - THANE_RUN.plate.thick;
  const g: G[] = [];
  for (const x of [-0.11, 0.11]) {
    g.push(drum('x', r, 0.13, [x, 0, 0], 0x1b1b1a, 14, 'rubber'));
    g.push(drum('x', r - 0.045, 0.14, [x, 0, 0], P.olive, 14, 'army'));
  }
  g.push(drum('x', 0.16, 0.32, [0, 0, 0], P.oliveDark, 10, 'army'), drum('x', 0.07, 0.38, [0.02, 0, 0], P.iron, 8, 'chassis'));
  return g;
}
