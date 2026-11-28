import { GEN_KIND, GEN_PLACE, GEN_SMALL_PLACE } from './generator';
import { ownTool } from './items';
import { CONFIG } from '../config';
import { worksOf } from '../view/truck/works';
import { SPECS } from './specs';
import type { Vec3 } from '../core/math';
import type { EntityId } from '../core/ids';
import { engineMake, specOf } from './specs';
import { ownPart, partIn, partOf, fits, slotOf } from './catalogue';
import type { Decay, FittedPart, LoosePart, PartLook, TruckState, WorldState } from './world';

/**
 * THE PARTS REGISTER (docs/RENOVATION_PLAN.md, step R1). The owner, 15 Nov 2026: "pretty
 * much everything that could be removed on the vehicle ... removable ... renovate the
 * vehicles by taking bits off ... replacing them with new bits."
 *
 * Here, for each kind of vehicle, is every PLACE on her where a part comes off and goes
 * back on: a door, a bonnet panel, a wing, a lamp, a mirror, the bumper, the windscreen, the
 * tailgate, the bed's sides, the hoops. For each: what holds it on (bolts for the spanner,
 * screws for the screwdriver, or nothing but its own weight and a pin, to be lifted off by
 * hand), where those fixings are (her design frame: x right, y up from the ground, forward
 * -z, metres), how heavy it is, and how her drawing knows it:
 *
 *   - `body`: the pieces of her drawing named for it (`panel(id, ...)` in view/truck/), in
 *     her merged body or her glass;
 *   - `door`, `bonnet`, `lid`: the hinged controls (her doors, the Ranger's two bonnet side
 *     panels, a car's one-piece bonnet lid), by `side` (0 her left, 1 her right).
 *
 * Which places are EMPTY on a truck is `TruckState.gone`: dealt from a wreck's decay record
 * when she is made (`goneAtStart`), the truth after that. A part still on her has no record of
 * its own (she carries it as drawn); a part taken off will be a thing in the world of its own
 * (step R2). `tests/parts.test.ts` checks every place is drawn, and its fixings are on it.
 *
 * Nothing here changes how she drives yet: the masses are for when parts come and go (R2).
 */
export type Fixing = 'bolts' | 'screws' | 'hand';
export type Drawn = 'body' | 'door' | 'bonnet' | 'lid' | 'wheel';

export interface PartPlace {
  /** Its name: the place's, and the drawing's (`panel(id, ...)`) for a `body` part. */
  id: string;
  /** In plain words, for the hands' prompts. */
  label: string;
  fixing: Fixing;
  drawn: Drawn;
  /** For a door or a bonnet side panel: which one (0 her left, the driver's; 1 her right). */
  side?: 0 | 1;
  /** Where each bolt or screw is (design frame); none for a part lifted off by hand. */
  bolts: Vec3[];
  /** Where to take hold of it (design frame). */
  grip: Vec3;
  /** Parts that are in its way: it cannot be unbolted or taken off (nor put on) while any of them is on her. */
  under?: string[];
  /**
   * What it hangs on (stripping her to her frame, change set 269): it goes on only while every one
   * of these is on her, and none of them comes off while it is on (a door hangs on her cab's side,
   * a pane in its frame, her roof on her cab's sides, back and windscreen frame). `under` is the
   * other way round: the parts over it, in its way.
   */
  on?: string[];
  /** On a cab that tips (the Drover's): not worked while it is tipped up, when it has carried the part's bolts up with it. */
  cab?: boolean;
  /** It is got at only with her bonnet open (a cab that tips: tipped). */
  open?: boolean;
  /** kg. */
  mass: number;
  /** A road wheel (run 2, P5): which of hers. It comes off and goes on only with her corner jacked clear (`wheelFree`). */
  wheel?: number;
  /** A part lifted by crane (run 2, P7: her engine): where its lifting eye is (design frame), for the hook; and how high its foot is (design frame): off her, it stands on it. */
  eye?: Vec3;
  foot?: number;
  /** An ADD-ON (her snorkel): no truck has one as she comes (`goneAtStart`); bought from the shop and bolted on. Her mass is without it (`goneMass`). */
  addon?: boolean;
}

/**
 * A place that is one of her SLOTS (sim/catalogue.ts): a mechanical part from the shared
 * catalogue, drawn as her own (`panel(id, ...)` in her engine's drawing), that goes on any kind
 * whose slot it fits. Its mass is her own part's, from the catalogue.
 */
function slot(kind: string, p: Omit<PartPlace, 'mass' | 'drawn'>): PartPlace {
  return { ...p, drawn: 'body', mass: partOf(ownPart(kind, p.id) ?? '')?.mass ?? 10 };
}

/**
 * The starter motor (a slot): two bolts through its flange into the flywheel's housing, at its
 * back end, on her right side low on the engine; got at with the bonnet open. `at`: the middle
 * of its drawn body (a drum along her length, `r` round, `len` long).
 */
function starter(kind: string, at: Vec3, r: number, len: number): PartPlace {
  const z = at[2] + len / 2 - 0.025;
  const d = r * Math.SQRT1_2;
  return slot(kind, { id: 'starter', label: 'Starter motor', fixing: 'bolts', bolts: [[at[0] + d, at[1] + d, z], [at[0] + d, at[1] - d, z]], grip: at, open: true });
}

/** A place of her right side, and its mirror on her left (`...R` → `...L`, x the other way). */
function pair(p: PartPlace, leftLabel: string): PartPlace[] {
  const flip = (v: Vec3): Vec3 => [-v[0], v[1], v[2]];
  const left: PartPlace = {
    ...p,
    id: p.id.endsWith('R') ? `${p.id.slice(0, -1)}L` : p.id,
    label: leftLabel,
    ...(p.side !== undefined ? { side: 0 as const } : {}),
    bolts: p.bolts.map(flip),
    grip: flip(p.grip),
    ...(p.on ? { on: p.on.map((id) => (id.endsWith('R') ? `${id.slice(0, -1)}L` : id)) } : {}),
  };
  return [left, p];
}

// ---- the Ranger's front: hers, and the Surveyor's and the Carrier's (they stand on her cab and front) ----
const RANGER_FRONT: PartPlace[] = [
  ...pair({ id: 'doorR', label: "Passenger's door", fixing: 'bolts', drawn: 'door', side: 1, bolts: [[1.106, 1.36, -1.16], [1.106, 1.36, -1.125], [1.106, 1.84, -1.16], [1.106, 1.84, -1.125]], grip: [1.13, 1.75, -0.2], mass: 28, on: ['cabSideR'] }, "Driver's door"),
  ...pair({ id: 'bonnetR', label: 'Right bonnet side panel', fixing: 'bolts', drawn: 'bonnet', side: 1, bolts: [[0.55, 1.77, -2.6], [0.62, 1.8, -1.75]], grip: [0.6, 1.45, -2.2], mass: 9 }, 'Left bonnet side panel'),
  { id: 'bonnetTop', label: 'Bonnet top', fixing: 'bolts', drawn: 'body', bolts: [[-0.51, 1.759, -2.843], [0.503, 1.762, -2.842], [-0.55, 1.832, -1.5], [0.55, 1.835, -1.5]], grip: [0, 1.92, -2.2], mass: 18, on: ['grille', 'scuttle'] },
  ...pair({ id: 'wingR', label: 'Right front wing', fixing: 'bolts', drawn: 'body', bolts: [[0.704, 1.3, -2.77], [0.704, 1.39, -1.43], [1.15, 0.8, -1.2]], grip: [0.95, 1.4, -2.2], mass: 15, on: ['innerWingR'] }, 'Left front wing'),
  ...pair({ id: 'lampR', label: 'Right headlamp', fixing: 'screws', drawn: 'body', bolts: [[0.767, 1.335, -2.886], [0.52, 1.503, -2.918]], grip: [0.7, 1.47, -3.0], mass: 4, on: ['grille'] }, 'Left headlamp'),
  ...pair({ id: 'mirrorR', label: 'Right mirror', fixing: 'screws', drawn: 'body', bolts: [[1.13, 2.515, -1.334], [1.12, 2.03, -1.36]], grip: [1.42, 2.27, -1.33], mass: 2, on: ['cabSideR'] }, 'Left mirror'),
  ...pair({ id: 'screenR', label: 'Right windscreen half', fixing: 'screws', drawn: 'body', bolts: [[0.1, 2.15, -1.351], [0.95, 2.15, -1.351]], grip: [0.52, 2.35, -1.31], mass: 6, on: ['screenFrame'] }, 'Left windscreen half'),
  { id: 'bumper', label: 'Front bumper', fixing: 'bolts', drawn: 'body', bolts: [[-0.84, 0.85, -3.374], [-0.52, 0.85, -3.424], [0.52, 0.85, -3.424], [0.84, 0.85, -3.374]], grip: [0, 0.9, -3.38], mass: 40 },
  // (The radiator lifts out upward, behind its shell: the bonnet's top comes off first.)
  slot('ranger', { id: 'radiator', label: 'Radiator', fixing: 'bolts', bolts: [[-0.42, 1.04, -3.01], [0.42, 1.04, -3.01], [-0.42, 1.72, -3.01], [0.42, 1.72, -3.01]], grip: [0, 1.72, -3.01], under: ['bonnetTop'] }),
  // (Her starter, as view/truck/bonnet.ts draws it: under the right bonnet side panel.)
  starter('ranger', [0.27, 1.06, -1.74], 0.07, 0.3),
];

