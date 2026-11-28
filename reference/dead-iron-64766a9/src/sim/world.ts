import type { Rumour } from './rumours';
import type { BridgeState } from './bridges';
import type { WeatherState } from './weather';
import type { Rewards } from './rewards';
import type { EntityId } from '../core/ids';
import type { Quat, Vec3 } from '../core/math';
import type { Photo } from './photos';

/**
 * The world's state: plain numbers only, so it can be saved, sent to another player or
 * compared in a test as it is. `Simulation.step` (sim/simulation.ts) is the only thing that
 * changes it; the views only read it.
 */
export interface WheelState {
  /** Spin (rad/s): positive rolls her forward. */
  omega: number;
  /** The spring's length now (m): the mounting point down to the axle. */
  length: number;
  contact: boolean;
  /** The ground's push on the tyre (N). */
  load: number;
  /** How much faster the tread goes than the ground under it (m/s): wheelspin positive, a locked wheel negative. */
  slip: number;
  /** The tyre's pressure: 1 as it should be, about a half soft, 0 flat (a wreck's: sim/decay.ts; the foot pump puts it back). */
  pressure: number;
  /** Its brake rusted on: 1 held, wearing to 0 as the wheel is dragged round. */
  seized: number;
  /** How far it has sunk into the ground (m). */
  sink: number;
  /** How far the ground just ahead of it was already pressed down (m): the dig map (sim/dig.ts), read while it rolls. */
  dug: number;
  /** The ground's softness under it, 0 hard .. 1 bog. */
  soft: number;
  /** This wheel's steering angle (rad, positive to her right). */
  steer: number;
  /** The tread's grip at a standstill (see CONFIG.truck.tyre, bristle): its stretch along and across (m). */
  bx: number;
  by: number;
}

export interface EngineState {
  rpm: number;
  /** Firing. */
  running: boolean;
  /** The starter is turning her. */
  cranking: boolean;
  /** How long she has turned fast enough to fire (s). */
  catching: number;
  /** The governor's fuel setting, 0..1: also how hard she is working (smoke, sound). */
  fuel: number;
  /** The clutch: 0 out .. 1 fully in, and whether it has locked up. */
  clutch: number;
  locked: boolean;
  /** Torque through the clutch to the gearbox now (N m). */
  torque: number;
  /** Fuel is being injected (she is turning, the stop lever is at run and fuel reaches the pump): smoke. */
  injecting: boolean;
  /** How settled her firing is, 0 just caught from cold .. 1 run in: cold, cylinders miss. */
  warm: number;
  /** The crank's place between one cylinder's firing and the next (0..1), and how many have come round. */
  phase: number;
  firing: number;
  /** Whether the cylinder now on its stroke fired. */
  hit: boolean;
  /** How rough she is running, 0 even .. 1 missing all the time (smoothed): sound, smoke, shake. */
  rough: number;
  /** Overheated and seized: she won't fire again until she has cooled. */
  seized: boolean;
  /** The starter's solenoid: time until it tries again after dropping out (s); 0 when it is ready or in. */
  solenoidWait: number;
  /** The solenoid is in this step (it clunks as it pulls in: what you hear of a starter that will not turn). */
  engaged?: boolean;
  /** The turbocharger's speed, 0 still .. 1 at full boost (sim/turbo.ts); always 0 for an engine without one. */
  turbo: number;
  /** The fuel setting her burning has caught up with: it trails `fuel` (engine.oldSmoke.lag); the charge beyond it is a worn engine's black puff. */
  settled?: number;
}

/**
 * What the engine needs to run, and what the faults are made of (sim/systems.ts). A fault is
 * nothing but a starting state here: flat batteries, an empty tank and air in the line, a
 * stop lever stuck at stop. Every symptom is worked out from it.
 */
