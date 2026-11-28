import { CONFIG } from '../../config';
import { BONNET, CAB, DASH, DIFF_X, ENGINE, HALF_TRACK, LOCKER, LOCKER_LID, PINION, SPRING, STEERING, TANK, TRANSFER, WING } from './layout';

/**
 * EACH VEHICLE'S OWN WORKS (owner, Nov 2026: "each vehicle should be an original design, not
 * a scaling or reuse of the original truck").
 *
 * Where the things that are worked by hand, and the running gear, are on each kind of
 * vehicle, in her own design frame in real metres (x right, y up from the ground, forward
 * -z, origin midway between her axles... the Ranger's is midway between hers). The view
 * (view/truckView.ts), the hands-on parts (liveParts.ts) and the tools (app/toolkit.ts) read
 * a vehicle's works; her body, cab, engine and chassis are drawn round them in her own files.
 * Nothing is scaled: a smaller vehicle has smaller parts in other places, drawn for her.
 *
 * The Ranger's are the numbers in layout.ts (she was the first, and they stay there). The
 * Surveyor and the Carrier still stand on the Ranger's cab and front, so they share hers.
 */
type V3 = readonly [number, number, number];
/** `n` points evenly from `a` to `b` (a row of injectors along a cylinder head). */
function line6(a: V3, b: V3, n: number): V3[] {
  return Array.from({ length: n }, (_, i) => [0, 1, 2].map((k) => a[k] + ((b[k] - a[k]) * i) / Math.max(1, n - 1)) as unknown as V3);
}
interface Lever {
  pivot: readonly number[];
  length: number;
}
export interface CabWorks {
  /** The steering wheel (on a tank, with no wheel, where the driver's hands are on her two levers' grips: the avatar's hands). */
  steering: { centre: V3; tilt: number; radius: number };
  /** A tracked vehicle's two STEERING LEVERS (change set 220): the right one's pivot on the floor, and its length to the grip; the left one is the right mirrored across her middle. */
  steerLevers?: { pivot: V3; length: number };
  /** The dash board's middle, and its lean (rad about x; the top leans away). */
  dash: { y: number; z: number; tilt: number };
  gear: Lever & { planeAngle: number; depthAngle: number };
  range: Lever;
  fourWD: Lever;
  diffLock: Lever;
  handbrake: Lever;
  handThrottle: Lever;
  winch: Lever;
  /** A big truck's AIR lever (central tyre inflation: specOf(t).ctis) and her tyre-pressure gauge on the dash: drawn only on a truck that has the system. */
  ctis?: Lever;
  tyreGauge?: { x: number; u: number; radius: number };
  /**
   * The inclinometer (owner, 22 Nov 2026): two small dials on the dash, ROLL (her from behind)
   * and PITCH (her from the side), the first at `x`, `u`, the second `step` further across.
   */
  incline?: { x: number; u: number; radius: number; step: number };
  /** The dash's switches: across the dash (x) and up its face (u, from its middle). */
  master: { x: number; u: number };
  lamps: { x: number; u: number };
  /** The WORK switch for her work lights (drawn only on a kind that has them: CONFIG.truck.workLights). */
  work?: { x: number; u: number };
  starter: { x: number; u: number };
  stop: { x: number; u: number };
  gauges: { x: readonly number[]; u: number; radius: number; rev: { x: number; u: number; radius: number }; lampU: number; lampRadius: number };
  /**
   * How far back the handbrake is pulled to be ON (rad; default 0.5). The big cabs' is short
   * (owner, 21 Nov 2026: "the handbrake a little bit too far behind to easily grab it in VR"):
   * pulled on, its handle stood beside the driver's hip, 21 cm behind his eyes in the Ranger's
   * cab and 47 in the Drover's; now about level with them. (Forward, the gear stick is in the way.)
   */
  handbrakeOn?: number;
  /**
   * A car's handbrake (change set 285, controls/CarHandbrake.ts): `handbrake.pivot` is then its
   * hinge at the BACK of a console on the tunnel, the lever lying forward from it `length` long,
   * pulled up; no plate. Otherwise a truck's upright lever, pulled back.
   */
  carHandbrake?: boolean;
  /** Which side of the handbrake its plate lies (m across, + right; default 0.08 x lettering): away from the drive levers' plates. */
  handbrakePlate?: number;
  /** The gear positions' plate on the dash (or, given `tunnel`, lying on the tunnel at that point, as a small car's), and how big the cab's lettering is (1: the Ranger's). */
  gearPlate: { x: number; u: number; tunnel?: V3 };
  lettering: number;
  /** Where the engineer's readout and the dash's map hang. */
  readout: V3;
  map: V3;
}
export interface Works {
  cab: CabWorks;
  /** The engine's parts that are worked: the fan's hub and size, the caps, the dipstick, the primer's and the stop lever's pivots, the bleed screw. */
  engine: { fan: V3; fanRadius: number; radiatorCap: V3; oilFiller: V3; dipstick: V3; primer: V3; stop: V3; bleedScrew: V3; bowl: V3; radiatorFoot: V3; intake: V3; intakeOutside?: boolean; injectors: readonly V3[]; distributor?: V3 };
  /** The fuel filler's neck, and the battery box (its outboard face is the flap; `lid`: the flap's height). */
  filler: V3;
  locker: { x0: number; x1: number; y0: number; y1: number; z0: number; z1: number; lid: number };
  /** Wheels: the rim's radius, the pattern of the wheel's centre, its paint, how many tread bars. */
  wheel: { rim: number; style: 'truck' | 'car' | 'heavy'; colour: number; bars: number };
  /** Leaf springs: across her, their eyes' height, half their length, their curve, the pack's depth, the seat on the axle, how many leaves. */
  spring: { x: number; eyeY: number; half: number; camber: number; pack: number; seat: number; leaves: number };
  /** Axles: the differential's place off-centre, its size, the tube's, the brake drum's; the pinion's flange. */
  axle: { diffX: number; diff: number; tube: number; drum: number; pinionY: number; pinionOut: number };
  /** Where her drawn spare wheel rides (the Scout: 'bonnet' lies it flat on her bonnet lid, 'tail' hangs it on her tail door). Drawing only. */
  spare?: 'bonnet' | 'tail';
  transfer: { front: V3; rear: V3 };
  /** What stands over the wheels (the tops of the wings or arches): a wheel is never drawn nearer than a hand's breadth. */
  wing: { front: number; rear: number };
  /** The headlamps: where the beam starts, and each lens (lit when the lamps are on). */
  lamp: V3;
  lenses: readonly V3[];
  lensRadius: number;
  /**
   * The winch's own buttons outside her, by the winch (owner, 17 Nov 2026: "all of them should
   * have a winch that can be operated outside the vehicle, maybe some buttons by the winch"): a
   * small box with WIND IN and PAY OUT, each held; `at` is the middle of its face, `face` the
   * way it looks. None for a kind whose winch is worked from elsewhere (the Drover's crane box).
   */
  winchBox?: { at: V3; face: 'fore' | 'aft' | 'left' | 'right' };
}