/**
 * THE RANGER'S CAB AND FRONT, TO HER FRAME (change set 269; owner, 27 Nov 2026: "strip it down to
 * the chassis beams, the axles, the wheels, a steering wheel and an engine"): what was her shell's
 * and never came off. Her roof, her cab's two sides and its back, the windscreen's frame, the
 * scuttle, the radiator's grille and the engine bay's inner wings. What stays is her frame, the
 * firewall with the dash and the steering on it, the cab's floor with the seats, pedals and levers
 * (the controls, which work stripped). Hers, the Surveyor's and the Carrier's (they stand on her
 * cab and front). After every place she had before (`goneAtStart` rolls once per place, in order).
 */
const RANGER_CAB: PartPlace[] = [
  { id: 'roof', label: 'Cab roof', fixing: 'bolts', drawn: 'body', bolts: [[-1.13, 2.62, -1.2], [-1.13, 2.62, 0], [1.13, 2.62, -1.2], [1.13, 2.62, 0]], grip: [0, 2.74, -0.6], mass: 42, on: ['cabSideL', 'cabSideR', 'cabBack', 'screenFrame'] },
  { id: 'screenFrame', label: 'Windscreen frame', fixing: 'bolts', drawn: 'body', bolts: [[-1, 2.05, -1.39], [1, 2.05, -1.39], [-1, 2.6, -1.3], [1, 2.6, -1.3]], grip: [0, 2.35, -1.33], mass: 16, on: ['scuttle'] },
  { id: 'scuttle', label: 'Scuttle', fixing: 'bolts', drawn: 'body', bolts: [[-0.9, 2.068, -1.3], [0, 2.068, -1.3], [0.9, 2.068, -1.3]], grip: [0, 2.07, -1.32], mass: 12 },
  ...pair({ id: 'cabSideR', label: "Cab's right side", fixing: 'bolts', drawn: 'body', bolts: [[1.1, 1.2, -1.3], [1.1, 2.5, -1.3], [1.1, 1.2, 0.07], [1.1, 2.5, 0.07]], grip: [1.1, 2.3, -0.1], mass: 26 }, "Cab's left side"),
  { id: 'cabBack', label: "Cab's back", fixing: 'bolts', drawn: 'body', bolts: [[-1, 1.3, 0.14], [1, 1.3, 0.14], [-1, 2.55, 0.14], [1, 2.55, 0.14]], grip: [0, 2.5, 0.14], mass: 30 },
  { id: 'grille', label: 'Radiator grille', fixing: 'bolts', drawn: 'body', bolts: [[-0.48, 0.98, -3], [0.48, 0.98, -3], [-0.384, 1.825, -3], [0.384, 1.825, -3]], grip: [0, 1.5, -3.1], mass: 20 },
  ...pair({ id: 'innerWingR', label: 'Right inner wing', fixing: 'bolts', drawn: 'body', bolts: [[0.482, 1, -2.9], [0.482, 1, -1.45], [0.592, 1.3, -1.999]], grip: [0.5, 1.3, -2.2], mass: 9 }, 'Left inner wing'),
];

// ---- the Ranger's cargo bed ----
const RANGER_BED: PartPlace[] = [
  { id: 'tailgate', label: 'Tailgate', fixing: 'bolts', drawn: 'body', bolts: [[-1, 1.5, 3.349], [1, 1.5, 3.349]], grip: [0, 1.95, 3.34], mass: 22 },
  ...pair({ id: 'bedSideR', label: 'Right bed side', fixing: 'bolts', drawn: 'body', bolts: [[1.18, 1.5, 0.5], [1.18, 1.5, 1.8], [1.18, 1.5, 3.1]], grip: [1.18, 2.0, 1.8], mass: 35 }, 'Left bed side'),
  ...pair({ id: 'rearWingR', label: 'Right rear wing', fixing: 'bolts', drawn: 'body', bolts: [[0.95, 1.38, 1.4], [0.95, 1.38, 2.5]], grip: [1.0, 1.3, 1.95], mass: 8 }, 'Left rear wing'),
  { id: 'hoops', label: 'Canopy hoops', fixing: 'hand', drawn: 'body', bolts: [], grip: [0, 3.0, 1.6], mass: 20 },
  { id: 'load', label: 'Load', fixing: 'hand', drawn: 'body', bolts: [], grip: [0, 1.9, 1.38], mass: 60 },
];

/** Her bed's headboard, the frame of boards at its front (change set 269). */
const RANGER_HEADBOARD: PartPlace = { id: 'headboard', label: 'Headboard', fixing: 'bolts', drawn: 'body', bolts: [[-1.14, 1.47, 0.3], [1.14, 1.47, 0.3], [-1.15, 2.37, 0.3], [1.15, 2.37, 0.3]], grip: [0, 2.39, 0.3], mass: 24 };

const SCOUT: PartPlace[] = [
  ...pair({ id: 'doorR', label: "Passenger's door", fixing: 'bolts', drawn: 'door', side: 1, bolts: [[0.84, 0.87, -0.47], [0.84, 0.87, -0.42], [0.82, 1.15, -0.47], [0.82, 1.15, -0.42]], grip: [0.83, 1.2, 0.3], mass: 20, on: ['sideR'] }, "Driver's door"),
  { id: 'lid', label: 'Bonnet', fixing: 'bolts', drawn: 'lid', bolts: [[-0.35, 1.18, -0.53], [0.35, 1.18, -0.53]], grip: [0, 1.15, -1.6], mass: 14, on: ['scuttle'] },
  ...pair({ id: 'wingR', label: 'Right front wing', fixing: 'bolts', drawn: 'body', bolts: [[0.6, 1, -1.6], [0.6, 1, -0.7], [0.824, 0.784, -0.519]], grip: [0.75, 1.0, -1.1], mass: 10, on: ['innerWingR'] }, 'Left front wing'),
  ...pair({ id: 'lampR', label: 'Right headlamp', fixing: 'screws', drawn: 'body', bolts: [[0.36, 1.05, -1.75], [0.36, 0.87, -1.75]], grip: [0.36, 0.96, -1.76], mass: 2, on: ['grille'] }, 'Left headlamp'),
  ...pair({ id: 'mirrorR', label: 'Right mirror', fixing: 'screws', drawn: 'body', bolts: [[0.82, 1.33, -0.44], [0.86, 1.36, -0.45]], grip: [1.0, 1.42, -0.44], mass: 1, on: ['sideR'] }, 'Left mirror'),
  { id: 'bumper', label: 'Front bumper', fixing: 'bolts', drawn: 'body', bolts: [[-0.3, 0.55, -1.904], [0.3, 0.55, -1.904]], grip: [0, 0.58, -1.89], mass: 18 },
  slot('scout', { id: 'radiator', label: 'Radiator', fixing: 'bolts', bolts: [[-0.31, 0.58, -1.63], [0.31, 0.58, -1.63], [-0.31, 1.02, -1.63], [0.31, 1.02, -1.63]], grip: [0, 1.02, -1.63], under: ['lid'] }),
  { id: 'screen', label: 'Windscreen', fixing: 'screws', drawn: 'body', bolts: [[-0.6, 1.34, -0.5], [0.6, 1.34, -0.5]], grip: [0, 1.55, -0.47], mass: 8, on: ['screenFrame'] },
  { id: 'tailgate', label: 'Tail door', fixing: 'bolts', drawn: 'body', bolts: [[-0.78, 0.8, 1.8], [-0.78, 1.5, 1.8]], grip: [0.6, 1.1, 1.82], mass: 30, on: ['sideL'] },
  starter('scout', [0.2, 0.66, -0.84], 0.055, 0.24),
];

const WAYFARER: PartPlace[] = [
  ...pair({ id: 'doorR', label: "Passenger's door", fixing: 'bolts', drawn: 'door', side: 1, bolts: [[0.912, 0.81, -0.44], [0.912, 0.81, -0.4], [0.912, 1.09, -0.44], [0.912, 1.09, -0.4]], grip: [0.93, 1.2, 0.3], mass: 25, on: ['sideR'] }, "Driver's door"),
  { id: 'lid', label: 'Bonnet', fixing: 'bolts', drawn: 'lid', bolts: [[-0.5, 1.13, -0.72], [0.5, 1.13, -0.72]], grip: [0, 1.14, -2.0], mass: 18, on: ['scuttle'] },
  ...pair({ id: 'wingR', label: 'Right front wing', fixing: 'bolts', drawn: 'body', bolts: [[0.87, 1.11, -2], [0.87, 1.11, -0.6], [0.904, 0.7, -0.55]], grip: [0.9, 1.0, -1.3], mass: 12, on: ['innerWingR'] }, 'Left front wing'),
  ...pair({ id: 'lampR', label: 'Right headlamp', fixing: 'screws', drawn: 'body', bolts: [[0.62, 1.01, -2.1], [0.62, 0.83, -2.1]], grip: [0.62, 0.92, -2.1], mass: 2, on: ['grille'] }, 'Left headlamp'),
  ...pair({ id: 'mirrorR', label: 'Right mirror', fixing: 'screws', drawn: 'body', bolts: [[0.87, 1.13, -1.14], [0.9, 1.4, -1.13]], grip: [0.9, 1.38, -1.13], mass: 1 }, 'Left mirror'),
  { id: 'bumper', label: 'Front bumper', fixing: 'bolts', drawn: 'body', bolts: [[-0.6, 0.644, -2.1], [0.6, 0.644, -2.1]], grip: [0, 0.56, -2.12], mass: 25 },
  slot('wayfarer', { id: 'radiator', label: 'Radiator', fixing: 'bolts', bolts: [[-0.43, 0.58, -1.97], [0.43, 0.58, -1.97], [-0.43, 1.08, -1.97], [0.43, 1.08, -1.97]], grip: [0, 1.08, -1.97], under: ['lid'] }),
  { id: 'screen', label: 'Windscreen', fixing: 'screws', drawn: 'body', bolts: [[-0.7, 1.29, -0.641], [0.7, 1.29, -0.641]], grip: [0, 1.48, -0.5], mass: 10, on: ['screenFrame'] },
  { id: 'tailgate', label: 'Tail door', fixing: 'bolts', drawn: 'body', bolts: [[-0.7, 0.64, 2.62], [0.7, 0.64, 2.62]], grip: [0, 1.15, 2.62], mass: 25 },
  starter('wayfarer', [0.24, 0.56, -0.92], 0.06, 0.24),
];