export interface SystemsState {
  // ---- electrical: two 12 V batteries in series ----
  /** State of charge, 0..1, and how much charge they can still hold (a worn-out pair: little). */
  charge: number;
  health: number;
  /** A booster pack is connected across them. */
  boost: boolean;
  /** Volts at the battery terminals now (the voltmeter with the master on; a multimeter always). */
  volts: number;
  // ---- fuel ----
  /** Diesel in the tank (litres). */
  tank: number;
  /** How much of the line, filter and pump gallery is fuel rather than air, 0..1. */
  primed: number;
  /**
   * The fuel gauge's sender in the tank: stuck at this reading (0..1) after years standing, or
   * null if it works. (With a live gauge the empty tank would show from the cab, and the spec's
   * puzzle is that the two cranks-but-won't-fire faults can't be told apart from there.)
   */
  fuelSender: number | null;
  /** The filter's bleed screw is open. */
  bleedOpen: boolean;
  /** Strokes of the primer made with the screw open, counted (the drawing shows each one's spurt). */
  bleedStrokes: number;
  /** What last came out of the open bleed screw on a stroke of the primer: 0 air or nothing .. 1 solid fuel. */
  bleedFlow: number;
  /** The stop lever on the injection pump: 0 run .. 1 stop. The cab's knob pulls it by a cable. */
  stopLever: number;
  /** The lever is rusted solid (at stop); penetrating oil is on it; how far it has been worked free, 0..1. */
  stopSeized: boolean;
  stopOiled: boolean;
  stopFree: number;
  // ---- oil ----
  /** Oil in the sump, 0 empty .. 1 the dipstick's full mark; the pressure the pump is making (bar). */
  oilLevel: number;
  /**
   * THE OIL CHANGE (change set 233; sim/oilChange.ts): how worn her oil is (0 fresh amber .. 1
   * black sludge) and her oil filter (0 new .. 1 clogged); both thin her oil pressure. Her sump
   * plug out (`sumpOpen`: the oil runs out of her, into a drain pan under her or onto the ground),
   * and her oil filter off (`filterOff`). Absent: fresh, sound, in and on (the tests' trucks).
   */
  oilAge?: number;
  filterAge?: number;
  sumpOpen?: boolean;
  filterOff?: boolean;
  oilPressure: number;
  // ---- cooling ----
  /** Coolant in the radiator, 0..1, and its temperature (deg C). */
  coolant: number;
  temp: number;
  // ---- starting ----
  /** Starting spray (ether) drawn into her intake and not yet burnt or blown away: in seconds of spray (sim/engine.ts). */
  ether?: number;
  /** The injectors cracked open with a spanner (W2: to blow water out of a drowned engine): nothing holds compression, nothing fires. */
  cracked?: boolean;
  /**
   * Which injectors' pipe nuts are cracked, one bit a cylinder (owner, 21 Nov 2026: "I don't see
   * the nuts ... to undo for the injectors": each is undone with the spanner as a bolt is).
   * `cracked` is true while any is. Absent: none, or all as `cracked` says (older saves, the tests).
   */
  crackedNuts?: number;
}

/**
 * The state a truck starts in. `healthy`: everything right and run in (the tests' truck).
 * `neglected`: she has stood for years but nothing stops her starting: cold, low on coolant
 * and oil, the stop knob left pulled. The three faults are `neglected` plus one thing wrong.
 * The two bodges are what a hurried fix leaves: `jumped` is running now on batteries that are
 * still dead; `rushed` has air left in the fuel line. The recovery jobs' trucks: `abandoned`
 * (dead on the hill), `stuck` (nothing wrong with her but where she is: stopped and left in a
 * bog) and `rolled` (she went over: lying on her side her fuel line has filled with air and
 * some of her oil has run out).
 */
export type Condition = 'healthy' | 'neglected' | 'batteries' | 'fuel' | 'stop' | 'jumped' | 'rushed' | 'abandoned' | 'stuck' | 'rolled' | 'starter' | 'weakStarter' | 'leak' | 'water' | 'worn' | 'seized' | 'coil' | 'points' | 'cap' | 'plugs' | 'brakes' | 'tyre' | 'perished' | 'noTyre' | 'broken' | 'selector' | 'stripped' | 'thrown' | 'link' | 'roadWheel' | 'gummed' | 'drowned' | 'handbrake' | 'oilLeak';

/**
 * A part from the catalogue (sim/catalogue.ts) as it is in one of her slots, or loose: which
 * part (`starter:heavy`), how worn (0 new .. 1 worn out: how it looks, what it fetches) and
 * its faults by name (the catalogue's list for its family; each 0 none .. 1 at its worst).
 * The faults ARE the starting state: every symptom is worked out from them by the model.
 */
export interface FittedPart {
  part: string;
  wear: number;
  faults: Record<string, number>;
  /** How grimy it is (run 3, S3; 0 clean .. 1 caked): as worn as it is until it has been through the parts washer. */
  grime?: number;
  /** An engine's design (change set 188, the prep for engine swaps: sim/specs.ts `engineMake`): a kind's id, or one of `CONFIG.engines`. */
  make?: string;
}

export type HookPlace = 'home' | 'held' | 'ground' | 'anchored';

export interface WinchState {
  /** Cable out of the fairlead (m). */
  cable: number;
  hook: HookPlace;
  /** Where the hook is when it isn't home (world). */
  hookPos: Vec3 | null;
  /** Who carries it. */
  holder: EntityId | null;
  /** What it is hooked round: an anchor's id, or a point on another truck (`truck-2/rear`: CONFIG.truck.towPoints). */
  anchor: string | null;
  /** The snatch block the cable runs through, if any (sim/kit.ts): the strap it is on, where it is (world), and the most the two lines have put on it this tick (N). */
  via: { strap: string; at: Vec3; load: number } | null;
  /** The pull in the cable (N), and whether the safety clutch is slipping. */
  tension: number;
  slipping: boolean;
  /** A crane's load (run 2, P7; sim/hoist.ts): a part hung on her hook by its lifting eye, which hangs from her jib's head on the cable. */
  load?: HungLoad | null;
}

/**
 * A part on a crane's hook (sim/hoist.ts): which (`WorldState.parts`, `where: 'hook'`), its mass
 * (kg), how far its foot is below its eye (m), where its eye is and how fast it moves (world:
 * a pendulum on the cable), whether it rests on something (the ground, or a truck's load floor:
 * `on`), and where a guiding hand is pushing it (`guide`, for `guideT` more seconds).
 */