const L = LOCKER;
const [lx, ly, lz] = ENGINE.liftPump;
const [px, py, pz] = ENGINE.injectionPump;
const RANGER: Works = {
  cab: { incline: { x: 0.0, u: 0.21, radius: 0.04, step: 0.1 }, ...CAB, steering: STEERING, dash: DASH, gearPlate: { x: 0.5, u: -0.1 }, lettering: 1, readout: [0.42, 2.27, -1.14], map: [0.8, 1.9, -1.1], ctis: { pivot: [0.2, 1.22, -0.8], length: 0.26 }, tyreGauge: { x: 0.37, u: -0.115, radius: 0.045 }, work: { x: 0.22, u: -0.1 } },
  engine: { fan: ENGINE.fan, fanRadius: 0.26, radiatorCap: ENGINE.radiatorCap, oilFiller: ENGINE.oilFiller, dipstick: ENGINE.dipstick, primer: [lx - 0.03, ly - 0.01, lz], stop: [px, py + 0.04, pz + 0.26], bleedScrew: ENGINE.bleedScrew, bowl: [ENGINE.bleedScrew[0], ENGINE.bleedScrew[1] - 0.235, ENGINE.bleedScrew[2]], radiatorFoot: [0.3, 1.0, -3.0], intake: [0.4, 1.62, -1.66], injectors: line6([-0.14, 1.625, -2.62], [-0.14, 1.625, -1.68], 6) },
  filler: TANK.filler,
  locker: { x0: L.x0, x1: L.x1, y0: L.y0, y1: L.y1, z0: L.z0, z1: L.z1, lid: LOCKER_LID },
  wheel: { rim: 0.3, style: 'truck', colour: 0x6b7252, bars: 22 },
  spring: { ...SPRING, leaves: 6 },
  axle: { diffX: DIFF_X, diff: 0.215, tube: 0.07, drum: 0.25, pinionY: PINION.y, pinionOut: PINION.out },
  transfer: TRANSFER,
  wing: { front: WING.front, rear: WING.rear },
  lamp: CONFIG.day.lamps.at as unknown as V3,
  lenses: [
    [HALF_TRACK - 0.17, 1.52, BONNET.front - 0.098],
    [-(HALF_TRACK - 0.17), 1.52, BONNET.front - 0.098],
  ],
  lensRadius: 0.1,
  // (On the bumper's face between the fairlead and the right over-rider: at 0.8 it stood inside the towing eye's bracket, which hid its buttons.)
  winchBox: { at: [0.345, 0.84, -3.404], face: 'fore' },
};

