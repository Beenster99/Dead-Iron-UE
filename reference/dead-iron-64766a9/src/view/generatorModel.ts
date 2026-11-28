import * as THREE from 'three';
import { GEN_SET, GEN_SMALL } from '../sim/generator';
import { mergeParts } from './geometry';
import { ball, drum, liftEye, panel, pipe, rod, span, type G, type V3 } from './truck/shapes';

/**
 * THE FIELD GENERATOR, drawn (docs/GENERATOR_PLAN.md GE1; sim/generator.ts). An original design
 * in the manner of an ex-army welder-set of the 1960s to 80s: a tubular frame with two small
 * wheels at one end and lifting handles at the other; a single-cylinder air-cooled diesel at the
 * wheel end, its recoil starter facing out over the wheels; the alternator behind it, the fuel tank
 * over the alternator, and the control panel on the alternator's right side. No maker's name.
 *
 * Its own frame (sim/generator.ts `GEN_PLACE`): x across (+ its right as you face the panel side
 * from the handles), y up from the ground, -z the wheel end. `generatorParts` is the still body
 * (one part, `set`, for the parts view: carried, lying, on a bed, on a hook); `GEN_WORKS` is where
 * its worked controls are, drawn and moved by view/generatorView.ts and found by the hands
 * (app/generatorHands.ts).
 */
const GREEN = 0x4b5a3a;
const IRON = 0x3a3b3a;
const FIN = 0x55585a;
const BLACK = 0x1c1d1e;
const RUBBER = 0x1a1a1a;
const STEEL = 0x8a8d8f;
const FACE = 0xe8e4d4;
const RED = 0xa8281e;
const BRASS = 0xa88a3a;

/** Where its worked controls are (its own frame), and the wheels' axle for the pushing view. */
export const GEN_WORKS = {
  /** The pull cord's handle at rest (the cord comes out of the recoil housing here, along -z). */
  cordOut: [0.02, 0.36, -0.47] as V3,
  /** The decompression lever's pivot on the cylinder head, and its arm's length (it lifts toward +y set, lies along +z dropped). */
  decomp: [-0.05, 0.66, -0.2] as V3,
  decompArm: 0.09,
  /** The stop lever's pivot by the injection pump (it swings forward, toward -z, to stop). */
  stop: [0.13, 0.36, -0.27] as V3,
  stopArm: 0.08,
  /** The fuel tank's filler cap, and the oil filler (with its dipstick) on the crankcase. */
  fuelFiller: [0.1, 0.735, 0.1] as V3,
  oilFiller: [-0.19, 0.3, -0.06] as V3,
  /** The dials on the panel (their faces' middles, facing +x): the voltmeter, the hour meter. */
  voltmeter: [0.251, 0.44, 0.1] as V3,
  hours: [0.251, 0.44, 0.24] as V3,
  dial: 0.045,
  /** The breaker's button and the two sockets (GE2). */
  breaker: [0.251, 0.32, 0.08] as V3,
  sockets: [
    [0.251, 0.31, 0.18],
    [0.251, 0.31, 0.27],
  ] as V3[],
  /** The exhaust's mouth (smoke), and the cylinder (the shake comes from it). */
  exhaust: [-0.21, 0.66, -0.33] as V3,
  /** Its two wheels' axle: height and z (it is pushed on these). */
  axle: { y: 0.13, z: -0.36, r: 0.13, x: 0.34 },
};