export interface HungLoad {
  part: string;
  mass: number;
  drop: number;
  pos: Vec3;
  vel: Vec3;
  rest: boolean;
  on: EntityId | null;
  guide: Vec3 | null;
  guideT: number;
  /** A hand crane's chain pull as her frame feels it (N): smoothed by its stretch (sim/hoist.ts; change set 243). */
  pull?: number;
}

export interface TruckState {
  /** Which kind of vehicle she is: her description is `specOf(truck)` (sim/specs.ts). */
  spec: string;
  id: EntityId;
  /** Her centre of mass, and her attitude (her forward is local -z). */
  pos: Vec3;
  quat: Quat;
  vel: Vec3;
  angVel: Vec3;
  driver: EntityId | null;
  /** Who rides in the passenger's seat (they work nothing: the truck is the driver's). */
  passenger: EntityId | null;
  // ---- the cab's controls ----
  /** The steering wheel, -1 full left .. 1 full right; `steerActual` is where the road wheels have got to. */
  steer: number;
  steerActual: number;
  /**
   * A tracked vehicle's two STEERING LEVERS (change set 220), [left, right], each 0 (forward, off)
   * .. 1 (pulled right back): a lever pulled slows its own track (sim/vehicle.ts), so she turns
   * to that side; both pulled together brake her. Her `steer` is then right less left. Absent
   * on a vehicle on wheels (and read as both forward).
   */
  levers?: [number, number];
  /** Accelerator and foot brake, 0..1. */
  throttle: number;
  brake: number;
  /** The hand throttle, 0..1: holds the revs up without a foot. */
  handThrottle: number;
  handbrake: boolean;
  /**
   * How far a car's handbrake is pulled up, 0..1, while it is on but not right up (change set 285,
   * controls/CarHandbrake.ts); absent (or null over the wire) = right up. Read it by `handPullOf`
   * (sim/vehicle.ts), never on its own.
   */
  handPull?: number;
  /** -1 reverse, 0 neutral, 1..4. */
  gear: number;
  /** The transfer box: 1 high range, 0 low. */
  range: number;
  fourWD: boolean;
  diffLock: boolean;
  /** The battery master switch. */
  master: boolean;
  /** The headlamps' switch (they shine with the master switch on). */
  lights: boolean;
  /** The WORK switch: her work lights over her deck (CONFIG.truck.workLights; lit with the master switch on). Absent: off, or she has none. */
  workLights?: boolean;
  /** The horn push held (sim/systems.ts `hornShare`: it sounds through the master switch, as loud as the batteries let it). Absent: not pressed. */
  horn?: boolean;
  /** A wreck's decay (absent on a truck that is nobody's wreck: your own, the tests'). */
  decay?: Decay;
  /** The knocks she has taken (sim/damage.ts: a fall, a roll, a tree): each a dent in her design frame, drawn crumpled by her view. Absent: none. */
  knocks?: Knock[];
  /** Her shell as bent, where she is a soft body (sim/softBody.ts, `truck.soft`): each moved node as four whole numbers, its number and its change x, y, z in mm (design frame). A new array whenever it changes. Absent: as made. */
  soft?: number[];
  /** She was sent out from the yard when called for (sim/simulation.ts `callTruck`): not one that came to you dead. */
  called?: boolean;
  /** When she was last sent out (the world's time, s): sent back soon after, the call's fee comes back (sim/shop.ts `sendBack`). */
  calledAt?: number;
  /** Bought at the shop (sim/shop.ts): the colour she was bought in, `<kind>:<n>` (CONFIG.shop.liveries), and the place she was first stood in (her place when she is brought back). */
  paint?: string;
  bay?: number;
  /** How she was bought (sim/shop.ts): a restored or rough one already runs, so getting her going earns nothing. */
  bought?: 'restored' | 'rough' | 'wreck';
  /** How dry each of her hinges is, 0..1, by `HINGES` id (sim/hinges.ts): dealt from her decay as she is first stepped. */
  hinges?: Record<string, number>;
  /** The starter button, while held. */
  starter: boolean;
  /** The engine stop knob, pulled out (fuel off). */
  stop: boolean;
  /** The winch lever: 1 wind in, 0 stop, -1 pay out. */
  winchLever: number;
  /** The AIR lever (central tyre inflation, a big truck's: specOf(t).ctis): -1 letting the tyres down, 0 holding, 1 pumping up. */
  ctis: number;
  /** The bonnet's two lift-up side panels, open or shut: her left (the fuel side), her right. */
  bonnet: [boolean, boolean];
  /**
   * Each half of a two-hinged bonnet's top folded up about its centre hinge (with its side panel
   * open on it), her left and her right: only on a kind with `bonnetFold` (owner, 21 Nov 2026).
   * Absent: both down.
   */
  bonnetUp?: [boolean, boolean];
  /** When (world time, s) her tipping cab last began to move: a press while it is still moving does nothing (docs/MP_BUGS_PLAN.md M3). */
  cabMoved?: number;
  /** Another truck's winch cable pulling on her this tick: where (world) and the force (N). Null: none. */
  pulled: { at: Vec3; f: Vec3 } | null;
  /** A kinetic rope pulling on her this tick (sim/rope.ts): where (world) and the force (N). Null: none. */
  snatch: { at: Vec3; f: Vec3 } | null;
  /** Where each of her body's points that touches the ground took hold of it (x, z; sim/vehicle.ts), by point; null, not touching. */
  scrape?: ([number, number] | null)[];
  /** The kit's pulls and pushes on her this tick: hand winches' wires (sim/handWinch.ts) and lifting bags (sim/liftBag.ts), each its force (N, world) and where; null or empty, none. */
  haul?: { at: Vec3; f: Vec3 }[] | null;
  /**
   * A wrecker's crane (CONFIG.truck.crane; null: she has none): how far the jib is slewed (rad;
   * 0 straight aft, positive to her right) and raised (rad above level), and which way each is
   * being worked (-1, 0, 1). `legs`: how far each stabiliser leg (her left, her right) is run
   * out (m: first sideways on its beam, `crane.legs.reach`, then its jack down), and `brace`
   * which way they are being worked (1 out and down, -1 up and in, 0 held).
   */
  jib: { slew: number; luff: number; turn: number; raise: number; legs: [number, number]; brace: number } | null;
  /** A transporter's ramps, let down (sim/deck.ts; nothing on a truck with no deck). */
  ramps: boolean;
  /**
   * She is strapped home on a transporter's deck (sim/deck.ts): not simulated on her own, but
   * placed on the lorry `by` each tick. `s`: how far her leading axle is up the rails from
   * the ramps' foot (m): the headboard's, once she is home. `end`: which end of her leads.
   * `from`, `settle` (0 to 1): where she stood when the straps took her, and how far she has
   * been brought square from there (null once she is square). (Change set 154.)
   */
  /** How far her engine's air intake is below the water now (m; 0 or none: dry), set by her step (sim/vehicle.ts) for the engine (W2). */
  wading?: number;
  carried: { by: EntityId; s: number; end: 'front' | 'rear'; s0: number; settle?: number; lashed?: boolean; from: { pos: Vec3; quat: Quat } | null } | null;
  /** The cab's doors, open or shut: the driver's (her left), the passenger's. */
  doors: [boolean, boolean];
  /** Her tailgate let down (the Ranger's: view/truckView.ts draws it on its hinge); absent or false: up. */
  gate?: boolean;
  /** Her lockers' doors open (by her kind's `lockers`, in order); absent or false: shut. */
  lockers?: boolean[];
  /**
   * The places on her with no part on them (sim/parts.ts: her kind's register, `placesOf`):
   * a door, a bonnet panel, a wing, a lamp... Dealt from a wreck's decay as she is found
   * (`goneAtStart`); after that, this is the truth (her decay record says only how she was found).
   */
  gone: string[];
  /** Parts on her with bolts out (sim/parts.ts, renovation step R3): by place, which of its bolts are out (bit i: bolt i). A place not listed has all its bolts in. */
  unbolted: Record<string, number>;
  /**
   * Parts on her with a look of their own (renovation step R5): a new one from the yard, an old
   * one off another truck. By place; a place not listed looks as she does (her decay).
   */
  looks?: Record<string, PartLook>;
  /** kg of parts carried on her load floor (sim/cargo.ts: kept by the simulation each tick from `WorldState.parts`). */
  cargo?: number;
  /** Where that weight rides, its centre (her design frame), when she carries any (run 2, P8). */
  cargoAt?: [number, number, number];
  /**
   * Her slots' parts where they are not simply her own as she came (sim/catalogue.ts): by slot.
   * A slot not listed holds her kind's own part, as worn as she is, with nothing wrong with it;
   * a slot with nothing in it is in `gone` (it is a place of the parts register).
   */
  fit?: Record<string, FittedPart>;
  /** Jacks under her axle ends (run 2, P5; sim/vehicle.ts): by wheel, how far each is pumped up (m). */
  jacks?: Record<number, number>;
  /** A trailer's drawbar on a truck's rear hook (run 4, H3): on the trailer, the truck that tows her; on the truck, the trailer she tows. */
  hitch?: string | null;
  towing?: string | null;
  /** A workshop crane (`crane.hand`, sim/workCrane.ts) pushed by her handle: by whom, where they want her handle (world x, z), and until when (s of `WorldState.time`: the hand's last word lasts a moment). */
  push?: { by: EntityId; at: [number, number]; until: number } | null;
  /** A trailer's drawbar as it is now (m), while its eye slides home on the hook after coupling; and whether she was let go by hand and waits for the truck to draw clear before she may couple again. */
  hitchLen?: number;
  unhitched?: boolean;
  /** A tracked vehicle's sprockets' speeds (rad/s; left, right) while a track is off her and they turn apart from her road wheels (run 4, H2). */
  sprockets?: [number, number];
  /** A tracked vehicle's two track tensioners backed off (run 4, H2; left, right): a slack track goes back on, and comes off. `scrub`: how long each slack track has been scrubbing sideways (s). */
  slack?: { on: [boolean, boolean]; scrub: [number, number] };
  /** Restoration work on her parts, by place (run 3; sim/restore.ts). A part taken off takes its work with it. */
  work?: Record<string, WorkMap>;
  /**
   * A truck in trouble as she was found (run 2, P6; sim/severity.ts): where she lay, and the class
   * of what was wrong with her then (1 quick fixes .. 4 low loader or tow). Never shown: the
   * scouting fee is paid by it (sim/rewards.ts).
   */
  found?: { x: number; z: number; cls: number };
  /** A wreck dealt on a real place (sim/rumours.ts): nearly whole, or one to strip; and where she lies (by a track, in the trees, in the open), for the radio's words. */
  wreck?: 'project' | 'donor';
  wreckAt?: 'track' | 'trees' | 'open';
  /** When someone first came within `rewards.reachedWithin` of her while she was dead (the world's time, s): the time to get her going is told when she first runs (run 2, P8). */
  reached?: number;
  // ---- what she is doing ----
  engine: EngineState;
  systems: SystemsState;
  /** Things on her that open (and the tarpaulin over her, still on): the battery locker's lid, the fuel filler's cap, the radiator's, the oil filler's. */
  parts: { locker: boolean; fuelCap: boolean; radCap: boolean; oilCap: boolean; tarp: boolean; drain?: boolean };
  /** Front left, front right, rear left, rear right. */
  wheels: WheelState[];
  /** Road speed along her own forward (m/s). */
  speed: number;
  winch: WinchState;
}