/**
 * The Lochaber Scout's (CONFIG.vehicles.scout; her body is view/truck/scout.ts). A four-
 * cylinder engine under a short bonnet, the bulkhead 0.64 m behind the front axle; a
 * car-sized cab: a 40 cm wheel, a flat steel dash with the dials in its middle, the gear
 * and drive levers on the tunnel ahead of the seats and the handbrake between them.
 */
const SCOUT: Works = {
  cab: { incline: { x: 0.15, u: 0.135, radius: 0.03, step: 0.075 },
    steering: { centre: [-0.38, 1.2, -0.1], tilt: -0.78, radius: 0.2 },
    dash: { y: 1.14, z: -0.4, tilt: -0.2 },
    // (The cab study first moved it back 8 cm: from the driver's eyes the long stick's knob hid the foot of the dash.
    // A car's short stick, not a truck's long one (the owner, 16 Nov 2026: "I like the long throw gear stick in the
    // trucks but it feels wrong in the cars"): 30 cm, its knob about 5 cm across and 6 fore and aft from one gate to
    // the next, where the trucks' go 9 and 11; with its knob lower, 6 cm left of where the long one stood (the Wayfarer's 6 too, for her fifth gear's plane), clear of the range lever.)
    gear: { pivot: [-0.08, 0.72, -0.17], length: 0.3, planeAngle: 0.16, depthAngle: 0.19 },
    // (The drive levers 10 cm apart, the cab study: at 8 a hand a few cm off took the next one.)
    range: { pivot: [0.07, 0.72, -0.02], length: 0.28 },
    fourWD: { pivot: [0.17, 0.72, -0.02], length: 0.28 },
    diffLock: { pivot: [0.27, 0.72, -0.02], length: 0.24 },
    // (A car's handbrake, the owner's ask (27 Nov 2026): hinged at the back of a console between the seats, its
    // grip forward, ending 16 cm behind the drive levers' knobs, at about the seat cushion's height pulled up.)
    handbrake: { pivot: [0, 0.8, 0.46], length: 0.28 },
    carHandbrake: true,
    // (The cab study, 16 Nov 2026, docs/CAB_STUDY.md: the hand throttle and the winch lever stood in the gear stick's
    // sweep (it ran into them in reverse and third) and half behind the wheel's rim; the starter and the stop were out of
    // the driver's reach on the far side. The rim hides the dash from about x -0.67 to -0.03, and the gear knob swings to
    // x 0.07: right of the rim, one row along the dash's foot, 10 to 12 cm apart (the hand throttle 12 from the starter): the stop nearest the driver, the
    // starter, the hand throttle (clear of the gear knob), the lamps, the winch lever.)
    handThrottle: { pivot: [0.22, 0.95, -0.34], length: 0.12 },
    winch: { pivot: [0.48, 0.95, -0.34], length: 0.13 },
    master: { x: -0.71, u: 0.07 },
    lamps: { x: 0.355, u: -0.07 },
    starter: { x: 0.1, u: -0.07 },
    stop: { x: 0.0, u: -0.07 },
    gauges: { x: [0.1, 0.185, 0.27, 0.355], u: 0.01, radius: 0.036, rev: { x: -0.005, u: 0.02, radius: 0.055 }, lampU: 0.07, lampRadius: 0.012 },
    // (On the tunnel beside the stick, in front of the drive levers, as a small car's: on her narrow dash the map and the grab handle hid it.)
    gearPlate: { x: 0.46, u: 0.07, tunnel: [0.13, 0.745, -0.22] },
    lettering: 0.72,
    readout: [0.42, 1.5, -0.44],
    map: [0.66, 1.08, -0.34],
  },
  engine: { fan: [0, 0.86, -1.5], fanRadius: 0.17, radiatorCap: [0, 1.065, -1.6], oilFiller: [0, 1.045, -1.2], dipstick: [-0.15, 0.96, -0.86], primer: [-0.22, 0.7, -1.0], stop: [-0.25, 0.86, -0.98], bleedScrew: [-0.3, 1.075, -0.58], bowl: [-0.3, 0.875, -0.58], radiatorFoot: [0.2, 0.55, -1.62], intake: [0.32, 1.06, -0.66], injectors: line6([-0.095, 1.005, -1.32], [-0.095, 1.005, -0.84], 4) },
  filler: [-0.86, 0.98, 0.62],
  // (Its top 5 mm under the floor's: level with it, the two flickered seen from below.)
  locker: { x0: 0.44, x1: 0.78, y0: 0.36, y1: 0.615, z0: 0.3, z1: 0.7, lid: 0.1 },
  wheel: { rim: 0.21, style: 'car', colour: 0xd9d4c2, bars: 16 },
  spring: { x: 0.36, eyeY: 0.56, half: 0.5, camber: 0.08, pack: 0.06, seat: 0.07, leaves: 5 },
  axle: { diffX: 0.16, diff: 0.14, tube: 0.045, drum: 0.15, pinionY: 0.015, pinionOut: 0.26 },
  transfer: { front: [0.16, 0.5, -0.15], rear: [0.16, 0.5, 0.25] },
  wing: { front: 1.0, rear: 0.97 },
  // (Her spare on her tail door. 'bonnet' lies it on her bonnet, as many of the 1960s utility 4x4s carried it,
  // but from her seat it hid the ground straight ahead of the driver; `?spare=bonnet` shows it so.)
  spare: 'tail',
  lamp: [0, 0.94, -1.78],
  lenses: [
    [0.36, 0.96, -1.762],
    [-0.36, 0.96, -1.762],
  ],
  lensRadius: 0.085,
  // (2 mm higher than the bumper: level with it top and bottom, their faces flickered.)
  winchBox: { at: [0.58, 0.552, -1.905], face: 'fore' },
};