/** The still body: every piece named as the one part `set`. */
export function generatorParts(): G[] {
  const W = GEN_WORKS;
  const g: G[] = [];
  // ---- the frame: two side rails, uprights at the corners, top rails, a cross tube with the lifting eye ----
  const x = 0.27;
  const z0 = -0.42;
  const z1 = 0.4;
  const top = 0.8;
  for (const s of [-1, 1]) {
    g.push(rod([s * x, 0.16, z0], [s * x, 0.16, z1], 0.018, GREEN, 6, 'army'));
    g.push(rod([s * x, top, z0], [s * x, top, z1], 0.018, GREEN, 6, 'army'));
    g.push(rod([s * x, 0.16, z0], [s * x, top, z0], 0.018, GREEN, 6, 'army'));
    g.push(rod([s * x, 0.16, z1], [s * x, top, z1], 0.018, GREEN, 6, 'army'));
    // The handles, out beyond the frame at the handle end, and a foot under each corner there.
    g.push(rod([s * x, 0.72, z1], [s * x, 0.72, 0.6], 0.016, GREEN, 6, 'army'));
    g.push(drum('z', 0.024, 0.11, [s * x, 0.72, 0.54], BLACK, 8));
    g.push(rod([s * x, 0.16, z1 - 0.02], [s * x, 0.0, z1 - 0.02], 0.018, GREEN, 6, 'army'));
    g.push(span(s * x - 0.04, s * x + 0.04, 0.0, 0.015, z1 - 0.07, z1 + 0.03, BLACK));
  }
  for (const zz of [z0, z1]) g.push(rod([-x, 0.16, zz], [x, 0.16, zz], 0.016, GREEN, 6, 'army'));
  g.push(rod([-x, top, -0.02], [x, top, -0.02], 0.02, GREEN, 6, 'army'));
  g.push(...liftEye([0, 0.86, -0.02]));
  // ---- the wheels and their axle ----
  const A = W.axle;
  g.push(rod([-A.x - 0.03, A.y, A.z], [A.x + 0.03, A.y, A.z], 0.014, STEEL, 6, 'bare'));
  for (const s of [-1, 1]) {
    g.push(drum('x', A.r, 0.07, [s * A.x, A.y, A.z], RUBBER, 14));
    g.push(drum('x', A.r * 0.55, 0.075, [s * A.x, A.y, A.z], GREEN, 10, 'army'));
    g.push(drum('x', 0.025, 0.09, [s * A.x, A.y, A.z], STEEL, 8, 'bare'));
  }
  // ---- the engine: crankcase, the finned cylinder standing up, its head, the cowl and the recoil starter ----
  g.push(span(-0.17, 0.11, 0.17, 0.42, -0.36, -0.04, IRON));
  for (let k = 0; k < 6; k++) g.push(drum('y', 0.085, 0.012, [-0.05, 0.44 + k * 0.03, -0.2], FIN, 12));
  g.push(drum('y', 0.065, 0.2, [-0.05, 0.53, -0.2], IRON, 10));
  g.push(span(-0.13, 0.03, 0.62, 0.66, -0.28, -0.12, IRON));
  // The cooling cowl round the flywheel end, and the recoil starter's round housing facing out over the wheels.
  g.push(span(-0.2, 0.15, 0.15, 0.5, -0.42, -0.36, GREEN, 'army'));
  g.push(drum('z', 0.11, 0.05, [0.02, 0.34, -0.445], GREEN, 14, 'army'));
  g.push(drum('z', 0.03, 0.02, [0.02, 0.36, -0.475], BLACK, 8));
  // The injection pump and its fuel pipe up to the head; the stop lever's quadrant.
  g.push(span(0.1, 0.16, 0.28, 0.4, -0.3, -0.22, IRON));
  g.push(...pipe([[0.13, 0.4, -0.24], [0.1, 0.6, -0.22], [0.0, 0.64, -0.2]], 0.005, BLACK, 5));
  g.push(span(0.155, 0.165, 0.3, 0.42, -0.31, -0.23, STEEL, 'bare'));
  // The oil filler on the crankcase's left side, its cap and dipstick ring.
  g.push(drum('x', 0.022, 0.03, W.oilFiller, BRASS, 8, 'bare'));
  g.push(drum('x', 0.014, 0.012, [W.oilFiller[0] - 0.02, W.oilFiller[1], W.oilFiller[2]], BLACK, 8));
  // The exhaust: a silencer can on the head's left, its outlet up.
  g.push(...pipe([[-0.1, 0.58, -0.2], [-0.21, 0.56, -0.28], [-0.21, 0.5, -0.33]], 0.016, BLACK, 6));
  g.push(drum('y', 0.05, 0.16, [-0.21, 0.52, -0.33], BLACK, 10));
  g.push(drum('y', 0.018, 0.06, [-0.21, 0.63, -0.33], BLACK, 6));
  // The air cleaner, an oil-bath pot on the head's right.
  g.push(drum('y', 0.055, 0.1, [0.1, 0.6, -0.12], GREEN, 10, 'army'));
  // ---- the alternator: a drum along its length behind the engine, on two feet ----
  g.push(drum('z', 0.15, 0.32, [0, 0.32, 0.16], GREEN, 14, 'army'));
  g.push(drum('z', 0.13, 0.03, [0, 0.32, 0.335], IRON, 14));
  for (const zz of [0.06, 0.28]) g.push(span(-0.17, 0.17, 0.16, 0.19, zz - 0.03, zz + 0.03, IRON));
  // ---- the fuel tank over the alternator, its filler cap ----
  g.push(span(-0.22, 0.22, 0.52, 0.71, -0.02, 0.34, GREEN, 'army'));
  g.push(drum('y', 0.035, 0.03, W.fuelFiller, BLACK, 10));
  g.push(...pipe([[0.15, 0.52, 0.0], [0.15, 0.45, -0.06], [0.13, 0.4, -0.24]], 0.005, BLACK, 5));
  // ---- the control panel on the alternator's right side: a box, its two dials, the breaker and the sockets ----
  g.push(span(0.17, 0.25, 0.25, 0.5, 0.03, 0.31, BLACK));
  for (const d of [W.voltmeter, W.hours]) {
    g.push(drum('x', W.dial + 0.008, 0.008, [d[0] - 0.004, d[1], d[2]], STEEL, 14, 'bare'));
    g.push(drum('x', W.dial, 0.004, [d[0] + 0.002, d[1], d[2]], FACE, 14));
  }
  g.push(drum('x', 0.016, 0.02, W.breaker, RED, 8));
  for (const sk of W.sockets) {
    g.push(drum('x', 0.03, 0.02, sk, 0x2c4a7a, 10));
    g.push(drum('x', 0.006, 0.004, [sk[0] + 0.011, sk[1] + 0.01, sk[2]], BLACK, 6), drum('x', 0.006, 0.004, [sk[0] + 0.011, sk[1] - 0.01, sk[2]], BLACK, 6));
  }
  return panel(GEN_SET, g);
}