/** Where a player's body is, as others see it (for the figure, view/avatarView.ts; nothing in the model reads it). */
/** A player's handheld radio as others need it. */
export interface RadioPose {
  hand: 'left' | 'right' | null;
  tx: boolean;
}

export interface PlayerPose {
  /** The feet. */
  position: Vec3;
  /** Head position and orientation (x, y, z, qx, qy, qz, qw). */
  head: [number, number, number, number, number, number, number];
  /** The VR hands (null on desktop, or untracked), and how they are turned. */
  left: Vec3 | null;
  right: Vec3 | null;
  leftQ?: Quat | null;
  rightQ?: Quat | null;
  /**
   * In a seat: the same head and hands in her design frame (`truck`), so each machine draws the
   * figure on the truck as it draws her, fixed in the seat, not trailing behind a moving cab
   * (owner, 19 Nov 2026: "they kind of get stretched backwards a little bit").
   */
  seat?: { truck: string; head: [number, number, number, number, number, number, number]; left: Vec3 | null; right: Vec3 | null; leftQ: Quat | null; rightQ: Quat | null };
  /** The VR hands' gestures [left, right] (player/handGesture.ts codes). */
  poses?: [number, number];
  /** Their handheld radio (voice chat on): which hand holds it, and whether they are talking on it. */
  radio?: RadioPose;
  /** Their drone, if it is out (drone/drone.ts): where it is (x, y, z), its heading and its camera's tilt. */
  drone?: [number, number, number, number, number] | null;
  /** Their jet suit, worn (docs/JET_SUIT_PLAN.md): its turbines' spools [left arm, right arm, back], 0..1; null shut down or not worn. */
  jet?: [number, number, number] | null;
  /** Set on the twin (a copy of you moved in front of you): its hands aren't on the truck's wheel. */
  offset?: boolean;
}