/**
 * The Kintail Wayfarer's (CONFIG.vehicles.wayfarer; her body and V8 are view/truck/wayfarer.ts).
 * A V8 under a long flat bonnet, the bulkhead 0.85 m behind the front axle; a wide car's
 * cab: a 40 cm wheel, a padded dash with the dials in a hooded binnacle in front of the
 * driver, the levers on the tunnel. Her injection pump and filter are down her left side
 * under the bonnet; her battery box under her right side, behind the front door.
 */
const WAYFARER: Works = {
  cab: { incline: { x: 0.5, u: 0.0, radius: 0.032, step: 0.08 },
    steering: { centre: [-0.42, 1.27, -0.12], tilt: -0.82, radius: 0.2 },
    dash: { y: 1.2, z: -0.42, tilt: -0.22 },
    // (The cab study first moved it back 11 cm: from the driver's eyes the long stick's knob hid the foot of the dash.
    // A car's short stick, as the Scout's: 32 cm, its knob about 5 cm across and 6 fore and aft between gates.)
    gear: { pivot: [-0.08, 0.8, -0.16], length: 0.32, planeAngle: 0.16, depthAngle: 0.19 },
    range: { pivot: [0.08, 0.8, -0.04], length: 0.3 },
    fourWD: { pivot: [0.18, 0.8, -0.04], length: 0.3 },
    diffLock: { pivot: [0.28, 0.8, -0.04], length: 0.26 },
    handbrake: { pivot: [0, 0.8, 0.2], length: 0.3 },
    handbrakePlate: -0.075,
    // (The cab study, 16 Nov 2026, docs/CAB_STUDY.md: as the Scout's. The rim hides the dash from about x -0.71 to -0.1.
    // Right of it, one row along the dash's foot: the stop nearest the driver, the starter, the hand throttle (clear of
    // the gear knob), the winch lever. Left of it, the master switch over the lamps (the lamps were behind the rim). The
    // water gauge was wholly behind the rim: it joins the volts and fuel right of it; the oil gauge stays with the rev
    // counter in the binnacle, the rev counter a little lower, clear of the hood.)
    handThrottle: { pivot: [0.22, 1.06, -0.35], length: 0.12 },
    winch: { pivot: [0.34, 1.06, -0.35], length: 0.13 },
    master: { x: -0.8, u: 0.05 },
    lamps: { x: -0.8, u: -0.07 },
    starter: { x: 0.1, u: -0.07 },
    stop: { x: 0.0, u: -0.07 },
    gauges: { x: [-0.26, 0.0, 0.075, 0.15], u: 0.025, radius: 0.032, rev: { x: -0.42, u: 0.02, radius: 0.06 }, lampU: 0.075, lampRadius: 0.011 },
    // (Clear of the dash's map, which hid it: the gearing change, 16 Nov 2026.)
    gearPlate: { x: 0.3, u: 0.07 },
    lettering: 0.75,
    readout: [0.46, 1.56, -0.46],
    map: [0.72, 1.14, -0.36],
  },
  engine: { fan: [0, 0.92, -1.86], fanRadius: 0.2, radiatorCap: [0, 1.105, -1.98], oilFiller: [-0.22, 1.07, -1.4], dipstick: [-0.33, 1.0, -0.8], primer: [-0.34, 0.74, -1.12], stop: [-0.38, 0.9, -1.2], bleedScrew: [-0.42, 1.12, -0.66], bowl: [-0.42, 0.92, -0.66], radiatorFoot: [0.3, 0.55, -1.96], intake: [0.19, 1.05, -1.3], injectors: [...line6([-0.27, 1.05, -1.6], [-0.27, 1.05, -1.09], 4), ...line6([0.27, 1.05, -1.6], [0.27, 1.05, -1.09], 4)] },
  filler: [-0.93, 1.06, 1.85],
  // (Between the doors' sills and the rear wheel: at z 0.62 to 1.02 it ran into the tyre and the silencer.)
  locker: { x0: 0.48, x1: 0.84, y0: 0.38, y1: 0.64, z0: -0.1, z1: 0.35, lid: 0.1 },
  wheel: { rim: 0.2, style: 'car', colour: 0xd3d4ce, bars: 16 },
  // (0.405, not 0.4: the spring seats' inner faces lay in the frame rails' and flickered.)
  spring: { x: 0.405, eyeY: 0.6, half: 0.6, camber: 0.08, pack: 0.07, seat: 0.075, leaves: 6 },
  axle: { diffX: 0.16, diff: 0.15, tube: 0.048, drum: 0.16, pinionY: 0.015, pinionOut: 0.28 },
  transfer: { front: [0.16, 0.52, -0.4], rear: [0.16, 0.52, 0.12] },
  wing: { front: 1.02, rear: 1.0 },
  lamp: [0, 0.92, -2.12],
  lenses: [
    [0.62, 0.92, -2.088],
    [-0.62, 0.92, -2.088],
  ],
  lensRadius: 0.082,
  winchBox: { at: [0.55, 0.56, -2.136], face: 'fore' },
};

