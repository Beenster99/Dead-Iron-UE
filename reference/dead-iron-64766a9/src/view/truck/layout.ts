import { CONFIG } from '../../config';

/**
 * Where things are on the truck, and what colour (design frame: x right, y up from the
 * ground, forward -z, origin on the ground midway between the axles). The body modules
 * (chassis.ts, bonnet.ts, cab.ts, bed.ts, running.ts) and the view that assembles them
 * (view/truckView.ts) all read these, so a control and the metal it sits on agree.
 */
const T = CONFIG.truck;

/** Paint and material colours (the pixel paint's tiles multiply these: view/pixelPaint.ts). */
export const PAINT = {
  /** Army drab, faded by years outside; a darker shade for inner and lower panels; a paler one where the sun has had it. */
  olive: 0x6b7252,
  oliveDark: 0x4f5641,
  oliveLight: 0x7b8262,
  chassis: 0x2c2e2f,
  iron: 0x45484a,
  steel: 0x8b9094,
  /** Unpainted boards gone grey. */
  wood: 0x8f8a7c,
  woodDark: 0x6e6a5f,
  canvas: 0x8c8568,
  canvasDark: 0x6a654f,
  rubber: 0x1f2021,
  glass: 0xa9c3cf,
  lamp: 0xe9e3c9,
  lampRed: 0x8e2b22,
  lampAmber: 0xc98522,
  dash: 0x2b2d29,
  /** The engine's own paint: a dull grey-green. */
  engine: 0x62726a,
  brass: 0xa8873e,
  exhaust: 0x5a4a40,
  black: 0x151617,
} as const;

export const WHEELBASE_FRONT = T.axles.front.z;
export const WHEELBASE_REAR = T.axles.rear.z;
export const HALF_TRACK = T.axles.front.halfTrack;
export const WHEEL_R = T.wheel.radius;
export const WHEEL_W = T.wheel.width;

/** The chassis's two rails: their middles across her, their top and bottom, and how far they run. */
export const RAIL = { x: 0.42, top: 1.06, bottom: 0.84, front: -3.24, rear: 3.3 } as const;
/** Leaf springs: across her, their eyes' height (under the rails), half their length, and the pack's depth. */
export const SPRING = { x: 0.52, eyeY: 0.88, half: 0.62, camber: 0.11, pack: 0.085, seat: 0.1 } as const;
/** The differentials sit off-centre (so the prop shafts clear the engine's sump), and the transfer box's two outputs. */
export const DIFF_X = 0.22;
export const TRANSFER = { front: [DIFF_X, 0.86, -0.16], rear: [DIFF_X, 0.86, 0.46] } as const;
/** A differential's pinion flange, from the axle's own middle: toward the transfer box. */
export const PINION = { y: 0.02, out: 0.38 } as const;

/** The cab's box. */
export const CABIN = { halfWidth: 1.1, floor: 1.15, front: -1.37, back: 0.14, roof: 2.65, belt: 1.95, screenFoot: 2.07, doorFront: -1.2, doorBack: 0.0 } as const;
/** The bonnet: its half-width and heights at the scuttle and at the radiator, and where its side panels end. */
export const BONNET = { rear: -1.4, front: -2.96, halfRear: 0.63, halfFront: 0.5, shoulderRear: 1.81, shoulderFront: 1.75, crownRear: 1.91, crownFront: 1.87, crownHalfRear: 0.3, crownHalfFront: 0.24, skirt: 1.31 } as const;
/** The cargo bed. */
export const BED = { front: 0.27, rear: 3.35, halfWidth: 1.17, floor: 1.47, side: 0.55, head: 0.9 } as const;

/**
 * The wings' tops over the wheels (design frame, m): the front wings', and the rear wings' under the
 * bed. A tyre's top stands at 1.22 at rest and its lugs a little more; the springs can close a
 * further 0.2 m. The wings stand well clear of the tyre at rest, and the wheels are never
 * drawn nearer a wing than `gap` (view/truckView.ts): the bump stop, as you see it.
 */
export const WING = { front: 1.47, rear: 1.4, gap: 0.03, lugs: 0.05 } as const;