/** The Scout's body to her frame (change set 269): after all her places before (`goneAtStart` rolls in order). */
const SCOUT_BODY: PartPlace[] = [
  { id: 'roof', label: 'Roof', fixing: 'bolts', drawn: 'body', bolts: [[-0.797, 1.819, -0.4], [-0.797, 1.819, 1.7], [0.797, 1.819, -0.4], [0.797, 1.819, 1.7]], grip: [0, 1.98, 0.6], mass: 25, on: ['sideL', 'sideR', 'screenFrame'] },
  { id: 'screenFrame', label: 'Windscreen frame', fixing: 'bolts', drawn: 'body', bolts: [[-0.7, 1.3, -0.522], [0.7, 1.3, -0.522], [-0.7, 1.78, -0.472], [0.7, 1.78, -0.472]], grip: [0, 1.78, -0.47], mass: 10, on: ['scuttle'] },
  { id: 'scuttle', label: 'Scuttle', fixing: 'bolts', drawn: 'body', bolts: [[-0.65, 1.28, -0.5], [0.65, 1.28, -0.5]], grip: [0, 1.28, -0.5], mass: 6 },
  ...pair({ id: 'sideR', label: 'Right body side', fixing: 'bolts', drawn: 'body', bolts: [[0.8, 0.7, -0.48], [0.8, 1.2, -0.48], [0.8, 0.7, 1.75], [0.79, 1.75, 1.75]], grip: [0.8, 1.1, 1.1], mass: 30 }, 'Left body side'),
  { id: 'grille', label: 'Grille panel', fixing: 'bolts', drawn: 'body', bolts: [[-0.48, 0.65, -1.72], [0.48, 0.65, -1.72], [-0.48, 1.08, -1.72], [0.48, 1.08, -1.72]], grip: [0, 0.95, -1.73], mass: 8 },
  ...pair({ id: 'innerWingR', label: 'Right inner wing', fixing: 'bolts', drawn: 'body', bolts: [[0.5, 0.95, -1.65], [0.5, 0.95, -0.55], [0.5, 0.62, -0.6]], grip: [0.5, 0.95, -1.1], mass: 5 }, 'Left inner wing'),
];

/** The Wayfarer's body to her frame (change set 269): after all her places before. */
const WAYFARER_BODY: PartPlace[] = [
  { id: 'roof', label: 'Roof', fixing: 'bolts', drawn: 'body', bolts: [[-0.848, 1.769, -0.2], [-0.848, 1.769, 2.5], [0.848, 1.769, -0.2], [0.848, 1.769, 2.5]], grip: [0, 1.82, 1.1], mass: 30, on: ['sideL', 'sideR', 'screenFrame', 'tailWindow'] },
  { id: 'screenFrame', label: 'Windscreen frame', fixing: 'bolts', drawn: 'body', bolts: [[-0.8, 1.305, -0.657], [0.8, 1.305, -0.657], [-0.8, 1.72, -0.285], [0.8, 1.72, -0.285]], grip: [0, 1.7, -0.3], mass: 12, on: ['scuttle'] },
  { id: 'scuttle', label: 'Scuttle', fixing: 'bolts', drawn: 'body', bolts: [[-0.8, 1.24, -0.6], [0.8, 1.24, -0.6]], grip: [0, 1.24, -0.6], mass: 8 },
  ...pair({ id: 'sideR', label: 'Right body side', fixing: 'bolts', drawn: 'body', bolts: [[0.9, 0.7, -0.49], [0.9, 1.15, -0.49], [0.9, 0.7, 2.55], [0.85, 1.7, 2.55]], grip: [0.9, 1.0, 1.6], mass: 45 }, 'Left body side'),
  { id: 'grille', label: 'Grille panel', fixing: 'bolts', drawn: 'body', bolts: [[-0.85, 0.66, -2.08], [0.85, 0.66, -2.08], [-0.85, 1.08, -2.08], [0.85, 1.08, -2.08]], grip: [0, 0.9, -2.09], mass: 10 },
  ...pair({ id: 'innerWingR', label: 'Right inner wing', fixing: 'bolts', drawn: 'body', bolts: [[0.8, 1.05, -2], [0.8, 1.05, -0.6], [0.8, 0.65, -0.6]], grip: [0.8, 1.0, -1.3], mass: 6 }, 'Left inner wing'),
  { id: 'tailWindow', label: 'Tail window', fixing: 'bolts', drawn: 'body', bolts: [[-0.8, 1.25, 2.62], [0.8, 1.25, 2.62], [-0.8, 1.73, 2.62], [0.8, 1.73, 2.62]], grip: [0, 1.5, 2.62], mass: 14 },
];

/** The Drover's cab and front to her frame (change set 269): on her tipping cab, all but her grille and mudguards. */
const DROVER_BODY: PartPlace[] = [
  { id: 'roof', label: 'Cab roof', fixing: 'bolts', drawn: 'body', bolts: [[-1.24, 3.08, -3], [-1.24, 3.08, -1.5], [1.24, 3.08, -3], [1.24, 3.08, -1.5]], grip: [0, 3.15, -2.3], mass: 55, on: ['cabSideL', 'cabSideR', 'cabBack', 'screenFrame'], cab: true },
  { id: 'screenFrame', label: 'Windscreen frame', fixing: 'bolts', drawn: 'body', bolts: [[-1.12, 2.55, -3.21], [1.12, 2.55, -3.21], [-1.1, 3.04, -3.11], [1.1, 3.04, -3.11]], grip: [0, 3.06, -3.15], mass: 22, on: ['cabFront'], cab: true },
  { id: 'cabFront', label: "Cab's front panel", fixing: 'bolts', drawn: 'body', bolts: [[-1.1, 1.62, -3.22], [1.1, 1.62, -3.22], [-1.1, 2.45, -3.22], [1.1, 2.45, -3.22]], grip: [0, 2.0, -3.24], mass: 30, cab: true },
  ...pair({ id: 'cabSideR', label: "Cab's right side", fixing: 'bolts', drawn: 'body', bolts: [[1.22, 1.7, -3.1], [1.22, 2.95, -3.05], [1.22, 1.7, -1.5], [1.22, 2.95, -1.5]], grip: [1.22, 2.6, -1.7], mass: 32, cab: true }, "Cab's left side"),
  { id: 'cabBack', label: "Cab's back", fixing: 'bolts', drawn: 'body', bolts: [[-1.1, 1.7, -1.45], [1.1, 1.7, -1.45], [-1.1, 2.95, -1.45], [1.1, 2.95, -1.45]], grip: [0, 2.95, -1.46], mass: 38, cab: true },
  { id: 'grille', label: 'Front panel and grille', fixing: 'bolts', drawn: 'body', bolts: [[-1.1, 0.97, -3.24], [1.1, 0.97, -3.24], [-1.1, 1.5, -3.24], [1.1, 1.5, -3.24]], grip: [0, 1.3, -3.25], mass: 35 },
  ...pair({ id: 'wingR', label: 'Right front mudguard', fixing: 'bolts', drawn: 'body', bolts: [[0.75, 1.39, -2.649], [0.75, 1.39, -1.251], [1.27, 1.47, -1.95]], grip: [1.0, 1.5, -1.95], mass: 22 }, 'Left front mudguard'),
];

/** The Surveyor's recovery body behind her cab: the locker body (its two lockers' doors with it) and her wheel guards (change set 300). */
const SURVEYOR_BODY: PartPlace[] = [
  { id: 'lockers', label: 'Locker body', fixing: 'bolts', drawn: 'body', bolts: [[-1.0, 2.32, 0.4], [1.0, 2.32, 0.4], [-1.0, 2.32, 1.45], [1.0, 2.32, 1.45]], grip: [0, 2.32, 0.95], mass: 90 },
  ...pair({ id: 'guardR', label: 'Right wheel guard', fixing: 'bolts', drawn: 'body', bolts: [[0.8, 1.43, 1.6], [0.8, 1.43, 3.7]], grip: [0.97, 1.43, 2.7], mass: 18 }, 'Left wheel guard'),
];

/** The Carrier's deck fittings: the headboard, the kerb rails and the mud flaps (change set 300). */
const CARRIER_BODY: PartPlace[] = [
  { id: 'headboard', label: 'Headboard', fixing: 'bolts', drawn: 'body', bolts: [[-1.16, 1.45, 0.4], [1.16, 1.45, 0.4], [-1.16, 2.45, 0.4], [1.16, 2.45, 0.4]], grip: [0, 2.5, 0.36], mass: 45 },
  ...pair({ id: 'kerbR', label: 'Right kerb rail', fixing: 'bolts', drawn: 'body', bolts: [[1.16, 1.44, 0.5], [1.16, 1.44, 3.2], [1.16, 1.44, 5.8]], grip: [1.17, 1.44, 3.2], mass: 30 }, 'Left kerb rail'),
  ...pair({ id: 'flapR', label: 'Right mud flap', fixing: 'bolts', drawn: 'body', bolts: [[0.8, 1.2, 6.54], [1.12, 1.2, 6.54]], grip: [0.96, 1.2, 6.54], mass: 4 }, 'Left mud flap'),
];