/**
 * The Wetherby Drover's (CONFIG.vehicles.drover; her cab is view/truck/droverCab.ts, the rest
 * of her view/truck/drover.ts). A big six under a cab that tips, the radiator at the very
 * front under the cab's floor; a wide cab: a flat 52 cm wheel, the dials in a binnacle to
 * its right, the levers on a console between the seats.
 */
const DROVER: Works = {
  cab: { incline: { x: 0.11, u: 0.19, radius: 0.04, step: 0.1 },
    steering: { centre: [-0.55, 2.4, -2.72], tilt: -1.1, radius: 0.26 },
    dash: { y: 2.3, z: -3.0, tilt: -0.3 },
    gear: { pivot: [-0.1, 1.7, -2.6], length: 0.6, planeAngle: 0.2, depthAngle: 0.24 },
    range: { pivot: [0.05, 1.7, -2.25], length: 0.42 },
    fourWD: { pivot: [0.16, 1.7, -2.25], length: 0.42 },
    diffLock: { pivot: [0.27, 1.7, -2.25], length: 0.36 },
    ctis: { pivot: [0.22, 1.7, -2.62], length: 0.26 },
    tyreGauge: { x: 0.44, u: 0.1, radius: 0.045 },
    // (28 cm forward of where it stood, and a short pull: 21 Nov 2026, see `handbrakeOn`. Pulled
    // off it stands 12 cm from the gear knob in its back gates: the cab study's least.)
    handbrake: { pivot: [-0.18, 1.7, -2.3], length: 0.5 },
    handbrakeOn: 0.2,
    handThrottle: { pivot: [-0.2, 2.0, -2.87], length: 0.17 },
    // (The cab study, 16 Nov 2026, docs/CAB_STUDY.md: the rim hides the dash from about x -0.94 to -0.17. The master switch
    // and the starter one above the other left of it; the stop and the lamps right of it under the binnacle, the stop
    // nearest the driver; the winch lever moved right to clear them. The starter and the stop were out of reach on the
    // binnacle's right, the lamps behind the rim.)
    winch: { pivot: [0.2, 2.0, -2.87], length: 0.19 },
    master: { x: -1.06, u: 0.07 },
    lamps: { x: 0.07, u: -0.1 },
    // (WORK beside the lamps, under the third small dial: 13 cm from LAMPS, 14 from the dial.)
    work: { x: 0.2, u: -0.1 },
    starter: { x: -1.06, u: -0.08 },
    stop: { x: -0.06, u: -0.1 },
    gauges: { x: [0.0, 0.11, 0.22, 0.33], u: 0.04, radius: 0.05, rev: { x: -0.145, u: 0.06, radius: 0.085 }, lampU: 0.125, lampRadius: 0.014 },
    // (Clear of the dash's map, which hid it: the gearing change, 16 Nov 2026.)
    gearPlate: { x: 0.42, u: -0.1 },
    lettering: 1,
    readout: [0.5, 2.74, -2.96],
    map: [0.88, 2.34, -2.9],
  },
  engine: { fan: [0, 1.1, -2.9], fanRadius: 0.32, radiatorCap: [0, 1.52, -3.08], oilFiller: [0.04, 1.5, -2.2], dipstick: [-0.23, 1.3, -1.75], primer: [-0.31, 0.98, -2.0], stop: [-0.37, 1.2, -1.85], bleedScrew: [-0.42, 1.43, -1.58], bowl: [-0.42, 1.19, -1.58], radiatorFoot: [0.35, 0.65, -3.15], intake: [0.5, 2.26, -1.05], intakeOutside: true, injectors: line6([-0.15, 1.42, -2.62], [-0.15, 1.42, -1.55], 6) },
  filler: [-1.02, 0.72, 0.5],
  locker: { x0: 0.6, x1: 1.2, y0: 0.3, y1: 0.7, z0: 0.2, z1: 0.9, lid: 0.14 },
  wheel: { rim: 0.3, style: 'heavy', colour: 0x5d6548, bars: 20 },
  spring: { x: 0.55, eyeY: 0.9, half: 0.7, camber: 0.12, pack: 0.1, seat: 0.11, leaves: 8 },
  axle: { diffX: 0.26, diff: 0.25, tube: 0.085, drum: 0.27, pinionY: 0.02, pinionOut: 0.42 },
  transfer: { front: [0.26, 0.86, 0.0], rear: [0.26, 0.86, 0.6] },
  wing: { front: 1.5, rear: 1.5 },
  lamp: [0, 1.2, -3.3],
  lenses: [
    [0.88, 1.2, -3.262],
    [-0.88, 1.2, -3.262],
  ],
  lensRadius: 0.1,
};