export interface PlayerState {
  id: EntityId;
  name: string;
  /** Their network id, for voice calls between players (net/voice.ts): the host gives it. */
  peerId?: string;
  pose: PlayerPose | null;
  /** Their look (outfit, skin, beard: view/avatarOutfits.ts). */
  look?: number;
}

/** A hand tool's sound as it works (made by the player's own hands, app/toolkit.ts and app/bolting.ts, never by the model). */
export type ToolSound = 'clink' | 'squeal' | 'tink' | 'squirt' | 'wheeze' | 'pump' | 'probe' | 'take' | 'scrub' | 'spray' | 'prime' | 'spit';

/**
 * A knock she has taken (sim/damage.ts), in her design frame: where on her outline (`at`), the
 * way into her there (`into`, unit), how far across (m), how deep (m), and a number for the
 * crumpling her view draws in it (the same for every player).
 */
export interface Knock {
  at: Vec3;
  into: Vec3;
  r: number;
  depth: number;
  seed: number;
}

/** Something that happened, for sounds and haptics. `seq` counts up; old ones are dropped. */
export interface WorldEvent {
  seq: number;
  kind: 'start' | 'stall' | 'stop' | 'gear' | 'lever' | 'hookOn' | 'hookOff' | 'winchSlip' | 'click' | 'clunk' | 'knock' | 'overheat' | 'tick' | 'crack' | 'dig' | 'ratchet' | 'crunch' | ToolSound;
  mag: number;
  /** The truck it happened to, where it is one truck's (a `crunch`): heard from her. */
  truck?: EntityId;
}

/**
 * Tools and supplies (sim/items.ts). Three hand tools live in the player's backpack; the rest
 * stand on the workbench. One is `held` in a player's hand, `fitted` to the truck (the booster
 * pack's leads on her batteries; the charged pair in her locker), or at `home`. Let go of,
 * a thing goes home: nothing is ever lost.
 */