/** The Drover's locker bodies (each with its three lockers' doors and its work lamp) and mud flaps (change set 300). */
const DROVER_REAR: PartPlace[] = [
  ...pair({ id: 'lockersR', label: 'Right locker body', fixing: 'bolts', drawn: 'body', bolts: [[0.95, 2.19, 0.2], [0.95, 2.19, 2.2], [0.7, 1.6, 0.3], [0.7, 1.6, 2.1]], grip: [0.97, 2.19, 1.2], mass: 75 }, 'Left locker body'),
  ...pair({ id: 'flapR', label: 'Right mud flap', fixing: 'bolts', drawn: 'body', bolts: [[0.8, 1.35, 4.33], [1.17, 1.35, 4.33]], grip: [0.98, 1.35, 4.33], mass: 4 }, 'Left mud flap'),
];

/** The Colossus's cab and front to her frame (change set 269). */
const COLOSSUS_BODY: PartPlace[] = [
  { id: 'roof', label: 'Cab roof', fixing: 'bolts', drawn: 'body', bolts: [[-1.27, 3, -1.2], [-1.27, 3, 0.7], [1.27, 3, -1.2], [1.27, 3, 0.7]], grip: [0, 3.05, -0.3], mass: 50, on: ['cabSideL', 'cabSideR', 'cabBack', 'screen'] },
  { id: 'screen', label: 'Windscreen', fixing: 'screws', drawn: 'body', bolts: [[0, 2.3, -1.2], [0, 2.95, -1.2]], grip: [0, 2.6, -1.21], mass: 24 },
  ...pair({ id: 'cabSideR', label: "Cab's right side", fixing: 'bolts', drawn: 'body', bolts: [[1.25, 1.45, -1.1], [1.25, 2.9, -1.18], [1.25, 1.6, 0.7], [1.25, 2.9, 0.7]], grip: [1.25, 2.6, 0.5], mass: 36 }, "Cab's left side"),
  { id: 'cabBack', label: "Cab's back", fixing: 'bolts', drawn: 'body', bolts: [[-1.1, 1.6, 0.8], [1.1, 1.6, 0.8], [-1.1, 2.9, 0.8], [1.1, 2.9, 0.8]], grip: [0, 2.9, 0.8], mass: 40 },
  { id: 'grille', label: 'Radiator grille', fixing: 'bolts', drawn: 'body', bolts: [[-0.55, 1.2, -3.72], [0.55, 1.2, -3.72], [-0.55, 2.05, -3.72], [0.55, 2.05, -3.72]], grip: [0, 1.65, -3.73], mass: 24 },
  ...pair({ id: 'innerWingR', label: 'Right inner wing', fixing: 'bolts', drawn: 'body', bolts: [[0.6, 1.25, -3.4], [0.6, 1.25, -1.4]], grip: [0.6, 1.25, -2.4], mass: 8 }, 'Left inner wing'),
];

const DROVER: PartPlace[] = [
  ...pair({ id: 'doorR', label: "Passenger's door", fixing: 'bolts', drawn: 'door', side: 1, bolts: [[1.232, 1.84, -2.99], [1.232, 1.84, -2.95], [1.232, 2.29, -2.99], [1.232, 2.29, -2.95]], grip: [1.25, 2.2, -2.1], mass: 35, on: ['cabSideR'] }, "Driver's door"),
  ...pair({ id: 'lampR', label: 'Right headlamp', fixing: 'screws', drawn: 'body', bolts: [[0.88, 1.33, -3.24], [0.88, 1.07, -3.24]], grip: [0.88, 1.2, -3.26], mass: 5, on: ['grille'] }, 'Left headlamp'),
  ...pair({ id: 'mirrorR', label: 'Right mirror', fixing: 'screws', drawn: 'body', bolts: [[1.23, 2.88, -3.1], [1.23, 2.27, -3.128]], grip: [1.6, 2.6, -3.15], mass: 3, on: ['cabSideR'], cab: true }, 'Left mirror'),
  ...pair({ id: 'screenR', label: 'Right windscreen half', fixing: 'screws', drawn: 'body', bolts: [[0.1, 2.55, -3.192], [1.05, 2.55, -3.192]], grip: [0.58, 2.76, -3.14], mass: 9, on: ['screenFrame'], cab: true }, 'Left windscreen half'),
  { id: 'bumper', label: 'Front bumper', fixing: 'bolts', drawn: 'body', bolts: [[-0.43, 0.9, -3.31], [-0.43, 1.05, -3.31], [0.43, 0.9, -3.31], [0.43, 1.05, -3.31]], grip: [0, 1.0, -3.4], mass: 80 },
  // (Her radiator stands with her front panel, under the cab's floor: got at with the cab tipped.)
  slot('drover', { id: 'radiator', label: 'Radiator', fixing: 'bolts', bolts: [[-0.5, 0.68, -3.164], [0.5, 0.68, -3.164], [-0.5, 1.45, -3.164], [0.5, 1.45, -3.164]], grip: [0, 1.45, -3.08], open: true }),
  // (Her starter is under the cab's floor: got at with the cab tipped.)
  starter('drover', [0.33, 0.86, -1.72], 0.09, 0.4),
];

/**
 * HER ROAD WHEELS (run 2, P5), each a place: where it hangs at its spring's full droop (as it
 * does jacked clear of the ground: the only time it comes off), its nuts on the studs of its hub
 * as her works draw them (every other stud: view/truck/running.ts), turned with the spanner (the
 * wheel brace). Worked out from her own numbers, so every kind has hers.
 */
function wheelsOf(kind: string): PartPlace[] {
  const T = SPECS[kind];
  if (!T) return [];
  const S = T.suspension;
  const R = T.wheel.radius;
  const Wk = worksOf(kind).wheel;
  const rears = T.axles.rear2 ? [T.axles.rear, T.axles.rear2] : [T.axles.rear];
  const bogie = rears.reduce((n, a) => n + a.z, 0) / rears.length;
  const frontShare = (bogie - T.com[2]) / (bogie - T.axles.front.z);
  // (Each stud's outer end on the hub's face, in the wheel's own frame, its outer face +x: as running.ts draws them.)
  const studs: { n: number; at: number; x: number } =
    Wk.style === 'truck' ? { n: 8, at: Wk.rim * 0.47, x: 0.105 } : Wk.style === 'car' ? { n: 5, at: Wk.rim * 0.36, x: T.wheel.width / 2 - 0.04 } : { n: 10, at: Wk.rim * 0.52, x: 0.1 };
  const every = studs.n > 5 ? 2 : 1;
  const out: PartPlace[] = [];
  let i = 0;
  for (const axle of [T.axles.front, ...rears]) {
    const front = axle === T.axles.front;
    const spring = front ? S.front : S.rear;
    const load = (T.mass * 9.81 * (front ? frontShare : (1 - frontShare) / rears.length)) / 2;
    // (Her wheel's middle at full droop: as at rest, less how far the spring is closed by her weight.)
    const y = R - load / spring.stiffness;
    for (const side of [-1, 1] as const) {
      const centre: Vec3 = [side * axle.halfTrack, y, axle.z];
      const nuts: Vec3[] = [];
      for (let k = 0; k < studs.n; k += every) {
        const a = (k / studs.n) * Math.PI * 2;
        // (A left-hand wheel is turned round: its outer face is her -x.)
        nuts.push([centre[0] + side * studs.x, centre[1] + Math.cos(a) * studs.at, centre[2] + side * Math.sin(a) * studs.at]);
      }
      const name = `${front ? 'Front' : axle === T.axles.rear2 ? 'Rearmost' : 'Rear'} ${side < 0 ? 'left' : 'right'} wheel`;
      out.push({ ...slot(kind, { id: `wheel${i}`, label: name, fixing: 'bolts', bolts: nuts, grip: centre }), drawn: 'wheel', side: side > 0 ? 1 : 0, wheel: i });
      i++;
    }
  }
  return out;
}

// ---- the Torridon Thane (view/truck/thane.ts): a tank's plates and fittings ----
const THANE: PartPlace[] = [
  // (Her engine deck's lid: two bolts through its hinge strap at the bulkhead.)
  { id: 'lid', label: 'Engine deck lid', fixing: 'bolts', drawn: 'lid', bolts: [[-0.6, 1.455, 1.6], [0.6, 1.455, 1.6]], grip: [0, 1.46, 3.3], mass: 60 },
  ...pair({ id: 'guardR', label: 'Right front mudguard', fixing: 'bolts', drawn: 'body', bolts: [[1.2, 1.155, -3.0], [1.6, 1.155, -3.0]], grip: [1.4, 1.16, -3.4], mass: 18 }, 'Left front mudguard'),
  ...pair({ id: 'skirtR', label: 'Right skirt plate', fixing: 'bolts', drawn: 'body', bolts: [[1.75, 1.08, -2.6], [1.75, 1.08, 0.2], [1.75, 1.08, 3.0]], grip: [1.75, 0.9, 0.2], mass: 70 }, 'Left skirt plate'),
  ...pair({ id: 'binR', label: 'Right stowage bin', fixing: 'bolts', drawn: 'body', bolts: [[1.62, 1.62, -0.4], [1.62, 1.62, 0.6]], grip: [1.62, 1.78, 0.1], mass: 25 }, 'Left stowage bin'),
  ...pair({ id: 'lampR', label: 'Right headlamp', fixing: 'screws', drawn: 'body', bolts: [[0.8, 1.55, -3.36], [0.91, 1.44, -3.36]], grip: [0.8, 1.44, -3.42], mass: 5 }, 'Left headlamp'),
  // (The radiator lifts out upward through the open deck.)
  slot('thane', { id: 'radiator', label: 'Radiator', fixing: 'bolts', bolts: [[0.54, 1.36, 2.24], [0.88, 1.36, 2.24], [0.54, 1.36, 3.26], [0.88, 1.36, 3.26]], grip: [0.71, 1.36, 2.75], open: true }),
  starter('thane', [0.27, 1.2, 3.22], 0.06, 0.3),
];