/** The worked controls, each its own mesh with its pivot at the origin (view/generatorView.ts moves them). */
export function generatorWorks(): { handle: THREE.Mesh; decomp: THREE.Mesh; stop: THREE.Mesh; volt: THREE.Mesh; hour: THREE.Mesh } {
  const W = GEN_WORKS;
  const mat = new THREE.MeshLambertMaterial({ vertexColors: true });
  const mesh = (gs: G[]): THREE.Mesh => new THREE.Mesh(mergeParts(gs), mat);
  // The pull handle: a T of black rubber across, its middle at the origin (the cord leaves it along +z).
  const handle = mesh([drum('x', 0.016, 0.1, [0, 0, 0], BLACK, 8)]);
  // A lever: an arm from its pivot along +z, a red knob at its end.
  const lever = (len: number): THREE.Mesh => mesh([rod([0, 0, 0], [0, 0, len], 0.006, STEEL, 6, 'bare'), ball(0.014, [0, 0, len], RED)]);
  // A needle: from the dial's middle up its face (+y), turned about x.
  const needle = (): THREE.Mesh => mesh([span(0.004, 0.006, -0.004, W.dial * 0.85, -0.002, 0.002, BLACK)]);
  return { handle, decomp: lever(W.decompArm), stop: lever(W.stopArm), volt: needle(), hour: needle() };
}

/**
 * THE SMALL GENERATOR (change set 283; CONFIG.generator.small): a compact diesel set in a tube
 * cage, carried by the cage's two top rails. Its single-cylinder engine at the -z end with its
 * electric starter on the engine's left, the alternator at the +z end, a flat tank across the top,
 * and the panel on its right side (+x): ONE big green start button (it is also the stop button), a
 * voltmeter, the breaker and two sockets. No pull cord, no levers, no oil filler. No maker's name.
 * Its own frame as the big one's: x across, y up from the ground, -z its engine end.
 */
export const SMALL_WORKS = {
  /** The start button's face (facing +x), its radius. */
  start: [0.212, 0.29, 0.13] as V3,
  startR: 0.032,
  fuelFiller: [0.09, 0.425, 0.12] as V3,
  voltmeter: [0.212, 0.3, 0.02] as V3,
  dial: 0.034,
  breaker: [0.212, 0.2, -0.02] as V3,
  sockets: [
    [0.212, 0.19, 0.07],
    [0.212, 0.19, 0.15],
  ] as V3[],
  exhaust: [-0.14, 0.36, -0.22] as V3,
};