/** Where the dash board is: its middle, and its lean (rad about x; the top leans away). */
export const DASH = { y: 1.86, z: -1.2, tilt: -0.35 } as const;
export const STEERING = { centre: [-0.5, 1.98, -0.9] as [number, number, number], tilt: -0.96, radius: 0.24 } as const;

/**
 * Where the cab's controls are. Floor levers pivot at the console; the dash's switches are
 * given across the dash (x) and up its face (u, from its middle).
 */
export const CAB = {
  gear: { pivot: [-0.12, 1.22, -0.78], length: 0.58, planeAngle: 0.2, depthAngle: 0.24 },
  range: { pivot: [0.02, 1.22, -0.44], length: 0.42 },
  fourWD: { pivot: [0.13, 1.22, -0.44], length: 0.42 },
  diffLock: { pivot: [0.24, 1.22, -0.44], length: 0.36 },
  // (Brought forward 25 cm in the cab study, 16 Nov 2026: it stood behind the driver's hip, out of sight.)
  handbrake: { pivot: [-0.2, 1.22, -0.45], length: 0.5 },
  // (A short pull: 21 Nov 2026, works.ts `handbrakeOn`. Pulled on, its handle 7 cm behind the eyes, not 21.)
  handbrakeOn: 0.2,
  handThrottle: { pivot: [-0.16, 1.56, -1.06], length: 0.17 },
  winch: { pivot: [0.22, 1.56, -1.06], length: 0.19 },
  // (The cab study, 16 Nov 2026, docs/CAB_STUDY.md: the wheel's rim hides the dash from about x -0.89 to -0.11 from the
  // driver's eyes. The master switch and the starter stand one above the other left of it; the engine stop and the lamps
  // to its right, on the driver's side of the dials, under the dials.)
  master: { x: -0.98, u: 0.07 },
  lamps: { x: 0.09, u: -0.08 },
  starter: { x: -0.98, u: -0.08 },
  stop: { x: -0.02, u: -0.08 },
  /** The four small dials (oil, water, volts, fuel) with a warning lamp over the first three, and the rev counter, larger, to their right (clear of the wheel's rim). */
  gauges: { x: [-0.11, 0.0, 0.11, 0.22], u: 0.04, radius: 0.05, rev: { x: 0.37, u: 0.06, radius: 0.085 }, lampU: 0.125, lampRadius: 0.014 },
} as const;

/**
 * The engine bay: where the parts the player will work on are (build step 6 makes them
 * live; until then they are drawn in place). The engine is an in-line six along her centre
 * line, the fuel side on her left (the driver's side), exhaust and electrics on her right.
 */
export const ENGINE = {
  /** The block's ends, half-width, and the heights of the sump's joint, the head's joint, and the rocker cover's foot and top. */
  front: -2.74,
  rear: -1.56,
  half: 0.18,
  sump: 1.0,
  deck: 1.44,
  cover: 1.6,
  top: 1.68,
  /** The fan's hub. */
  fan: [0, 1.36, -2.85],
  oilFiller: [0.02, 1.7, -2.45],
  dipstick: [-0.19, 1.5, -1.82],
  injectionPump: [-0.31, 1.26, -2.36],
  stopLever: [-0.34, 1.36, -2.1],
  fuelFilter: [-0.36, 1.52, -1.7],
  bleedScrew: [-0.36, 1.635, -1.7],
  liftPump: [-0.24, 1.1, -2.02],
  primer: [-0.33, 1.08, -2.02],
  radiatorCap: [0, 1.905, -3.03],
  airCleaner: [0.4, 1.44, -1.66],
  generator: [0.3, 1.3, -2.56],
  starter: [0.27, 1.06, -1.74],
  oilFilter: [0.28, 1.16, -2.2],
} as const;

/** The battery locker (her right side, under the cab's back) and the fuel tank's filler (her left). */
export const LOCKER = { x0: 0.56, x1: 1.16, y0: 0.7, y1: 1.1, z0: 0.3, z1: 0.9 } as const;
/** How much of the locker's height is its lid's skirt (the batteries show when it is lifted). */
export const LOCKER_LID = 0.14;
// (Its rear end clear of the rear tyre on a closing spring: it was 1.1 m long to z 1.4, and the tyre came into it.)
export const TANK = { x: -0.86, y: 0.82, z: 0.78, radius: 0.27, length: 0.95, filler: [-1.02, 1.1, 0.52] } as const;