/**
 * Each engine drawing's LIFTING EYE (run 2, P7; design frame): a ring on top of the engine, over
 * the middle of its block, for a crane's hook (`PartPlace.eye`). The drawings put it here too
 * (`liftEye` in view/truck/shapes.ts). The Surveyor and the Carrier have the Ranger's engine.
 */
export const ENGINE_EYES: Record<string, Vec3> = {
  ranger: [0, 1.73, -2.15],
  scout: [0, 1.09, -1.08],
  wayfarer: [0, 1.05, -1.62],
  drover: [0, 1.53, -2.085],
  colossus: [0, 2.0, -2.4],
};

/**
 * Each gearbox drawing's LIFTING EYE (run 2, P8; design frame): a ring on top of the gearbox,
 * behind the engine, for a crane's hook. The Surveyor and the Carrier have the Ranger's.
 */
export const GEARBOX_EYES: Record<string, Vec3> = {
  ranger: [0, 1.19, -1.2],
  scout: [0, 0.81, -0.49],
  wayfarer: [0, 0.83, -0.53],
  drover: [0, 1.17, -0.91],
  colossus: [0, 1.47, -1.0],
};

/**
 * HER GEARBOX (run 2, P8), a slot: behind her engine, so it comes out only with the engine out
 * (`under`), up through the engine's bay on a crane's hook on its lifting eye (a heavy one: over
 * `CONFIG.parts.handMost`), or by two hands (a light one, a Scout's or a Wayfarer's). Four bolts
 * on the sides of its case, two each side (`side`: the case's half width, `y` the bolts' height,
 * `z` the front pair's and the back pair's), `grip` its middle, `foot` the bottom of its case.
 */
function gearboxOf(kind: string, drawing: string, side: number, y: number, z: [number, number], grip: Vec3, foot: number): PartPlace {
  const bolts: Vec3[] = [];
  for (const zz of z) for (const s of [-1, 1]) bolts.push([s * side, y, zz]);
  return { ...slot(kind, { id: 'gearbox', label: 'Gearbox', fixing: 'bolts', bolts, grip, open: true, under: ['engine'] }), eye: GEARBOX_EYES[drawing], foot };
}
const RANGER_GEARBOX = (kind: string): PartPlace => gearboxOf(kind, 'ranger', 0.17, 0.95, [-1.3, -0.86], [0, 1.0, -1.08], 0.84);

/**
 * HER ENGINE (run 2, P7), a slot: far too heavy for hands (`CONFIG.parts.handMost`), it comes
 * out and goes in on a crane's hook on its lifting eye, the bonnet open (a cab-over's tipped).
 * Four mounting bolts low on the sides of its block, two each side (`side`: the block's half
 * width; `y`: the bolts' height; `z`: the front pair's and the back pair's), `grip` its middle,
 * `foot` the bottom of its sump (as drawn).
 */
function engineOf(kind: string, drawing: string, side: number, y: number, z: [number, number], grip: Vec3, foot: number, under?: string[]): PartPlace {
  const bolts: Vec3[] = [];
  for (const zz of z) for (const s of [-1, 1]) bolts.push([s * side, y, zz]);
  return { ...slot(kind, { id: 'engine', label: 'Engine', fixing: 'bolts', bolts, grip, open: true, ...(under ? { under } : {}) }), eye: ENGINE_EYES[drawing], foot };
}
// (The Ranger's comes up out of her past where her bonnet's top is: that comes off first, as for her radiator.)
const RANGER_ENGINE = (kind: string): PartPlace => engineOf(kind, 'ranger', 0.18, 1.04, [-2.59, -1.71], [0, 1.3, -2.15], 0.8, ['bonnetTop']);

/** Where a snorkel clamp's bolt is: in the middle of the block's outer face (away from her middle). */
export function snorkelBolts(s: { clamps: readonly (readonly number[])[] }): Vec3[] {
  return s.clamps.map((c) => [c[0] + Math.sign(c[0] || 1) * 0.026, c[1], c[2]]);
}

/**
 * HER SNORKEL (an add-on: CONFIG.truck.snorkel, and each kind's own; drawn by
 * view/truck/snorkel.ts): bolted on by its clamps, taken by the middle of its pipe. None for a
 * kind without one. Last in her list (a place added after the rest: `goneAtStart` rolls in order).
 */
function snorkelOf(kind: string): PartPlace[] {
  const S = SPECS[kind]?.snorkel;
  if (!S) return [];
  const a = S.pipe[S.pipe.length - 2];
  const b = S.pipe[S.pipe.length - 1];
  return [{ id: 'snorkel', label: 'Snorkel', fixing: 'bolts', drawn: 'body', bolts: snorkelBolts(S), grip: [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2], mass: S.mass, addon: true }];
}

/** Every place a part comes off, for each kind of vehicle (by `TruckState.spec`). (Her wheels and her engine last: `goneAtStart` rolls once per place, in order.) */
const GEN_PLACES: readonly PartPlace[] = [GEN_PLACE, GEN_SMALL_PLACE];

export const PLACES: Record<string, readonly PartPlace[]> = {
  // (Her gearbox after all the rest: run 2, P8.)
  // (Her cab and front to her frame after all of those: change set 269.)
  ranger: [...RANGER_FRONT, ...RANGER_BED, ...wheelsOf('ranger'), RANGER_ENGINE('ranger'), RANGER_GEARBOX('ranger'), ...snorkelOf('ranger'), ...RANGER_CAB, RANGER_HEADBOARD],
  surveyor: [...RANGER_FRONT, ...wheelsOf('surveyor'), RANGER_ENGINE('surveyor'), RANGER_GEARBOX('surveyor'), ...snorkelOf('surveyor'), ...RANGER_CAB, ...SURVEYOR_BODY],
  carrier: [...RANGER_FRONT, ...wheelsOf('carrier'), RANGER_ENGINE('carrier'), RANGER_GEARBOX('carrier'), ...snorkelOf('carrier'), ...RANGER_CAB, ...CARRIER_BODY],
  // (Her petrol engine's plugs, distributor, coil and carburettor were places of hers from run 2, P4 to
  // change set 187: gone with that engine, CONFIG.engines.petrolFour.)
  scout: [
    ...SCOUT,
    ...wheelsOf('scout'),
    engineOf('scout', 'scout', 0.13, 0.68, [-1.3, -0.86], [0, 0.8, -1.08], 0.46),
    gearboxOf('scout', 'scout', 0.1, 0.6, [-0.62, -0.36], [0, 0.64, -0.49], 0.52),
    ...snorkelOf('scout'),
    ...SCOUT_BODY,
  ],
  wayfarer: [...WAYFARER, ...wheelsOf('wayfarer'), engineOf('wayfarer', 'wayfarer', 0.2, 0.55, [-1.56, -1.07], [0, 0.75, -1.33], 0.42), gearboxOf('wayfarer', 'wayfarer', 0.12, 0.62, [-0.78, -0.28], [0, 0.65, -0.53], 0.52), ...snorkelOf('wayfarer'), ...WAYFARER_BODY],
  drover: [...DROVER, ...wheelsOf('drover'), engineOf('drover', 'drover', 0.21, 0.96, [-2.6, -1.57], [0, 1.2, -2.085], 0.6), gearboxOf('drover', 'drover', 0.17, 0.8, [-1.25, -0.57], [0, 0.92, -0.91], 0.72), ...snorkelOf('drover'), ...DROVER_BODY, ...DROVER_REAR],
  colossus: [
    ...pair({ id: 'doorR', label: "Passenger's door", fixing: 'bolts', drawn: 'door', side: 1, bolts: [[1.25, 1.7, -1.08], [1.25, 1.7, -1.05], [1.25, 2.1, -1.08], [1.25, 2.1, -1.05]], grip: [1.26, 2.3, -0.4], mass: 34, on: ['cabSideR'] }, "Driver's door"),
    { id: 'lid', label: 'Bonnet', fixing: 'bolts', drawn: 'lid', bolts: [[-0.4, 2.14, -1.3], [0.4, 2.14, -1.3]], grip: [0, 2.14, -3.5], mass: 45 },
    ...pair({ id: 'wingR', label: 'Right front wing', fixing: 'bolts', drawn: 'body', bolts: [[1.0, 1.8, -3.3], [1.0, 1.8, -1.9], [1.3, 1.8, -2.6]], grip: [1.1, 1.8, -2.6], mass: 30, on: ['innerWingR'] }, 'Left front wing'),
    ...pair({ id: 'lampR', label: 'Right headlamp', fixing: 'screws', drawn: 'body', bolts: [[1.1, 2.08, -3.4], [1.23, 1.95, -3.4]], grip: [1.1, 1.95, -3.47], mass: 5 }, 'Left headlamp'),
    { id: 'bumper', label: 'Front bumper', fixing: 'bolts', drawn: 'body', bolts: [[-0.9, 0.97, -3.9], [0.9, 0.97, -3.9]], grip: [0, 1.0, -3.9], mass: 80 },
    slot('colossus', { id: 'radiator', label: 'Radiator', fixing: 'bolts', bolts: [[-0.45, 1.3, -3.52], [0.45, 1.3, -3.52], [-0.45, 1.9, -3.52], [0.45, 1.9, -3.52]], grip: [0, 2.0, -3.57], under: ['lid'] }),
    starter('colossus', [0.4, 1.3, -1.75], 0.07, 0.3),
    ...wheelsOf('colossus'),
    engineOf('colossus', 'colossus', 0.3, 1.3, [-3.1, -1.7], [0, 1.6, -2.4], 1.15),
    gearboxOf('colossus', 'colossus', 0.22, 1.2, [-1.3, -0.7], [0, 1.2, -1.0], 1.0),
    ...snorkelOf('colossus'),
    ...COLOSSUS_BODY,
  ],
  // (A tank's road wheels do not come off: no jack lifts her. Her engine is beyond any crane here.)
  thane: THANE,
};