export type ItemKind = 'multimeter' | 'spanner' | 'oilcan' | 'pump' | 'screwdriver' | 'gauge' | 'tester' | 'tyreGauge' | 'booster' | 'batteries' | 'jerry' | 'water' | 'engineOil' | 'spray' | 'jack' | 'brush' | 'primer' | 'paint' | 'grinder' | 'welder' | 'hammer' | 'patchKit' | 'kitStarter' | 'kitCarb' | 'kitDistributor' | 'kitRadiator' | 'kitEngine' | 'link' | 'lance' | 'drainPan' | 'oilFilter' | 'charger' | 'lamp' | 'jetsuit';

export interface ItemState {
  id: string;
  kind: ItemKind;
  /** `packed`: in a player's pack (`holder`), not in a hand: sim/items.ts `packItem`, the inventory. */
  /** `worn`: the jet suit on a player (`holder`): docs/JET_SUIT_PLAN.md. */
  place: 'home' | 'held' | 'fitted' | 'stowed' | 'packed' | 'ground' | 'worn';
  holder: EntityId | null;
  /** Which hand: 0 left, 1 right. */
  hand: number;
  /** What is left in a can (litres). */
  amount: number;
  /** Fitted: which truck it is on. */
  on: EntityId | null;
  /** One a truck carries (CONFIG.kit.loadout): her id. Put down, it goes back on her (`stowed`), not to the bench. Absent: the shed's. */
  stow?: EntityId;
  /** Off the barn's shelves (sim/shop.ts) and not yet a truck's: let go anywhere but on a truck, it goes back on them. */
  shelf?: boolean;
  /** Stowed: its place on her (view/itemsView.ts `lockerSlots`: in one of her lockers, else on her floor). Absent: the next free one, in order. */
  slot?: number;
  /** The compression gauge or the spark tester, fitted: the cylinder (the gauge screwed into, the tester clipped on its plug's lead; 0 her first), and the gauge's highest reading since (bar: its needle holds there). */
  cyl?: number;
  peak?: number;
  /** The jack, fitted: the wheel whose axle end it is under (its lift is the truck's: `TruckState.jacks`). */
  wheel?: number;
  /**
   * Put down on the ground (`place` 'ground': owner, 21 Nov 2026: "you should be able to put things
   * down anywhere ... if you forget it on the ground, that's your bad luck"): where (world, its foot
   * on the ground) and which way it lies (rad about y).
   */
  at?: [number, number, number];
  /** GE2: a power tool's lead plugged into a generator's socket (the generator's part id), or none. */
  plug?: string | null;
  /** A paint can's colour (change set 271; `CONFIG.restore.colours` by number), chosen at the colour card in the barn. Absent: 0, her own colour. */
  colour?: number;
  yaw?: number;
}

/** How a wreck has decayed (sim/decay.ts): dealt from `seed`; `age` 0 a good runner .. 1 thirty years in a hedge. */
export interface Decay {
  seed: number;
  age: number;
  /** Which of `CONFIG.decay.liveries` she was painted. */
  livery: number;
  /** What has gone from her: each door (driver's, passenger's), each bonnet side panel (her left, her right), and the other panels and fittings by name (`CONFIG.decay.parts`). */
  missing: { doors: [boolean, boolean]; panels: [boolean, boolean]; parts: string[] };
  /** Her luck with each trouble, 0..1 (compared with her age: sim/decay.ts `applyDecay`). */
  trouble: { coolant: number; oil: number };
  /** Each tyre's pressure as found (front left, front right, rear left, rear right), and which rear brakes have rusted on. */
  tyres: [number, number, number, number];
  brakes: [boolean, boolean];
}

/**
 * A piece of the recovery kit (sim/kit.ts): a plank, the shovel. `stowed`: on the truck `on`,
 * where her kit lives. `held`: in `holder`'s `hand`. `rigged`: in use (the strap round an
 * anchor, the rope between two trucks). `laid`: on the ground at `at` (its
 * middle; x, z), lying along `yaw` (rad about the upright; 0: along north-south).
 */
export type KitKind = 'plank' | 'shovel' | 'strap' | 'rope' | 'lash' | 'puller' | 'bag' | 'ramp';
export interface KitPiece {
  id: string;
  kind: KitKind;
  place: 'stowed' | 'held' | 'laid' | 'rigged';
  /** The truck it belongs on (and is on, while stowed). */
  on: EntityId;
  holder: EntityId | null;
  hand: number;
  at: [number, number];
  yaw: number;
  /** A plank's (or a drive-up ramp's) strength left, 1 new .. 0 broken (a ramp: bent); how far it has been pressed into the ground (m); the most a wheel has put on it this tick (N). */
  health: number;
  sink: number;
  load: number;
  /** The shovel: a spadeful on the blade; the world's time of its last stroke. (A plank: `full` is set for a tick when the wheel that loaded it was over a gap under it.) */
  full: boolean;
  last: number;
  /** The strap, rigged: the tree or post it is round (an anchor's id). A wheel strap (`lash`), rigged: the wheel it holds down (`truck-2/lash3`: sim/lash.ts). */
  anchor: string | null;
  /** The rope: the tow hooks its two ends are on (`truck-2/rear`). One on and the other in a hand: held. Both on: rigged. */
  ends: [string | null, string | null];
  /**
   * The hand winch (sim/handWinch.ts): `anchor` the tree or post its body is slung round (held
   * with an anchor: slung, its hook in the hand); `ends[0]` the tow point its hook is on (then
   * rigged); `cable` how much wire is out between its body and the hook (m); `load` its pull (N).
   */
  cable?: number;
  /**
   * The lifting bag (sim/liftBag.ts): `down` lying where it is put (`at`, `yaw`) with its hose in
   * the hand (held); `ends[0]` the tailpipe its hose is on (`truck-2/exhaust`, then rigged);
   * `gas` what is in it (m3 of air at the air's pressure); `lift` its height now (m); `load` its push (N).
   */
  down?: boolean;
  gas?: number;
  lift?: number;
}