/** The small one's still body: every piece named as the one part `small`. */
export function smallGeneratorParts(): G[] {
  const W = SMALL_WORKS;
  const g: G[] = [];
  const x = 0.2;
  const z0 = -0.28;
  const z1 = 0.28;
  const top = 0.45;
  const low = 0.04;
  const YELLOW = 0x6b6a3c;
  // ---- the cage: a rectangle of tube at the foot and one at the top (its top side rails are the handles), four uprights ----
  for (const s of [-1, 1]) {
    g.push(rod([s * x, low, z0], [s * x, low, z1], 0.014, GREEN, 6, 'army'));
    g.push(rod([s * x, top, z0], [s * x, top, z1], 0.014, GREEN, 6, 'army'));
    for (const zz of [z0, z1]) g.push(rod([s * x, low, zz], [s * x, top, zz], 0.014, GREEN, 6, 'army'));
    // Rubber grips on the top rails, where you carry it; rubber feet at the corners.
    g.push(drum('z', 0.019, 0.16, [s * x, top, 0], BLACK, 8));
    for (const zz of [z0 + 0.04, z1 - 0.04]) g.push(drum('y', 0.022, 0.04, [s * x, 0.02, zz], RUBBER, 8));
  }
  for (const zz of [z0, z1]) {
    g.push(rod([-x, low, zz], [x, low, zz], 0.012, GREEN, 6, 'army'));
    g.push(rod([-x, top, zz], [x, top, zz], 0.012, GREEN, 6, 'army'));
  }
  g.push(...liftEye([0, 0.5, 0]));
  g.push(rod([-x, top, 0], [x, top, 0], 0.012, GREEN, 6, 'army'));
  // ---- the engine: crankcase, a short finned cylinder, its head, the cowl over the flywheel; the starter motor on its left ----
  g.push(span(-0.13, 0.09, 0.06, 0.24, -0.26, -0.03, IRON));
  for (let k = 0; k < 4; k++) g.push(drum('y', 0.065, 0.01, [-0.03, 0.26 + k * 0.022, -0.14], FIN, 12));
  g.push(drum('y', 0.05, 0.1, [-0.03, 0.29, -0.14], IRON, 10));
  g.push(span(-0.09, 0.03, 0.34, 0.37, -0.2, -0.08, IRON));
  g.push(span(-0.15, 0.13, 0.07, 0.3, -0.275, -0.255, YELLOW, 'army'));
  g.push(drum('z', 0.035, 0.09, [-0.15, 0.13, -0.12], BLACK, 10));
  // The exhaust: a small silencer by the head, its outlet out to the left.
  g.push(drum('z', 0.035, 0.12, [-0.14, 0.34, -0.17], BLACK, 10));
  g.push(drum('x', 0.012, 0.05, [-0.17, 0.36, -0.22], BLACK, 6));
  // The air filter box on the head's right.
  g.push(span(0.04, 0.12, 0.27, 0.35, -0.2, -0.1, YELLOW, 'army'));
  // ---- the alternator at the far end, on its feet ----
  g.push(drum('z', 0.11, 0.24, [0, 0.17, 0.12], YELLOW, 14, 'army'));
  g.push(drum('z', 0.095, 0.02, [0, 0.17, 0.245], IRON, 14));
  for (const zz of [0.04, 0.2]) g.push(span(-0.12, 0.12, 0.045, 0.07, zz - 0.02, zz + 0.02, IRON));
  // ---- the flat tank across the top, its filler cap ----
  g.push(span(-0.17, 0.17, 0.34, 0.415, -0.02, 0.26, GREEN, 'army'));
  g.push(drum('y', 0.028, 0.02, W.fuelFiller, BLACK, 10));
  g.push(...pipe([[0.12, 0.34, 0.0], [0.1, 0.26, -0.04]], 0.005, BLACK, 5));
  // ---- the panel on its right side: a box, the voltmeter's face, the breaker, two sockets, and the start button's bezel ----
  g.push(span(0.14, 0.205, 0.12, 0.335, -0.06, 0.2, BLACK));
  g.push(drum('x', W.dial + 0.006, 0.008, [W.voltmeter[0] - 0.004, W.voltmeter[1], W.voltmeter[2]], STEEL, 14, 'bare'));
  g.push(drum('x', W.dial, 0.004, [W.voltmeter[0] + 0.002, W.voltmeter[1], W.voltmeter[2]], FACE, 14));
  g.push(drum('x', 0.014, 0.02, W.breaker, RED, 8));
  for (const sk of W.sockets) g.push(drum('x', 0.026, 0.02, sk, 0x2c4a7a, 10));
  g.push(drum('x', W.startR + 0.012, 0.012, [W.start[0] - 0.003, W.start[1], W.start[2]], STEEL, 16, 'bare'));
  return panel(GEN_SMALL, g);
}

/** The small one's worked parts: its start button (pushed in while its starter turns) and its voltmeter's needle. */
export function smallGeneratorWorks(): { start: THREE.Mesh; volt: THREE.Mesh } {
  const W = SMALL_WORKS;
  const mat = new THREE.MeshLambertMaterial({ vertexColors: true });
  const mesh = (gs: G[]): THREE.Mesh => new THREE.Mesh(mergeParts(gs), mat);
  const start = mesh([drum('x', W.startR, 0.024, [0.012, 0, 0], 0x2f8a3a, 16), drum('x', W.startR * 0.55, 0.004, [0.025, 0, 0], 0xe8e4d4, 12)]);
  const volt = mesh([span(0.004, 0.006, -0.004, W.dial * 0.85, -0.002, 0.002, BLACK)]);
  return { start, volt };
}