/** (The Carrier stands on the Ranger's cab and front, but her winch pulls a casualty up her deck from the tail: its box is at the back of the deck, on her left, where you watch the load come up.) */
const CARRIER: Works = { ...RANGER, winchBox: { at: [-1.215, 1.05, 6.4], face: 'left' } };
/**
 * The Torridon Thane's (CONFIG.vehicles.thane; her body is view/truck/thane.ts): a tank. The
 * driver sits in the middle of her bow with his head out of the hatch: two STEERING LEVERS
 * standing up before his knees (change set 220; they replaced a steering bar), the dials on a panel on the glacis
 * in front of him (the rev counter to the left of the bar, the four small dials to its right,
 * the switches at the panel's ends, clear of the bar as he sees it), the gear lever by his
 * right hand and the handbrake by his left on the edges of the hatch. She has no range, front
 * axle, differential lock or winch lever (their places here are not drawn). Her engine is at
 * the back under the deck lid; the batteries in a locker in her right sponson; the fuel filler
 * on her left rear sponson.
 */
const THANE: Works = {
  cab: { incline: { x: 0.32, u: 0.13, radius: 0.03, step: 0.08 },
    steering: { centre: [0, 1.6, -2.74], tilt: -0.96, radius: 0.17 },
    // (Their grips at the hands' height where the bar's were, 17 cm either side of her middle; forward they lean a little away.)
    steerLevers: { pivot: [0.17, 1.2, -2.8], length: 0.42 },
    dash: { y: 1.63, z: -3.0, tilt: -0.5 },
    gear: { pivot: [0.31, 1.3, -2.52], length: 0.36, planeAngle: 0.13, depthAngle: 0.19 },
    range: { pivot: [0.6, 1.2, -2.3], length: 0.2 },
    fourWD: { pivot: [0.7, 1.2, -2.3], length: 0.2 },
    diffLock: { pivot: [0.8, 1.2, -2.3], length: 0.2 },
    handbrake: { pivot: [-0.33, 1.34, -2.42], length: 0.3 },
    handbrakePlate: -0.0,
    handThrottle: { pivot: [-0.34, 1.47, -2.8], length: 0.12 },
    winch: { pivot: [0.9, 1.2, -2.3], length: 0.13 },
    master: { x: -0.57, u: 0.045 },
    starter: { x: -0.57, u: -0.07 },
    stop: { x: -0.45, u: -0.07 },
    lamps: { x: 0.585, u: -0.075 },
    gauges: { x: [0.27, 0.36, 0.45, 0.54], u: 0.02, radius: 0.038, rev: { x: -0.32, u: 0.025, radius: 0.058 }, lampU: 0.085, lampRadius: 0.012 },
    gearPlate: { x: 0.4, u: -0.07 },
    lettering: 0.72,
    readout: [-0.2, 1.84, -3.06],
    map: [0.72, 1.6, -2.4],
  },
  engine: { fan: [-0.72, 1.26, 3.3], fanRadius: 0.12, radiatorCap: [0.7, 1.4, 3.1], oilFiller: [0.2, 1.32, 1.9], dipstick: [-0.34, 1.33, 3.08], primer: [-0.66, 1.24, 2.55], stop: [-0.6, 1.3, 2.92], bleedScrew: [-0.68, 1.36, 2.15], bowl: [-0.68, 1.17, 2.15], radiatorFoot: [0.7, 0.48, 3.3], intake: [-0.22, 1.33, 1.66], injectors: line6([0, 1.335, 1.95], [0, 1.335, 2.85], 6) },
  filler: [-1.38, 1.455, 2.4],
  locker: { x0: 1.34, x1: 1.72, y0: 1.19, y1: 1.55, z0: -1.4, z1: -0.8, lid: 0.36 },
  // (Her road wheels are view/truck/thane.ts's; she has no axles, leaf springs, prop shafts or wings: not drawn.)
  wheel: { rim: 0.3, style: 'heavy', colour: 0x6b7252, bars: 0 },
  spring: { x: 1.0, eyeY: 1.0, half: 0.5, camber: 0.1, pack: 0.1, seat: 0.1, leaves: 1 },
  axle: { diffX: 0, diff: 0.1, tube: 0.05, drum: 0.2, pinionY: 0, pinionOut: 0.2 },
  // (Her gearbox is behind the engine, under the deck's tail: its selector is reached there.)
  transfer: { front: [0.1, 1.1, 3.5], rear: [0, 1.0, 3.3] },
  wing: { front: 9, rear: 9 },
  lamp: [0, 1.42, -3.5],
  lenses: [
    [0.8, 1.44, -3.42],
    [-0.8, 1.44, -3.42],
  ],
  lensRadius: 0.085,
};