/**
 * A part off a truck (sim/parts.ts, renovation step R2): a door, a lamp, a bed side... It
 * fits the place `place` on any vehicle drawn as the kind `kind` is there. `from`: the truck
 * it came off (it wears her paint), or `rack` for a new one from the parts yard (step R4).
 * `held` in `holder`'s `hand`; `lying` on the ground with its grip at `at` (x, z), turned `yaw`
 * (rad about the upright); or `carried` on the truck `on`'s load floor, `at` and `yaw` then in
 * her design frame (it rides with her, and its weight is hers).
 */
/** How old a part looks: `age` 0 new .. 1 thirty years in a hedge, and which of `CONFIG.decay.liveries` it was painted. */
export interface PartLook {
  age: number;
  livery: number;
  /** The truck it was first knocked about on (its dents are hers, where it sat on her); none: new, smooth. */
  dents?: EntityId;
  /** The colour she was bought in (sim/shop.ts, `<kind>:<n>`), which a part off her keeps; none: as drawn (or her livery's tint, a wreck's). */
  paint?: string;
  /**
   * Its condition (run 3, restoration; sim/restore.ts `conditionOf`), where it differs from what
   * its `age` alone would make it: how rusty (0..1), how far rusted through (0..1). A part
   * restored is `rust` 0, its paint fresh (`age` 0), whatever holes it still has kept here.
   */
  rust?: number;
  holes?: number;
  /** How deep its dents still are (run 3, S2), against as it was found (1); 0 beaten out. */
  dent?: number;
}

/**
 * The work done on a part's surface (run 3; sim/restore.ts), by cell (`"i,j,k"`: its place in her
 * design frame, `CONFIG.restore.cell` m cells): [state, since, progress, flat]. State 0 rusty (as
 * she is), 1 bare metal (`since`: when it was bared), 2 primed, 3 painted, 4 a welded patch, 6 a
 * filled patch (a hole's cell; 5 is an open hole, never kept: it is where a part is rusted
 * through, `holeCells`); `progress` 0..1 toward the next state under the tool working it; `flat`
 * 1 where a dent has been beaten out there (or how far, toward 1); `colour` (painted cells, change
 * set NEXT) the paint's colour, `CONFIG.restore.colours` by number (0 or none: her own).
 */
export type WorkMap = Record<string, [number, number, number, number?, number?]>;

/**
 * A FIELD GENERATOR's running state (sim/generator.ts; docs/GENERATOR_PLAN.md GE1). The machine
 * itself is a loose part of kind `generator` (where it is, who carries it); this is its engine and
 * what it runs on.
 */
export interface GenState {
  /** Diesel in its tank, and oil in its sump (litres). */
  fuel: number;
  oil: number;
  /** How much of its fuel line, tank to injector, holds fuel and not air (0..1). */
  line: number;
  /** The crankshaft (rpm, never negative), and whether it fired this tick. */
  rpm: number;
  running: boolean;
  /** The governor's fuel rack, 0..1: how hard it is working (sound, smoke). */
  rack: number;
  /** The decompression lever set (the valve held open until the cord's pull drops it), and the stop lever at stop. */
  decomp: boolean;
  stop: boolean;
  /** How far its pull cord is out (m), and how fast it is being pulled (m/s); `puller` holds its handle (none: it winds back). */
  cord: number;
  pull: number;
  puller: string | null;
  /** The low-oil switch: how long it has run low (s). */
  lowOil: number;
  /** Running hours (its hour meter). */
  hours: number;
  /** GE2: the power the tools plugged into it draw this tick (W; summed by the tools, used and cleared by its step). */
  draw?: number;
  /** GE2: its breaker's heat (1 trips it) and whether it has popped out (its sockets dead until it is pushed back in). */
  heat?: number;
  tripped?: boolean;
  /** The small generator (change set 283, CONFIG.generator.small): electric start, a sealed sump. `crank`: how long its starter is still switched in (s). */
  small?: boolean;
  crank?: number;
}