/**
 * How far above its register place a part is on her now (m, her design frame's up): a road wheel
 * rides its spring, so its hub (and its nuts) are higher than at full droop by how far the spring
 * is closed. Every other part: 0.
 */
export function liveOffset(t: TruckState, p: PartPlace): number {
  if (p.wheel === undefined || !t.wheels[p.wheel]) return 0;
  return specOf(t).suspension.maxLength - t.wheels[p.wheel].length;
}

/** A road wheel's corner free to take it off or put one on: jacked, and carrying nothing. (Any other place: yes.) */
export function wheelFree(t: TruckState, p: PartPlace): boolean {
  if (p.wheel === undefined) return true;
  const w = t.wheels[p.wheel];
  return !!w && t.jacks?.[p.wheel] != null && w.load < 200;
}

/** A kind's places (none for a kind not yet cut into parts). */
export function placesOf(kind: string): readonly PartPlace[] {
  // (A machine that is a loose part of its own, the field generator: sim/generator.ts. Not in PLACES, which is the vehicles'.)
  if (kind === GEN_KIND) return GEN_PLACES;
  return PLACES[kind] ?? [];
}

/** One place of a kind's, by its id. */
export function placeOf(kind: string, id: string): PartPlace | undefined {
  return placesOf(kind).find((p) => p.id === id);
}

/** A small repeatable random stream (the one sim/decay.ts uses). */
function stream(seed: number): () => number {
  let s = (Math.abs(Math.floor(seed)) % 2147483646) + 1;
  return () => ((s = (s * 16807) % 2147483647) - 1) / 2147483646;
}

/**
 * Which of her places are empty as she is found, from her decay record: her doors and bonnet
 * panels (or a car's lid) as the record says; the panels and fittings it names; and the parts
 * it was made before (mirrors, bumper, one-piece screens: `CONFIG.decay.more`) dealt here on a
 * stream of their own, so that every wreck dealt before them is still the same wreck.
 */
export function goneAtStart(kind: string, d: Decay | undefined): string[] {
  // (Her add-ons are never on her as she comes, wreck or new: the shop sells them. Nor is what
  // was only for show, `CONFIG.parts.leftOff`: the Ranger's crate and spare in her bed, her canopy
  // hoops and rolled tilt (owner, 23 Nov 2026: "not useful"); they take her bed's room.)
  const addons = placesOf(kind).filter((p) => p.addon || CONFIG.parts.leftOff.includes(p.id)).map((p) => p.id);
  if (!d) return addons;
  const more = stream(d.seed * 5 + 29);
  const chance = (p: { from: number; most: number }): number => Math.max(0, (d.age - p.from) / (1 - p.from)) * p.most;
  const out: string[] = [];
  for (const p of placesOf(kind)) {
    const extra = CONFIG.decay.more.find((m) => m.id === p.id);
    // (One draw for every place, gone or not, so that the stream keeps step whatever her kind.)
    const roll = more();
    const gone =
      p.drawn === 'door' ? d.missing.doors[p.side ?? 0]
      : p.drawn === 'bonnet' ? d.missing.panels[p.side ?? 0]
      : p.drawn === 'lid' ? d.missing.panels[0]
      : d.missing.parts.includes(p.id) || (!!extra && roll < chance(extra));
    if (gone || p.addon || CONFIG.parts.leftOff.includes(p.id)) out.push(p.id);
  }
  return out;
}

/** How she looks herself (her decay's age and paint; a truck that is nobody's wreck: `CONFIG.decay.own`). */
export function ownLook(t: TruckState): PartLook {
  // (Her shell worked on, or restored: its look is hers. Run 3, S4: sim/restore.ts SHELL.)
  const shell = t.looks?.shell;
  if (shell) return shell;
  // (One bought restored from the shop is freshly painted: no age at all. A wreck, or one that has
  // taken knocks (sim/damage.ts), has dents: hers, by her id.)
  return { age: t.decay?.age ?? (t.paint ? 0 : CONFIG.decay.own), livery: t.decay?.livery ?? 0, ...(t.decay || t.knocks?.length ? { dents: t.id } : {}), ...(t.paint ? { paint: t.paint } : {}) };
}

/** Whether a place on her is empty. */
export function isGone(t: { gone?: readonly string[] }, id: string): boolean {
  return !!t.gone?.includes(id);
}

// ---- step R2: parts off the trucks, as things of their own ----

/** kg of parts gone from her (her mass is less by it: sim/vehicle.ts). */
export function goneMass(t: { spec: string; gone?: readonly string[] }): number {
  let m = 0;
  for (const id of t.gone ?? []) {
    const p = placeOf(t.spec, id);
    if (p && !p.addon && !CONFIG.parts.leftOff.includes(id)) m += p.mass;
  }
  // (Her add-ons, and what she comes without (`parts.leftOff`), are not in her own mass: one put on makes her heavier by its own.)
  for (const p of placesOf(t.spec)) if ((p.addon || CONFIG.parts.leftOff.includes(p.id)) && !t.gone?.includes(p.id)) m -= p.mass;
  return m;
}

/** A loose part's weight (kg): a catalogue part's own (sim/catalogue.ts), else its place's. */
export function looseMass(o: LoosePart): number {
  return (o.fit ? partOf(o.fit.part)?.mass : undefined) ?? placeOf(o.kind, o.place)?.mass ?? 0;
}

/** A loose part's name, for the hands' prompts: a catalogue part's with its class ("Starter motor (heavy)"). */
export function looseLabel(o: LoosePart): string {
  return (o.fit ? partOf(o.fit.part)?.name : undefined) ?? placeOf(o.kind, o.place)?.label ?? 'part';
}

/** The catalogue part a new one for this kind's place is (her own part in that slot), new or reconditioned; none for a place that is not a slot. */
export function newFitted(kind: string, place: string, wear: number): FittedPart | undefined {
  const own = slotOf(kind, place) ? ownPart(kind, place) : undefined;
  return own ? { part: own, wear, faults: {} } : undefined;
}

/** Whether a part comes off with a hand alone: nothing but its weight and a pin holds it. */
export function byHand(p: PartPlace): boolean {
  return p.fixing === 'hand';
}

/** Which of a part's bolts are out (bit i: bolt i). */
export function boltsOut(t: { unbolted?: Record<string, number> }, place: string): number {
  return t.unbolted?.[place] ?? 0;
}

/** Every bolt of a place out. */
export function allOut(p: PartPlace): number {
  return (1 << p.bolts.length) - 1;
}

/** Whether a part is free to lift off: nothing holds it but a pin, or every bolt is out. */
export function loose(t: TruckState, p: PartPlace): boolean {
  return byHand(p) || (p.bolts.length > 0 && boltsOut(t, p.id) === allOut(p));
}

/**
 * What is in a part's way on her now (renovation: "what do I take off first?"): the parts over it
 * that are still on (their places), and whether her bonnet (or tipping cab) must be opened first.
 */
export function inTheWay(t: TruckState, p: PartPlace): { parts: PartPlace[]; shut: boolean } {
  const parts = (p.under ?? []).filter((id) => !isGone(t, id)).map((id) => placeOf(t.spec, id)).filter((q): q is PartPlace => !!q);
  // (And what hangs on it, still on her: her doors on her cab's side, her roof on it. Change set 269.)
  for (const q of placesOf(t.spec)) if (q.on?.includes(p.id) && !isGone(t, q.id) && !parts.includes(q)) parts.push(q);
  return { parts, shut: !!p.open && !(t.bonnet[0] || t.bonnet[1]) };
}

/** What a part hangs on that is not on her now (`PartPlace.on`): it cannot go on until they are. */
export function mountsGone(t: TruckState, p: PartPlace): PartPlace[] {
  return (p.on ?? []).filter((id) => isGone(t, id)).map((id) => placeOf(t.spec, id)).filter((q): q is PartPlace => !!q);
}

/** Whether a part can be got at: nothing over it, her bonnet open if it needs that. */
export function reachable(t: TruckState, p: PartPlace): boolean {
  // (A part on a cab that is tipped up: its bolts have gone up with it.)
  if (p.cab && t.bonnet[0] && t.bonnet[1]) return false;
  const w = inTheWay(t, p);
  return !w.parts.length && !w.shut;
}

/** The tool a part's fixings want: the spanner for bolts, the screwdriver for screws (none: by hand). */
export function toolFor(p: PartPlace): 'spanner' | 'screwdriver' | null {
  return p.fixing === 'bolts' ? 'spanner' : p.fixing === 'screws' ? 'screwdriver' : null;
}

/** How long a bolt takes to turn out or in on her (s): longer the more rust (her decay's age). */
export function boltTime(t: TruckState): number {
  const [a, b] = CONFIG.parts.boltTime;
  return a + (b - a) * (t.decay?.age ?? 0);
}

/**
 * A bolt (`i`) of a part on her turned out (`out`) or back in. Only on a part that is on her;
 * the player must hold the tool for it (the hands decide when the turning is done).
 */