/**
 * The Cromarty Sixty's (CONFIG.vehicles.sixty; view/truck/sixty.ts): a trailer. She has no cab or
 * engine (those places are a truck's, never drawn on her); her wheels are twin heavy ones on
 * beam axles and leaf springs under her deck; her winch's two buttons are on the left of her
 * headboard, where the load is watched coming up.
 */
const SIXTY: Works = {
  ...RANGER,
  wheel: { rim: 0.26, style: 'heavy', colour: 0x4f5641, bars: 16 },
  spring: { x: 0.9, eyeY: 0.86, half: 0.5, camber: 0.08, pack: 0.1, seat: 0.09, leaves: 9 },
  axle: { diffX: 0, diff: 0.11, tube: 0.09, drum: 0.3, pinionY: 0, pinionOut: 0.1 },
  // (Her deck is what stands over her wheels: drawn with no limit, a wheel on a closing spring came up through it.)
  wing: { front: CONFIG.vehicles.sixty.deck!.rail[1][1], rear: CONFIG.vehicles.sixty.deck!.rail[1][1] },
  lenses: [],
  winchBox: { at: [-1.735, 1.5, -3.9], face: 'left' },
};

/** A cab's controls and dials as laid out, moved bodily up and back (to stand in a cab whose floor and scuttle are elsewhere). */
function moved(cab: CabWorks, dy: number, dz: number): CabWorks {
  const at = <L extends { pivot: readonly number[] }>(l: L): L => ({ ...l, pivot: [l.pivot[0], l.pivot[1] + dy, l.pivot[2] + dz] });
  const v = (p: V3): V3 => [p[0], p[1] + dy, p[2] + dz];
  return { ...cab, steering: { ...cab.steering, centre: v(cab.steering.centre) }, dash: { ...cab.dash, y: cab.dash.y + dy, z: cab.dash.z + dz }, gear: at(cab.gear), range: at(cab.range), fourWD: at(cab.fourWD), diffLock: at(cab.diffLock), handbrake: at(cab.handbrake), handThrottle: at(cab.handThrottle), winch: at(cab.winch), ...(cab.ctis ? { ctis: at(cab.ctis) } : {}), readout: v(cab.readout), map: v(cab.map) };
}