export interface LoosePart {
  id: string;
  kind: string;
  place: string;
  from: EntityId;
  /** `hook`: hung on a crane's hook (run 2, P7): `on` is the crane's truck, and where it is her `winch.load`. `stand`: clamped on a work stand in the workshop (`on` the stand's id: sim/stands.ts). */
  where: 'held' | 'lying' | 'carried' | 'hook' | 'stand';
  /** How old it looks (it keeps this wherever it goes, and onto whichever truck it is fitted). */
  look?: PartLook;
  /** A part from the catalogue (a starter motor...): which, and its condition. It goes into any slot its tags fit, on any kind. */
  fit?: FittedPart;
  /** Restoration work on its surface (run 3; sim/restore.ts), cells in its kind's design frame. */
  work?: WorkMap;
  /** Carried: the truck it is on. */
  on?: EntityId | null;
  holder: EntityId | null;
  hand: number;
  at: [number, number];
  yaw: number;
  /** Carried: how far above her load floor it lies (m): 0 on the floor, more when stacked on other parts (sim/cargo.ts, kept by `weighCargo`). */
  lift?: number;
  /** On a work stand: how far it is tipped over about the stand's spindle (rad; `yaw` is its turn round its upright). */
  roll?: number;
  /** A used part from Mr. Hughes (sim/shop.ts `usedOffer`): his note on it, what is wrong with it in his words. */
  note?: string;
}

export interface WorldState {
  time: number;
  /**
   * The makers' stock today (sim/shop.ts `dealStock`, CONFIG.shop.stock): which families of part are
   * out (`out`), the day's number, the seed Mr. Hughes's offers are dealt from, and how many of each
   * part (`kind|place`) he has sold today. None until the host's first tick.
   */
  stock?: { day: number; seed: number; out: string[]; sold: Record<string, number> };
  /** The hour of the day, 0..24, and how fast it passes (game hours a real second; 0: stopped). CONFIG.day. */
  clock: number;
  clockRate: number;
  tick: number;
  trucks: Record<EntityId, TruckState>;
  items: Record<string, ItemState>;
  /** The recovery kit's pieces (sim/kit.ts). */
  kit: Record<string, KitPiece>;
  /** Parts off the trucks (sim/parts.ts): held, or lying on the ground. A part on a truck has no entry: she carries it as drawn. */
  parts: Record<string, LoosePart>;
  /** Field generators' running state (sim/generator.ts), by the id of the loose part that is the machine. */
  gens?: Record<string, GenState>;
  players: Record<EntityId, PlayerState>;
  events: WorldEvent[];
  seq: number;
  /** What the estate has paid this game (sim/rewards.ts). */
  rewards?: Rewards;
  /** Places tagged with the laser pointer (sim/tags.ts), seen by everyone; each fades after a while. */
  tags?: Tag[];
  /** What restoration's consumables have cost and is not yet charged (run 3, S2: discs, rods), by what (pounds). */
  spend?: Record<string, number>;
  /** The scouts' reports (run 2, P6): by truck in trouble, the class of job the team judges her (1..4). */
  reports?: Record<EntityId, number>;
  /** The weather and the ground's wetness (run 3, W1: sim/weather.ts); none: the ground as designed, no rain (the tests). */
  weather?: WeatherState;
  /** (W3) Bridges that have been strained or have failed, by id (sim/bridges.ts); the rest stand as built. */
  bridges?: Record<string, BridgeState>;
  /** (W5) Field gates opened (true) by id (Region.fieldGates); shut as made. */
  gates?: Record<string, boolean>;
  /** The players' plan boards (sim/planBoard.ts; docs/PLAN_BOARD_PLAN.md), by id (`plan~<player>`). */
  plans?: Record<string, PlanBoard>;
  /** Each player's last drone photo straight down (sim/planBoard.ts `shotPlan`): where and how wide. */
  planShots?: Record<EntityId, { centre: [number, number]; span: number }>;
  /** The drone's photos, the newest last (sim/photos.ts): where each was taken from, never a picture file. */
  photos?: Photo[];
  /** Counts the photos ever taken, for their ids. */
  photoSeq?: number;
  /** The radio's tips about wrecks, by id (sim/rumours.ts; read by the paper map and the map table). */
  rumours?: Record<string, Rumour>;
}

/**
 * A plan board (sim/planBoard.ts): a sheet rolled out at a site, a photo of it from above, the
 * lines drawn on it. Its lines are in the WORLD's metres (x, z), so a new photo or a wider view
 * keeps them where they were on the ground.
 */
export interface PlanBoard {
  id: string;
  owner: EntityId;
  /** Rolled up (not drawn; its lines kept for when it is rolled out again). */
  rolled: boolean;
  /** The truck it lies on (`at`, `q` in her design frame), or null: on the ground (`at`, `q` in the world). */
  on: EntityId | null;
  at: Vec3;
  q: Quat;
  /** The middle of the photo (world x, z, m) and how many metres of ground it covers. */
  centre: [number, number];
  span: number;
  /** Counts the changes of photo: each player's drawing takes its own again when this changes. */
  photo: number;
  /** It has a drone's photo (false: plain paper, the grid and the marks only). */
  shot: boolean;
  lines: PlanLine[];
  /** The barn's map table (CONFIG.mapTable, docs/REAL_PLACES_PLAN.md R3): the whole map, nobody's, never rolled up. */
  table?: boolean;
}

/** A line on a plan board: who drew it, with which pen, and its points (world x, z in centimetres, in pairs). */
export interface PlanLine {
  /** `<player>#<n>`, the drawer's own count: so the drawer knows it before the host has it. */
  id: string;
  by: EntityId;
  pen: number;
  pts: number[];
}

/** A place a player tagged with the laser pointer (sim/tags.ts): where, who, and when (the world's time, s). */
export interface Tag {
  by: EntityId;
  at: Vec3;
  time: number;
}