export function turnBolt(s: WorldState, truck: EntityId, place: string, i: number, out: boolean, player: EntityId): boolean {
  const t = s.trucks[truck];
  const p = t ? placeOf(t.spec, place) : undefined;
  const tool = p ? toolFor(p) : null;
  if (!t || !p || !tool || isGone(t, place) || !(i >= 0 && i < p.bolts.length) || !reachable(t, p)) return false;
  const it = s.items[ownTool(s, player, tool)];
  if (!it || it.place !== 'held' || it.holder !== player) return false;
  t.unbolted ??= {};
  const was = boltsOut(t, place);
  const now = out ? was | (1 << i) : was & ~(1 << i);
  if (now === was) return false;
  if (now) t.unbolted[place] = now;
  else delete t.unbolted[place];
  return true;
}

/**
 * The part of hers a kind of recovery kit hangs on (`kitStow`), where that part comes off: her roof
 * (stowed above its lowest bolt: the Scout's planks, change set 269), a locker body (beside one of
 * its lockers: the Drover's, change set 300), or a bed side (the planks on her left, the shovel,
 * strap and rope on her right; not the drive-up ramps, on her floor). Null: on what stays.
 */
export function kitMount(kind: string, kit: string): string | null {
  const at = (SPECS[kind]?.kitStow as Record<string, readonly number[]> | undefined)?.[kit];
  if (!at) return null;
  const roof = placeOf(kind, 'roof');
  if (roof && at[1] > Math.min(...roof.bolts.map((b) => b[1]))) return 'roof';
  for (const L of SPECS[kind]?.lockers ?? []) {
    const b = L.box;
    if (L.place && at[0] > b[0] - 0.15 && at[0] < b[1] + 0.15 && at[1] > b[2] - 0.15 && at[1] < b[3] + 0.15 && at[2] > b[4] - 0.15 && at[2] < b[5] + 0.15) return L.place;
  }
  const side = at[0] > 0 ? 'bedSideR' : 'bedSideL';
  if (kit !== 'ramp' && placeOf(kind, side)) return side;
  return null;
}

/** Whether a part has her recovery kit hung on it (`kitMount`): it must be taken off before the part comes off. */
export function kitOnIt(s: WorldState | null, t: TruckState, place: string): boolean {
  if (!s) return false;
  return Object.values(s.kit ?? {}).some((k) => k.place === 'stowed' && k.on === t.id && kitMount(t.spec, k.kind) === place);
}

/**
 * The tow points a part of hers carries (change set 269): her roof's rails (`roofLeft`,
 * `roofRight`) are her roof's, so with it off there is nothing there to hook. None for a kind with
 * no roof that comes off.
 */
export function pointsOn(t: { spec: string }, place: string): string[] {
  return place === 'roof' && placeOf(t.spec, 'roof') ? ['roofLeft', 'roofRight'] : [];
}

/** Whether one of her tow points has gone with the part that carried it (her roof's rails with her roof). */
export function pointGone(t: { spec: string; gone?: readonly string[] }, name: string): boolean {
  return name.startsWith('roof') && !!placeOf(t.spec, 'roof') && isGone(t, 'roof');
}

/** Whether anything is hooked on a tow point this part carries: a winch's hook, a rope's or a hand winch's end. */
export function hookedOn(s: WorldState | null, t: TruckState, place: string): boolean {
  const refs = pointsOn(t, place).map((n) => `${t.id}/${n}`);
  if (!s || !refs.length) return false;
  if (Object.values(s.trucks).some((o) => !!o.winch && refs.includes(o.winch.anchor ?? ''))) return true;
  return Object.values(s.kit ?? {}).some((k) => k.ends?.some((e) => !!e && refs.includes(e)));
}

/** Whether the part at `place` can be taken off her by hand now (`s`: the world, for her kit; null: not asked). */
export function canTakeOff(t: TruckState, place: string, s: WorldState | null = null): boolean {
  const p = placeOf(t.spec, place);
  // (Not through her tarpaulin, nor a side with her kit hung on it, nor a roof with a cable on its rail.)
  return !!p && loose(t, p) && !isGone(t, place) && !t.parts.tarp && !kitOnIt(s, t, place) && !stowedIn(s, t, place) && !hookedOn(s, t, place) && reachable(t, p) && wheelFree(t, p);
}

/**
 * Whether a loose part goes on this truck at its place, with nothing on it there: a body part
 * to a place drawn the same; a catalogue part (a starter motor...) to a slot of hers whose tags
 * it has, whatever her kind.
 */
export function fitsOn(part: LoosePart, t: TruckState): boolean {
  const m = mountsMissing(part, t);
  return !!m && !m.length;
}

/**
 * For a part that would go on this truck at its place but for what it hangs on (`PartPlace.on`):
 * those missing mounts, so the hands can say what to put back first. Empty: it fits. Null: it
 * does not go on here for some other reason.
 */
export function mountsMissing(part: LoosePart, t: TruckState): PartPlace[] | null {
  if (part.fit) {
    const slot = slotOf(t, part.place);
    const at = placeOf(t.spec, part.place);
    return !!slot && !!at && fits(part.fit.part, slot) && isGone(t, part.place) && reachable(t, at) && wheelFree(t, at) ? mountsGone(t, at) : null;
  }
  const p = placeOf(part.kind, part.place);
  return !!p && placeOf(t.spec, part.place) === p && isGone(t, part.place) && reachable(t, p) ? mountsGone(t, p) : null;
}

/** Whatever this player holds in this hand is put down where they stand. */
function freeHand(s: WorldState, player: EntityId, hand: number): void {
  for (const o of Object.values(s.parts)) {
    if (o.where === 'held' && o.holder === player && o.hand === hand) {
      const at = s.players[player]?.pose?.position;
      Object.assign(o, { where: 'lying', holder: null, at: at ? [at[0] + 0.6, at[2]] : o.at });
    }
  }
}

/** A hand takes a part off her: her place is then empty, and the part is a thing of its own, in that hand. Returns its id. */
export function takeOff(s: WorldState, truck: EntityId, place: string, player: EntityId, hand: number): string | null {
  const t = s.trucks[truck];
  if (!t || !canTakeOff(t, place, s) || massAt(t, place) > CONFIG.parts.handMost) return null;
  const h = hand ? 1 : 0;
  freeHand(s, player, h);
  return detachPart(s, t, place, { where: 'held', holder: player, hand: h, on: null });
}

/** What the part in her place weighs now (kg): the catalogue part in her slot, or the place's own. */
export function massAt(t: TruckState, place: string): number {
  const fitted = slotOf(t, place) ? partIn(t, place) : null;
  return (fitted && partOf(fitted.part)?.mass) || placeOf(t.spec, place)?.mass || 0;
}

/**
 * A part comes off her, whatever takes it (a hand, or a crane's hook: sim/hoist.ts): her place
 * is empty, and the part is a loose one, `how` it is held. Returns its id.
 */
export function detachPart(s: WorldState, t: TruckState, place: string, how: Pick<LoosePart, 'where' | 'holder' | 'hand' | 'on'>): string {
  const truck = t.id;
  const fitted = slotOf(t, place) ? partIn(t, place) : null;
  t.gone.push(place);
  if (t.unbolted) delete t.unbolted[place];
  // (A door, a bonnet panel or a lid that has gone is as good as open: what is behind it can be got at.)
  const p = placeOf(t.spec, place)!;
  if (p.drawn === 'door') t.doors[p.side ?? 0] = true;
  if (p.drawn === 'bonnet') t.bonnet[p.side ?? 0] = true;
  if (p.drawn === 'lid') t.bonnet = [true, true];
  // (Her work lamps go with the part they stand on, and are out: change set 269.)
  if (lampMounts(t.spec).includes(place)) t.workLights = false;
  // (A locker in it goes with it, shut: change set 300.)
  (specOf(t).lockers ?? []).forEach((L, k) => {
    if (L.place === place && t.lockers) t.lockers[k] = false;
  });
  // (Her radiator off, the water in it is on the ground: a radiator put back is to be filled again.)
  if (place === 'radiator') {
    t.systems.coolant = 0;
    t.parts.radCap = false;
  }
  // (A slot's part takes its condition and faults with it: sim/catalogue.ts. Read before she lost it, above.
  // A wheel takes its tyre's pressure: as how far it is down, `low`.)
  const fit = fitted && p.wheel !== undefined ? { ...fitted, faults: { ...fitted.faults, low: 1 - (t.wheels[p.wheel]?.pressure ?? 1) } } : fitted;
  // (An engine takes its design with it, so in another truck it is still what it was: sim/specs.ts.)
  if (fit && place === 'engine' && !fit.make) fit.make = engineMake(t);
  if (t.fit) delete t.fit[place];
  // (It keeps how it looked on her: her own look, or its own if it had one.)
  const look = t.looks?.[place] ?? ownLook(t);
  if (t.looks) delete t.looks[place];
  // (And the restoration work done on it: run 3.)
  const work = t.work?.[place];
  if (t.work) delete t.work[place];
  let n = 1;
  while (s.parts[`${place}@${truck}#${n}`]) n++;
  const id = `${place}@${truck}#${n}`;
  // (Turned as she was: a part lifted out by a crane hangs as it sat in her.)
  const yaw = Math.atan2(2 * (t.quat[3] * t.quat[1] + t.quat[0] * t.quat[2]), 1 - 2 * (t.quat[1] * t.quat[1] + t.quat[2] * t.quat[2]));
  s.parts[id] = { id, kind: t.spec, place, from: truck, ...how, at: [t.pos[0], t.pos[2]], yaw, look, ...(fit ? { fit: structuredClone(fit) } : {}), ...(work ? { work } : {}) };
  return id;
}