/**
 * The Strathmore Colossus's (CONFIG.vehicles.colossus; view/truck/colossus.ts): a heavy ballast
 * tractor. Her cab is a big truck's, laid out as one (a wheel, a long gear lever, the drive
 * levers in a row, a full-width steel dash), its floor a quarter of a metre higher than the
 * Ranger's and its scuttle further back; a straight eight under a long square bonnet (one lid);
 * the batteries in a locker under her right side, the fuel tank under her left.
 */
const COLOSSUS: Works = {
  cab: moved(RANGER.cab, 0.22, 0.1),
  engine: { fan: [0, 1.6, -3.42], fanRadius: 0.3, radiatorCap: [0, 2.07, -3.57], oilFiller: [0.1, 1.97, -2.0], dipstick: [-0.36, 1.72, -1.9], primer: [-0.52, 1.42, -2.6], stop: [-0.52, 1.6, -2.3], bleedScrew: [-0.5, 1.88, -1.7], bowl: [-0.5, 1.66, -1.7], radiatorFoot: [0.4, 1.0, -3.6], intake: [0.42, 1.98, -2.0], injectors: line6([-0.1, 1.975, -3.15], [-0.1, 1.975, -1.65], 8) },
  filler: [-0.95, 1.5, -0.2],
  locker: { x0: 0.95, x1: 1.38, y0: 1.02, y1: 1.4, z0: -0.9, z1: -0.25, lid: 0.3 },
  wheel: { rim: 0.36, style: 'truck', colour: 0x6b7252, bars: 24 },
  spring: { x: 0.62, eyeY: 1.02, half: 0.6, camber: 0.1, pack: 0.1, seat: 0.09, leaves: 9 },
  axle: { diffX: 0.2, diff: 0.26, tube: 0.085, drum: 0.3, pinionY: 0.02, pinionOut: 0.36 },
  transfer: { front: [0.2, 0.98, -0.6], rear: [0.2, 0.98, 0.3] },
  wing: { front: 1.75, rear: 1.5 },
  lamp: [0, 1.95, -3.6],
  lenses: [
    [1.1, 1.95, -3.48],
    [-1.1, 1.95, -3.48],
  ],
  lensRadius: 0.11,
  winchBox: { at: [1.0, 0.98, -3.905], face: 'fore' },
};

/** The Surveyor: the Ranger's cab and front, and her winch's IN / OUT box at her tail, by the hook her jib lets down (her winch pays out over its head). */
const SURVEYOR: Works = { ...RANGER, winchBox: { at: [-0.5, 1.2, 4.07], face: 'aft' } };
/**
 * The Kelso engine crane's (CONFIG.vehicles.kelso; view/truck/kelso.ts): no cab, engine or winch
 * box (her pump's buttons are on her mast, drawn with her boom). Her wheels are small solid ones
 * in forks: nothing stands over them.
 */
const KELSO: Works = {
  ...SIXTY,
  wheel: { rim: 0.04, style: 'heavy', colour: 0x8b9094, bars: 6 },
  wing: { front: 1, rear: 1 },
  lenses: [],
  winchBox: undefined,
  // (She has no batteries: the battery locker every kind's drawing has is shut away inside her mast.)
  locker: { x0: -0.04, x1: 0.04, y0: 0.5, y1: 0.56, z0: -0.04, z1: 0.04, lid: 0.03 },
};

const ALL: Record<string, Works> = { ranger: RANGER, kelso: KELSO, surveyor: SURVEYOR, carrier: CARRIER, scout: SCOUT, drover: DROVER, wayfarer: WAYFARER, thane: THANE, sixty: SIXTY, colossus: COLOSSUS };

/** A kind of vehicle's works (the Ranger's for a kind that has none of its own: the tests' made-up kinds). */
export const worksOf = (kind: string): Works => ALL[kind] ?? RANGER;

/** A point on a dash's face (x across, u up it, `out` from it), in the design frame. */
export function dashPointOf(D: CabWorks['dash'], x: number, u: number, out = 0.004): [number, number, number] {
  const c = Math.cos(D.tilt);
  const s = Math.sin(D.tilt);
  return [x, D.y + u * c - out * s, D.z + u * s + out * c];
}