/** A hand picks up a part lying on the ground (not one in someone's hands). */
export function takePart(s: WorldState, id: string, player: EntityId, hand: number): void {
  const o = s.parts[id];
  // (Off the ground, or out of a truck's bed: not off a crane's hook, nor one too heavy for hands.)
  if (!o || o.where === 'held' || o.where === 'hook' || looseMass(o) > CONFIG.parts.handMost) return;
  freeHand(s, player, hand ? 1 : 0);
  Object.assign(o, { where: 'held', holder: player, hand: hand ? 1 : 0, on: null });
  delete o.roll;
}

// ---- step R4: spares, and parts carried on a truck ----

/** Whether a kind's part can be had new from the parts yard (all but what no truck comes with now, `CONFIG.parts.leftOff`: the Ranger's old load and canopy hoops; change set 214). */
export function inStock(kind: string, place: string): boolean {
  return !!placeOf(kind, place) && !CONFIG.parts.leftOff.includes(place);
}

/** A new part from the parts yard, into a hand (there is always another: the yard never runs out). Returns its id. */
export function newPart(s: WorldState, kind: string, place: string, player: EntityId, hand: number): string | null {
  if (!inStock(kind, place)) return null;
  const h = hand ? 1 : 0;
  freeHand(s, player, h);
  let n = 1;
  while (s.parts[`${place}@rack#${n}`]) n++;
  const id = `${place}@rack#${n}`;
  const at = s.players[player]?.pose?.position;
  const fit = newFitted(kind, place, 0);
  s.parts[id] = { id, kind, place, from: 'rack', where: 'held', holder: player, hand: h, at: at ? [at[0], at[2]] : [0, 0], yaw: 0, on: null, look: { age: 0, livery: 0 }, ...(fit ? { fit } : {}) };
  return id;
}

/** A new part not wanted after all, put back on the yard's stock (only one that came from it). */
export function returnPart(s: WorldState, id: string, player: EntityId): boolean {
  const o = s.parts[id];
  if (!o || o.where !== 'held' || o.holder !== player || o.from !== 'rack') return false;
  delete s.parts[id];
  return true;
}

/**
 * Put down on a truck's load floor (her bed, a deck: `loadFloor`), with its grip at (x, z) and
 * turned `yaw` in her design frame. It rides with her, and she carries its weight.
 */
export function stowPart(s: WorldState, id: string, player: EntityId, truck: EntityId, x: number, z: number, yaw: number, lift = 0): boolean {
  const o = s.parts[id];
  const t = s.trucks[truck];
  const F = t ? specOf(t).loadFloor : null;
  if (!o || !t || !F || o.where !== 'held' || o.holder !== player || !Number.isFinite(x + z + yaw)) return false;
  // (Its grip kept near her floor; where it lies is sim/cargo.ts `roomFor`'s, which lets a long
  // thing ride over her tail: clamped to the floor itself, that one landed on what was beside it.)
  const reach = CONFIG.parts.cargo.tail + 0.6;
  const cx = Math.max(-F.x - 0.6, Math.min(F.x + 0.6, x));
  const cz = Math.max(F.z[0] - 0.6, Math.min(F.z[1] + reach, z));
  Object.assign(o, { where: 'carried', holder: null, on: truck, at: [cx, cz], yaw, lift: Math.max(0, lift) });
  return true;
}

/** Let go: it lies on the ground with its grip at (x, z), turned `yaw`. */
export function layPart(s: WorldState, id: string, player: EntityId, x: number, z: number, yaw: number): void {
  const o = s.parts[id];
  if (!o || o.where !== 'held' || o.holder !== player || !Number.isFinite(x + z + yaw)) return;
  Object.assign(o, { where: 'lying', holder: null, at: [x, z], yaw, on: null, lift: 0 });
}

/** Offered up to its place on a truck (the hands decide how near): it goes on, and is part of her again. */
export function fitPart(s: WorldState, id: string, player: EntityId, truck: EntityId): boolean {
  const o = s.parts[id];
  const t = s.trucks[truck];
  if (!o || !t || o.where !== 'held' || o.holder !== player || !fitsOn(o, t)) return false;
  seatPart(s, o, t);
  return true;
}

/** A loose part goes into its place on her (it fits: `fitsOn`), whatever brought it (a hand, or a crane's hook). It goes on loose. */
export function seatPart(s: WorldState, o: LoosePart, t: TruckState): void {
  const id = o.id;
  t.gone = t.gone.filter((g) => g !== o.place);
  // (A catalogue part is in her slot now, as it is: its wear and its faults go with it. A wheel's tyre is as far down as it was.)
  if (o.fit) {
    const f = structuredClone(o.fit);
    const at = placeOf(t.spec, o.place);
    if (at?.wheel !== undefined && t.wheels[at.wheel]) {
      t.wheels[at.wheel].pressure = 1 - (f.faults.low ?? 0);
      delete f.faults.low;
    }
    (t.fit ??= {})[o.place] = f;
  }
  // (It looks as it did: new on an old truck, old on a new one.)
  if (o.look) (t.looks ??= {})[o.place] = o.look;
  // (Its restoration work with it, if its cells are hers: the same kind's part. Run 3.)
  if (o.work && o.kind === t.spec) (t.work ??= {})[o.place] = o.work;
  // (It goes on loose: its bolts are to be put back in, step R3.)
  const p = placeOf(t.spec, o.place)!;
  if (!byHand(p)) (t.unbolted ??= {})[o.place] = allOut(p);
  delete s.parts[id];
}

/**
 * A SPARE WHEEL for each truck whose kind carries one (`CONFIG.kit.loadout.<kind>.spare`; the Ranger:
 * docs/RESCUE_KIT_EASE_PLAN.md 6.5, I3): a real wheel of her own kind's, riding on her load floor at the
 * headboard as cargo, to fit in place of one gone flat, broken or perished (owner: "I'm not too sure if
 * this wheel, for example, is something I can use to repair things").
 */
export function spareWheels(s: WorldState, trucks: readonly TruckState[]): void {
  for (const t of trucks) {
    if (!CONFIG.kit.loadout[t.spec]?.spare) continue;
    const id = `wheel@spare#${t.id}`;
    if (s.parts[id]) continue;
    const place = wheelsOf(t.spec).at(-1)?.id;
    const F = specOf(t).loadFloor;
    if (!place || !F) continue;
    const fit = newFitted(t.spec, place, 0.2);
    s.parts[id] = { id, kind: t.spec, place, from: 'shop', where: 'carried', on: t.id, holder: null, hand: 1, at: [-F.x + 0.55, F.z[1] - 0.62], yaw: Math.PI / 2, look: { age: 0.3, livery: 0 }, ...(fit ? { fit } : {}) };
  }
}

/**
 * ON FOOT, A STRIPPED CAB IS OPEN (change set 300). A player on foot is kept out of a truck by
 * posts along her middle (`body.footVR`, App `obstacles`). A post stands for her body round it:
 * the body places of the register whose grip is within a post's radius of it along her. With
 * every one of those off her, the post is gone and you can walk in among her frame. Only a post
 * in her cab (a door by it) can go: one at her bed or deck stands for its floor, which stays.
 */
const POST_PLACES = new Map<string, string[][]>();
function postPlaces(kind: string): string[][] {
  let got = POST_PLACES.get(kind);
  if (!got) {
    const B = SPECS[kind].body;
    const body = placesOf(kind).filter((p) => !slotOf(kind, p.id) && p.wheel === undefined && !p.addon && !CONFIG.parts.leftOff.includes(p.id));
    // (Only a post in her cab, one with a door by it: a post at her bed or deck stands for its floor, which does not come off.)
    got = B.footVR.map((z) => {
      const near = body.filter((p) => Math.abs(p.grip[2] - z) < B.footRadius);
      return near.some((p) => p.drawn === 'door') ? near.map((p) => p.id) : [];
    });
    POST_PLACES.set(kind, got);
  }
  return got;
}
/** Whether her `i`th foot post (`body.footVR[i]`) still keeps you out: some of her body round it is on her. */
export function footPostStands(t: TruckState, i: number): boolean {
  const ids = postPlaces(t.spec)[i];
  if (!ids || !ids.length) return true;
  for (const id of ids) if (!isGone(t, id)) return true;
  return false;
}

/** The parts her work lamps stand on (`workLights.on`, and a lamp's own `on`): with one off, they are gone with it. Change set 300. */
export function lampMounts(kind: string): string[] {
  const W = SPECS[kind]?.workLights;
  if (!W) return [];
  const out = W.on ? [W.on] : [];
  for (const l of W.lamps) if (l.on && !out.includes(l.on)) out.push(l.on);
  return out;
}

/** Whether her locker `k` is on her: in no part of the register, or in one that is on her. Change set 300. */
export function lockerOn(t: TruckState, k: number): boolean {
  const L = specOf(t).lockers?.[k];
  return !!L && (!L.place || !isGone(t, L.place));
}

/**
 * Whether a part that lockers are in still has things in them (sim/items.ts stowage): its body
 * does not come off full. A thing stowed on her with no place of its own yet (her own gear, as
 * she came) is taken as in her lockers. Change set 300.
 */
export function stowedIn(s: WorldState | null, t: TruckState, place: string): boolean {
  if (!s) return false;
  const lockers = specOf(t).lockers ?? [];
  const mine = lockers.map((L, k) => (L.place === place ? k : -1)).filter((k) => k >= 0);
  if (!mine.length) return false;
  for (const it of Object.values(s.items)) {
    if (it.place !== 'stowed' || it.stow !== t.id) continue;
    // (A stowed place's hold, view/itemsView.ts slotCode: its lockers in order, then her floor.)
    const h = it.slot != null && it.slot >= 0 ? Math.floor(Math.floor(it.slot / 262144) / 4) : null;
    if (h === null ? lockers.length > 0 : mine.includes(h)) return true;
  }
  return false;
}
