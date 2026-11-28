import { isPetrol } from '../sim/ignition';
import { conditionFits } from '../sim/faults';
import { BACKPACK, handsKg } from '../sim/items';
import { waterDepth } from '../sim/water';
import { YardRadio, type YardChoice } from './yardRadio';
import { RewardBanner } from '../view/rewardBanner';
import { isHome, jobName, outTrucks } from '../sim/rewards';
import { reportOpen } from '../sim/severity';
import { partEyes } from '../sim/hoist';
import { inWorkshop, placeAt, restorable, SHELL, surfaceCells } from '../sim/restore';
import { footPostStands, looseLabel, ownLook as truckLook, placeOf } from '../sim/parts';
import { grimeOf, heldFit, washerAt } from '../sim/rebuild';
import { LoadGuide } from './loadGuide';
import { playChime } from '../audio/chime';
import { mixer } from '../audio/mixer';
import { RainSound } from '../audio/rainSound';
import { Ambience } from '../audio/ambience';
import { BIOME } from '../world/biome';
import { RiggingGuide } from '../view/riggingGuide';
import { dryness } from '../sim/hinges';
import * as THREE from 'three';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';
import { AudioWorld } from '../audio/spatial';
import { TruckAudio } from '../audio/truckAudio';
import { CONFIG } from '../config';
import { Control } from '../controls/Control';
import { InteractionSystem, type HandFrame } from '../controls/InteractionSystem';
import type { Intent } from '../core/intents';
import { KEYS, keyName, keyNames, type KeyAction } from '../core/keybindings';
import { Keyboard } from '../core/keyboard';
import { FixedStepLoop } from '../core/loop';
import { clamp, type Quat, type Vec3, len2, len3 } from '../core/math';
import { DesktopController } from '../player/desktopController';
import { Gamepad, type PadButton } from '../player/gamepad';
import { HandGestures } from '../player/handGesture';
import { Locomotion, type Obstacle } from '../player/locomotion';
import { OwnHands } from '../player/ownHands';
import { RideComfort } from '../player/rideComfort';
import { PlayerRig } from '../player/rig';
import { WorldGrab } from '../player/worldGrab';
import { SeatCamera } from '../player/seatCamera';
import { TouchControls } from '../player/touchControls';
import { DesktopHand } from '../player/desktopHand';
import { XRControllers } from '../player/xrControllers';
import { XR_BUTTON, XRInput, type Handedness } from '../player/xrInput';
import { ClientSession } from '../net/clientSession';
import { HostSession } from '../net/hostSession';
import { netNote, netNotes, onNetNote } from '../net/netLog';
import { LocalClientTransport, LocalHostTransport, PeerClientTransport, PeerHostTransport, randomRoomCode, type ClientTransport } from '../net/transport';
import { LOST_ID, Simulation, TRUCK_ID } from '../sim/simulation';
import { BACK, barnStart, onBackWall, toWorld as barnToWorld } from '../world/barnPlan';
import { ShopBoard } from './shopBoard';
import { Shelves } from './shelves';
import { cannotSendBack, CONDITIONS, GRADES } from '../sim/shop';
import { anchorById, anchorPoint, anchorsNear, groundHeight, inField, inPit, obstaclesNear, SHED, softnessAt, surveyHeight } from '../sim/terrain';
import { inLine, wayOut } from '../sim/rigAim';
import { waterSurface } from '../sim/water';
import { fairleadDesign, newTruck, towPoints, towPointWorld } from '../sim/vehicle';
import { designToWorld, designToWorldInto, wheelMountsDesign, worldToDesign } from '../sim/vehicle';
import { workLightBeam, workTakesHeadlamps } from '../view/truck/workLights';
import { DEFAULT_SPEC, SPECS, specOf, type VehicleSpec } from '../sim/specs';
import { mechanicHint } from '../sim/hints';
import { seatLanding, seatRing, type Seat } from '../sim/seats';
import { exhaustSize, exhaustSmoke } from '../sim/systems';
import type { Condition, ItemKind, ItemState, KitKind, PlayerPose, TruckState, WorldState } from '../sim/world';
import { APP_BUILD } from '../build';
import { AvatarsView, playerColor } from '../view/avatarView';
import { randomLook } from '../view/avatarOutfits';
import { ExhaustSmoke } from '../view/exhaustSmoke';
import { CabMirror } from '../view/mirror';
import { ItemsView, itemModel } from '../view/itemsView';
import { MudSpray } from '../view/mudSpray';
import { MudClods } from '../view/mudClods';
import { WashJet } from '../view/washJet';
import { WorkEffects } from '../view/workEffects';
import { ColourCard } from '../view/colourCard';
import { ToolAudio } from '../audio/toolAudio';
import { JetSuitAudio, type JetVoice } from '../audio/jetSuitAudio';
import { MUD_LOOK } from '../view/pixelPaint';
import { NoticeBoard } from '../view/noticeBoard';
import { workOf } from '../view/truck/liveParts';
import { gearName, ReadoutBoard, readoutLines } from '../view/readout';
import { RutMap } from '../view/ruts';
import { SceneryView } from '../view/sceneryView';
import { LIGHT, SkyView, daylightAt } from '../view/skyView';
import { TagView } from '../view/tagView';
import { SOFT } from '../sim/softBody';
import { HandLaser } from '../view/handLaser';
import { WristCard } from '../view/wristCard';
import { TerrainView } from '../view/terrainView';
import { mapSheet, markOnMap, markRumours } from '../view/paperMap';
import { GpsUnit } from '../view/gpsUnit';
import { nextTip, radioRefusal, unseen, wrecks } from '../sim/rumours';
import { guideRow, guideSheet, guideTexture, GUIDES } from '../view/workshopGuide';
import { standsMesh } from '../view/standsView';
import { RainView } from '../view/rainView';
import { fordPosts } from '../view/fordView';
import { BridgeView } from '../view/bridgeView';
import { FieldGateView } from '../view/fieldGateView';
import { WaterView } from '../view/waterView';
import { WaterSpray } from '../view/waterSpray';
import { addInkNormals, CEL, inkMaterial, useCelStyle } from '../view/celStyle';
import { PLACE } from '../world/seed';
import { useBridges } from '../sim/bridges';
import { accessLine } from '../sim/access';
import { forecastCard, groundSoftness, isDifficulty, useWeather, weatherNow, type WeatherKind } from '../sim/weather';
import { FaunaView } from '../view/faunaView';
import { VoiceChat, type VoiceSpeaker } from '../net/voice';
import { RadioHandset, radioGeometry } from '../player/radioHandset';
import { HandsetAudio } from '../audio/handsetAudio';
import { flatMaterial } from '../view/geometry';
import type Peer from 'peerjs';
import { TruckView } from '../view/truckView';
import { MADE, REGION } from '../world/region';
import { Toolkit, type ToolHand } from './toolkit';
import { KitHands } from './kitHands';
import { PartHands } from './partHands';
import { Bolting } from './bolting';
import { BoltsView } from '../view/boltsView';
import { blockAt, carriesKit, KIT_NAMES, kitNear, packUpCount } from '../sim/kit';
import { isSmallGen, lampLit, placeGen, pushPace } from '../sim/generator';
import { storesNear } from '../sim/stores';
import { GeneratorView, genFrame } from '../view/generatorView';
import { GEN_WORKS, SMALL_WORKS } from '../view/generatorModel';
import { GeneratorHands } from './generatorHands';
import { JetSuitHands } from './jetSuitHands';
import { JetSuitView } from '../view/jetSuitView';
import { PACK_FILLER } from '../view/jetSuitModel';
import { CraneHands } from './craneHands';
import { isWorkCrane } from '../sim/workCrane';
import { KELSO_BOX } from '../view/truck/kelso';
import { KitView } from '../view/kitView';
import { familiesOf, partShape, PartsView } from '../view/partsView';
import { GroundClutter } from '../view/groundClutter';
import { contactShade } from '../view/contactShade';
import { SunShadows } from '../view/sunShadows';
import { GrassField } from '../view/grassField';
import { PostChain } from '../view/postChain';
import { updateAir, useAir } from '../view/airHaze';
import { Drone, droneObject } from '../drone/drone';
import { CloudsView } from '../view/cloudsView';
import { headRelative } from '../drone/flight';
import { PhotoWall } from '../view/photoWall';
import { setupXR, xrSessionInfo, xrBaseFoveation, setXrFoveation, xrHz } from './xrSession';
import { FoveationGovernor } from './xrGovernor';
import { updateShown } from '../view/shownMatrices';
import { GpuTimer } from '../view/gpuTimer';
import { TIER } from '../tier';
import { picture } from '../view/picture';
import { sight, updateSight } from './sight';
import { DrivingHud, type HudMode } from './drivingHud';
import { KeyMapPanel } from './keyMapPanel';
import { PlanDesk, PlanPen } from './planHands';
import { PlanBoardView } from '../view/planBoardView';
import { planId } from '../sim/planBoard';

/** The bendable bodywork, as this browser last left it (the menu's Debug: `deadiron.soft`). */
try {
  if (localStorage.getItem('deadiron.soft') === 'off') SOFT.on = false;
} catch {
  /* not kept */
}
import { promptHtml, topHtml, type InputMode } from './promptBar';

export interface StartOptions {
  name: string;
  /** On your own, hosting a room for friends, or joining theirs by its code. */
  mode?: 'solo' | 'host' | 'join';
  code?: string;
  /** For testing: every truck starts with nothing wrong with her. */
  working?: boolean;
  /** The time of day: passing (the default), or held at midday or in the night (the first page's choice; CONFIG.day). */
  time?: 'cycle' | 'day' | 'night';
  /** Which kind of vehicle your own truck is (sim/specs.ts): the first page's choice; `?truck=surveyor` does the same. None (on a made estate): you start on foot in the barn with none, and buy them at its shop. */
  truck?: string;
  /** For testing: plenty of money to spend (CONFIG.shop.rich); `?money=rich` or `?money=<n>` does the same. */
  rich?: boolean;
  /** Voice chat with the other players (it asks for the microphone). */
  voice?: boolean;
}

/** `?mirror=off`: the working door mirrors are plain glass (view/mirror.ts). */
// (`?merge=off`: trucks near are drawn in their own parts always, to compare: view/truckMerge.ts.)
if (typeof location !== 'undefined' && new URLSearchParams(location.search).get('merge') === 'off') (CONFIG.merge as { off: boolean }).off = true;
const MIRRORS_OFF = typeof location !== 'undefined' && new URLSearchParams(location.search).get('mirror') === 'off';
/** An empty list kept for the mirrors of trucks you are not in (they draw nothing). */
const NOTHING = (): (THREE.Object3D | THREE.Material)[] => [];
/** A kept vector for where your eye is, for calls that only read it. */
const _eyeAt = new THREE.Vector3();

/** Everything the app keeps for one truck: how she is drawn and worked, her smoke, her sound, and her last two poses to draw between. */
/** A kept vector for `footFrom`. */
const FOOT_EYE = new THREE.Vector3();

interface TruckRig {
  /** The most of her parts seen drawn at once while she was the whole truck (net/netLog.ts: one drawn with almost none is said in words). */
  meshMost?: number;
  /** Her steering last frame (for the kingpins' squeal: how fast it is being turned). */
  lastSteer?: number;
  id: string;
  view: TruckView;
  /** Drawn as her one baked far shape now. */
  far: boolean;
  /** Her cab's controls from the seat, and what is worked from outside on foot. */
  interaction: InteractionSystem;
  outside: InteractionSystem;
  smoke: ExhaustSmoke;
  steam: ExhaustSmoke;
  stackWas: THREE.Vector3;
  steamWas: THREE.Vector3;
  audio: TruckAudio | null;
  /** How much she is going through water this frame (App.markGround), for her sound; and which of her wheels were in it last frame. */
  water: { swash: number; plunge: number };
  inWater: boolean[];
  before: { pos: Vec3; quat: Quat; lengths: number[] };
  drawPos: THREE.Vector3;
  drawQuat: THREE.Quaternion;
  drawLengths: number[];
  /** Her working door mirrors (view/mirror.ts, CONFIG.mirrors): none for most kinds yet. */
  mirrors: CabMirror[];
}

/**
 * The view of each kind of vehicle (sim/specs.ts): how she is drawn and where her controls
 * are. A new kind is drawn in modules of its own and listed here. (An unknown kind is drawn
 * as the Ranger rather than not at all.)
 */
const VIEWS: Record<string, () => TruckView> = { ranger: () => new TruckView('ranger'), surveyor: () => new TruckView('surveyor'), carrier: () => new TruckView('carrier'), drover: () => new TruckView('drover'), wayfarer: () => new TruckView('wayfarer'), scout: () => new TruckView('scout'), thane: () => new TruckView('thane'), sixty: () => new TruckView('sixty'), kelso: () => new TruckView('kelso'), colossus: () => new TruckView('colossus') };
const viewFor = (spec: string): TruckView => (VIEWS[spec] ?? VIEWS.ranger)();

/** A truck's place and attitude, and which kind she is (so a point of her design can be put in the world: sim/vehicle.ts `designToWorld`). */
type Posed = { pos: Vec3; quat: Quat; spec: string };
/** Where your map would be rolled out (app `planPlace`): on a truck (her id) or the ground, at a world place and turn. */
type PlanPlace = { on: string | null; at: THREE.Vector3; q: THREE.Quaternion };
const HANDS = ['left', 'right'] as const;
/** The keys the drone's flying takes while you look through it on desktop (drone/). */
/** The inventory panel's keys while it is open (app/inventory.ts): they don't also walk. */
const PANEL_CODES = ['KeyW', 'KeyS', 'KeyA', 'KeyD', 'ArrowUp', 'ArrowDown', 'ArrowLeft', 'ArrowRight', 'Enter'];
const DRONE_CODES = ['KeyW', 'KeyA', 'KeyS', 'KeyD', 'Space', 'KeyC', 'ControlLeft', 'ShiftLeft', 'ShiftRight', 'KeyR', 'KeyN'];
const UP = new THREE.Vector3(0, 1, 0);

/** A hand this frame, as the game reads it (VR). */
interface HandSample {
  tracked: boolean;
  pos: THREE.Vector3;
  ray: THREE.Ray | null;
  gripDown: boolean;
  gripPressed: boolean;
  triggerDown: boolean;
  triggerPressed: boolean;
  trigger: number;
  primaryPressed: boolean;
  primaryDown: boolean;
  secondaryPressed: boolean;
}

/**
 * The app shell: the renderer and scene, the player (VR or desktop), and the frame loop
 * that turns hands and keys into intents, steps the simulation on its fixed tick, and draws
 * the result. Simulation state is only ever changed by `Simulation.step`.
 *
 * A frame, in order:
 *   1. read the controllers, keys and mouse;
 *   2. run the simulation ticks that are due, with the intents gathered last frame;
 *   3. draw the truck where she is now (blended between the last two ticks);
 *   4. put the player where they are: on foot, or in the driver's seat riding with her;
 *   5. work out what the hands are on (cab controls, the winch hook) and gather the
 *      intents for the next tick;
 *   6. ruts, mud, sound, the screen's text; render.
 */
// The cel-shaded trial has to be chosen before anything is drawn (it changes the light's shader).
// The cel-shaded look is the game's (owner, 11 Nov 2026); `?style=plain` (or the first page's box) gives the old one.
if (new URLSearchParams(location.search).get('style') === 'cel' || (PLACE.cel && new URLSearchParams(location.search).get('style') !== 'plain')) useCelStyle();

export class App {
  readonly renderer: THREE.WebGLRenderer;
  readonly scene = new THREE.Scene();
  readonly camera = new THREE.PerspectiveCamera(70, 1, 0.05, 2600);
  /** The world. Hosting or on your own it is stepped here; joined to someone's room it only holds their latest snapshot. */
  readonly sim: Simulation;
  host: HostSession | null = null;
  client: ClientSession | null = null;
  private sincePose = 0;
  playerId = 'player-1';
  private readonly rig = new PlayerRig(this.camera);
  private readonly keyboard = new Keyboard();
  private readonly pad = new Gamepad();
  /** The view is yours to aim: the mouse is captured, or a controller is in use. */
  private get aiming(): boolean {
    return this.desktop.pointerLocked || this.pad.active;
  }
  /** The touchscreen's controls (player/touchControls.ts): made once the picture exists. */
  private touch: TouchControls | null = null;
  /** VR: the driver's right stick was steering last frame. */
  private vrStickSteer = false;
  /** Desktop: your elastic hand, out to whatever control the mouse holds (player/desktopHand.ts). */
  private readonly deskHand = new DesktopHand();
  private readonly deskHandAt = new THREE.Vector3();
  /** A tap on the picture: you are turned to face it this frame and the click is made the next (`hold`: kept down while the finger is). */
  private touchClick: 'tap' | 'hold' | 'release' | null = null;
  private readonly xrInput = new XRInput();
  private readonly controllers: XRControllers;
  private readonly desktop: DesktopController;
  private readonly loco: Locomotion;
  private readonly loop = new FixedStepLoop(CONFIG.tick.rate, CONFIG.tick.maxTicksPerFrame);
  private readonly rideComfort = new RideComfort();
  private readonly worldGrab = new WorldGrab();
  private readonly seatGrab = new WorldGrab();
  /** The controller's views from the driving seat: inside, orbit, flyby (player/seatCamera.ts). */
  private readonly seatCam = new SeatCamera();
  private readonly seatCamStick = { x: 0, y: 0 };
  private seatCamFov: number | null = null;
  private readonly hands = new OwnHands();
  private readonly gestures = new HandGestures();
  /** Your look (outfit, skin, beard): kept between visits; ?look=<number> picks another. */
  private readonly outfit = ownLook();
  /**
   * The twin (?twin=1): your own figure, as another player would see you, standing in front of
   * you and copying you. The slice is one player, so this is how the figure is checked.
   */
  private readonly twin = new AvatarsView();
  private twinOn = new URLSearchParams(location.search).get('twin') === '1';
  private readonly twinPivot = new THREE.Vector3(0, -1e6, 0);

  private readonly ruts = new RutMap();
  /** Grass round you (PC tier). */
  private readonly grass = new GrassField(this.ruts);
  private readonly terrain = new TerrainView(this.ruts);
  /** Light and colour (PC tier): tone mapping, ambient occlusion, glow. */
  private readonly post: PostChain;
  /** The sun's shadows (PC tier). */
  private readonly shadows: SunShadows;
  /** Things standing on the ground near you (plan stage G4): in the ground's own group, so they take no ink lines. */
  private readonly clutter = new GroundClutter();
  private readonly sky: SkyView;
  private readonly scenery = new SceneryView();
  /** One rig per truck in the world, and the one your hands and eyes are on: the truck you drive, else the nearest. */
  private readonly rigs = new Map<string, TruckRig>();
  private focusId = TRUCK_ID;
  private get focus(): TruckRig {
    return this.rigs.get(this.focusId) ?? [...this.rigs.values()][0];
  }
  private get truck(): TruckView {
    return this.focus.view;
  }
  private get interaction(): InteractionSystem {
    return this.focus.interaction;
  }
  private get outside(): InteractionSystem {
    return this.focus.outside;
  }
  private get smoke(): ExhaustSmoke {
    return this.focus.smoke;
  }
  private get steam(): ExhaustSmoke {
    return this.focus.steam;
  }
  private get stackWas(): THREE.Vector3 {
    return this.focus.stackWas;
  }
  private get steamWas(): THREE.Vector3 {
    return this.focus.steamWas;
  }
  private get truckAudio(): TruckAudio | null {
    return this.focus.audio;
  }
  private get drawPos(): THREE.Vector3 {
    return this.focus.drawPos;
  }
  private get drawQuat(): THREE.Quaternion {
    return this.focus.drawQuat;
  }
  private get drawLengths(): number[] {
    return this.focus.drawLengths;
  }
  /** The other players' figures. */
  private readonly avatars = new AvatarsView();
  /** Mud off the wheels: the light tier's dots, or the PC's clods and splats (CONFIG.spray.look). */
  private readonly spray: MudSpray | MudClods = CONFIG.spray.look === 'clods' ? new MudClods() : new MudSpray();
  private get sprayObject(): THREE.Object3D {
    return this.spray instanceof MudClods ? this.spray.object : this.spray.points;
  }
  /** Water thrown up by wheels in a burn (CONFIG.splash). */
  private readonly splash = new WaterSpray();
  /** The pressure washer's jet: a sheet of water and its splash (view/washJet.ts). */
  private readonly washJet = new WashJet();
  /** What the restoration tools throw off, and their sounds (change set 271). */
  private readonly workFx = new WorkEffects();
  private toolAudio: ToolAudio | null = null;
  /** The jet suits' turbines heard (audio/jetSuitAudio.ts), and the list handed to it each frame. */
  private jetAudio: JetSuitAudio | null = null;
  private readonly jetHeard: JetVoice[] = [];
  private readonly jetMine: JetVoice = { id: '', pos: new THREE.Vector3(), spool: [0, 0, 0], lit: false };
  /** The colour card on the barn's back wall (change set 271): a paint can touched to it is tinted. */
  private colourCard: ColourCard | null = null;
  /** The board of words: the mechanic's opinion when asked for, and the end of the drive. */
  private readonly notice = new NoticeBoard();
  private hintOn = false;
  /** She has been running this game; the drive is over (stopped at the far gate). */
  private hasRun = false;
  private ended = false;
  /** How many of the trucks out on the place are home (the recovery jobs). */
  private homeCount = 0;
  private readonly items = new ItemsView();
  private readonly toolkit: Toolkit;
  /** The recovery kit: its drawing, and your hands on it (sim/kit.ts). */
  private readonly kitView = new KitView();
  /** The field generators: their worked parts, smoke and sound (view/generatorView.ts), and your hands on their controls (app/generatorHands.ts). */
  private readonly genView = new GeneratorView();
  /** The jet suit (docs/JET_SUIT_PLAN.md): your own in your hands and flying you, and every worn one drawn. */
  private readonly jetHands: JetSuitHands;
  /** `?jetsuit=<litres>`: one to lay beside the first truck on the first frame. */
  private jetTry: number | null = null;
  private jetView!: JetSuitView;
  private readonly gens: GeneratorHands;
  /** Your hands on a workshop crane's handle (app/craneHands.ts; change set 222). */
  private readonly cranes: CraneHands;
  /** The rigging guide: the next step with the strap and its snatch block, shown in the world (view/riggingGuide.ts); and in words on desktop. */
  private readonly guide = new RiggingGuide();
  private riggingStep: string | null = null;
  /** Calling the yard: the card (app/yardRadio.ts); while it is open (or shut this frame) on desktop, the keys and the click are its. */
  private readonly yard = new YardRadio();
  /** The barn's shop board (app/shopBoard.ts): only on a made estate, which has the barn. */
  private readonly tags = new TagView();
  /** The hands' lasers in VR (view/handLaser.ts): on unless turned off on the menu (`deadiron.laser`). */
  private readonly laser = new HandLaser();
  private laserOn = (() => {
    try {
      return localStorage.getItem('deadiron.laser') !== 'off';
    } catch {
      return true;
    }
  })();
  /** Each hand's laser: the distance to a truck or loose thing found along it last time looked (m; Infinity: none), and the frames since. */
  private readonly laserFar = { left: { d: Infinity, age: 99 }, right: { d: Infinity, age: 99 } };
  private readonly shop: ShopBoard | null = REGION.barn ? new ShopBoard(REGION.barn, groundHeight(REGION.barn.x, REGION.barn.z)) : null;
  /** The barn's shelves of kit and supplies, and loading a truck from them (app/shelves.ts). */
  private readonly shelves: Shelves | null = REGION.barn ? new Shelves(REGION.barn) : null;
  private yardCaptured = false;
  /** The pay banner (sim/rewards.ts, view/rewardBanner.ts) and how many payments have been shown. */
  private readonly banner = new RewardBanner();
  private rewardSeen = -1;
  /** THE RADIO (sim/rumours.ts): how many rumours had been heard last frame (-1: not looked yet), what it said last and for how long more it shows, and what the map sheets were last drawn with. */
  private rumoursSeen = -1;
  private radioText = '';
  private radioFor = 0;
  private radioShown = '';
  private rumoursDrawn = '';
  private readonly kit: KitHands;
  /** Parts off the trucks: their drawing, and your hands on them (sim/parts.ts, renovation step R2). */
  private readonly partsView = new PartsView((id) => (this.sim.state.trucks[id] ? truckLook(this.sim.state.trucks[id]) : null));
  private readonly parts: PartHands;
  /** Bolts and screws on the parts that come off (app/bolting.ts, renovation step R3). */
  private readonly boltsView = new BoltsView();
  private readonly bolting: Bolting;
  private frameDt = 0;
  /**
   * Your drone (drone/, Workboat World's): out flying, and whether you are looking through it.
   * `droneDesk`: in your hand on desktop, ready to throw. `droneHeld`: its model in the hand
   * or hanging with the backpack's tools.
   */
  /** The headlamps' beam, or your head torch (see `updateLamp`): the one extra light in the scene. */
  private readonly lamp = new THREE.SpotLight(CONFIG.day.lamps.colour, 0, CONFIG.day.lamps.range, 0.5, CONFIG.day.lamps.penumbra, CONFIG.day.lamps.decay);
  /**
   * The work lights' own light (CONFIG.workLights.ownLight, a tier setting: the PC's): the flood
   * over the deck of the nearest truck with her work lights on, beside the one light above. On the
   * Quest there is none and the work lights take turns with the headlamps and the torch for that one.
   */
  private readonly deckLamp = new THREE.SpotLight(CONFIG.workLights.colour, 0, CONFIG.workLights.range, 0.5, CONFIG.workLights.penumbra, CONFIG.workLights.decay);
  private readonly clouds: CloudsView;
  private readonly drone = new Drone();
  /** The photo wall at home (view/photoWall.ts; null with no barn): the drone's photos, in the game only. */
  private photoWall: PhotoWall | null = null;
  private readonly droneHeld = droneObject();
  private droneDesk = false;
  private droneLook: { yaw: number; pitch: number } | null = null;
  private droneLookYaw = 0;
  private droneCine = false;
  private droneCineSaid = false;
  private droneShot = false;
  private droneFov: number | null = null;
  /** Running water and the animals: for the life of the place (drawn only). */
  private readonly water = new WaterView();
  /** Rain round the eyes (view/rainView.ts), and how far the haze lets you see now (m). */
  private readonly rain = new RainView();
  /** How hard it is raining now (0..1), for what the rain does to the trucks' mud. */
  private rainNow = 0;
  private readonly bridges = new BridgeView();
  /** (W5) The field gates across the old roads, and the one looked at on desktop (its id). */
  private readonly fieldGates = new FieldGateView();
  private gateAimed: string | null = null;
  private rainSound: RainSound | null = null;
  /** The world's own sound: wind, water, birds (audio/ambience.ts). */
  private ambience: Ambience | null = null;
  private seeTo: number = CONFIG.terrain.haze;
  private readonly fauna = new FaunaView();
  private readonly readout = new ReadoutBoard();
  /** The readout's first lines on your left wrist in VR on foot (view/wristCard.ts). */
  private readonly wristCard = new WristCard();
  /** VR, the jet suit worn: its state and what the hands do, over your left fist (app/jetSuitHands.ts `vrCard`). */
  private readonly suitCard = new WristCard(3, 1.6);
  private readonly jetTurnHead = new THREE.Vector3();
  private readonly suitCardAt = new THREE.Vector3();
  /** The GPS on the dash (view/gpsUnit.ts: it rides in the truck you are at), and the paper map held up to read on desktop. */
  private readonly cabMap = new GpsUnit().group;
  private readonly gps = this.cabMap.userData.unit as GpsUnit;
  private readonly heldMap = mapSheet(CONFIG.map.hold.size);
  /** VR: the map in your hand, or hanging in the backpack's ring after the drone (app/toolkit.ts `mapHand`). */
  private readonly handMap = mapSheet(CONFIG.map.hand);
  /** Desktop, in the seat: the map held up (M puts it up and away). */
  private seatMapUp = false;
  private readonly mapSheets: THREE.Group[] = [this.heldMap, this.handMap];
  /** The workshop sheets on the wall (view/workshopGuide.ts), and the one taken down to read on desktop. */
  private readonly guideRows: THREE.Group[] = [];
  private readonly heldGuide = guideSheet(0, CONFIG.guide.hold.size);
  /** Desktop: the sheet looked at (its number), and the one held up to read. */
  private guideAimed: number | null = null;
  /** Desktop: what R and Shift+R would do to a part on a work stand looked at (sim/stands.ts). */
  private standHint: string | null = null;
  private guideHeld: number | null = null;
  /** Desktop: the picture is taken from behind you (or the truck) rather than from your eyes. Remembered. */
  /** How far off the view from behind is, as a share of its usual distance (zoomed: the mouse wheel; a controller's D-pad on foot, the right stick held in with RT / LT in the seat). */
  private behindZoom = 1;
  /**
   * In the seat the view from behind is the seat's own (a controller's View cycles the cab, from
   * behind, round her, a fly-past): on foot's `thirdPerson` is not carried into the cab, so the
   * cab is always one press round (owner, 21 Nov 2026). Not remembered: each game starts in the cab.
   */
  private seatBehind = false;
  /** The view from behind now: the seat's own while seated, else on foot's. */
  private get behind(): boolean {
    return this.seated ? this.seatBehind : this.thirdPerson;
  }
  private thirdPerson = (() => {
    try {
      return localStorage.getItem('deadiron.view') === 'third';
    } catch {
      return false;
    }
  })();
  /**
   * Voice between the players (net/voice.ts, Workboat World's): on only in a shared game with
   * the first page's box ticked. `peer`: this player's network connection, which the calls go
   * through. The handheld radio (VR: on your left shoulder; desktop: hold B) and its click.
   */
  private peer: Peer | null = null;
  private readonly voiceOn: boolean;
  private voice: VoiceChat | null = null;
  private readonly radio = new RadioHandset();
  private readonly handsetAudio = new HandsetAudio();
  private radioTx = false;
  /** The other players' radios, drawn in their hands while they hold them. */
  private readonly otherRadios = new Map<string, THREE.Mesh>();
  private outsideLabel: string | null = null;
  private readonly teleportMark: THREE.Mesh;
  private readonly teleportArc: THREE.Line;

  private audio: AudioWorld | null = null;
  private lastEvent = 0;

  /** Intents gathered this frame, for the next tick. */
  private intents: Intent[] = [];
  private lastTime = 0;
  /** The previous frame's time as the display gave it (s), and a steady clock on performance.now's base advanced by each frame's dt (App.frameTime). */
  private lastStamp: number | null = null;
  private steadyClock = 0;

  // The seat.
  private seated = false;
  private readonly seatOffset = new THREE.Vector3();
  private readonly seatOffset0 = new THREE.Vector3();
  private seatYaw = 0;
  private deskRigid = 0;
  private cabActive: Control | null = null;
  private cabLabel: string | null = null;
  /** Desktop pedals and wheel (eased), and what was last sent. */
  private readonly desk = { steer: 0, throttle: 0, steerTouched: false };
  private readonly sent = { throttle: -1, brake: -1, steer: 99 };
  private hapticClock = 0;

  // On foot.
  private snapTurnLatch = 0;
  private teleportAim: THREE.Vector3 | null = null;
  private hookHand: Handedness | null = null;
  /** The VR hand carrying the hook took it with the trigger (carried while the trigger is held), not the grip. */
  private hookByTrigger = false;
  private hookDesktop = false;
  private nearAnchor: string | null = null;
  /** Desktop, the hook in hand: your look meets the ground within reach (and nothing it hooks on): a click puts it down there. */
  private hookGround = false;

  // Desktop.
  private readonly mouse = { left: false, right: false, leftPressed: false, rightPressed: false };
  private helpOn = false;
  /** E held as the left button last frame (on foot). */
  private useKeyDown = false;
  /** Crouch held down (the setting `deadiron.crouch` = 'hold'), else a toggle; and whether you are crouched by the toggle. */
  private crouchHold = (() => {
    try {
      return localStorage.getItem('deadiron.crouch') === 'hold';
    } catch {
      return false;
    }
  })();
  private crouchOn = false;
  /** Lying on your back (desktop: `desktop.lie`; VR: `locomotion.lie`, latched by the stick held back). */
  private lieOn = false;
  /** VR: how long the right stick has been held back (s), and whether it has been let go since lying down or getting up. */
  private stickBackFor = 0;
  private stickBackFresh = true;
  /** Your own keys (app/keyMapPanel.ts), from the menu's Settings. */
  private readonly keyPanel = new KeyMapPanel();
  /** The plan boards (docs/PLAN_BOARD_PLAN.md PB1): the sheets, your pen, and the desktop's lean over one. */
  private readonly planView = new PlanBoardView();
  private readonly planPen = new PlanPen(() => this.playerId, (control, value, extra) => this.send(control, value, extra));
  private planDesk!: PlanDesk;
  /** Desktop: a board's sheet looked at, near enough to click (its id). */
  private planAimed: string | null = null;
  /** When the mouse was last moved (s): which device you are using. */
  private mouseUsed = 0;
  /** The device you are using now (the last touched): the prompts are written for it (app/promptBar.ts). */
  get inputMode(): InputMode {
    if (this.touch?.active) return 'touch';
    return this.pad.lastUsed > Math.max(this.keyboard.lastUsed, this.mouseUsed) ? 'pad' : 'keys';
  }
  /** The driving HUD for desktop players in a seat (app/drivingHud.ts). */
  private readonly drivingHud = new DrivingHud();
  /** VR: how long the controllers' list stays up (s), from the menu. */
  private xrHelpLeft = 0;
  /** The menu's "Ask the old mechanic" was picked this frame. */
  private menuAsked = false;
  private overlayOn = readKept('deadiron.readout') === 'on';
  /** A small frame-rate tag in front of your eyes in VR, kept between visits (menu, Settings). */
  private fpsTag = readKept('deadiron.fpstag') === 'on';
  private readonly tagCard = new WristCard();
  private readonly hud = document.getElementById('hud')!;
  private readonly help = document.getElementById('help')!;
  private readonly reticle = document.getElementById('reticle')!;
  private note = '';
  private noteUntil = 0;
  private frames = 0;
  private fps = 0;
  private fpsClock = 0;

  private constructor(container: HTMLElement, opts: StartOptions, joined: { client: ClientSession; playerId: string; world: WorldState } | null) {
    // The world: yours to run (on your own, or hosting), or the host's, as last heard.
    // (The scene's places are worked out by `updateShown`, not by the renderer: view/shownMatrices.ts.)
    this.scene.matrixWorldAutoUpdate = false;
    workingTrucks = !!opts.working;
    startTruck = new URLSearchParams(location.search).get('truck') ?? opts.truck ?? '';
    richGame = !!opts.rich;
    this.voiceOn = !!opts.voice && opts.mode !== 'solo' && opts.mode !== undefined;
    // (What the shared game notices is said on screen too, the headset's included: net/netLog.ts.)
    onNetNote((n) => this.say(`Shared game: ${n.text}.`, 6));
    // (Your own truck is the kind you chose; in a shared game the others' are Rangers.)
    this.sim = new Simulation(joined ? [] : startConditions(opts.mode === 'host'), [startTruck, ...withKinds()], startWear());
    if (!joined) this.sim.state.rewards!.total = startMoney();
    // (`?gen=<litres>`: a field generator stands beside the first truck with that much diesel in it, to try one at once: sim/generator.ts.)
    {
      const gen = new URLSearchParams(location.search).get('gen');
      const first = Object.values(this.sim.state.trucks)[0];
      if (!joined && gen !== null && first) {
        const yaw = Math.atan2(2 * (first.quat[0] * first.quat[2] + first.quat[3] * first.quat[1]), 1 - 2 * (first.quat[0] ** 2 + first.quat[1] ** 2));
        const side = new THREE.Vector3(Math.cos(yaw), 0, -Math.sin(yaw)).multiplyScalar(-3.2);
        placeGen(this.sim.state, first.pos[0] + side.x, first.pos[2] + side.z, yaw, Math.max(0, Number(gen) || 0));
      }
      // (`?smallgen=<litres>`: the small generator there instead, change set 283.)
      const small = new URLSearchParams(location.search).get('smallgen');
      if (!joined && small !== null && first) {
        const yaw = Math.atan2(2 * (first.quat[0] * first.quat[2] + first.quat[3] * first.quat[1]), 1 - 2 * (first.quat[0] ** 2 + first.quat[1] ** 2));
        const side = new THREE.Vector3(Math.cos(yaw), 0, -Math.sin(yaw)).multiplyScalar(-2.6);
        placeGen(this.sim.state, first.pos[0] + side.x, first.pos[2] + side.z, yaw, Math.max(0, Number(small) || 0), true);
      }
    }
    // (`?jetsuit=<litres>`: a jet suit lying beside the first truck, hers once put away: docs/JET_SUIT_PLAN.md. Laid on the first frame, once she stands where she starts.)
    {
      const js = new URLSearchParams(location.search).get('jetsuit');
      if (!joined && js !== null) this.jetTry = Math.min(CONFIG.jetSuit.tank, Math.max(0, Number(js) || CONFIG.jetSuit.tank));
    }
    // The weather (sim/weather.ts): on a made estate, dealt from its seed at the first page's
    // difficulty; `?sky=dry|showers|steady|heavy|fog` opens the game in that spell (to try it).
    if (!joined && MADE) {
      const sky = new URLSearchParams(location.search).get('sky');
      this.sim.startWeather(PLACE.seed ?? 1, isDifficulty(PLACE.weather) ? PLACE.weather : undefined, sky && sky in CONFIG.weather.kinds ? (sky as WeatherKind) : undefined);
      // (`?wet=0..1`: the ground that wet and the burns that far up to start with, to try a soaked estate or a ford in spate at once.)
      const wet = Number(new URLSearchParams(location.search).get('wet'));
      if (wet > 0 && wet <= 1) Object.assign(this.sim.state.weather!, { open: Math.max(CONFIG.weather.ground.normal, wet), forest: Math.max(CONFIG.weather.ground.normal, wet * 0.85), flood: wet });
    }
    // The clock (the host's, in a shared game): passing, or held; `?time=21.5` starts at an hour, `?clock=stop` holds it there.
    {
      const q = new URLSearchParams(location.search);
      const hour = Number(q.get('time'));
      if (opts.time === 'day') Object.assign(this.sim.state, { clock: 13, clockRate: 0 });
      if (opts.time === 'night') Object.assign(this.sim.state, { clock: 0.5, clockRate: 0 });
      if (q.has('time') && Number.isFinite(hour)) this.sim.state.clock = ((hour % 24) + 24) % 24;
      if (q.get('clock') === 'stop') this.sim.state.clockRate = 0;
    }
    if (joined) {
      // (Your own controls wait for the host's world to agree for the round trip: docs/MP_BUGS_PLAN.md M3.)
      Control.joinedWait = CONFIG.interaction.pendingJoinedMs;
      this.client = joined.client;
      this.playerId = joined.playerId;
      this.sim.state = joined.world;
    }
    this.renderer = new THREE.WebGLRenderer({ antialias: true, powerPreference: 'high-performance' });
    this.gpu = new GpuTimer(this.renderer.getContext());
    this.renderer.setPixelRatio(Math.min(window.devicePixelRatio, CONFIG.render.pixelRatio));
    this.renderer.setSize(window.innerWidth, window.innerHeight);
    container.appendChild(this.renderer.domElement);
    // Light and colour (the PC tier's: view/postChain.ts): tone mapping, and on a flat screen ambient occlusion and a glow.
    this.post = new PostChain(this.renderer, this.scene, this.camera);
    const resize = () => {
      this.camera.aspect = window.innerWidth / window.innerHeight;
      this.camera.updateProjectionMatrix();
      this.renderer.setSize(window.innerWidth, window.innerHeight);
    };
    window.addEventListener('resize', resize);
    resize();

    if (!joined) {
      this.sim.addPlayer(this.playerId, opts.name, this.outfit);
      // ?coolant=full: the radiators topped up (they start low).
      if (new URLSearchParams(location.search).get('coolant') === 'full') for (const t of Object.values(this.sim.state.trucks)) t.systems.coolant = 1;
    }
    // The air (the PC tier's: view/airHaze.ts): the haze rule rewritten before anything is drawn.
    useAir();
    this.sky = new SkyView(this.scene, PLACE.seed ?? 1);
    {
      let top = 0;
      for (let i = 0; i < REGION.heights.length; i++) top = Math.max(top, REGION.heights[i]);
      this.clouds = new CloudsView(PLACE.seed ?? 1, top);
      this.scene.add(this.clouds.mesh);
    }
    if (this.water.mesh) this.scene.add(this.water.mesh);
    this.scene.add(this.rain.lines);
    this.droneHeld.visible = false;
    this.lamp.visible = false;
    this.scene.add(this.lamp, this.lamp.target);
    this.deckLamp.visible = false;
    if (CONFIG.workLights.ownLight) this.scene.add(this.deckLamp, this.deckLamp.target);
    this.scene.add(this.drone.root, this.droneHeld);
    this.scene.add(this.fauna.group, this.tags.group, this.laser.group, this.planView.group);
    this.planDesk = new PlanDesk(this.planPen, this.planView, this.renderer, () => ({ s: this.sim.state, me: this.playerId, truckPose: (id) => this.drawnPose(id), colour: playerColor, key: KEYS.plan.codes[0] }));
    this.terrain.group.add(this.clutter.group);
    // Grass round you (the PC tier's: view/grassField.ts), in the ground's group: it takes shadows, casts none.
    this.terrain.group.add(this.grass.group);
    this.grass.useWays(this.terrain.ways);
    this.terrain.group.add(contactShade());
    // Sun shadows (the PC tier's: view/sunShadows.ts). The ground takes them but casts none; the sky, clouds, water and the air's things neither.
    this.shadows = new SunShadows(
      this.renderer,
      this.sky.sun,
      this.scene,
      () => [this.terrain.group],
      () => [this.sky.group, this.clouds.mesh, this.rain.lines, this.tags.group, this.laser.group, ...(this.water.mesh ? [this.water.mesh] : [])],
    );
    // (W3: the bridges.)
    this.scene.add(this.bridges.group, this.fieldGates.group);
    // (W2: the depth posts at the fords.)
    {
      const posts = fordPosts();
      if (posts) this.scene.add(posts);
    }
    this.scene.add(this.deskHand.root, this.terrain.group, this.scenery.group, this.avatars.group, this.sprayObject, this.splash.object, this.washJet.object, this.workFx.group, this.notice.mesh, this.items.group, this.kitView.group, this.genView.group, this.guide.group, this.partsView.group, this.boltsView.group, this.twin.group, this.rig.carrier);
    this.jetView = new JetSuitView(this.scene);
    if (this.shop) this.scene.add(this.shop.mesh);
    // The paper map: a big sheet on the shed's back wall, a small one tucked into the grab rail
    // on the passenger's side of the dash (leaning as the dash does, turned a little to the
    // driver), and on desktop a copy held up in front of you while P is down.
    if (REGION.barn) {
      const b = REGION.barn;
      // (Clear of the block wall's face, its foot over the blocks.)
      // The photo wall: the drone's photos, high on the back wall above the parts pallets (view/photoWall.ts).
      {
        const pw = onBackWall(b, CONFIG.photos.wall.x, 0.04);
        this.photoWall = new PhotoWall({ x: pw.x, y: groundHeight(b.x, b.z) + CONFIG.photos.wall.y, z: pw.z, yaw: b.yaw + Math.PI });
        this.scene.add(this.photoWall.group);
      }
      // The colour card (change set 271), on the back wall right of the map.
      {
        const C = CONFIG.restore.card;
        const cw = onBackWall(b, C.x, 0.05);
        this.colourCard = new ColourCard();
        this.colourCard.place(cw.x, groundHeight(b.x, b.z) + C.y, cw.z, b.yaw + Math.PI);
        this.scene.add(this.colourCard.mesh);
      }
      const at = onBackWall(b, BACK.map, 0.16);
      const wall = mapSheet(CONFIG.map.shed);
      wall.position.set(at.x, groundHeight(b.x, b.z) + 1.85, at.z);
      wall.rotation.y = b.yaw + Math.PI;
      this.scene.add(wall);
      this.mapSheets.push(wall);
      // The workshop sheets in a row on the barn's right-hand side wall, facing in, read left to right toward the back (view/workshopGuide.ts).
      const row = guideRow();
      const [gx, gz] = barnToWorld(b, CONFIG.made.barn.width / 2 - 0.13, CONFIG.guide.barnWall);
      row.position.set(gx, groundHeight(b.x, b.z) + CONFIG.guide.height, gz);
      row.rotation.y = b.yaw - Math.PI / 2;
      this.scene.add(row);
      this.guideRows.push(row);
    }
    if (REGION.shed) {
      const S = REGION.shed;
      const wall = mapSheet(CONFIG.map.shed);
      wall.position.set(1.75, 1.45, SHED.depth / 2 - 0.05).applyAxisAngle(new THREE.Vector3(0, 1, 0), S.yaw);
      wall.position.add(new THREE.Vector3(S.x, groundHeight(S.x, S.z), S.z));
      wall.rotation.y = S.yaw + Math.PI;
      this.scene.add(wall);
      this.mapSheets.push(wall);
    }
    // (On a place with no barn: the sheets on a board of their own on two posts, beside the workbench, facing the way it does.)
    if (!REGION.barn) {
      const B = REGION.bench;
      const row = guideRow();
      const span = GUIDES.length * CONFIG.guide.spacing;
      const posts = new THREE.Mesh(
        mergeGeometries([new THREE.BoxGeometry(span + 0.3, 1.5, 0.05).translate(0, 0, -0.04), new THREE.BoxGeometry(0.12, 2.4, 0.12).translate(-span / 2, -0.4, -0.1), new THREE.BoxGeometry(0.12, 2.4, 0.12).translate(span / 2, -0.4, -0.1)]),
        new THREE.MeshLambertMaterial({ color: 0x6b5a40 }),
      );
      row.add(posts);
      // (Beside it to its right as you face it, a little back: clear of where trucks stand behind it.)
      const [behind, side] = CONFIG.guide.byBench;
      const x = B.x + Math.sin(B.yaw) * behind - Math.cos(B.yaw) * side;
      const z = B.z + Math.cos(B.yaw) * behind + Math.sin(B.yaw) * side;
      row.position.set(x, groundHeight(x, z) + CONFIG.guide.height, z);
      row.rotation.y = B.yaw + Math.PI;
      this.scene.add(row);
      this.guideRows.push(row);
    }
    // The work stands in the workshop (sim/stands.ts), one mesh.
    this.scene.add(standsMesh());
    this.heldGuide.position.set(0, 0, -CONFIG.guide.hold.distance);
    this.heldGuide.visible = false;
    this.camera.add(this.heldGuide);
    this.cabMap.rotation.set(-0.35, -0.3, 0, 'YXZ');
    this.heldMap.position.set(0, 0, -CONFIG.map.hold.distance);
    this.heldMap.visible = false;
    this.camera.add(this.heldMap);
    this.handMap.visible = false;
    this.scene.add(this.handMap);
    // The readout board stands on the dash top on the passenger's side, turned to the driver.
    // (Its foot clear of the dash's top edge: at 2.08 its lower half was sunk in the dash and the frame rate, on its last lines, could not be read.)
    this.readout.mesh.rotation.y = -0.35;

    this.controllers = new XRControllers(this.renderer, this.rig.root);
    setupXR(this.renderer, this.camera);
    this.desktop = new DesktopController(this.camera, this.renderer.domElement, this.keyboard);
    this.syncRigs();
    this.hangInCab();
    this.toolkit = new Toolkit(this.items, (c, v, extra) => this.send(c, v, extra), (h, i, ms) => this.xrInput.pulse(h, i, ms), (truck, ev) => this.rigs.get(truck)?.audio?.play(ev));
    this.kit = new KitHands(this.kitView, (c, v, extra) => this.send(c, v, extra), (h, i, ms) => this.xrInput.pulse(h, i, ms));
    this.parts = new PartHands(this.partsView, (c, v, extra) => this.send(c, v, extra), (h, i, ms) => this.xrInput.pulse(h, i, ms));
    this.gens = new GeneratorHands((c, v, extra) => this.send(c, v, extra), (h, i, ms) => this.xrInput.pulse(h, i, ms));
    this.jetHands = new JetSuitHands((c, v, extra) => this.send(c, v, extra), (h, i, ms) => this.xrInput.pulse(h, i, ms));
    this.cranes = new CraneHands((c, v, extra) => this.send(c, v, extra));
    this.bolting = new Bolting(this.boltsView, (c, v, extra) => this.send(c, v, extra), (h, i, ms) => this.xrInput.pulse(h, i, ms), (truck, ev) => this.rigs.get(truck)?.audio?.play(ev));
    this.toolkit.bolting = this.bolting;
    // (Hints name the hot bar key a tool is on: the player's own hot bar.)
    this.bolting.keyOf = this.parts.keyOf = (tool) => this.toolkit.inventory.keyFor(tool);

    // The teleport's landing mark and arc (VR).
    this.teleportMark = new THREE.Mesh(new THREE.RingGeometry(0.28, 0.36, 24).rotateX(-Math.PI / 2), new THREE.MeshBasicMaterial({ color: 0x9fe08a, transparent: true, opacity: 0.85, depthTest: false }));
    this.teleportMark.visible = false;
    this.teleportArc = new THREE.Line(new THREE.BufferGeometry().setFromPoints(new Array(24).fill(0).map(() => new THREE.Vector3())), new THREE.LineBasicMaterial({ color: 0x9fe08a }));
    this.teleportArc.visible = false;
    this.teleportArc.frustumCulled = false;
    this.scene.add(this.teleportMark, this.teleportArc);

    // You start in the yard, facing the shed, the truck beside you.
    const p = startPlace();
    this.loco = new Locomotion(p.x, p.z, 0);
    this.desktop.setLook(p.yaw, -0.06);

    this.touch = new TouchControls(this.renderer.domElement, this.keyboard);
    // The mouse wheel: the view from behind nearer or further; else, on foot, the next tool (gathered, and taken a notch at a time in the frame).
    this.renderer.domElement.addEventListener('wheel', (e) => {
      if (this.behind) this.zoomBehind(Math.sign(e.deltaY) * 0.12);
      // (In the seat's outside views, round her and the fly-past, it zooms their camera: change set 262.)
      else if (this.seated && this.seatCam.view !== 'inside') this.seatCam.zoomBy(-Math.sign(e.deltaY), CONFIG.seatCamera.wheel);
      else if (!this.seated) this.toolWheel += e.deltaY;
    }, { passive: true });
    document.addEventListener('pointerdown', (e) => {
      if (this.desktop.pointerLocked) {
        if (e.button === 0 && e.pointerType === 'mouse') this.mouseHeldLeft = true;
        if (e.button === 0) this.mouse.left = this.mouse.leftPressed = true;
        if (e.button === 2) this.mouse.right = this.mouse.rightPressed = true;
        // (The middle button tags what you look at: the co-op games' "ping".)
        if (e.button === 1 && !this.seated) this.keyboard.inject(KEYS.tag.codes[0], true), this.keyboard.inject(KEYS.tag.codes[0], false);
      }
      this.audio?.resume();
    });
    document.addEventListener('pointerup', (e) => {
      if (e.button === 0) this.mouse.left = false;
      if (e.button === 2) this.mouse.right = false;
    });
    // (Hold to carry depends on seeing the left button let go: owner, 21 Nov 2026, "everything I
    // pick up still sticks in my hands". Pointer events come only for the first button pressed
    // and the last let go: the left let go while the right is still down sends no pointerup. So
    // the mouse's own events, one for every button, are heard too, and every movement sets the
    // buttons from what the mouse says is down now; leaving the window lets go of everything.)
    document.addEventListener('mousedown', (e) => {
      if (!this.desktop.pointerLocked) return;
      if (e.button === 0) this.mouseHeldLeft = true;
      if (e.button === 0 && !this.mouse.left) this.mouse.left = this.mouse.leftPressed = true;
      if (e.button === 2) this.mouseHeldRight = true;
      if (e.button === 2 && !this.mouse.right) this.mouse.right = this.mouse.rightPressed = true;
    });
    document.addEventListener('mouseup', (e) => {
      if (e.button === 0) this.mouse.left = this.mouseHeldLeft = false;
      if (e.button === 2) this.mouse.right = this.mouseHeldRight = false;
    });
    // (Only a press the mouse made: a controller's RT and a finger on a touchscreen hold the button down too.)
    document.addEventListener('mousemove', (e) => {
      // (The mouse in use: the prompts speak of keys and clicks, app/promptBar.ts.)
      if (this.desktop.pointerLocked && Math.abs(e.movementX) + Math.abs(e.movementY) > 2) this.mouseUsed = performance.now() / 1000;
      if (this.mouseHeldLeft && !(e.buttons & 1)) this.mouse.left = this.mouseHeldLeft = false;
      if (this.mouseHeldRight && !(e.buttons & 2)) this.mouse.right = this.mouseHeldRight = false;
    });
    window.addEventListener('blur', () => (this.mouse.left = this.mouse.right = this.mouseHeldLeft = this.mouseHeldRight = false));
    document.addEventListener('contextmenu', (e) => e.preventDefault());
    document.addEventListener('pointerlockchange', () => {
      if (!this.aiming) this.mouse.left = this.mouse.right = false;
    });
    window.addEventListener('keydown', () => this.audio?.resume());
    this.renderer.xr.addEventListener('sessionstart', () => {
      this.audio?.resume();
      this.reticle.style.display = 'none';
      this.setText(this.hud, '');
      this.setText(this.help, '');
      // Sat in the cab on the desktop, then put the headset on: sit down again, properly.
      if (this.seated) this.seated = false;
    });
    this.renderer.xr.addEventListener('sessionend', () => {
      this.reticle.style.display = 'block';
      this.interaction.releaseAll();
      this.outside.releaseAll();
      this.hookHand = null;
      if (this.seated) this.seated = false;
    });
  }

  static async create(container: HTMLElement, opts: StartOptions): Promise<App> {
    // (`?net=local`: the test link between pages of one browser, not PeerJS: net/transport.ts. `?lag=` ms each way.)
    const params = new URLSearchParams(location.search);
    const local = params.get('net') === 'local';
    const lag = Math.max(0, Number(params.get('lag')) || 0);
    if (opts.mode === 'join') {
      // Join first: the game is built round the host's world and the id they give you.
      const link: ClientTransport & { peer?: Peer } = local ? new LocalClientTransport(opts.code ?? '', lag) : new PeerClientTransport(opts.code ?? '');
      const client = new ClientSession(link, opts.name, ownLook(), undefined, APP_BUILD);
      const joined = await new Promise<{ client: ClientSession; playerId: string; world: WorldState }>((resolve, reject) => {
        const timer = setTimeout(() => reject(new Error('No answer from that room. Check the code, and that the host is still in the game.')), 20000);
        client.onWelcome = (playerId, world) => (clearTimeout(timer), resolve({ client, playerId, world }));
        client.onClosed = (reason) => (clearTimeout(timer), reject(new Error(reason)));
      });
      if (client.hostPlace && client.hostPlace !== REGION.name) throw new Error(`That room is on another map (${client.hostPlace}).`);
      const app = new App(container, opts, joined);
      app.peer = link.peer ?? null;
      client.onClosed = (reason) => app.say(`The game has ended: ${reason}.`, 600);
      return app;
    }
    const app = new App(container, opts, null);
    if (opts.mode === 'host') {
      // (The first page chose the code: it is also the estate's seed.)
      const code = opts.code ?? randomRoomCode();
      if (local) {
        app.host = new HostSession(app.sim, new LocalHostTransport(code, lag), code);
        app.startHostClock();
        return app;
      }
      const transport = new PeerHostTransport(code);
      await transport.ready;
      app.host = new HostSession(app.sim, transport, code);
      app.startHostClock();
      // (The host's own network id is the room's: the others call it for voice.)
      app.peer = transport.peer;
      const me = app.sim.state.players[app.playerId];
      if (me) me.peerId = transport.peer.id;
    }
    return app;
  }

  /** Which truck `checkDrawn` looks at next. */
  private checkAt = 0;
  /**
   * One truck a frame, in a shared game: is she drawn as herself? A truck in the world, not far
   * (so not her one baked shape), whose drawing shows under a quarter of the parts it has shown
   * before, or a part whose shape has no size (a number that is not one in it: drawn nowhere), is
   * said in words (net/netLog.ts). Only looks: it changes nothing.
   */
  private checkDrawn(): void {
    const rigs = [...this.rigs.values()];
    if (!rigs.length) return;
    const rig = rigs[this.checkAt++ % rigs.length];
    const tr = this.sim.state.trucks[rig.id];
    if (!tr || rig.far) return;
    let parts = 0;
    let shapeless = false;
    rig.view.group.traverseVisible((o) => {
      const m = o as THREE.Mesh;
      if (!m.isMesh) return;
      parts++;
      const b = m.geometry?.boundingSphere;
      if (b && !Number.isFinite(b.radius + b.center.x + b.center.y + b.center.z)) shapeless = true;
    });
    const dist = rig.view.group.position.distanceTo(this.camera.getWorldPosition(new THREE.Vector3()));
    if (!rig.view.group.visible) netNote(`${rig.id} is in the world but hidden, ${dist.toFixed(0)} m away`, `hidden:${rig.id}`);
    else if (shapeless) netNote(`${rig.id} has a part with no shape (drawn nowhere), ${dist.toFixed(0)} m away`, `shapeless:${rig.id}`);
    // (Near her, her small parts are drawn too: the most is kept only from as near.)
    if (dist < CONFIG.net.detailRange) rig.meshMost = Math.max(rig.meshMost ?? 0, parts);
    else if (rig.meshMost && parts < rig.meshMost * 0.25 && dist < CONFIG.net.bake.parked) netNote(`${rig.id} drawn with almost nothing (${parts} of ${rig.meshMost} parts), ${dist.toFixed(0)} m away`, `few:${rig.id}`);
  }

  /** A rig for every truck in the world (a joined player learns of them from the host). */
  /** The kinds whose shells' cells have been asked for (S4). */
  private readonly shellsDue: string[] = [];
  private syncRigs(): void {
    for (const id of Object.keys(this.sim.state.trucks)) {
      if (this.rigs.has(id)) continue;
      const view = viewFor(this.sim.state.trucks[id]?.spec ?? '');
      // (Her own controls work her: never whichever truck is nearest. docs/MP_BUGS_PLAN.md M3.)
      const emit = (channel: string, value: number) => this.send(channel, value, { targetId: id });
      const pulse = (h: Handedness, i: number, ms: number) => this.xrInput.pulse(h, i, ms);
      const rig: TruckRig = {
        far: false,
        id,
        view,
        interaction: new InteractionSystem(view.controls, emit, pulse),
        outside: new InteractionSystem(view.outside, emit, pulse),
        smoke: new ExhaustSmoke(),
        steam: new ExhaustSmoke(),
        stackWas: new THREE.Vector3(),
        steamWas: new THREE.Vector3(),
        audio: null,
        water: { swash: 0, plunge: 0 },
        inWater: [],
        before: { pos: [0, 0, 0], quat: [0, 0, 0, 1], lengths: [0, 0, 0, 0] },
        drawPos: new THREE.Vector3(),
        drawQuat: new THREE.Quaternion(),
        drawLengths: [0, 0, 0, 0],
        mirrors: (CONFIG.mirrors.kinds[this.sim.state.trucks[id]?.spec ?? ''] ?? []).map((m) => new CabMirror(m)),
      };
      for (const m of rig.mirrors) view.cabin.add(m.glass);
      this.rigs.set(id, rig);
      this.scene.add(view.group, view.world, rig.smoke.object, rig.steam.object, ...rig.interaction.beams, ...rig.outside.beams);
      const t = this.sim.state.trucks[id];
      rig.before = { pos: [...t.pos], quat: [...t.quat], lengths: t.wheels.map((w) => w.length) };
      // (Her shell's cells, run 3 S4: tens of thousands, worked out a few seconds in, one kind at a
      // time, rather than in the moment a tool first touches her.)
      const kind = t.spec;
      if (!this.shellsDue.includes(kind)) {
        this.shellsDue.push(kind);
        setTimeout(() => surfaceCells(kind, SHELL), 3000 + 1500 * this.shellsDue.length);
      }
    }
    // A truck that has gone (sent away from the board, or a new game): her drawing, controls and sound go with her.
    for (const [id, rig] of this.rigs) {
      if (this.sim.state.trucks[id]) continue;
      rig.interaction.releaseAll();
      rig.outside.releaseAll();
      this.scene.remove(rig.view.group, rig.view.world, rig.smoke.object, rig.steam.object, ...rig.interaction.beams, ...rig.outside.beams);
      rig.audio?.silence();
      for (const m of rig.mirrors) m.dispose();
      this.rigs.delete(id);
    }
    if (!this.rigs.has(this.focusId)) this.focusId = [...this.rigs.keys()][0] ?? TRUCK_ID;
  }

  /**
   * Your truck is the one you drive; on foot, the one whose hook you are carrying; else the
   * nearest (another has to be a metre nearer to take over). (Not the nearest while you carry
   * a hook: walked to the truck you mean to hook, she was nearer, became "your truck", and the
   * hook in your hand stopped following it: the owner's report, 18 Nov 2026.)
   */
  /** The workshop crane whose handle you hold, or whose pump box is within a metre of your eyes (app/craneHands.ts). */
  private craneAt(): string | null {
    // (Hers while one of her buttons is held: a step back must not let it go.)
    const now = this.sim.state.trucks[this.focusId];
    if (now && isWorkCrane(now) && (this.outside.deskHeld('left') || this.outside.deskHeld('right'))) return now.id;
    const eye = this.camera.getWorldPosition(new THREE.Vector3());
    for (const t of Object.values(this.sim.state.trucks)) {
      if (!isWorkCrane(t)) continue;
      if (t.push?.by === this.playerId) return t.id;
      const b = designToWorld(t, [KELSO_BOX.x, KELSO_BOX.y, KELSO_BOX.z]);
      if (len3(b[0] - eye.x, b[1] - eye.y, b[2] - eye.z) < CONFIG.workCrane.boxNear) return t.id;
    }
    return null;
  }

  /** How far your eyes are from a truck's body (her footprint, level), m. */
  private footFrom(t: TruckState): number {
    const eye = this.camera.getWorldPosition(FOOT_EYE);
    const R = specOf(t).body.rub;
    const at = worldToDesign(t, [eye.x, t.pos[1], eye.z]);
    return len2(Math.max(Math.abs(at[0]) - R.half, 0), Math.max(R.ends[0] - at[2], at[2] - R.ends[1], 0));
  }

  private chooseFocus(): void {
    const trucks = this.sim.state.trucks;
    let want =
      Object.values(trucks).find((t) => t.driver === this.playerId || t.passenger === this.playerId)?.id ??
      Object.values(trucks).find((t) => t.winch.hook === 'held' && t.winch.holder === this.playerId)?.id ??
      // (The hook just taken, before the world says it is in your hand.)
      (this.hookHand || this.hookDesktop ? this.hookOf : null) ??
      // (A workshop crane you push, or stand at her pump's box: her buttons are the ones you mean. Change set 222.)
      this.craneAt() ??
      null;
    if (!want) {
      const eye = this.camera.getWorldPosition(new THREE.Vector3());
      // How far you are from a truck's BODY (her footprint, not her middle): a tank strapped on a trailer and the trailer
      // under her overlap, and a long trailer's middle is nearer than a tank's at the tank's own door, which once made
      // the trailer the truck you were "at" and left you unable to climb back in (owner, 24 Nov 2026; change set 252).
      const far = (id: string): number => {
        const t = trucks[id];
        if (!t) return 1e9;
        const R = specOf(t).body.rub;
        const at = worldToDesign(t, [eye.x, t.pos[1], eye.z]);
        return len2(Math.max(Math.abs(at[0]) - R.half, 0), Math.max(R.ends[0] - at[2], at[2] - R.ends[1], 0));
      };
      // The nearest truck wins, if it is a metre nearer than the one you are at (so you do not flicker between two). Of two as
      // near, the one with a seat: a trailer must be a hand's breadth nearer than a truck (the tank on her deck, the trailer under her).
      want = this.focusId;
      let best = far(want) - 1;
      for (const id of Object.keys(trucks)) {
        if (!this.rigs.has(id)) continue;
        const d = far(id) + (specOf(trucks[id]).trailer ? 0.3 : 0);
        if (d < best) [want, best] = [id, d];
      }
    }
    if (want === this.focusId || !this.rigs.has(want)) return;
    this.interaction.releaseAll();
    this.outside.releaseAll();
    this.focusId = want;
    this.hangInCab();
  }

  /** The engineer's readout and the dash's map, hung in the cab of the truck you are at: where that kind's cab has room for them (view/truck/works.ts). */
  private hangInCab(): void {
    const C = this.truck.W.cab;
    this.readout.mesh.position.set(C.readout[0], C.readout[1], C.readout[2]);
    this.cabMap.position.set(C.map[0], C.map[1], C.map[2]);
    // (A small cab gets a smaller sheet and readout, as its lettering is.)
    this.cabMap.scale.setScalar(C.lettering);
    this.readout.mesh.scale.setScalar(C.lettering);
    this.truck.cabin.add(this.readout.mesh, this.cabMap);
  }

  start(): void {
    this.lastTime = performance.now() / 1000;
    this.renderer.setAnimationLoop((stamp) => this.safeFrame(stamp));
    this.reticle.style.display = 'block';
    // Leaving the page says goodbye properly, so the others see you go at once.
    window.addEventListener('pagehide', () => {
      this.voice?.close();
      this.client?.close();
      this.host?.close();
      this.hostClock?.terminate();
    });
  }

  get state(): WorldState {
    return this.sim.state;
  }

  /** The focus truck's description: which kind of vehicle she is (sim/specs.ts). */
  private get T(): VehicleSpec {
    return specOf(this.truckState);
  }
  private get truckState(): TruckState {
    return this.sim.state.trucks[this.focusId] ?? Object.values(this.sim.state.trucks)[0];
  }

  /**
   * Desktop on foot: where what you carry is (world), for the elastic hand: the hook, a can or
   * tool taken up (not one off your belt by its key), a piece of the kit, a part.
   */
  private carryPoint(out: THREE.Vector3): THREE.Vector3 | null {
    if (this.hookDesktop) {
      const h = this.hooks().find((o) => o.truck === this.hookOf);
      return h ? out.copy(h.at) : null;
    }
    return this.toolkit.handPoint(this.sim.state, this.playerId, out) ?? this.kit.handPoint(this.kitCtx(), out) ?? this.parts.handPoint(this.kitCtx(), out);
  }

  /** The left button is down because the mouse pressed it (not a controller's RT or a finger): the mouse's own movements may then say it is up. */
  private mouseHeldLeft = false;
  private mouseHeldRight = false;

  private send(control: string, value: number, extra: Partial<Intent> = {}): void {
    this.intents.push({ playerId: this.playerId, targetId: this.focusId, control, value, ...extra });
  }

  private say(text: string, seconds = 3): void {
    this.note = text;
    this.noteUntil = performance.now() / 1000 + seconds;
  }

  /**
   * Back to the yard (owner, 12 Nov 2026: "a way to recover back to the start position if
   * you're by yourself"): held for a couple of seconds, so it is never done by a slip. In the
   * driving seat your truck is stood back on her place at the start with you in her
   * (Simulation.recover); on foot you alone are put back by the shed.
   */
  private recoverFor = 0;
  private recoverDone = false;
  private recoverHold(inXR: boolean): void {
    const held =
      this.keyboard.action('recover') ||
      (this.pad.down('back') && this.pad.down('start')) ||
      (inXR && this.xrInput.isDown('left', XR_BUTTON.stick) && this.xrInput.isDown('right', XR_BUTTON.stick));
    if (!held) {
      this.recoverFor = 0;
      this.recoverDone = false;
      return;
    }
    if (this.recoverDone || this.ended) return;
    // (By the clock, not by frames: a slow frame must not make the hold longer.)
    this.recoverFor ||= performance.now();
    const left = CONFIG.recover.hold - (performance.now() - this.recoverFor) / 1000;
    const t = this.truckState;
    const driving = this.seated && !this.riding;
    if (this.seated && this.riding) return this.say('Only her driver can take her back to the yard (get out to go back yourself).', 1);
    if (driving && !/^truck-\d+$/.test(t.id)) return this.say('She has to be got home the hard way.', 1);
    if (left > 0) return this.say(`${driving ? 'Back to the yard with her' : 'Back to the yard'}: keep holding (${Math.ceil(left)})`, 0.3);
    this.recoverDone = true;
    this.goHome();
  }

  /** Back to the yard: in the driving seat, your truck with you in her; on foot, just you, by the shed. (The long hold, or the yard's card.) */
  private goHome(): void {
    const t = this.truckState;
    const driving = this.seated && !this.riding;
    if (this.seated && this.riding) return this.say('Only her driver can take her back to the yard (get out to go back yourself).', 3);
    if (driving && !/^truck-\d+$/.test(t.id)) return this.say('She has to be got home the hard way.', 3);
    if (driving) this.send('recover', 1);
    else {
      const p = startPlace();
      this.deskOn = this.deskBed = null;
      this.vrBed = null;
      this.worldGrab.reset();
      this.loco.position.set(p.x, groundHeight(p.x, p.z), p.z);
      this.loco.settle();
      this.desktop.setLook(p.yaw, -0.06);
    }
    this.say(driving ? 'Back in the yard.' : 'Back at the shed.');
  }

  private ensureAudio(): void {
    if (this.audio) return;
    try {
      this.audio = new AudioWorld();
    } catch {
      /* no WebAudio: silent */
    }
  }

  // ---- the frame -----------------------------------------------------------------------------

  /** What has already been reported as failing (`safely`), once each. */
  private readonly failed = new Set<string>();

  /**
   * Runs a part of the frame that is not the game itself (a sound): if it throws, the frame goes
   * on without it, and the console says so once. (A sound given a number that was not a number
   * threw, every frame, and stopped the game: the owner's shared-game crashes, 19 Nov 2026.)
   */
  private safely(what: string, run: () => void): void {
    try {
      run();
    } catch (e) {
      if (this.failed.has(what)) return;
      this.failed.add(what);
      console.warn(`Dead Iron: the ${what} failed and was skipped:`, e);
    }
  }

  /** A thing in your hand put away (app/toolkit.ts `putAway`): `atFeet` false in a seat or flying, where what will not go in the pack goes where it lives. */
  private putAway(it: ItemState, atFeet = true, seat?: TruckState): void {
    this.toolkit.putAway(this.sim.state, this.playerId, it, this.camera.getWorldPosition(new THREE.Vector3()), this.camera.getWorldDirection(new THREE.Vector3()), atFeet, seat ? { id: seat.id, name: specOf(seat).name } : undefined);
  }

  /** The kinds still to have their picture made for the shop's board (one a frame, off screen; App.shopThumb). */
  private thumbsToMake: string[] = Object.keys(SPECS);
  /** When this App was made (s, the page's clock): the board's pictures wait a moment after. */
  private readonly startedAt = performance.now() / 1000;

  /**
   * Every material's shader made once, a second after the start (the judder when turning, owner,
   * 27 Nov 2026). three.js makes a material's shader the first time it is drawn, and making one
   * holds the frame up (tens of milliseconds on the Quest): measured here, five were still being
   * made the first time the player looked round, each a dropped frame or more. `compile` makes
   * them for everything in the scene, shown or not, as it would be drawn to the screen (and the
   * headset); and once more as drawn into a picture (the PC's light and colour chain, the mirrors),
   * which three.js gives shaders of their own. A lamp switched on later (one more light) still makes
   * its own the first time.
   */
  private shadersMade = false;
  private makeShaders(): void {
    this.shadersMade = true;
    try {
      this.scene.updateMatrixWorld(true);
      this.renderer.compile(this.scene, this.camera);
      const was = this.renderer.getRenderTarget();
      const target = new THREE.WebGLRenderTarget(4, 4);
      this.renderer.setRenderTarget(target);
      this.renderer.compile(this.scene, this.camera);
      this.renderer.setRenderTarget(was);
      target.dispose();
    } catch (e) {
      this.reportError('making the shaders', e);
    }
  }

  /**
   * One kind's picture for the shop's board (owner, 19 Nov 2026: "I want thumbnails in the board
   * where I can buy trucks"): her own drawing, as new, three-quarters from the front, rendered off
   * screen into a small picture once. Not while in VR (the headset owns the drawing then).
   */
  private shopThumb(): void {
    if (!this.thumbsToMake.length || this.renderer.xr.isPresenting) return;
    const kind = this.thumbsToMake.shift()!;
    const Wp = 320;
    const Hp = 200;
    const t = newTruck('thumb', 0, 0, 0, 'healthy', 0, undefined, kind);
    const view = viewFor(kind);
    view.update(t, t.wheels.map((w) => w.length), 0);
    // (Three-quarters from her front left, a little above: view/picture.ts.)
    const canvas = picture(this.renderer, [view.group, view.world], Wp, Hp, new THREE.Vector3(-0.62, 0.34, -0.71), { frame: view.group });
    // (The drawing made for the picture goes: its shapes' memory on the graphics card with it; the materials are shared.)
    for (const o of [view.group, view.world]) o.traverse((m) => (m as THREE.Mesh).geometry?.dispose());
    if (this.shop) this.shop.thumbs = { ...this.shop.thumbs, [kind]: canvas };
    // (The menu's truck lists show them too: app/yardRadio.ts.)
    this.yard.thumbs = { ...this.yard.thumbs, [kind]: canvas };
  }

  /** The kinds still to have their inventory picture made (one a frame, off screen; App.itemIcon). */
  private iconsToMake: string[] = [...Object.keys(CONFIG.inventory.kinds), ...Object.keys(KIT_NAMES).map((k) => `kit:${k}`)];

  /**
   * One thing's picture for the inventory (docs/CONTROLS_PLAN.md 14: "the pictures of the 3D
   * models"): its own model, from a little above and to the side, on a clear ground, kept as a
   * data URL for the panel's and the hot bar's tiles. Made once, one a frame, not in VR.
   */
  private itemIcon(): void {
    if (!this.iconsToMake.length || this.renderer.xr.isPresenting) return;
    const kind = this.iconsToMake.shift() as string;
    // (A piece of the recovery kit, `kit:<kind>`: its shape shares the kit's drawing's geometries, so it is not disposed.)
    const kit = kind.startsWith('kit:');
    // (A part, `part:<kind>|<place>`: its own shape, as the parts view draws it. Shared geometry: not disposed.)
    const shape = kind.startsWith('part:') ? partShape(kind.slice(5).split('|')[0], kind.slice(5).split('|')[1]) : null;
    const m = shape ? new THREE.Group().add(new THREE.Mesh(shape, new THREE.MeshLambertMaterial({ vertexColors: true }))) : kit ? this.kitView.model(kind.slice(4) as KitKind) : itemModel(kind as ItemKind);
    const canvas = picture(this.renderer, [m], 96, 96, new THREE.Vector3(-0.55, 0.5, 0.7), { background: null, fill: 1.25 });
    if (!kit && !shape) m.traverse((o) => (o as THREE.Mesh).geometry?.dispose());
    this.toolkit.inventory.icons = { ...this.toolkit.inventory.icons, [kind]: canvas.toDataURL() };
  }

  /**
   * How long since the last frame, from the time the display gives each frame, never the
   * clock at the moment our code happens to run. In VR that time is the headset's frame
   * (evenly spaced at its 72 Hz); performance.now() wobbles by a few milliseconds frame to
   * frame on the Quest, and since the truck is drawn between her last two 60 Hz ticks by
   * that time, the wobble put her a little early or late each frame: you ride in the cab, so
   * it showed as the world outside juddering, worst when turning (owner, 22 Nov 2026).
   * A frame within `tick.frameSnap` of the headset's own interval is taken as exactly it.
   */
  private frameTime(stamp: number | undefined, wall: number): number {
    const at = stamp !== undefined && stamp > 0 ? stamp / 1000 : wall;
    let dt = this.lastStamp === null ? wall - this.lastTime : at - this.lastStamp;
    this.lastStamp = at;
    dt = Math.min(0.1, Math.max(0, dt));
    const rate = this.renderer.xr.isPresenting ? (this.renderer.xr.getSession() as (XRSession & { frameRate?: number }) | null)?.frameRate : undefined;
    if (rate && rate > 0) {
      const step = 1 / rate;
      if (Math.abs(dt - step) < CONFIG.tick.frameSnap * step) dt = step;
    }
    // The steady clock (for drawing a joined game between the host's snapshots) keeps to the wall clock over time.
    this.steadyClock += dt;
    if (Math.abs(this.steadyClock - wall) > 0.1) this.steadyClock = wall;
    return dt;
  }

  // ---- hosting in the background --------------------------------------------------------------

  /**
   * HOSTING WITH THE PAGE IN THE BACKGROUND (owner, 22 Nov 2026: "when my browser is out of focus
   * MP lags badly ... so the peer js always serves"). A browser draws no frames for a page behind
   * another tab, minimised, or covered by another window, and its own timers are slowed to once a
   * second or less; the host's world was stepped and sent only in a frame, so everyone else's game
   * stood still. A worker's clock is not held back like that: while no frame is drawn, it steps the
   * host's world and sends it (`CONFIG.net.background`), drawing nothing. When frames come back
   * they take over where it left off.
   */
  private hostClock: Worker | null = null;
  /** When a frame last ran (s), start or end: the background clock covers only for frames that stopped. */
  private lastFrameAt = 0;
  /** When the background clock last stepped the world (s); null while frames are running. */
  private backgroundAt: number | null = null;

  private startHostClock(): void {
    if (this.hostClock || !this.host || typeof Worker === 'undefined') return;
    const every = Math.round(1000 / CONFIG.net.background.rate);
    try {
      this.hostClock = new Worker(URL.createObjectURL(new Blob([`setInterval(() => postMessage(0), ${every});`], { type: 'text/javascript' })));
    } catch {
      return; // (no workers: the game stops in the background, as before)
    }
    this.hostClock.onmessage = () => this.backgroundTick();
  }

  private backgroundTick(): void {
    const B = CONFIG.net.background;
    const now = performance.now() / 1000;
    if (!this.host || now - this.lastFrameAt < B.after) return;
    // (From the last frame, or the last of these: the world's time kept to the wall clock.)
    let left = Math.min(B.most, now - (this.backgroundAt ?? this.lastFrameAt));
    this.backgroundAt = now;
    const elapsed = left;
    // (In pieces the fixed loop takes whole: it drops what is over its ticks a frame.)
    const piece = this.loop.dt * CONFIG.tick.maxTicksPerFrame;
    try {
      while (left > 1e-6) {
        const step = this.loop.advance(Math.min(piece, left));
        left -= Math.min(piece, left);
        for (let i = 0; i < step.ticks; i++) this.sim.step(i === 0 ? [...this.intents.splice(0), ...this.host.takeIntents()] : [], this.loop.dt);
      }
      this.host.tick(elapsed);
    } catch (e) {
      this.reportError('world stepped in the background', e);
    }
    // (The next frame drawn reckons its time from here, not from the last one drawn.)
    this.lastStamp = null;
    this.lastTime = now;
  }

  // ---- the safety net (docs/MP_BUGS_PLAN.md M1) ------------------------------------------------

  /**
   * A frame that throws stops the browser's frame loop for good (the owner's frozen shared game
   * after a right-click, 22 Nov 2026). So a frame is run inside a guard: an error is logged with
   * its whole trace (once for each message) and shown on the screen in words the owner can send,
   * and the next frame runs as usual.
   */
  private safeFrame(stamp?: number): void {
    const began = performance.now();
    this.drawSpent = 0;
    this.gpu.begin();
    try {
      this.frame(stamp);
    } catch (e) {
      this.reportError('frame', e);
    }
    this.gpu.end(began / 1000);
    this.reportFailures();
    // (How long the processor was busy: what the headset's frame needs the processor for, apart from the graphics chip's own work.)
    const spent = performance.now() - began;
    this.jsMs += (spent - this.jsMs) * 0.05;
    this.drawMs += (this.drawSpent - this.drawMs) * 0.05;
  }
  private drawSpent = 0;
  /** The graphics chip's time for each frame, where the browser can measure it (view/gpuTimer.ts): the readout's `gpu` figure. */
  private readonly gpu: GpuTimer;

  /** What has been shown already, by its words: each error is logged and shown once. */
  private readonly reported = new Set<string>();
  private errorBox: HTMLDivElement | null = null;

  private reportError(where: string, e: unknown): void {
    const words = e instanceof Error ? `${e.name}: ${e.message}` : String(e);
    const key = `${where}|${words}`;
    if (this.reported.has(key)) return;
    this.reported.add(key);
    console.error(`Dead Iron: an error in the ${where}; the game goes on.`, e);
    const line = `Something went wrong (${where}): ${words}`;
    this.say(`${line}. The game goes on: please send these words.`, 12);
    // (On the page too, outside the 3D picture: shown even if the frame fails before the picture is drawn.)
    if (typeof document === 'undefined') return;
    if (!this.errorBox) {
      const b = document.createElement('div');
      b.style.cssText = 'position:fixed;left:8px;top:34px;max-width:60vw;padding:6px 10px;background:rgba(90,20,15,0.85);color:#fff;font:12px/1.4 system-ui,sans-serif;border-radius:4px;z-index:50;white-space:pre-wrap;pointer-events:auto;cursor:pointer';
      b.title = 'Click to hide';
      b.addEventListener('click', () => (b.style.display = 'none'));
      document.body.appendChild(b);
      this.errorBox = b;
    }
    this.errorBox.style.display = '';
    this.errorBox.textContent = [line, ...(this.errorBox.textContent ? this.errorBox.textContent.split('\n') : [])].slice(0, 4).join('\n');
  }

  /** Actions the simulation dropped because they threw (sim/simulation.ts `failures`): each shown once. */
  private reportFailures(): void {
    const f = this.sim.failures;
    while (f.length) {
      const { intent, error } = f.shift()!;
      const who = intent.playerId === this.playerId ? 'yours' : `${this.sim.state.players[intent.playerId]?.name ?? intent.playerId}'s`;
      this.reportError(`action "${intent.control}", ${who}`, new Error(error));
    }
  }

  private frame(stamp?: number): void {
    const now = performance.now() / 1000;
    const dt = this.frameTime(stamp, now);
    this.lastTime = now;
    this.lastFrameAt = now;
    this.backgroundAt = null;
    this.frameDt = dt;
    // In the headset, the head's pose of THIS frame at once (change set 264). three.js puts the
    // headset's pose on the camera only when the picture is drawn, so everything this frame
    // worked out from the camera (the frame-rate card held in view, what you look at, the
    // light, the ground round your eyes) used the head of the frame before: a frame behind as
    // you turn, and the more behind the faster you turn. Drawing puts it on again, after the rig
    // has been moved.
    if (this.renderer.xr.isPresenting) {
      this.camera.parent?.updateMatrixWorld(true);
      this.renderer.xr.updateCamera(this.camera);
    }
    if (!this.shadersMade && now > this.startedAt + 1) this.makeShaders();
    if (this.thumbsToMake.length && now > this.startedAt + 2) this.shopThumb();
    else if (this.iconsToMake.length && now > this.startedAt + 3) this.itemIcon();
    // The touchscreen: its controls stand in for a controller (and a few keys); a finger
    // dragged over the picture looks round; a tap on a thing turns you to it and clicks it.
    if (this.touch) {
      const T = this.touch;
      const xr = this.renderer.xr.isPresenting;
      T.update(xr ? 'hidden' : this.drone.view ? 'drone' : this.yard.open ? 'yard' : this.seated ? 'seat' : 'foot', this.ended);
      if (T.active) {
        this.pad.virtual = T.pad;
        const vr = document.getElementById('VRButton');
        if (vr) vr.style.display = 'none';
        const look = T.takeLook();
        // (In the seat's outside views the drag swings the camera round her, as the controller's right stick does.)
        if (this.seatCam.view === 'orbit') {
          const O = CONFIG.seatCamera.orbit;
          this.seatCam.yaw += look.yaw;
          this.seatCam.pitch = clamp(this.seatCam.pitch - look.pitch, O.pitchMin, O.pitchMax);
        } else this.desktop.lookBy(look.yaw, look.pitch);
        // (Last frame's tap: you now face it, so the click lands on it. A tap is let go a frame later.)
        if (this.touchClick === 'release') {
          this.mouse.left = false;
          this.touchClick = null;
        } else if (this.touchClick === 'tap') {
          this.mouse.left = this.mouse.leftPressed = true;
          this.touchClick = 'release';
        } else if (this.touchClick === 'hold') {
          if (!this.mouse.left) this.mouse.left = this.mouse.leftPressed = true;
          if (!T.holding) this.touchClick = 'release';
        }
        const press = T.takePress();
        if (press && !this.touchClick) {
          // Turned so the tapped point comes to the middle of the picture, where the reticle is.
          const half = Math.tan((this.camera.fov * Math.PI) / 360);
          this.desktop.lookBy(-Math.atan(press.x * half * this.camera.aspect), Math.atan(press.y * half));
          this.touchClick = press.hold ? 'hold' : 'tap';
        }
      }
    }
    this.pad.update();
    // The pad's A is the mouse's left button, on foot and in the seat: it uses what you look
    // at, as if you reached out and touched it (held, for the starter). In the seat that is
    // how the switches you work once are worked (master, starter, stop): the buttons are
    // kept for what a driver needs while driving (owner, Nov 2026).
    // (On foot B is Q's work: put what you carry away. Setting a thing down is A looking at the ground: docs/RESCUE_KIT_EASE_PLAN.md 6.4.)
    if (this.pad.pressed('a')) this.mouse.left = this.mouse.leftPressed = true;
    if (this.pad.released('a')) this.mouse.left = false;
    // E on foot is the left button too ("use", as the walking games have it), held for pouring.
    const useKey = !this.seated && !this.renderer.xr.isPresenting && this.keyboard.action('use') && !this.yard.open && !this.toolkit.inventory.open;
    if (useKey && !this.useKeyDown) this.mouse.left = this.mouse.leftPressed = true;
    if (!useKey && this.useKeyDown) this.mouse.left = false;
    this.useKeyDown = useKey;
    const inXR = this.renderer.xr.isPresenting;
    this.xrInput.update(inXR ? this.renderer.xr.getSession() : null);
    // Looking through the drone on desktop, its flying keys are its own (they don't also walk or drive).
    // (The inventory panel open on desktop has W / S, the arrows and Enter: app/inventory.ts.)
    this.keyboard.claim(this.drone.view && !inXR ? DRONE_CODES : this.toolkit.inventory.open && !inXR ? PANEL_CODES : []);

    // 2. The world moves on. Yours (on your own, or hosting): the simulation's ticks, with last
    // frame's intents (and the other players') on the first. Someone else's: their snapshots,
    // drawn a moment in the past between the two either side of it; your intents go to them.
    let alpha: number;
    if (this.client) {
      this.client.sendIntents(this.intents.splice(0));
      const b = this.client.bracket(this.client.renderTime(this.steadyClock));
      if (b) {
        this.sim.state = b.b;
        this.syncRigs();
        for (const rig of this.rigs.values()) {
          const was = b.a.trucks[rig.id] ?? b.b.trucks[rig.id];
          if (was) rig.before = { pos: was.pos, quat: was.quat, lengths: was.wheels.map((w) => w.length) };
        }
      }
      alpha = b ? b.alpha : 1;
    } else {
      const step = this.loop.advance(dt);
      alpha = step.alpha;
      for (let i = 0; i < step.ticks; i++) {
        for (const rig of this.rigs.values()) this.snapshot(rig, this.sim.state.trucks[rig.id]);
        this.sim.step(i === 0 ? [...this.intents.splice(0), ...(this.host?.takeIntents() ?? [])] : [], this.loop.dt);
      }
      this.host?.tick(dt);
      // (A truck the yard has sent out since: her drawing, sound and controls.)
      this.syncRigs();
      // (On your own there is nobody to send the wheels' new presses to.)
      if (!this.host) this.sim.dig.outbox.length = this.sim.dig.forgot.length = 0;
    }
    this.chooseFocus();
    const t = this.truckState;
    // The straps take her at the headboard (sim/deck.ts): say so, and how to take her off again (once for each time she is taken).
    const strapped = !!t.carried && t.driver === this.playerId;
    if (strapped && !this.strapSaid) this.say('Strapped down on the deck. Her engine still works. To drive off: handbrake off, straps off her wheels, ramps down, then back her down them.', 7);
    this.strapSaid = strapped;

    // 3. Every truck's pose between her last two, and her moving parts.
    for (const rig of this.rigs.values()) {
      const tr = this.sim.state.trucks[rig.id];
      rig.view.group.visible = !!tr;
      if (!tr) continue;
      rig.drawPos.set(...rig.before.pos).lerp(new THREE.Vector3(...tr.pos), alpha);
      rig.drawQuat.set(...rig.before.quat).slerp(new THREE.Quaternion(...tr.quat), alpha);
      // (A place that is not a number draws her nowhere: she would vanish. Said in words instead,
      // and drawn where she last was. docs/MP_BUGS_PLAN.md M4, the truck gone in the mud.)
      if (![rig.drawPos.x, rig.drawPos.y, rig.drawPos.z, rig.drawQuat.w].every(Number.isFinite)) {
        this.reportError('drawing', new Error(`${rig.id} has no place (${tr.pos.map((v) => v.toFixed?.(2)).join(', ')})`));
        rig.drawPos.copy(rig.view.group.position);
        rig.drawQuat.copy(rig.view.group.quaternion);
      }
      for (let i = 0; i < tr.wheels.length; i++) rig.drawLengths[i] = (rig.before.lengths[i] ?? tr.wheels[i].length) + (tr.wheels[i].length - (rig.before.lengths[i] ?? tr.wheels[i].length)) * alpha;
      rig.view.group.position.copy(rig.drawPos);
      rig.view.group.quaternion.copy(rig.drawQuat);
      // (Her new dents wait while you sit in her in VR: from the cab her outside cannot be seen. sim/damage.ts.)
      rig.view.holdDamage = this.seated && this.renderer.xr.isPresenting && (tr.driver === this.playerId || tr.passenger === this.playerId);
      rig.view.update(tr, rig.drawLengths, dt);
      // (Rain on her: her mud wet, run down, slowly washed.)
      rig.view.rainOn(this.rainNow, dt);
      // (Restoration work on her parts: run 3.)
      rig.view.showWorkOn(tr, this.sim.state.time);
      // Her small parts are drawn only if she is yours, or near enough to see them.
      // Far off, or standing with nobody aboard a little way off, she is one baked shape (CONFIG.net.bake).
      {
        const B = CONFIG.net.bake;
        const dist = rig.drawPos.distanceTo(this.camera.getWorldPosition(new THREE.Vector3()));
        const parked = !tr.driver && !tr.passenger && Math.abs(tr.speed) < 0.2 && !tr.engine.running && !tr.pulled && tr.winch.hook === 'home';
        const range = (parked ? B.parked : B.moving) * (rig.far ? B.back : 1);
        // (Not the truck you are sitting in; the one you are merely nearest to may be, if she is that far.)
        rig.far = !(this.seated && rig.id === this.focusId) && dist > range;
        rig.view.setFar(rig.far, tr);
      }
      rig.view.setDetail(rig.id === this.focusId || rig.drawPos.distanceTo(this.camera.getWorldPosition(new THREE.Vector3())) < CONFIG.net.detailRange);
      // Near, she is a few merged meshes unless someone is working on her (view/truckMerge.ts, CONFIG.merge):
      // in her own parts while you are on foot beside her. (In her seat her cab's controls are never merged.)
      if (!rig.far && rig.view.mergeNear(this.seated || this.footFrom(tr) > CONFIG.merge.near, this.seated && rig.id === this.focusId, performance.now() / 1000)) this.inkCheck = 0;
    }
    const drawn = { pos: [this.drawPos.x, this.drawPos.y, this.drawPos.z] as Vec3, quat: [this.drawQuat.x, this.drawQuat.y, this.drawQuat.z, this.drawQuat.w] as Quat , spec: t.spec };

    // (In a shared game, one truck a frame looked over: drawn with almost nothing, or with a part
    // that has no shape, is said in words. net/netLog.ts; the owner's vanishing trucks, 27 Nov 2026.)
    if (this.client || (this.host?.playerCount ?? 1) > 1) this.checkDrawn();

    // 4. The player: in the seat, or on foot.
    // (In either seat: the driver's, or the passenger's, where you ride and work nothing.)
    const mine = t.driver === this.playerId || t.passenger === this.playerId;
    // (Kept as it was while getting out, so you step down on your own side.)
    if (mine) this.riding = t.passenger === this.playerId;
    if (mine && !this.seated) this.sitDown(drawn, inXR);
    if (!mine && this.seated) this.standUp(drawn);
    if (this.seated) this.placeOnSeat(drawn, dt, inXR);
    else this.walk(dt, inXR, drawn);
    // (Only what is shown: view/shownMatrices.ts. The picture's own pass is ours too, in `drawNow`.)
    updateShown(this.scene, true);

    // 5. Hands and keys -> intents.
    const samples = this.handSamples(inXR);
    this.updateRadio(samples, inXR);
    const droneFlying = this.updateDrone(dt, inXR, samples);
    // The jet suit (app/jetSuitHands.ts): put on, lit, its throttles and arms. Lit, your hands are on its throttles:
    // nothing else is worked, as when flying the drone.
    if (!this.seated && !droneFlying) this.updateJetSuit(samples, inXR);
    const flying = droneFlying || (!this.seated && this.jetHands.lit);
    // (The map in a VR hand, or hanging in the backpack's ring: app/toolkit.ts `mapHand`.)
    this.updateHandMap(samples);
    // (Change set 113: the shop's line had come between these two since change set 101, so the
    // card was shut again the frame it opened.)
    // What you can see along your look (app/sight.ts): the pickers below take nothing behind it. Desktop, on foot.
    {
      const eye = this.camera.getWorldPosition(new THREE.Vector3());
      const near: THREE.Object3D[] = [];
      if (!inXR && !this.seated && !flying && this.aiming) {
        for (const [id, rig] of this.rigs) {
          const p = this.sim.state.trucks[id]?.pos;
          if (p && len2(p[0] - eye.x, p[2] - eye.z) < CONFIG.interaction.sightNear) near.push(rig.view.group, rig.view.world);
        }
        near.push(this.items.group, this.kitView.group, this.partsView.group, this.planView.group);
      }
      // (What you carry, drawn in front of you in the world, is looked through: the kit and the parts in your hands.)
      const carried: THREE.Object3D[] = [];
      if (near.length) {
        for (const k of Object.values(this.sim.state.kit ?? {})) if (k.place === 'held' && k.holder === this.playerId) {
          const m = this.kitView.meshOf(k.id);
          if (m) carried.push(m);
        }
        for (const o of Object.values(this.sim.state.parts ?? {})) if (o.where === 'held' && o.holder === this.playerId) {
          const m = this.partsView.meshOf(o.id);
          if (m) carried.push(m);
        }
        for (const it of Object.values(this.sim.state.items)) if (it.place === 'held' && it.holder === this.playerId && this.items.models[it.id]) carried.push(this.items.models[it.id]);
      }
      updateSight(eye, near.length ? this.camera.getWorldDirection(new THREE.Vector3()) : null, near, CONFIG.interaction.pickReach + 1, this.camera, carried);
    }
    if (!flying) this.updateYard(samples, inXR, dt);
    else this.yard.close();
    // (What the pack or the belt refused, said once: app/toolkit.ts `putAway`, app/inventory.ts.)
    if (this.toolkit.inventory.said) {
      this.say(this.toolkit.inventory.said, 4);
      this.toolkit.inventory.said = null;
    }
    // (The plan boards: docs/PLAN_BOARD_PLAN.md. Before the shop and the tools, so a click on a sheet is the sheet's.)
    this.updatePlan(samples, inXR, dt, !flying && !this.seated && !this.yard.open && !this.ended);
    if (!flying && !this.seated && !this.yard.open) this.updateShop(samples, inXR);
    else this.shopAimed = false;
    // (W5: a field gate across an old road. Its own line: never between an if and its else, as change set 113 found.)
    if (!flying && !this.seated && !this.yard.open) this.updateFieldGates(samples, inXR);
    else this.gateAimed = null;
    this.updateTagging(samples, inXR, !flying && !this.seated && !this.yard.open && !this.shopAimed && !this.ended);
    if (flying) {
      // Looking through the drone, your hands fly it: nothing else is worked. In the driver's
      // seat your feet come off the pedals.
      if (this.seated && !this.riding) this.sendPedals(0, 0, null);
      for (const it of Object.values(this.sim.state.items)) if (it.place === 'held' && it.holder === this.playerId) this.putAway(it, false);
      this.toolkit.idle(this.sim.state);
      this.workFx.update(this.frameDt, null, null);
      this.toolAudio?.update(this.frameDt, null);
      this.heldMap.visible = false;
      for (const h of HANDS) samples[h].primaryPressed = samples[h].secondaryPressed = false;
    } else if (this.seated) {
      // (Sitting down stands you up from a crouch: you get out standing.)
      this.crouchOn = false;
      this.lieOn = false;
      // In the seat your hands are for the controls: whatever you carried is stowed on her if there is room
      // (the welder, the grinder: change set 283), else it has gone back where it lives.
      for (const it of Object.values(this.sim.state.items)) if (it.place === 'held' && it.holder === this.playerId) this.putAway(it, false, t ?? undefined);
      this.toolkit.idle(this.sim.state);
      this.workFx.update(this.frameDt, null, null);
      this.toolAudio?.update(this.frameDt, null);
      this.kit.idle(this.kitCtx());
      this.guide.hide();
      this.riggingStep = null;
      this.parts.idle(this.kitCtx());
      this.gens.letGo({ state: this.sim.state });
      // (Either seat works the cab's hand controls; only the driver's has the pedals.)
      this.driveFromSeat(t, samples, inXR, dt, this.riding);
    } else this.onFoot(t, samples, inXR, drawn);
    this.kit.draw(this.kitCtx());
    // The parts yard by the shed (step R4): laid out once, for the makes of vehicle in the game.
    // (Not on a made estate: there parts are ordered at the barn's shop.)
    if (!REGION.barn) this.partsView.buildYard(familiesOf(Object.values(this.sim.state.trucks).map((tr) => tr.spec)), REGION.shed ?? REGION.bench, REGION.start, groundHeight, YARD_NAMES);
    this.parts.draw(this.kitCtx());
    // The field generators' worked parts, smoke and beat, wherever each is (view/generatorView.ts).
    this.genView.update(this.sim.state, this.frameDt, (id) => this.parts.poseOfPart(this.kitCtx(), id), this.camera, this.renderer.getDrawingBufferSize(new THREE.Vector2()).y, this.audio ?? null);
    for (const o of Object.values(this.sim.state.parts ?? {})) {
      if (o.work || this.partsView.hasOwnPaint(o.id)) this.partsView.showWorkOn(o, this.sim.state.time);
      // (A catalogue part's grime: run 3, S3.)
      if (o.fit) this.partsView.showGrime(o);
    }
    this.bolting.endFrame();
    if (!inXR && !flying) this.desktopKeys();
    this.recoverHold(inXR);
    // Hand gestures (Workboat World's): a free hand's grip and stick make a fist, point, or the finger.
    if (inXR) {
      for (const h of HANDS) {
        const sys = this.seated ? this.interaction : this.outside;
        const busy = (!!sys.onControl(h) && !sys.pointing(h)) || (!this.seated && (this.hookHand === h || this.toolkit.busy(this.toolCtx(), h) || this.kit.busy(this.kitCtx(), h) || this.parts.busy(this.kitCtx(), h)));
        this.gestures.update(h, { grip: samples[h].gripDown, stick: this.xrInput.hands[h].stick, busy });
      }
    } else this.gestures.reset();
    this.hands.update(this.controllers, inXR, this.outfit, this.gestures.pose);
    const pose = this.ownPose(samples);
    pose.drone = this.drone.pose();
    pose.jet = this.jetHands.lit ? [this.jetHands.jet!.spool[0], this.jetHands.jet!.spool[1], this.jetHands.jet!.spool[2]] : null;
    this.jetView.update(this.sim.state, this.playerId, this.jetHands.worn ? this.ownSuitPose(inXR) : null, performance.now() / 1000);
    // Their turbines heard: yours from just below your head, everyone else's from their back units.
    if (this.audio) {
      this.jetAudio ??= new JetSuitAudio(this.audio);
      this.jetHeard.length = 0;
      const jet = this.jetHands.jet;
      if (this.jetHands.worn && jet) {
        const m = this.jetMine;
        m.id = this.playerId;
        this.camera.getWorldPosition(m.pos);
        m.pos.y -= 0.45;
        m.spool = jet.spool;
        m.lit = jet.lit !== 'off';
        this.jetHeard.push(m);
      }
      this.jetView.othersHeard(this.playerId, this.jetHeard);
      this.jetAudio.update(this.jetHeard);
    }
    if (this.client) {
      // Your head and hands go to the host a few times a second, for your figure in their world.
      this.sincePose += dt;
      if (this.sincePose >= 1 / CONFIG.net.rate) {
        this.sincePose = 0;
        this.client.sendPose(pose);
      }
    } else this.sim.setPose(this.playerId, pose);
    // (Seen from behind, your own figure is drawn too.)
    this.avatars.sync(this.sim.state, (this.behind || this.seatCam.view !== 'inside') && !inXR ? null : this.playerId, dt, (id) => this.rigs.get(id)?.view.design ?? null);
    this.updateTwin(pose, drawn, dt);

    // 6. The hook and cable, ruts, mud, sound, text.
    // (A crane's hook with a load on it hangs at the load's eye, run 2 P7; and every truck's hook and cable are drawn,
    // not only yours: you may be guiding a crane's load beside a truck nearer you.)
    const hookDrawn = (tr: TruckState): Vec3 | null => tr.winch.load?.pos ?? (tr.winch.hook === 'home' ? null : tr.winch.hookPos);
    this.truck.updateWinch(t, hookDrawn(t), t.winch.via?.at ?? null);
    for (const rig of this.rigs.values()) {
      const tr = this.sim.state.trucks[rig.id];
      if (tr && rig.view !== this.truck && (tr.jib || tr.winch.hook !== 'home')) rig.view.updateWinch(tr, hookDrawn(tr), tr.winch.via?.at ?? null);
    }
    this.scenery.markAnchor(this.nearAnchor ? (this.hookTargets().find((a) => a.id === this.nearAnchor)?.at ?? null) : null);
    // Ruts, mud and smoke for every truck.
    const mineId = this.focusId;
    for (const rig of this.rigs.values()) {
      const tr = this.sim.state.trucks[rig.id];
      if (!tr) continue;
      this.focusId = rig.id;
      rig.water = this.markGround(tr, { pos: [rig.drawPos.x, rig.drawPos.y, rig.drawPos.z], quat: [rig.drawQuat.x, rig.drawQuat.y, rig.drawQuat.z, rig.drawQuat.w], spec: tr.spec }, dt, rig);
    }
    this.focusId = mineId;
    this.spray.update(dt);
    this.washJet.update(dt);
    const camPos = this.camera.getWorldPosition(new THREE.Vector3());
    this.splash.update(dt, camPos);
    // The weather (sim/weather.ts): the host's, in a joined game, from the snapshot. The ground
    // and the water read it (useWeather), and so does the drawing: the sky, the haze, the rain.
    useWeather(this.sim.state.weather);
    useBridges(this.sim.state);
    this.bridges.update(this.sim.state, this.camera.getWorldPosition(new THREE.Vector3()));
    this.fieldGates.update(this.sim.state, dt, this.camera.getWorldPosition(new THREE.Vector3()));
    const wx = weatherNow(this.sim.state.weather);
    this.sky.update(camPos, this.sim.state.clock, wx);
    this.shadows.update(camPos);
    updateAir(this.sim.state.clock, Math.max(wx.rain, wx.fog), LIGHT.dir.value, this.sky.sun.color, this.sky.level);
    this.clouds.update(dt, camPos);
    this.clouds.setGrey(wx.cloud);
    this.rain.update(dt, camPos, wx.rain);
    this.rainNow = wx.rain;
    this.terrain.setWet(wx.open, wx.forest);
    this.seeTo = (this.scene.fog as THREE.Fog).far;
    this.updateLamp(t, drawn, inXR);
    // Water runs; the deer mind where the trucks and the people are.
    this.water.update(dt, wx.flood);
    {
      const near: { x: number; z: number }[] = [{ x: camPos.x, z: camPos.z }];
      for (const tr of Object.values(this.sim.state.trucks)) near.push({ x: tr.pos[0], z: tr.pos[2] });
      for (const pl of Object.values(this.sim.state.players)) if (pl.pose) near.push({ x: pl.pose.head[0], z: pl.pose.head[2] });
      this.fauna.update(dt, near);
    }
    // The ground's memory of the wheels (your own simulation's, or your copy of the host's): the
    // rut picture and the shaped patch are both kept round your eyes, wherever the trucks are.
    // "You are here" on every sheet of the map: where your eyes are, and the way she faces
    // (in the seat) or you do (on foot).
    {
      // (Her forward is (fx, fz) = (-2(xz + wy), -(1 - 2(x² + y²))); her heading, as the head's, is atan2(-fx, -fz).
      // Until 19 Nov 2026 this was atan2(fx, fz), half a turn out: the cab map's arrow pointed backwards, the owner's report.)
      const [qx, qy, qz, qw] = drawn.quat;
      const facing = this.seated ? Math.atan2(2 * (qx * qz + qw * qy), 1 - 2 * (qx * qx + qy * qy)) : this.headYaw();
      for (const sheet of this.mapSheets) markOnMap(sheet, camPos.x, camPos.z, facing);
      // The GPS on her dash, while you are near her (it is drawn only then).
      const [px, py, pz] = drawn.pos;
      if (len2(camPos.x - px, camPos.z - pz) < CONFIG.gps.awake) this.gps.update(dt, this.sim.state, this.focusId, px, py, pz, Math.atan2(2 * (qx * qz + qw * qy), 1 - 2 * (qx * qx + qy * qy)));
    }
    const dig = this.client ? this.client.dig : this.sim.dig;
    this.ruts.follow(camPos.x, camPos.z, dig);
    this.terrain.update(camPos, dig, this.seeTo);
    // The tufts and stones standing on the ground round your eyes (view/groundClutter.ts).
    // (On the surveyed ground, not the barn's pit: they are drawn with the ground, which is hidden in its mouth.)
    this.clutter.update(camPos, (x, z) => surveyHeight(x, z) + dig.heightAt(x, z));
    this.grass.update(camPos, (x, z) => surveyHeight(x, z) + dig.heightAt(x, z));
    // (The rut picture and the ground patch have both read what the wheels pressed this frame.)
    dig.touched.length = 0;
    dig.wiped = false;
    this.scenery.update(camPos);
    this.readout.mesh.visible = this.overlayOn && inXR;
    const perf = this.perfLines();
    this.readout.update(t, dt, perf);
    // (On foot in VR the cab's board is out of sight: the frame rate on your left wrist instead.)
    if (this.wristCard.mesh.parent !== this.scene) this.scene.add(this.wristCard.mesh);
    // (The same card held in front of your eyes, low and to the left, when the menu's "Frame rate in view" is on.)
    if (this.tagCard.mesh.parent !== this.scene) this.scene.add(this.tagCard.mesh);
    {
      const ahead = this.camera.getWorldDirection(new THREE.Vector3());
      const at = this.fpsTag && inXR ? camPos.clone().addScaledVector(ahead, 0.7).add(new THREE.Vector3(0, -0.2 - CONFIG.xr.wrist.above, 0)) : null;
      this.tagCard.update(at, camPos, perf, dt);
    }
    this.wristCard.update(this.overlayOn && inXR && !this.seated && samples.left.tracked ? samples.left.pos : null, camPos, perf, dt);
    if (this.suitCard.mesh.parent !== this.scene) this.scene.add(this.suitCard.mesh);
    {
      // (Above the frame rate's card when that is shown too.)
      const show = inXR && !this.seated && this.jetHands.worn && samples.left.tracked;
      const at = show ? this.suitCardAt.copy(samples.left.pos).setY(samples.left.pos.y + (this.overlayOn ? this.wristCard.height / 2 + this.suitCard.height / 2 + 0.01 : 0)) : null;
      this.suitCard.update(at, camPos, show ? this.jetHands.vrCard() : perf, dt);
    }

    this.words(t, inXR, samples);
    this.pay(dt);
    this.hearRadio();
    this.ensureAudio();
    if (this.audio) {
      // Every truck has her own voice (made when the sound starts, and for trucks that arrive later).
      const asked = new URLSearchParams(location.search).get('sound');
      const sound = asked === 'synth' || asked === 'loops' || asked === 'pipes' || asked === 'blend' ? asked : null;
      for (const rig of this.rigs.values()) {
        // (Made when she is first near enough to be heard: the trucks out on the hill have none until you get there.)
        if (!rig.audio && (rig === this.focus || rig.drawPos.distanceTo(camPos) < CONFIG.audio.range)) rig.audio = new TruckAudio(this.audio, sound ?? (SPECS[rig.view.kind] && isPetrol(SPECS[rig.view.kind]) ? 'loops' : null), SPECS[rig.view.kind]?.engine.cylinders ?? 6, rig.view.kind, SPECS[rig.view.kind]?.engine.maxRpm ?? 2700);
        const tr = this.sim.state.trucks[rig.id];
        if (tr && rig !== this.focus) this.safely('truck sound', () => rig.audio?.update(tr, rig.drawPos, rig.water, this.hingeSqueal(rig, tr, dt)));
      }
      if (this.truckAudio) this.truckAudio.pouring = this.toolkit.pouring;
      // In her cab, looking out of your own eyes, you hear her and the world through her walls (not from a camera outside her, nor through the drone).
      const inCab = this.seated && !this.behind && this.seatCam.view === 'inside' && !this.drone.view;
      for (const rig of this.rigs.values()) if (rig.audio) rig.audio.inside = rig === this.focus && inCab ? 1 : 0;
      // (The rain: run 3, W1.)
      this.rainSound ??= new RainSound(this.audio);
      this.rainSound.update(weatherNow(this.sim.state.weather).rain, this.seated);
      // (The wind, the burns, the shore and the birds: audio/ambience.ts.)
      this.ambience ??= new Ambience(this.audio);
      this.safely('ambient sound', () => {
        const aw = weatherNow(this.sim.state.weather);
        const mix = CONFIG.scenery.treeMix;
        const all = Object.values(mix).reduce((x, y) => x + y, 0) || 1;
        this.ambience?.update(dt, { pos: camPos, hour: this.sim.state.clock, daylight: daylightAt(this.sim.state.clock), rain: aw.rain, cloud: aw.cloud, fog: aw.fog, flood: aw.flood, biome: BIOME, inCab, needles: ((mix.spruce ?? 0) + (mix.pine ?? 0)) / all });
      });
      this.audio.listen(this.camera);
      for (const e of this.sim.state.events) {
        if (e.seq <= this.lastEvent) continue;
        this.lastEvent = e.seq;
        // (A knock is heard from the truck that took it; everything else from the one you are at.)
        const from = e.truck ? this.rigs.get(e.truck)?.audio : this.truckAudio;
        from?.play(e);
        if (e.kind === 'stall' || e.kind === 'overheat') this.say('She has stalled.');
      }
      this.safely('truck sound', () => this.truckAudio?.update(t, this.drawPos, this.focus.water, this.hingeSqueal(this.focus, t, dt)));
    }

    this.frames++;
    this.fpsClock += dt;
    this.slowest = Math.max(this.slowest, dt);
    // (A frame that took half as long again as the frames have been taking: the display waited a
    // frame for it, which is what shows as a judder when turning. Counted per second, over 2 s.)
    // (In the headset, against its own refresh: a frame over half as long again as its interval.)
    const hz = xrHz(this.renderer);
    if (hz ? dt > 1.5 / hz : this.fps > 0 && dt > 1.5 / this.fps) this.missing++;
    if (this.fpsClock >= 0.5) {
      this.fps = this.frames / this.fpsClock;
      this.missedRun = [this.missing / this.fpsClock, ...this.missedRun].slice(0, 4);
      this.missing = 0;
      this.governFoveation(this.fpsClock / this.frames);
      // (The slowest frame of the last two seconds: a hitch shows here when the average hides it.)
      this.worst = [this.slowest, ...this.worst].slice(0, 4);
      this.slowest = 0;
      this.frames = 0;
      this.fpsClock = 0;
    }
    // (`?bench=1`: the frame-rate check starts by itself a few seconds in.)
    if (this.benchAuto && now > this.startedAt + 6) {
      this.benchAuto = false;
      this.startBench();
    }
    this.updateBench(dt, inXR);
    if (!inXR) this.updateHud(t, now);
    // The driving HUD (app/drivingHud.ts): desktop only, in a seat, by the menu's setting.
    this.drivingHud.update(this.truckState, this.drivingHud.wanted(this.seated, inXR || this.drone.view, this.seatBehind || this.seatCam.view !== 'inside'), now);
    this.keyboard.endFrame();
    this.mouse.leftPressed = this.mouse.rightPressed = false;
    // Desktop: the elastic hand out to what the mouse holds; while it holds a lever or the wheel, the mouse works that (DesktopController.handOnMouse).
    {
      const held = inXR ? null : this.seated ? this.interaction.deskHeld('left') : this.outside.deskHeld('left');
      // (Pulling a generator's cord, the mouse pulls it: app/generatorHands.ts.)
      const cord = !!this.gens.pulling && !inXR;
      this.desktop.handOnMouse = ((!!held && this.aiming) || (this.yard.open && !inXR && this.aiming) || cord) && !this.touch?.active;
      if (!held && !cord) this.desktop.takeWork();
      this.deskHand.setColor(playerColor(this.playerId));
      // (On foot, also out to what you carry, grabbed with the button held: owner, 21 Nov 2026.)
      this.deskHand.update(this.camera, held ? held.grabPoint(this.deskHandAt) : inXR || this.seated ? null : this.carryPoint(this.deskHandAt), dt);
    }
    this.updateLaser(samples, inXR, flying);
    // The working mirrors: drawn into their own pictures before the eyes' picture.
    this.updateMirrors();
    // A plan board's photo from above, when one is due (docs/PLAN_BOARD_PLAN.md): the same scene, drawn straight down.
    this.planView.takePhotos(this.renderer, this.scene, this.sim.state, () => [...this.mirrorLeave(), ...this.sky.group.children.filter((o) => !(o as THREE.Light).isLight), this.planView.group], this.camera.getWorldPosition(_eyeAt));
    // The drone's photos on the wall at home: each drawn once by this game, from where it was taken (view/photoWall.ts).
    this.photoWall?.update(this.renderer, this.scene, this.sim.state, [this.drone.root, this.planView.group, this.tags.group, this.laser.group]);
    // The drone's camera: as with the view from behind, everything this frame was worked out
    // from your own eyes, where your body stands; only the picture is taken from the drone.
    if (this.renderFromDrone(inXR, dt)) return;
    // The view from behind (desktop): everything this frame was worked out from your own eyes;
    // only the picture is taken from further back, and the camera put back after.
    if (!this.seated || inXR) this.seatCam.reset();
    const camAt = new THREE.Vector3();
    const camQ = new THREE.Quaternion();
    const rig = this.focus;
    const tr = this.sim.state.trucks[rig.id];
    if (this.seatCam.view !== 'inside' && tr && !this.viewWorld && this.camera.parent && this.seatCam.update(dt, this.seatCamStick, { pos: rig.drawPos, quat: rig.drawQuat, length: specOf(tr).body.rub.ends[1] - specOf(tr).body.rub.ends[0], vel: new THREE.Vector3(...tr.vel) }, camAt, camQ)) {
      // The controller's outside views: as the view from behind, only the picture is taken from there.
      const parent = this.camera.parent;
      const ownP = this.camera.position.clone();
      const ownQ = this.camera.quaternion.clone();
      this.seatCamFov ??= this.camera.fov;
      this.camera.fov = this.seatCamFov * (this.seatCam.view === 'flyby' ? this.seatCam.fovScale : 1);
      this.camera.updateProjectionMatrix();
      parent.updateWorldMatrix(true, false);
      this.camera.position.copy(parent.worldToLocal(camAt));
      this.camera.quaternion.copy(parent.getWorldQuaternion(new THREE.Quaternion()).invert().multiply(camQ));
      this.camera.updateMatrixWorld(true);
      this.draw();
      this.camera.position.copy(ownP);
      this.camera.quaternion.copy(ownQ);
      this.camera.fov = this.seatCamFov;
      this.camera.updateProjectionMatrix();
      this.camera.updateMatrixWorld(true);
    } else if (this.behind && !inXR && !this.viewWorld && this.camera.parent) {
      const V = CONFIG.thirdPerson;
      const eye = this.camera.getWorldPosition(new THREE.Vector3());
      const look = this.camera.getWorldDirection(new THREE.Vector3());
      const right = new THREE.Vector3().crossVectors(look, new THREE.Vector3(0, 1, 0)).normalize();
      const z = this.behindZoom;
      const at = eye.clone().addScaledVector(look, -(this.seated ? V.seatBack : V.back) * z);
      if (!this.seated) at.addScaledVector(right, V.side * Math.min(1, z));
      at.y = Math.max(at.y + (this.seated ? V.seatUp : V.up) * z, groundHeight(at.x, at.z) + V.clear);
      const own = this.camera.position.clone();
      this.camera.position.copy(this.camera.parent.worldToLocal(at));
      this.camera.updateMatrixWorld(true);
      this.draw();
      this.camera.position.copy(own);
      this.camera.updateMatrixWorld(true);
    } else this.draw();
  }

  /**
   * The picture. In the cel-shaded look every solid thing has an ink twin: a second mesh of the
   * same shape hung on it, drawn with the one ink material (view/celStyle.ts `inkMaterial`),
   * which fattens it and shows only its far sides. The twins are in the scene like anything
   * else, so the picture is still one drawing.
   * (The first way was a second drawing of the scene after the first. On the Quest the picture's
   * depths are thrown away once a drawing is done, so the second had nothing to hide behind and
   * painted every twin in full: the owner saw everything black. The emulator keeps them, and did not show it.)
   */
  private draw(): void {
    const began = performance.now();
    try {
      this.drawNow();
    } finally {
      this.drawSpent += performance.now() - began;
    }
  }

  private drawNow(): void {
    if (this.ink) {
      // Which things take a line: looked over again every so often (trucks, people and tools come and go).
      if (--this.inkCheck <= 0) {
        this.inkCheck = 120;
        const ink = this.ink;
        const skip = new Set<THREE.Object3D>([this.terrain.group, this.sky.group, this.clouds.mesh]);
        if (this.water.mesh) skip.add(this.water.mesh);
        const mark = (o: THREE.Object3D): void => {
          if (skip.has(o) || o.userData.inkTwin || o.userData.noInk) return;
          const mesh = o as THREE.Mesh;
          const m = mesh.material as THREE.Material | undefined;
          if (mesh.isMesh && m && (m as THREE.MeshLambertMaterial).isMeshLambertMaterial && !m.transparent && m.visible && !o.userData.inked) {
            o.userData.inked = true;
            addInkNormals(mesh.geometry);
            const inst = o as THREE.InstancedMesh;
            let twin: THREE.Mesh;
            if (inst.isInstancedMesh) {
              // (The same places as the thing itself: its own list of them, and as many as it is drawing now.)
              const t = new THREE.InstancedMesh(mesh.geometry, ink, inst.instanceMatrix.count);
              t.instanceMatrix = inst.instanceMatrix;
              t.onBeforeRender = () => {
                t.count = inst.count;
              };
              t.count = inst.count;
              twin = t;
            } else twin = new THREE.Mesh(mesh.geometry, ink);
            twin.userData.inkTwin = true;
            // (A part kept hidden while she is drawn merged, view/truckMerge.ts: its line hidden with it.)
            twin.layers.mask = o.layers.mask;
            twin.frustumCulled = mesh.frustumCulled;
            twin.raycast = () => {};
            o.add(twin);
          }
          for (const c of [...o.children]) mark(c);
        };
        mark(this.scene);
      }
      // (The ink takes the scene's haze itself now: view/celStyle.ts inkMaterial.)
    }
    // (The renderer's own pass over the scene is off, `matrixWorldAutoUpdate`: this one skips what is hidden. view/shownMatrices.ts.)
    updateShown(this.scene);
    this.post.render();
  }
  private readonly ink = CEL ? inkMaterial() : null;
  private inkCheck = 0;

  /**
   * The working door mirrors (view/mirror.ts): only the truck you sit in, and only a mirror she
   * still has (`gone`), and not while you look through the drone. Each is drawn from the middle
   * of your head, with the small things left out (`mirrorLeave`). Every other truck's glass is plain.
   */
  private updateMirrors(): void {
    const mine = this.seated && !this.drone.view && !MIRRORS_OFF ? this.focus : null;
    const eye = this.camera.getWorldPosition(new THREE.Vector3());
    let drawn = 0;
    const straight = this.post.straight;
    for (const rig of this.rigs.values()) {
      if (!rig.mirrors.length) continue;
      const t = this.sim.state.trucks[rig.id];
      for (const m of rig.mirrors) {
        m.update(this.renderer, this.scene, eye, rig.view.cabin, rig === mine && !rig.far && !!t && !t.gone.includes(m.id), rig === mine ? this.leaveForMirror : NOTHING, straight);
        if (m.drawn) {
          drawn++;
          this.mirrorCalls = m.calls;
        }
      }
    }
    this.mirrorsDrawn = drawn;
  }
  /** How many mirrors were drawn this frame, and the draw calls of the last one's picture (the readout). */
  private mirrorsDrawn = 0;
  private mirrorCalls = 0;
  private readonly leaveForMirror = (): (THREE.Object3D | THREE.Material)[] => this.mirrorLeave();
  /** What a mirror's picture leaves out: the small things round your eye, the weather, the air's, and the ink lines. */
  private mirrorLeave(): (THREE.Object3D | THREE.Material)[] {
    const out: (THREE.Object3D | THREE.Material)[] = [this.clutter.group, this.grass.group, this.rain.lines, this.clouds.mesh, this.fauna.group, this.tags.group, this.laser.group, this.wristCard.mesh, this.tagCard.mesh, this.suitCard.mesh, this.sprayObject, this.splash.object];
    for (const rig of this.rigs.values()) out.push(rig.smoke.object, rig.steam.object, ...rig.interaction.beams, ...rig.outside.beams);
    if (this.ink) out.push(this.ink);
    return out;
  }

  /**
   * The one beam of light (CONFIG.day.lamps, torch). In a seat of a truck whose lamps are
   * switched on (and her master switch): her headlamps, from between them. On foot in the dark:
   * your head torch, on by itself. It is taken out of the scene when it lights nothing, so the
   * day pays nothing for it (the first dusk may hitch once as the light is first used).
   */
  /**
   * GE2: the lit work lamp nearest you within `lamp.near` m (sim/generator.ts `lampLit`), as the
   * one extra light: a flood from the top of its stand, tilted down along the way it was set facing,
   * as bright as the volts it gets. Returns whether one was.
   */
  private workLampLight(lamp: THREE.SpotLight): boolean {
    const L = CONFIG.generator.lamp;
    const me = this.loco.position;
    let best: { it: ItemState; lit: number; d: number } | null = null;
    for (const it of Object.values(this.sim.state.items)) {
      if (it.kind !== 'lamp' || !it.at) continue;
      const lit = lampLit(this.sim.state, it);
      const d = len2(it.at[0] - me.x, it.at[2] - me.z);
      if (lit > 0 && d < L.near && (!best || d < best.d)) best = { it, lit, d };
    }
    if (!best || !best.it.at) return false;
    const [x, y, z] = best.it.at;
    const yaw = best.it.yaw ?? 0;
    const rad = Math.PI / 180;
    lamp.position.set(x, y + L.height, z);
    // (Its face looks the way it was set facing, -z turned by its yaw, tilted down.)
    const fx = -Math.sin(yaw);
    const fz = -Math.cos(yaw);
    lamp.target.position.set(x + fx * 10, y + L.height - Math.tan(L.tiltDeg * rad) * 10, z + fz * 10);
    lamp.intensity = L.intensity * best.lit;
    lamp.distance = L.range;
    lamp.angle = (L.angleDeg / 2) * rad;
    lamp.visible = true;
    return true;
  }

  /**
   * The nearest truck's work lights that are lit (WORK and her master switch on), within
   * `CONFIG.workLights.near` of your eyes (the truck you sit in is nearest): where the flood
   * starts and where it is aimed, in the world, as she is drawn. Null: none.
   */
  private workFlood(): { from: Vec3; to: Vec3 } | null {
    const W = CONFIG.workLights;
    const eye = this.camera.getWorldPosition(new THREE.Vector3());
    let best: { from: Vec3; to: Vec3; d: number } | null = null;
    for (const [id, rig] of this.rigs) {
      const t = this.sim.state.trucks[id];
      if (!t || !t.workLights || !t.master) continue;
      const beam = workLightBeam(t.spec);
      if (!beam) continue;
      const posed: Posed = { pos: [rig.drawPos.x, rig.drawPos.y, rig.drawPos.z], quat: [rig.drawQuat.x, rig.drawQuat.y, rig.drawQuat.z, rig.drawQuat.w], spec: t.spec };
      const from = designToWorld(posed, beam.from);
      const d = this.seated && id === this.focusId ? 0 : len3(from[0] - eye.x, from[1] - eye.y, from[2] - eye.z);
      if (d < W.near && (!best || d < best.d)) best = { from, to: designToWorld(posed, beam.to), d };
    }
    return best;
  }

  /** Put a spot light where a work flood is (CONFIG.workLights). */
  private aimFlood(lamp: THREE.SpotLight, f: { from: Vec3; to: Vec3 }): void {
    const W = CONFIG.workLights;
    lamp.position.set(...f.from);
    lamp.target.position.set(...f.to);
    lamp.color.set(W.colour);
    lamp.intensity = W.intensity;
    lamp.distance = W.range;
    lamp.decay = W.decay;
    lamp.penumbra = W.penumbra;
    lamp.angle = (W.angleDeg * Math.PI) / 180;
    lamp.visible = true;
  }

  private updateLamp(t: TruckState, drawn: Posed, inXR: boolean): void {
    const D = CONFIG.day;
    const lamp = this.lamp;
    const rad = Math.PI / 180;
    const dark = this.sky.level < 0.9;
    // WORK LIGHTS (owner, 24 Nov 2026): on the PC a light of their own; on the Quest they have the
    // one light in place of the headlamps while they are on (workTakesHeadlamps), else after them.
    const flood = dark ? this.workFlood() : null;
    const ownLight = CONFIG.workLights.ownLight;
    if (ownLight && flood) this.aimFlood(this.deckLamp, flood);
    else this.deckLamp.visible = false;
    // (The one light's own settings, which a work flood changes: put back for the headlamps, the torch and a work lamp.)
    lamp.color.set(D.lamps.colour);
    lamp.decay = D.lamps.decay;
    lamp.penumbra = D.lamps.penumbra;
    if (this.seated && t.lights && t.master && dark && !workTakesHeadlamps(t)) {
      const H = D.lamps;
      // (From where this kind's own headlamps are.)
      const at = this.truck.W.lamp;
      lamp.position.set(...designToWorld(drawn, at));
      lamp.target.position.set(...designToWorld(drawn, [at[0], at[1] - Math.tan(H.dipDeg * rad) * 40, at[2] - 40]));
      lamp.intensity = H.intensity;
      lamp.distance = H.range;
      lamp.angle = H.angleDeg * rad;
      lamp.visible = true;
    } else if (!ownLight && flood) {
      // (The Quest: a truck's work lights take the one light, in place of her headlamps while WORK is on, and before a work lamp or the head torch.)
      this.aimFlood(lamp, flood);
    } else if (!this.seated && this.sky.level < D.torch.dark && this.workLampLight(lamp)) {
      // (GE2: a lit work lamp near you takes the one extra light from your head torch: no light more for the Quest.)
    } else if (!this.seated && this.sky.level < D.torch.dark) {
      const eye = this.camera.getWorldPosition(new THREE.Vector3());
      const look = this.camera.getWorldDirection(new THREE.Vector3());
      lamp.position.copy(eye).addScaledVector(look, 0.1);
      lamp.position.y += 0.1;
      lamp.target.position.copy(eye).addScaledVector(look, 10);
      lamp.intensity = D.torch.intensity;
      lamp.distance = D.torch.range;
      lamp.angle = D.torch.angleDeg * rad;
      lamp.visible = true;
    } else lamp.visible = false;
    void inXR;
  }

  /**
   * The picture taken from the drone's camera, when you are looking through it (and its HUD
   * hidden when you are not). Desktop: the camera is put at the drone's, with its lens's width,
   * for the picture only. VR (its goggles): your play space is put at the drone, turned to its
   * heading, so your head is at its camera and your own head does the looking; then put back.
   * A photo asked for this frame is taken from the same place. Returns whether it drew the frame.
   */
  private renderFromDrone(inXR: boolean, dt: number): boolean {
    const d = this.drone;
    const body = this.camera.getWorldPosition(new THREE.Vector3());
    const home = body.clone();
    home.y -= 0.3;
    const p = new THREE.Vector3();
    const q = new THREE.Quaternion();
    if (!d.view || !d.cameraPose(p, q) || !this.camera.parent) {
      d.updateHud(dt, body, q, home, this.droneCine);
      if (this.droneFov !== null) {
        this.camera.fov = this.droneFov;
        this.camera.updateProjectionMatrix();
        this.droneFov = null;
      }
      this.droneShot = false;
      return false;
    }
    if (inXR) {
      const s = d.state!;
      const { carrier, root } = this.rig;
      const was = { cp: carrier.position.clone(), cq: carrier.quaternion.clone(), rp: root.position.clone(), ry: root.rotation.y };
      carrier.position.set(0, 0, 0);
      carrier.quaternion.identity();
      root.position.set(0, 0, 0);
      root.rotation.set(0, s.yaw, 0);
      carrier.updateMatrixWorld(true);
      const head = this.camera.getWorldPosition(new THREE.Vector3());
      carrier.position.set(p.x - head.x, p.y - head.y, p.z - head.z);
      carrier.updateMatrixWorld(true);
      const eye = this.camera.getWorldPosition(new THREE.Vector3());
      const look = this.camera.getWorldQuaternion(new THREE.Quaternion());
      d.updateHud(dt, eye, look, home, this.droneCine);
      if (this.droneShot) this.dronePhoto(eye, look, true);
      this.draw();
      carrier.position.copy(was.cp);
      carrier.quaternion.copy(was.cq);
      root.position.copy(was.rp);
      root.rotation.set(0, was.ry, 0);
      carrier.updateMatrixWorld(true);
    } else {
      const own = { p: this.camera.position.clone(), q: this.camera.quaternion.clone() };
      const parent = this.camera.parent;
      parent.updateWorldMatrix(true, false);
      this.camera.position.copy(parent.worldToLocal(p.clone()));
      this.camera.quaternion.copy(parent.getWorldQuaternion(new THREE.Quaternion()).invert().multiply(q));
      if (this.droneFov === null) {
        this.droneFov = this.camera.fov;
        this.camera.fov = CONFIG.drone.fovDeg;
        this.camera.updateProjectionMatrix();
      }
      this.camera.updateMatrixWorld(true);
      d.updateHud(dt, p, q, home, this.droneCine);
      if (this.droneShot) this.dronePhoto(p, q, false);
      this.draw();
      this.camera.position.copy(own.p);
      this.camera.quaternion.copy(own.q);
      this.camera.updateMatrixWorld(true);
    }
    this.droneShot = false;
    return true;
  }

  /**
   * A photo from the drone (owner, 23 Nov 2026: "I don't want them saved locally ever. They're
   * just in-game pictures"): never a file. Where the camera was and which way it looked go to the
   * game (`photo`: the photo wall at home, sim/photos.ts); one looking down within `plan.shot.nadir`
   * is also a survey shot for the plan board (`planShot`): the ground the camera looks at, as wide
   * as its lens sees it from there.
   */
  private dronePhoto(pos: THREE.Vector3, quat: THREE.Quaternion, inXR: boolean): void {
    const P = CONFIG.plan;
    const fov = CONFIG.drone.fovDeg;
    this.send('photo', 1, { args: [pos.x, pos.y, pos.z, quat.x, quat.y, quat.z, quat.w, fov] });
    const look = new THREE.Vector3(0, 0, -1).applyQuaternion(quat);
    const down = look.y < -Math.cos((P.shot.nadir * Math.PI) / 180);
    if (down) {
      // The ground the camera looks at (or under it), and how much of it the lens takes in from there.
      const hit = this.tagHit(pos, look, 1000);
      const at = hit ?? new THREE.Vector3(pos.x, groundHeight(pos.x, pos.z), pos.z);
      const span = 2 * Math.max(1, at.distanceTo(pos)) * Math.tan((fov * Math.PI) / 360);
      this.send('planShot', 1, { args: [at.x, at.z, span] });
      this.say(`Photo taken: on the wall at home, and on the plan board (${Math.round(Math.max(P.shot.least, Math.min(P.shot.most, span)))} m across)`, 3);
    } else this.say(`Photo taken: on the wall at home. For the plan board, look straight down${inXR ? '' : ' (tilt the camera all the way down)'}`, 3.5);
    if (inXR) this.xrInput.pulse('right', 0.7, 35);
  }


  /**
   * Your drone each frame (drone/; Workboat World's, the same controls). It lives in the
   * backpack: desktop, 4 puts it in your hand and the left button throws it up; VR, it hangs
   * with the backpack's tools, taken with a grip and thrown with that hand's trigger. Thrown,
   * you are looking through its camera.
   *   Desktop: W A S D, Space / C up and down, the mouse turns it and tilts its camera, Shift
   *   sport, the right button cine, the left button or N a photo, 4 your own eyes and back, R
   *   (or 0 from your own eyes) home.
   *   VR: the left stick up / down and turning, the right stick ahead / back / sideways (ahead
   *   is where your head faces), A held sport, the left trigger cine, the right trigger a
   *   photo, X your own eyes and back, B home.
   * Returns whether you are looking through it (then nothing else is worked this frame).
   */
  /** What the jet suit flies over: the ground, and the trees' trunks near you (docs/JET_SUIT_PLAN.md). */
  private readonly jetEnv = { ground: (x: number, z: number) => groundHeight(x, z), trunks: (x: number, z: number) => obstaclesNear(x, z, 6) };

  /** The jet suit in your hands each frame on foot (app/jetSuitHands.ts). */
  private updateJetSuit(samples: Record<Handedness, HandSample>, inXR: boolean): void {
    if (this.jetTry !== null) {
      const first = Object.values(this.sim.state.trucks)[0];
      if (first) {
        const x = first.pos[0] + 2.5;
        const z = first.pos[2] + 2.5;
        this.sim.state.items['jetsuit@try'] = { id: 'jetsuit@try', kind: 'jetsuit', place: 'ground', holder: null, hand: 1, amount: this.jetTry, on: null, stow: first.id, at: [x, groundHeight(x, z), z], yaw: 0 };
      }
      this.jetTry = null;
    }
    const hand = (h: Handedness): ToolHand => {
      const grip = samples[h].tracked ? this.controllers.grips[h] : null;
      return { tracked: samples[h].tracked, pos: samples[h].pos, quat: grip ? grip.getWorldQuaternion(new THREE.Quaternion()) : new THREE.Quaternion(), gripDown: samples[h].gripDown, gripPressed: samples[h].gripPressed, triggerPressed: samples[h].triggerPressed, triggerDown: samples[h].triggerDown, grip };
    };
    const k = this.keyboard;
    const capture = !inXR && this.aiming && !this.yard.open && !this.toolkit.inventory.open;
    const ls = this.pad.stick('left');
    const used = this.jetHands.update({
      state: this.sim.state,
      playerId: this.playerId,
      inXR,
      camera: this.camera,
      hands: { left: hand('left'), right: hand('right') },
      triggers: { left: samples.left.tracked ? samples.left.trigger : 0, right: samples.right.tracked ? samples.right.trigger : 0 },
      keys: {
        // (A controller: LB + X lights it up and shuts it down, B takes it off: app/promptBar.ts PAD_FOOT.)
        suit: capture && (k.actionPressed('jetSuit') || this.pad.combo('x')),
        off: capture && (k.actionPressed('putDown') || this.pad.pressed('b')),
        up: capture && k.action('jump'),
        down: capture && k.action('crouch'),
        fwd: capture ? clamp((k.action('forward') ? 1 : 0) - (k.action('back') ? 1 : 0) + ls.y, -1, 1) : 0,
        right: capture ? clamp((k.action('right') ? 1 : 0) - (k.action('left') ? 1 : 0) + ls.x, -1, 1) : 0,
      },
      pad: this.pad.active ? { lt: this.pad.value('lt'), rt: this.pad.value('rt'), stick: Math.min(1, len2(ls.x, ls.y)) } : null,
      click: capture && this.mouse.leftPressed,
      held: capture && this.mouse.left,
      yaw: this.headYaw(),
      feet: this.loco.position,
      dt: this.frameDt,
      fillerOf: (it) => {
        const m = this.items.models[it.id];
        if (!m || !m.visible) return null;
        m.updateWorldMatrix(true, false);
        return m.localToWorld(new THREE.Vector3(...PACK_FILLER));
      },
    });
    if (used) this.mouse.leftPressed = false;
  }

  /** Your own worn suit's places for the drawing: on desktop in your own eyes its back is not drawn (it is behind your head). */
  private ownSuitPose(inXR: boolean): import('../view/jetSuitView').SuitPose {
    const p = this.jetHands.pose;
    const back = inXR || this.behind ? p.back : null;
    return { back, pods: p.pods, spool: p.spool, lit: p.lit };
  }

  private updateDrone(dt: number, inXR: boolean, hands: Record<Handedness, HandSample>): boolean {
    const d = this.drone;
    const k = this.keyboard;
    const xr = this.xrInput;
    const tell = (t: string, sec: number) => this.say(t, sec);
    const eye = this.camera.getWorldPosition(new THREE.Vector3());
    const fwd = this.camera.getWorldDirection(new THREE.Vector3());
    const yawOf = Math.atan2(-fwd.x, -fwd.z);
    let launch: THREE.Vector3 | null = null;
    // ── In the hand, and off it ──
    if (inXR) {
      this.droneDesk = false;
      const h = this.toolkit.takeLaunch();
      if (h && !d.active) launch = hands[h].pos.clone();
    } else {
      if (k.wasPressed('Digit4') && !this.yard.open) {
        if (d.active) d.toggleView();
        else if (!this.seated) this.droneDesk = !this.droneDesk;
        else this.say('The drone is launched on foot: get out first');
      }
      if (this.seated || d.active) this.droneDesk = false;
      if (this.droneDesk) {
        // (One thing in the hand: what you carried goes back.)
        for (const it of Object.values(this.sim.state.items)) if (it.place === 'held' && it.holder === this.playerId) this.putAway(it, false);
        if (k.actionPressed('putDown') || [1, 2, 3, 5, 6, 7, 8, 9].some((n) => k.wasPressed(`Digit${n}`))) this.droneDesk = false;
        else if (this.aiming && this.mouse.leftPressed) {
          launch = this.camera.localToWorld(new THREE.Vector3(...CONFIG.drone.hold));
          this.droneDesk = false;
          // (The click was the throw: it is not also a click on what is in front of you.)
          this.mouse.leftPressed = false;
        }
      }
      if (d.active && !d.view && k.wasPressed('Digit0')) d.recall(tell);
    }
    if (launch) {
      d.launch(launch, yawOf);
      this.droneLook = null;
      this.droneCine = false;
      this.say(
        inXR
          ? 'Drone up. Left stick: up / down, turn · right stick: fly · A: sport · left trigger: cine · right trigger: photo · X: your eyes · B: home'
          : 'Drone up. W A S D fly · Space / C up, down · mouse turns, tilts the camera · Shift: sport · right button: cine · left button: photo · 4: your eyes · R: home',
        7,
      );
    }
    // ── Its model in the hand, or hanging with the backpack's tools ──
    const held = this.droneHeld;
    const now = performance.now() / 1000;
    const ring = inXR && !d.active && !this.toolkit.droneHand ? this.toolkit.ringSlot(BACKPACK.length, now) : null;
    held.visible = true;
    if (inXR && this.toolkit.droneHand && this.controllers.grips[this.toolkit.droneHand]) {
      const g = this.controllers.grips[this.toolkit.droneHand]!;
      g.getWorldPosition(held.position);
      // (Turned as the hand sits on the controller, CONFIG.avatar.handTurn: its nose along the fingers.)
      held.quaternion.copy(g.getWorldQuaternion(new THREE.Quaternion())).multiply(new THREE.Quaternion().setFromEuler(new THREE.Euler((-CONFIG.avatar.handTurn.pitchDeg * Math.PI) / 180, 0, 0)));
      held.position.add(new THREE.Vector3(0, 0.05, -0.12).applyQuaternion(held.quaternion));
    } else if (ring) {
      held.position.copy(ring);
      held.rotation.set(0.3, this.toolkit.ringFacing, 0);
    } else if (this.droneDesk) {
      held.position.copy(this.camera.localToWorld(new THREE.Vector3(...CONFIG.drone.hold)));
      held.quaternion.copy(this.camera.getWorldQuaternion(new THREE.Quaternion()));
    } else held.visible = false;
    // ── Flown ──
    // Desktop: into its view, your look kept (and given back when you are back in your own eyes).
    if (!inXR && d.view && !this.droneLook) {
      this.droneLook = { yaw: this.desktop.lookYaw, pitch: this.desktop.lookPitch };
      this.desktop.setLook(this.desktop.lookYaw, d.state?.camTilt ?? 0);
      this.droneLookYaw = this.desktop.lookYaw;
    } else if (!d.view && this.droneLook) {
      if (!inXR) this.desktop.setLook(this.droneLook.yaw, this.droneLook.pitch);
      this.droneLook = null;
    }
    let input = { fwd: 0, right: 0, up: 0, turn: 0, tilt: d.state?.camTilt ?? 0, sport: false, cine: this.droneCine, yawDelta: 0 };
    if (d.view && !inXR) {
      const key = (c: string) => (k.isDown(c) ? 1 : 0);
      const yawDelta = this.desktop.lookYaw - this.droneLookYaw;
      this.droneLookYaw = this.desktop.lookYaw;
      if (this.mouse.rightPressed) this.droneCine = !this.droneCine;
      input = { fwd: key('KeyW') - key('KeyS'), right: key('KeyD') - key('KeyA'), up: key('Space') - key('KeyC'), turn: 0, tilt: this.desktop.lookPitch, sport: k.isDown('ShiftLeft') || k.isDown('ShiftRight'), cine: this.droneCine, yawDelta };
      if (!launch && ((this.aiming && this.mouse.leftPressed) || k.wasPressed('KeyN'))) this.droneShot = true;
      if (k.wasPressed('KeyR') || k.wasPressed('Digit0')) d.recall(tell);
    } else if (d.view && inXR) {
      const dz = (v: number) => (Math.abs(v) < 0.12 ? 0 : v);
      const [lx, ly] = xr.hands.left.stick;
      const [rx, ry] = xr.hands.right.stick;
      if (xr.wasPressed('left', XR_BUTTON.trigger)) this.droneCine = !this.droneCine;
      if (xr.wasPressed('right', XR_BUTTON.trigger) && !launch) this.droneShot = true;
      // Forward on the stick is where your head faces (Workboat World: on a swivel chair,
      // turned in your room, the stick's forward stays your forward): your head's turn in
      // your play space, the stick turned by it.
      const hf = new THREE.Vector3(0, 0, -1).applyQuaternion(this.camera.quaternion);
      const stick = headRelative(dz(-ry), dz(rx), Math.atan2(-hf.x, -hf.z));
      input = { fwd: stick.fwd, right: stick.right, up: dz(-ly), turn: dz(lx), tilt: Math.asin(clamp(hf.y, -1, 1)), sport: xr.isDown('right', XR_BUTTON.primary), cine: this.droneCine, yawDelta: 0 };
      if (xr.wasPressed('right', XR_BUTTON.secondary)) d.recall(tell);
    }
    if (inXR && d.active && !launch && xr.wasPressed('left', XR_BUTTON.primary)) {
      d.toggleView();
      // (X was the drone's: it is not also "climb in".)
      hands.left.primaryPressed = false;
    }
    if (d.view && input.cine !== this.droneCineSaid) {
      this.droneCineSaid = input.cine;
      this.say(input.cine ? 'Drone: cine (slow, smooth)' : 'Drone: normal speed', 1.5);
    }
    d.update(dt, {
      world: this.sim.state,
      me: this.playerId,
      // Home: your hand, where your body is.
      home: [eye.x, eye.y - 0.3, eye.z],
      floor: (x, z) => groundHeight(x, z),
      input,
      ear: eye,
      notify: tell,
      audio: () => (this.audio ? { ctx: this.audio.ctx, out: this.audio.bus('effects') } : null),
    });
    return d.view;
  }

  /**
   * The two things said in writing: the old mechanic's opinion, when you ask (H; the
   * controller's View button on foot; in VR, B or Y on foot, or the right stick clicked in the
   * seat), and the end of the drive, with the way to start again (Enter; the controller's Menu;
   * in VR, A or X).
   */
  private words(t: TruckState, inXR: boolean, hands: Record<Handedness, HandSample>): void {
    if (t.engine.running) this.hasRun = true;
    // The end. Where there is a second truck out on the place: when she has been found, got
    // going and brought home, and stands stopped in the yard. Otherwise (the surveyed place,
    // the test field): stopped at the far gate.
    // (The recovery jobs: the one dead on the hill, the one bogged, the one on her side. Each
    // is home when she stands stopped on her wheels in the yard.)
    const out = [LOST_ID, ...REGION.jobs.map((j) => j.id)].map((id) => this.sim.state.trucks[id]).filter((x): x is TruckState => !!x);
    const lost = out.length > 0;
    if (lost) {
      const homeNow = out.filter(isHome).length;
      if (homeNow > this.homeCount && homeNow < out.length) this.say(`That is ${homeNow} of ${out.length} home. ${out.length - homeNow} still out there: the map has them ringed.`, 8);
      this.homeCount = homeNow;
      if (!this.ended && homeNow === out.length) {
        this.ended = true;
        this.hintOn = false;
      }
    } else {
      const F = REGION.finish;
      const atGate = len2(t.pos[0] - F.x, t.pos[2] - F.z) < F.r;
      // (Stopped on purpose: the stop knob pulled; a petrol engine, her ignition off.)
      if (!this.ended && this.hasRun && atGate && !t.engine.running && Math.abs(t.speed) < 0.2 && (isPetrol(specOf(t)) ? !t.master : t.stop)) {
        this.ended = true;
        this.hintOn = false;
      }
    }
    // (He is asked from the menu, or with H on desktop: docs/CONTROLS_PLAN.md, "the rare things off the everyday buttons".)
    // (On foot H or a controller's LB + B; in the seat H is the horn and LB + B the master switch, so there he is on the menu.)
    const asked = (!this.seated && (this.keyboard.actionPressed('hint') || this.pad.combo('b'))) || this.menuAsked;
    this.menuAsked = false;
    if (asked && !this.ended) this.hintOn = !this.hintOn;
    if (this.ended) {
      const again = this.keyboard.wasPressed('Enter') || this.pad.pressed('start') || (inXR && (hands.left.primaryPressed || hands.right.primaryPressed));
      if (again) return this.newGame();
      if (!this.notice.visible) {
        const hot = t.systems.temp > 100 ? ' She is very hot.' : '';
        const batt = t.systems.health < 0.5 ? ' She came all the way on batteries that would not have started her again.' : '';
        const earned = ` Money in the bank: ${(this.sim.state.rewards?.total ?? 0) < 0 ? '\u2212' : ''}£${Math.abs(this.sim.state.rewards?.total ?? 0).toLocaleString('en-GB')}.`;
        if (lost) this.notice.show(this.camera, 'All home', out.length > 1 ? ['The one dead on the hill, the one in the bog, the one on her side: found, got out, and brought down to the yard.', `${out.length + 1} trucks where there was one dead one.${earned}`] : ['You found the one left out on the hill, got her going, and brought her down to the yard.', `Two trucks where there was one dead one.${earned}`], this.client ? 'The host can start a new game.' : inXR ? 'A or X: start again, with something else wrong with her' : 'Enter (controller: Menu): start again, with something else wrong with her');
        else this.notice.show(this.camera, 'The far gate', [`You found what was wrong with her, mended it, and brought her up through the forest.${hot}${batt}`, `Engine stopped. That is the end of the track.${earned}`], this.client ? 'The host can start a new game.' : inXR ? 'A or X: start again, with something else wrong with her' : 'Enter (controller: Menu): start again, with something else wrong with her');
      }
      return;
    }
    // What the radio said (change set 275): on the board for a while, unless the mechanic was asked for.
    // (Put away when the map is held up to read: it would cover it.)
    if (this.handMap.visible || this.heldMap.visible) this.radioFor = 0;
    if (this.radioFor > 0 && !this.hintOn) {
      this.radioFor -= this.frameDt;
      if (this.radioShown !== this.radioText) this.notice.hide();
      this.radioShown = this.radioText;
      if (!this.notice.visible) this.notice.show(this.camera, 'On the radio', [this.radioText, 'Pencilled on the map: the barn\'s sheet, the cab\'s, and your own.'], inXR ? 'Y, the radio: hear it again' : `${keyName('menu')}, the radio: hear it again`);
      if (this.radioFor > 0) return;
      this.radioShown = '';
    }
    if (!this.hintOn) {
      // (The menu's "The controls" in VR: the controllers' list, for CONFIG.menu.helpFor seconds or until the menu is opened again.)
      if (this.xrHelpLeft > 0 && inXR && !this.yard.open) {
        this.xrHelpLeft -= this.frameDt;
        if (!this.notice.visible) this.notice.show(this.camera, 'The controls', this.seated ? XR_SEAT_HELP : XR_FOOT_HELP, 'Y: the menu');
        return;
      }
      this.xrHelpLeft = 0;
      return this.notice.hide();
    }
    const h = mechanicHint(t, this.sim.state);
    this.notice.show(this.camera, 'The old mechanic says', [h.notice, h.todo], inXR ? 'Y, then the mechanic again: put this away' : 'H: put this away (ask again when you have done it)');
    // (Asked for again after moving, it is stood in front of you afresh.)
    if (asked) this.notice.hide(), this.notice.show(this.camera, 'The old mechanic says', [h.notice, h.todo], inXR ? 'Y, then the mechanic again: put this away' : 'H: put this away (ask again when you have done it)');
  }

  /**
   * Each frame: a tip new on the radio (anyone's listen, the host's world) is said on the notice
   * board; and the map sheets are pencilled again when what is heard or found changes.
   */
  private hearRadio(): void {
    const list = Object.values(this.sim.state.rumours ?? {});
    if (this.rumoursSeen < 0 || this.rumoursSeen > list.length) this.rumoursSeen = list.length;
    for (const r of list.slice(this.rumoursSeen)) if (!r.chance) [this.radioText, this.radioFor] = [r.text, CONFIG.rumours.say];
    this.rumoursSeen = list.length;
    const key = list.map((r) => r.id + (r.found ? '+' : '')).join();
    if (key !== this.rumoursDrawn) {
      this.rumoursDrawn = key;
      markRumours(list, this.sim.state.trucks);
    }
  }

  /** The menu's radio page picked "Listen in": said here why not, or sent to the host. */
  private listenIn(): void {
    const st = this.sim.state;
    const why = radioRefusal(st, this.playerId);
    if (why) return this.say(`${why}.`, 4);
    if (nextTip(st)) return this.send('listen', 1);
    this.say(wrecks(st).every((t) => Object.values(st.rumours ?? {}).some((r) => r.truck === t.id)) ? 'Nothing more on the radio about old trucks.' : 'Nothing new on the radio just now. Go and find one you have heard of.', 5);
  }

  /** Each frame: anything the estate has paid for since, on the banner, with its chime (sim/rewards.ts). */
  private pay(dt: number): void {
    const r = this.sim.state.rewards;
    if (r) {
      // (Joining a game under way, or a new game begun by the host: what was paid before is not shown again.)
      if (this.rewardSeen < 0 || this.rewardSeen > r.log.length) this.rewardSeen = r.log.length;
      let total = r.total;
      for (let k = r.log.length - 1; k >= this.rewardSeen; k--) total -= r.log[k].amount;
      for (let k = this.rewardSeen; k < r.log.length; k++) {
        total += r.log[k].amount;
        this.banner.push(r.log[k].label, r.log[k].amount, total);
      }
      this.rewardSeen = r.log.length;
    }
    const sum = this.banner.update(this.camera, dt);
    if (sum > 0 && this.audio) playChime(this.audio, sum >= 200);
  }

  /** Start again: a fresh truck with a new fault, the tools back, you back in the yard. */
  private newGame(): void {
    // (Only whoever runs the world can start it again.)
    if (this.client) return;
    this.send('leave', 1);
    this.intents.length = 0;
    this.sim.reset(startConditions(!!this.host), startWear());
    this.sim.state.rewards!.total = startMoney();
    this.ended = false;
    this.homeCount = 0;
    this.hasRun = false;
    this.hintOn = false;
    this.notice.hide();
    this.banner.clear();
    this.shop?.reset();
    this.rewardSeen = 0;
    this.lastEvent = 0;
    for (const rig of this.rigs.values()) {
      rig.view.setDirt(0, 0);
      rig.interaction.releaseAll();
      rig.outside.releaseAll();
      this.snapshot(rig, this.sim.state.trucks[rig.id]);
    }
    const p = startPlace();
    this.loco.position.set(p.x, groundHeight(p.x, p.z), p.z);
    this.loco.settle();
    this.desktop.setLook(p.yaw, -0.06);
  }

  /** Where your head and hands are, for your figure. */
  private ownPose(hands: Record<Handedness, HandSample>): PlayerPose {
    const head = this.camera.getWorldPosition(new THREE.Vector3());
    const hq = this.camera.getWorldQuaternion(new THREE.Quaternion());
    // The feet: straight under the head (the figure is an upper body, hung from the neck).
    const floor = this.seated ? head.y - 1.2 : groundHeight(head.x, head.z);
    const hand = (h: Handedness): Vec3 | null => (hands[h].tracked ? [hands[h].pos.x, hands[h].pos.y, hands[h].pos.z] : null);
    const turn = (h: Handedness): Quat | null => {
      const g = hands[h].tracked ? this.controllers.grips[h] : null;
      if (!g) return null;
      const q = g.getWorldQuaternion(new THREE.Quaternion());
      return [q.x, q.y, q.z, q.w];
    };
    // In a seat, the same in her design frame too (AvatarsView draws it on her as each machine draws her).
    let seat: PlayerPose['seat'];
    const T = this.seated ? this.truckState : null;
    if (T) {
      const d = this.truck.design;
      d.updateWorldMatrix(true, false);
      const inv = d.getWorldQuaternion(new THREE.Quaternion()).invert();
      const at = (p: Vec3 | null): Vec3 | null => (p ? (d.worldToLocal(new THREE.Vector3(...p)).toArray() as Vec3) : null);
      const qq = (q: Quat | null): Quat | null => (q ? (inv.clone().multiply(new THREE.Quaternion(...q)).toArray() as Quat) : null);
      const h = d.worldToLocal(head.clone());
      const q = inv.clone().multiply(hq);
      seat = { truck: T.id, head: [h.x, h.y, h.z, q.x, q.y, q.z, q.w], left: at(hand('left')), right: at(hand('right')), leftQ: qq(turn('left')), rightQ: qq(turn('right')) };
    }
    return {
      position: [head.x, floor, head.z],
      head: [head.x, head.y, head.z, hq.x, hq.y, hq.z, hq.w],
      left: hand('left'),
      right: hand('right'),
      leftQ: turn('left'),
      rightQ: turn('right'),
      ...(seat ? { seat } : {}),
      poses: this.gestures.codes(),
      ...(this.voiceOn ? { radio: this.radio.pose() } : {}),
    };
  }

  /**
   * The twin: your pose turned half a turn about an upright line `twinDistance / 2` in front of
   * you, so it stands facing you and copies you (its right hand is opposite your left, as a
   * person facing you). In the seat the line rides with the truck (the twin sits out over the
   * bonnet); on foot it stays put until you walk well away from it.
   */
  private updateTwin(pose: PlayerPose, drawn: Posed, dt: number): void {
    this.twin.group.visible = this.twinOn;
    if (!this.twinOn) return;
    const d = CONFIG.avatar.twinDistance / 2;
    const P = this.twinPivot;
    const head = new THREE.Vector3(pose.head[0], pose.head[1], pose.head[2]);
    if (this.seated) {
      const f = new THREE.Vector3(0, 0, -1).applyQuaternion(new THREE.Quaternion(...drawn.quat));
      P.copy(head).addScaledVector(f.setY(0).normalize(), d);
    } else if (len2(P.x - head.x, P.z - head.z) > 3 || P.y < -1e5) {
      const yaw = this.headYaw();
      P.set(head.x - Math.sin(yaw) * d, 0, head.z - Math.cos(yaw) * d);
    }
    const half = new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 1, 0), Math.PI);
    const pt = (v: Vec3): Vec3 => [2 * P.x - v[0], v[1], 2 * P.z - v[2]];
    const qt = (q: Quat): Quat => {
      const r = half.clone().multiply(new THREE.Quaternion(...q));
      return [r.x, r.y, r.z, r.w];
    };
    const h = pose.head;
    const twin: PlayerPose = {
      position: pt(pose.position),
      head: [...pt([h[0], h[1], h[2]]), ...qt([h[3], h[4], h[5], h[6]])],
      left: pose.left && pt(pose.left),
      right: pose.right && pt(pose.right),
      leftQ: pose.leftQ && qt(pose.leftQ),
      rightQ: pose.rightQ && qt(pose.rightQ),
      poses: pose.poses,
      offset: true,
    };
    const me = this.sim.state.players[this.playerId];
    const state = { ...this.sim.state, players: { 'player-2': { id: 'player-2', name: `${me?.name ?? 'You'} (twin)`, pose: twin, look: this.outfit } } } as WorldState;
    this.twin.sync(state, null, dt);
  }

  private slowest = 0;
  private worst: number[] = [];
  /** How the drawing is going: frames a second, the slowest frame lately, and what was sent to be drawn. */
  /** The headset's foveation raised when frames run long, eased back after a long calm (app/xrGovernor.ts). */
  private governor: FoveationGovernor | null = null;
  private governFoveation(avgDt: number): void {
    const xr = this.renderer.xr;
    if (!xr.isPresenting) {
      this.governor = null;
      return;
    }
    const session = xr.getSession() as (XRSession & { frameRate?: number }) | null;
    const interval = 1 / (session?.frameRate || CONFIG.xr.targetFrameRate);
    this.governor ??= new FoveationGovernor(xrBaseFoveation, CONFIG.xr.governor);
    const level = this.governor.window(avgDt, interval);
    if (level !== null) setXrFoveation(xr, level);
  }
  /** Milliseconds of the game's own work this frame and of that spent drawing (smoothed): the wrist card's `js` figure. */
  private jsMs = 0;
  private drawMs = 0;

  /** Frames that came late (see `frame`): this half second's so far, and the last four half seconds' rates (a second). */
  private missing = 0;
  private missedRun: number[] = [];

  private perfLines(): string[] {
    const info = this.renderer.info.render;
    const slow = Math.max(0, ...this.worst) * 1000;
    const late = this.missedRun.length ? this.missedRun.reduce((a, b) => a + b, 0) / this.missedRun.length : 0;
    const hz = xrHz(this.renderer);
    // (Which side is late: the processor (the game's work and sending the picture, `cpu`) or the graphics chip (`gpu`, ? where it can't be measured). A frame has 1000 / Hz ms for both.)
    const gpu = this.gpu.ms === null ? '?' : `${this.gpu.ms.toFixed(1)} (slowest ${this.gpu.slowest.toFixed(0)})`;
    return [`${TIER ?? 'light'} tier   ${this.fps.toFixed(0)} fps${hz ? ` of ${hz} Hz` : ''}   slowest ${slow.toFixed(0)} ms   late ${late.toFixed(0)}/s   cpu ${this.jsMs.toFixed(1)} ms (draw ${this.drawMs.toFixed(1)})   gpu ${gpu} ms   ${info.calls} draws   ${(info.triangles / 1000).toFixed(0)}k tris${this.mirrorsDrawn ? `   mirror ${this.mirrorCalls} draws` : ''}`, `${REGION.name}   ground tiles by detail (fine to coarse): ${this.terrain.drawn.join(' ')}`, this.weatherLine(), ...this.benchLines()];
  }

  /**
   * THE FRAME-RATE CHECK (W6; the yard radio's "Check the frame rate here", or `?bench=1`): you
   * are taken round this estate's busiest places in turn (the yard, the thickest woods, the old
   * depot, a bridge, the old camp, a viewpoint, the old bridge), facing four ways at each for
   * `CONFIG.bench.face` s after `settle` s, and at each the average and the slowest frame, and
   * the most draws and triangles, are written on the readout (F3; VR: right stick click) and to
   * the browser's console. In the headset, the frame rate is the headset's own: the owner's
   * measurement. On desktop the view is turned for you; in VR look round yourself.
   */
  private bench: { views: { name: string; x: number; z: number; yaw: number }[]; i: number; t: number; frames: number; time: number; slow: number; calls: number; tris: number } | null = null;
  private benchResults: string[] = [];
  private benchAuto = typeof location !== 'undefined' && new URLSearchParams(location.search).get('bench') === '1';

  private startBench(): void {
    if (this.seated) {
      this.say('Get out first: the check walks you round the estate');
      return;
    }
    const R = REGION;
    const views: { name: string; x: number; z: number; yaw: number }[] = [];
    const add = (name: string, x: number, z: number, tx: number, tz: number): void => void views.push({ name, x, z, yaw: Math.atan2(-(tx - x), -(tz - z)) });
    add('the yard', R.start.x + 25, R.start.z + 25, R.start.x, R.start.z);
    // The thickest woods: the 100 m square with the most trees.
    const count = new Map<string, number>();
    for (const [x, z] of R.trees) {
      const k = `${Math.floor(x / 100)},${Math.floor(z / 100)}`;
      count.set(k, (count.get(k) ?? 0) + 1);
    }
    let best = '';
    let most = 0;
    for (const [k, n] of count) if (n > most) [best, most] = [k, n];
    if (best) {
      const [cx, cz] = best.split(',').map((v) => (Number(v) + 0.5) * 100);
      add('the thickest woods', cx, cz, R.start.x, R.start.z);
    }
    for (const p of R.pois ?? []) if (p.kind !== 'gate') add(p.name.toLowerCase(), p.x + 25, p.z + 25, p.x, p.z);
    const bridge = (R.bridges ?? []).find((b) => !b.ruined);
    if (bridge) add(`the ${bridge.limit} t bridge`, (bridge.x0 + bridge.x1) / 2 + 20, (bridge.z0 + bridge.z1) / 2 + 20, (bridge.x0 + bridge.x1) / 2, (bridge.z0 + bridge.z1) / 2);
    const camp = R.places.find((q) => q.name === 'The old camp');
    if (camp) add('the old camp', camp.x + 45, camp.z, camp.x, camp.z);
    this.bench = { views, i: -1, t: Infinity, frames: 0, time: 0, slow: 0, calls: 0, tris: 0 };
    this.benchResults = [`Frame-rate check, ${R.name}, ${TIER ?? 'light'} tier:`];
    this.say(`Checking the frame rate at ${views.length} places: stand still`, 4);
  }

  /** Each frame while the check runs (see `startBench`). */
  private updateBench(dt: number, inXR: boolean): void {
    const B = this.bench;
    if (!B) return;
    const C = CONFIG.bench;
    B.t += dt;
    const span = C.settle + 4 * C.face;
    if (B.t >= span) {
      if (B.i >= 0) {
        const v = B.views[B.i];
        const line = `${v.name}: ${(B.frames / Math.max(1e-6, B.time)).toFixed(0)} fps, slowest ${(B.slow * 1000).toFixed(0)} ms, ${B.calls} draws, ${(B.tris / 1000).toFixed(0)}k tris`;
        this.benchResults.push(line);
        console.log(`[frame-rate check] ${line}`);
      }
      B.i++;
      if (B.i >= B.views.length) {
        this.bench = null;
        this.say('Frame-rate check done: the readout has it (F3; VR: right stick click)', 6);
        return;
      }
      const v = B.views[B.i];
      this.teleport(v.x, v.z, v.yaw, -0.05);
      Object.assign(B, { t: 0, frames: 0, time: 0, slow: 0, calls: 0, tris: 0 });
      return;
    }
    const v = B.views[B.i];
    // (Desktop: turned a quarter each `face` s; in VR you look round yourself.)
    if (!inXR) this.desktop.setLook(v.yaw + Math.floor(Math.max(0, B.t - C.settle) / C.face) * (Math.PI / 2), -0.05);
    if (B.t < C.settle) return;
    const info = this.renderer.info.render;
    B.frames++;
    B.time += dt;
    B.slow = Math.max(B.slow, dt);
    B.calls = Math.max(B.calls, info.calls);
    B.tris = Math.max(B.tris, info.triangles);
  }

  /** What the last check found (for the readout). */
  private benchLines(): string[] {
    return this.benchResults;
  }

  /** The weather on the readout (run 3, W1): the spell, the rain, the ground's wetness, the burns. */
  private weatherLine(): string {
    const w = this.sim.state.weather;
    if (!w) return 'no weather';
    const n = weatherNow(w);
    return `${n.kind}   rain ${n.rain.toFixed(2)}   wet open ${w.open.toFixed(2)} forest ${w.forest.toFixed(2)}   burns +${(w.flood * CONFIG.weather.flood.rise).toFixed(2)} m   see ${this.seeTo.toFixed(0)} m${this.truckState?.wading ? `   intake ${this.truckState.wading.toFixed(2)} m under` : ''}`;
  }

  private snapshot(rig: TruckRig, t: TruckState | undefined): void {
    if (!t) return;
    rig.before.pos = [...t.pos];
    rig.before.quat = [...t.quat];
    for (let i = 0; i < t.wheels.length; i++) rig.before.lengths[i] = t.wheels[i].length;
  }

  // ---- hands -----------------------------------------------------------------------------------

  /**
   * The handheld radio and the voices. The radio is taken first of all the things a hand can
   * do this frame: a hand holding it has its grip and trigger taken out of `hands`, so they
   * work nothing else (in the seat a trigger is a pedal).
   */
  private updateRadio(hands: Record<Handedness, HandSample>, inXR: boolean): void {
    if (!this.voiceOn) return;
    if (inXR) {
      const frame = (h: Handedness) => ({ tracked: hands[h].tracked, grip: hands[h].pos, quat: hands[h].tracked ? (this.controllers.grips[h]?.getWorldQuaternion(new THREE.Quaternion()) ?? null) : null, gripDown: hands[h].gripDown, gripPressed: hands[h].gripPressed, triggerDown: hands[h].triggerDown });
      const sys = this.seated ? this.interaction : this.outside;
      const busy = (h: Handedness): boolean => !!sys.onControl(h) || (!this.seated && (this.hookHand === h || this.toolkit.busy(this.toolCtx(), h) || this.kit.busy(this.kitCtx(), h) || this.parts.busy(this.kitCtx(), h)));
      const head = this.camera.getWorldPosition(new THREE.Vector3());
      const used = this.radio.updateXR(this.scene, { left: frame('left'), right: frame('right') }, { left: busy('left'), right: busy('right') }, head, this.camera.getWorldQuaternion(new THREE.Quaternion()), (h, i, ms) => this.xrInput.pulse(h, i, ms));
      for (const h of HANDS) if (used[h]) Object.assign(hands[h], { gripDown: false, gripPressed: false, triggerDown: false, triggerPressed: false, trigger: 0 });
    } else this.radio.updateDesktop(this.keyboard.action('talk'));
    if (this.radio.tx !== this.radioTx) {
      this.radioTx = this.radio.tx;
      this.handsetAudio.click(this.radioTx);
    }
    // The others' radios, in their hands while they hold them.
    const seen = new Set<string>();
    for (const p of Object.values(this.sim.state.players)) {
      const hand = p.pose?.radio?.hand;
      const at = hand ? p.pose![hand] : null;
      if (p.id === this.playerId || !hand || !at) continue;
      seen.add(p.id);
      let m = this.otherRadios.get(p.id);
      if (!m) {
        m = new THREE.Mesh(radioGeometry(), flatMaterial());
        this.otherRadios.set(p.id, m);
        this.scene.add(m);
      }
      m.position.set(at[0], at[1], at[2]);
      const q = hand === 'left' ? p.pose!.leftQ : p.pose!.rightQ;
      if (q) m.quaternion.set(q[0], q[1], q[2], q[3]);
    }
    for (const [id, m] of this.otherRadios) {
      if (seen.has(id)) continue;
      this.scene.remove(m);
      this.otherRadios.delete(id);
    }
    // The voices: made once the sound is on; each frame, who is where and who is talking.
    if (!this.audio || !this.peer) return;
    this.handsetAudio.attach(this.audio.ctx);
    this.voice ??= new VoiceChat(this.peer, this.audio.ctx);
    const head = this.camera.getWorldPosition(new THREE.Vector3());
    const speakers: VoiceSpeaker[] = [];
    for (const p of Object.values(this.sim.state.players)) {
      // (Only those with voice on carry a radio in their pose: the others are not called.)
      if (p.id === this.playerId || !p.peerId || !p.pose?.radio) continue;
      speakers.push({ peerId: p.peerId, head: { x: p.pose.head[0], y: p.pose.head[1], z: p.pose.head[2] }, tx: p.pose.radio.tx });
    }
    this.voice.update({ head, tx: this.radio.tx }, speakers);
  }

  private handSamples(inXR: boolean): Record<Handedness, HandSample> {
    const out = {} as Record<Handedness, HandSample>;
    for (const h of HANDS) {
      const pos = new THREE.Vector3();
      const tracked = inXR && this.xrInput.hands[h].connected && !!this.controllers.worldPosition(h, pos);
      const ray = new THREE.Ray();
      out[h] = {
        tracked,
        pos,
        ray: tracked && this.controllers.worldRay(h, ray) ? ray : null,
        gripDown: tracked && this.xrInput.isDown(h, XR_BUTTON.grip),
        gripPressed: tracked && this.xrInput.wasPressed(h, XR_BUTTON.grip),
        triggerDown: tracked && this.xrInput.isDown(h, XR_BUTTON.trigger),
        triggerPressed: tracked && this.xrInput.wasPressed(h, XR_BUTTON.trigger),
        trigger: tracked ? (this.xrInput.hands[h].values[XR_BUTTON.trigger] ?? 0) : 0,
        primaryPressed: tracked && this.xrInput.wasPressed(h, XR_BUTTON.primary),
        primaryDown: tracked && this.xrInput.isDown(h, XR_BUTTON.primary),
        secondaryPressed: tracked && this.xrInput.wasPressed(h, XR_BUTTON.secondary),
      };
    }
    return out;
  }

  // ---- the seat ----------------------------------------------------------------------------------

  /** Climbing in: your head goes to the driver's eye, facing forward, wherever it really is. */
  private sitDown(pose: Posed, inXR: boolean): void {
    this.seated = true;
    this.outside.releaseAll();
    this.outsideLabel = null;
    this.hookHand = null;
    this.hookDesktop = false;
    this.teleportAim = null;
    this.worldGrab.reset();
    this.seatGrab.reset();
    this.recentre(inXR);
    this.desktop.setLook(0, -0.12);
    this.desk.steer = this.truckState.steer;
    this.desk.steerTouched = false;
    this.desk.throttle = 0;
    this.sent.throttle = this.sent.brake = -1;
    this.sent.steer = 99;
    this.rideComfort.reset();
    void pose;
  }

  /** Where the rig's floor origin sits against the driver's eye (VR: from where your head is now). */
  private recentre(inXR: boolean): void {
    if (inXR) {
      const head = this.camera.position;
      const fwd = new THREE.Vector3(0, 0, -1).applyQuaternion(this.camera.quaternion);
      this.seatYaw = -Math.atan2(-fwd.x, -fwd.z);
      this.seatOffset.copy(head).applyAxisAngle(UP, this.seatYaw).negate();
    } else {
      this.seatYaw = 0;
      this.seatOffset.set(0, -CONFIG.desktop.eyeHeight, 0);
    }
    this.seatOffset0.copy(this.seatOffset);
  }

  /** Getting out: you stand beside the driver's door, looking the way you were. */
  private standUp(pose: Posed): void {
    this.seated = false;
    this.measureStand = true;
    this.lean = 0;
    this.leanWant = false;
    this.interaction.releaseAll();
    this.cabActive = null;
    this.cabLabel = null;
    const exit = designToWorld(pose, this.riding ? this.T.exitPassenger : this.T.exit);
    const fwd = new THREE.Vector3(0, 0, -1).applyQuaternion(new THREE.Quaternion(...pose.quat));
    const yaw = Math.atan2(-fwd.x, -fwd.z);
    this.loco.position.set(exit[0], groundHeight(exit[0], exit[2]), exit[2]);
    this.loco.settle();
    this.loco.walk(0, 0, [], 1);
    // In VR the rig is turned to face the way she faces. On desktop the rig is never turned:
    // the mouse's own heading does all of it (set just below), and W A S D walk along that. A
    // turned rig there swung the view round but not the keys, so after getting out W no
    // longer walked the way you were looking (the owner, 10 Nov 2026).
    this.loco.yaw = this.renderer.xr.isPresenting ? yaw + this.seatYaw : 0;
    this.desktop.setLook(yaw + this.desktop.lookYaw, this.desktop.lookPitch);
    this.rig.head.position.set(0, 0, 0);
    this.rig.head.quaternion.identity();
    this.rig.root.position.set(0, 0, 0);
    this.rig.carrier.quaternion.identity();
  }

  /** The rig rides with her: its origin at the driver's eye, your view loosely coupled to her motion. */
  /** Leaning out of the driver's window: wanted (the key is down), and how far out the head is, 0..1. */
  private leanWant = false;
  private lean = 0;

  private placeOnSeat(pose: Posed, dt: number, inXR: boolean): void {
    const q = new THREE.Quaternion(...pose.quat);
    // Desktop: leaning out of the window while the key is held (in VR you lean yourself).
    this.lean = clamp(this.lean + ((this.leanWant && !inXR ? 1 : -1) * dt) / this.T.leanOut.time, 0, 1);
    const ease = this.lean * this.lean * (3 - 2 * this.lean);
    const L = this.T.leanOut.offset;
    const seatEye: readonly number[] = this.riding ? this.T.passengerEye : this.T.driverEye;
    // (Out of her own side's window: the driver leans left, the passenger right.)
    const side = this.riding ? -1 : 1;
    const eyeWorld = new THREE.Vector3(...designToWorld(pose, [seatEye[0] + side * L[0] * ease, seatEye[1] + L[1] * ease, seatEye[2] + L[2] * ease]));
    this.rig.carrier.quaternion.copy(q);
    this.rig.carrier.position.copy(eyeWorld);
    this.rig.root.rotation.set(0, this.seatYaw, 0);
    this.rig.root.position.copy(this.seatOffset);
    const look = this.pad.stick('right');
    const lookRate = CONFIG.gamepad.lookRate * dt;
    // The controller's View button: the cab, from behind, round her, a fly-past, and the cab again
    // (player/seatCamera.ts; the driving games' camera button). Round her, the right stick swings
    // the camera instead of turning your head.
    if (inXR) this.seatCam.reset();
    else if (this.pad.pressed('back')) {
      if (this.seatCam.view === 'inside' && !this.seatBehind) this.seatBehind = true;
      else {
        this.seatBehind = false;
        this.seatCam.cycle();
      }
      const view = this.seatCam.view;
      this.say(view === 'orbit' ? 'Camera: round her · right stick swings it · hold the right stick in and push it up / down to zoom (or RT / LT)' : view === 'flyby' ? 'Camera: fly-past (she passes it) · hold the right stick in, RT / LT zoom' : this.seatBehind ? 'Camera: from behind · hold the right stick in, RT / LT nearer, further' : 'Camera: in the cab');
    }
    const outsideView = this.seatCam.view !== 'inside';
    // Round her, the right stick held pressed in and pushed up or down zooms the camera in or out
    // (owner, 25 Nov 2026: change set 262), so the triggers stay the pedals while you zoom; its up
    // and down then don't swing the camera.
    const stickZoom = this.seatCam.view === 'orbit' && this.pad.down('rs');
    this.seatCamStick.x = outsideView ? look.x : 0;
    this.seatCamStick.y = outsideView && !stickZoom ? look.y : 0;
    if (stickZoom) this.seatCam.zoomBy(look.y, dt);
    const zoomIn = (this.pad.value('rt') > 0.1 ? 1 : 0) - (this.pad.value('lt') > 0.1 ? 1 : 0);
    if (outsideView && this.pad.down('rs')) this.seatCam.zoomBy(zoomIn, dt);
    // (The view from behind, O, likewise.)
    else if (this.behind && this.pad.down('rs')) this.zoomBehind(-zoomIn * dt);
    if (!inXR) this.desktop.update(dt, { moveX: 0, moveY: 0, run: false, crouch: false, lookYaw: outsideView ? 0 : -look.x * lookRate, lookPitch: outsideView ? 0 : look.y * lookRate });
    const R = this.T.ride;
    // Desktop: rigid while the pointer is on a control, so it holds still under it.
    this.deskRigid = clamp(this.deskRigid + ((this.cabLabel ? 1 : -1) * dt) / R.desktopRigidTime, 0, 1);
    const coupling = inXR ? R.vrCoupling : R.desktopCoupling + (1 - R.desktopCoupling) * this.deskRigid;
    const outQ = new THREE.Quaternion();
    const offset = this.rideComfort.update(dt, coupling, q, eyeWorld.y, outQ);
    // In the root's frame (it carries the re-centring yaw): the rotation about the eye, and the offset.
    const rq = this.rig.root.quaternion;
    const rqi = rq.clone().invert();
    const hq = rqi.clone().multiply(outQ).multiply(rq);
    const eye = this.camera.position.clone();
    const up = new THREE.Vector3(0, offset, 0).applyQuaternion(q.clone().invert()).applyQuaternion(rqi);
    this.rig.head.quaternion.copy(hq);
    this.rig.head.position.copy(eye).sub(eye.clone().applyQuaternion(hq)).add(up);
  }

  /** In the seat: the cab's controls, the pedals, getting out. */
  /** In the passenger's seat (this frame). */
  private riding = false;

  /**
   * In a seat: the hands on the cab's controls. The passenger (owner, Nov 2026: "passengers
   * should be able to operate the controls too") works whatever their hands reach, the wheel,
   * the levers, the switches and the one-key shortcuts, as the driver does; only the PEDALS
   * are the driver's alone (they are under the driver's feet): in the passenger's seat the
   * triggers are only triggers, and W and S do not drive. If both work the same control, the
   * last to move it has it, as with two pairs of hands on one lever.
   */
  private driveFromSeat(t: TruckState, hands: Record<Handedness, HandSample>, inXR: boolean, dt: number, passenger = false): void {
    this.nearAnchor = null;
    if (inXR) {
      const frame = (h: Handedness): HandFrame => ({ tracked: hands[h].tracked, grip: hands[h].pos, ray: hands[h].ray, gripDown: hands[h].gripDown, gripPressed: hands[h].gripPressed, triggerDown: hands[h].triggerDown, triggerPressed: hands[h].triggerPressed, trigger: hands[h].trigger, thumbDown: hands[h].primaryDown });
      // The pointer is for a truck standing or crawling: under way the driver's triggers are only pedals. (The passenger's are always free.)
      this.interaction.rayOn = passenger || len3(t.vel[0], t.vel[1], t.vel[2]) < CONFIG.interaction.raySeatSpeed;
      const busy = this.interaction.updateXR({ left: frame('left'), right: frame('right') });
      // Grab-the-world in the seat: shift yourself in the cab with a free hand's grip.
      this.seatShift(hands, busy);
      // The driver's RIGHT STICK steers (owner, 15 Nov 2026: so you can lean out of the cab with
      // grab-to-move and still steer): where it is held is where the wheel is, as a controller's
      // stick; let go and the wheel comes back. Not while a hand is on the wheel itself.
      // (On a tank: a hand on either steering lever.)
      const steers = (c: unknown): boolean => !!c && (c === this.truck.steeringWheel || (this.truck.steerLevers as unknown[]).includes(c));
      const wheelInHand = HANDS.some((h) => steers(this.interaction.heldBy(h)));
      const stickSteer = !passenger && !wheelInHand && !this.gestures.ownsStick('right') ? this.xrInput.hands.right.stick[0] : 0;
      const dead = CONFIG.gamepad.deadzone;
      const steerBy = Math.abs(stickSteer) > dead ? (Math.sign(stickSteer) * Math.pow((Math.abs(stickSteer) - dead) / (1 - dead), CONFIG.gamepad.steerCurve)) : 0;
      // Either stick pushed left or right turns you in the seat by a step, about your own head
      // (owner: for squaring yourself up in your room); for the driver only the left, the right being the wheel.
      {
        const push = [this.xrInput.hands.left.stick[0], passenger ? this.xrInput.hands.right.stick[0] : 0].find((v, i) => Math.abs(v) > 0.6 && !this.gestures.ownsStick(i ? 'right' : 'left')) ?? 0;
        if (push && this.snapTurnLatch === 0) {
          const step = ((push > 0 ? -1 : 1) * CONFIG.locomotion.snapTurnDeg * Math.PI) / 180;
          const head = this.camera.position.clone();
          const was = head.clone().applyAxisAngle(UP, this.seatYaw);
          const now = head.clone().applyAxisAngle(UP, this.seatYaw + step);
          this.seatYaw += step;
          this.seatOffset.add(was).sub(now);
          this.seatOffset0.add(was).sub(now);
        }
        this.snapTurnLatch = push ? Math.sign(push) : 0;
      }
      // The triggers are the pedals (right accelerates, left brakes), unless that hand is on
      // a switch or button, where the trigger presses it instead.
      const pedal = (h: Handedness) => (hands[h].tracked && this.interaction.onControl(h)?.kind !== 'press' && hands[h].trigger >= 0.05 ? hands[h].trigger : 0);
      // (The stick's steering is sent while it is pushed, and once more as it comes back to the middle.)
      const steering = steerBy !== 0 || this.vrStickSteer;
      this.vrStickSteer = steerBy !== 0;
      if (!passenger) this.sendPedals(pedal('right'), pedal('left'), steering ? steerBy : null);
      // The wheel buzzes in the hand with the engine's work and with wheelspin.
      this.hapticClock += dt;
      if (this.hapticClock > 0.09) {
        this.hapticClock = 0;
        const H = this.T.haptics;
        const slip = Math.max(...t.wheels.map((w) => (w.contact ? Math.min(1, Math.abs(w.slip) / 3) : 0)));
        const strength = t.engine.running ? H.idle + H.load * t.engine.fuel + H.slip * slip : t.engine.cranking ? 0.2 : 0;
        for (const h of HANDS) if (strength > 0.02 && steers(this.interaction.heldBy(h))) this.xrInput.pulse(h, Math.min(1, strength), 60);
      }
      // X gets you out, as it got you in (owner, 15 Nov 2026: X "just a toggle to get you in and out of the cab").
      // (Not while that hand holds a car handbrake: its thumb button is then the lever's release.)
      const thumbFree = (h: Handedness) => !this.interaction.heldBy(h)?.usesThumb;
      if (hands.left.primaryPressed && thumbFree('left')) this.send('leave', 1);
      // A: the handbrake, the lever most reached for and in the big cabs the furthest from your hand
      // (docs/CONTROLS_PLAN.md 1). The lever still works by hand. Only the driver's.
      if (hands.right.primaryPressed && !passenger && thumbFree('right')) this.send('handbrake', t.handbrake ? 0 : 1);
      // The left stick's click re-centres you on the seat. (The readout and the old mechanic are on the menu, Y.)
      if (this.xrInput.wasPressed('left', XR_BUTTON.stick)) this.recentre(true);
      return;
    }
    // Desktop: an elastic hand (Workboat World's). The left button puts it on the lever or wheel
    // clicked, where it stays; the mouse then works that control (the right button held looks
    // round instead), and so do W A S D; the rest of the keys still drive.
    const k = this.keyboard;
    const ray = new THREE.Ray();
    this.camera.getWorldPosition(ray.origin);
    this.camera.getWorldDirection(ray.direction);
    const ax = (pos: KeyAction, neg: KeyAction, pressed: boolean) => ((pressed ? k.actionPressed(pos) : k.action(pos)) ? 1 : 0) - ((pressed ? k.actionPressed(neg) : k.action(neg)) ? 1 : 0);
    const move = { x: ax('right', 'left', false), y: ax('forward', 'back', false) };
    // (A hand put on a lever with the controller's A: the left stick then works the lever, as W A S D do.)
    if (this.cabActive) {
      const ls = this.pad.stick('left');
      move.x = clamp(move.x + ls.x, -1, 1);
      move.y = clamp(move.y + ls.y, -1, 1);
    }
    const step = { x: ax('right', 'left', true), y: ax('forward', 'back', true) };
    // (One hand on the mouse, as in Workboat World: the right button is for looking round, not a second hand.)
    this.cabActive = this.interaction.updateDesktop(this.aiming ? ray : null, { left: { pressed: this.mouse.leftPressed, down: this.mouse.left }, right: { pressed: false, down: false } }, move, step, dt);
    // The mouse works what the hand holds (the wheel left and right, a lever forward and back), unless the right button is down.
    const work = this.desktop.takeWork();
    this.interaction.deskNudge(work.dx, work.dy);
    this.cabLabel = this.interaction.desktopHoverLabel;
    const taken = this.cabActive?.keyAxes ?? { x: false, y: false };
    // Each shortcut is a key or a controller button (the scheme: README.md, F1).
    const did = (a: KeyAction): boolean => k.actionPressed(a) || (!!PAD_SEAT[a] && this.pad.pressed(PAD_SEAT[a]!));
    const holding = (a: KeyAction): boolean => k.action(a) || (!!PAD_SEAT[a] && this.pad.down(PAD_SEAT[a]!));
    // The wheel: A / D turn it at a rate, and it eases back when let go.
    const d = this.desk;
    const steerKeys = taken.x || passenger ? 0 : move.x;
    const stick = taken.x || passenger ? 0 : this.pad.stick('left').x;
    if (stick) {
      // The controller's stick is the wheel itself: where it is held is where the wheel is.
      d.steerTouched = true;
      d.steer = Math.sign(stick) * Math.pow(Math.abs(stick), CONFIG.gamepad.steerCurve);
    } else if (steerKeys) {
      d.steerTouched = true;
      d.steer = clamp(d.steer + steerKeys * CONFIG.desktop.keySteerRate * dt, -1, 1);
    } else if (d.steerTouched && !taken.x) {
      d.steer += (0 - d.steer) * Math.min(1, dt * 2.5);
      if (Math.abs(d.steer) < 0.005) d.steerTouched = false;
    } else {
      d.steer = t.steer;
      d.steerTouched = false;
    }
    // The pedals: W ramps the accelerator down, S is the foot brake.
    const go = !taken.y && move.y > 0;
    const stopping = !taken.y && move.y < 0;
    d.throttle = go ? Math.min(1, d.throttle + CONFIG.desktop.pedalRate * dt) : 0;
    // The controller's triggers are the pedals themselves.
    // (But while the right stick is held in, in an outside view, they zoom its camera.)
    const zooming = this.seatCam.view !== 'inside' && this.pad.down('rs');
    const trig = (b: PadButton): number => (!zooming && this.pad.value(b) > CONFIG.gamepad.triggerDead ? this.pad.value(b) : 0);
    if (!passenger) this.sendPedals(Math.max(d.throttle, trig('rt')), Math.max(stopping ? 1 : 0, trig('lt')), d.steerTouched ? d.steer : null);

    // The one-key shortcuts for the cab (each is also a lever or switch you can click).
    if (did('handbrake')) this.send('handbrake', t.handbrake ? 0 : 1);
    // (R, N, then her own box's gears.)
    const order = [-1, ...Array.from({ length: this.T.gearbox.gears.length - 1 }, (_, i) => i)];
    const gearStep = (did('gearUp') ? 1 : 0) - (did('gearDown') ? 1 : 0);
    if (gearStep) {
      const g = order[clamp(order.indexOf(t.gear) + gearStep, 0, order.length - 1)];
      if (g !== t.gear) this.send('gear', g);
    }
    if (did('range')) {
      if (t.gear !== 0 && Math.abs(t.speed) >= 0.6) this.say('The range lever only goes across in neutral, or stopped.');
      this.send('range', t.range >= 1 ? 0 : 1);
    }
    if (did('fourWD')) this.send('fourWD', t.fourWD ? 0 : 1);
    if (did('diffLock')) this.send('diffLock', t.diffLock ? 0 : 1);
    if (did('master')) this.send('master', t.master ? 0 : 1);
    if (did('lights')) {
      this.send('lights', t.lights ? 0 : 1);
      if (!t.lights && !t.master) this.say(`The lamps want the battery master switch on (${keyName('master')}).`);
    }
    if (did('workLights')) {
      if (!specOf(t).workLights) this.say('She has no work lights: the big trucks have them.');
      else {
        this.send('workLights', t.workLights ? 0 : 1);
        if (!t.workLights && !t.master) this.say(`The work lights want the battery master switch on (${keyName('master')}).`);
        else if (!t.workLights && t.lights && !CONFIG.workLights.ownLight) this.say('Work lights on: on this device they take the place of the headlamps. Off, the headlamps come back.');
      }
    }
    if (did('stop')) this.send('stop', t.stop ? 0 : 1);
    // A big truck's AIR lever (central tyre inflation), from the keys: each sets it, and again puts it back to hold.
    if (did('airDown')) this.send('ctis', t.ctis === -1 ? 0 : -1);
    if (did('airUp')) this.send('ctis', t.ctis === 1 ? 0 : 1);
    if (did('handThrottleUp')) this.send('handThrottle', Math.min(1, t.handThrottle + 0.25));
    if (did('handThrottleDown')) this.send('handThrottle', Math.max(0, t.handThrottle - 0.25));
    // THE CONTROLLER'S SECOND SET (owner, 22 Nov 2026, "modifiers, just like Farming Simulator"):
    // LB held with another button (player/gamepad.ts `combo`). The plain buttons keep the driving
    // games' layout; the things a driver needs now and then are on LB + a button (PAD_HELP lists them).
    const pad = this.pad;
    if (pad.combo('b')) this.send('master', t.master ? 0 : 1);
    if (pad.combo('x')) {
      this.send('lights', t.lights ? 0 : 1);
      if (!t.lights && !t.master) this.say('The lamps want the battery master switch on (LB + B).');
    }
    if (pad.combo('y')) this.send('stop', t.stop ? 0 : 1);
    if (pad.combo('up')) this.send('handThrottle', Math.min(1, t.handThrottle + 0.25));
    if (pad.combo('down')) this.send('handThrottle', Math.max(0, t.handThrottle - 0.25));
    // (LB + D-pad left / right teleport to another seat: desktopKeys. So the AIR lever is on LB and the stick clicks.)
    if (pad.combo('ls')) this.send('ctis', t.ctis === -1 ? 0 : -1);
    if (pad.combo('rs')) this.send('ctis', t.ctis === 1 ? 0 : 1);
    // The horn, held: H, or LB + RB.
    const horn = k.action('horn') || pad.comboDown('rb');
    if (horn !== this.keyHorn) {
      this.send('horn', horn ? 1 : 0);
      this.keyHorn = horn;
    }
    // Held keys: the starter (E, or LB + A held), the winch.
    const starter = holding('starter') || pad.comboDown('a');
    if (starter !== this.keyStarter) {
      if (starter && !t.master) this.say(`Nothing: the battery master switch is off (${keyName('master')}, or the switch left of the wheel).`);
      this.send('starter', starter ? 1 : 0);
      this.keyStarter = starter;
    }
    const winch = (holding('winchIn') ? 1 : 0) - (holding('winchOut') ? 1 : 0);
    if (winch !== this.keyWinch) {
      this.send('winch', winch);
      this.keyWinch = winch;
    }
    this.leanWant = holding('lean');
    if (did('lookAhead') && this.seatCam.view === 'inside') this.desktop.setLook(0, -0.12);
    // Stopped, the look stays where you left it; moving, it eases back to straight ahead (not with a hand on a control: the mouse works that).
    const moving = CONFIG.desktop.lookReturn.moving > 0 && Math.abs(t.speed) > CONFIG.desktop.lookReturn.moving;
    if (moving && this.seatCam.view === 'inside' && !this.interaction.deskHeld('left')) this.desktop.returnLook(dt, 0, CONFIG.desktop.lookReturn.pitch);
    // Q lets go of the controls; F gets out (docs/CONTROLS_PLAN.md). A controller's Y does both, as
    // the driving games' do: let go first, then out.
    if (k.actionPressed('putDown')) this.interaction.deskLetGoAll();
    if (k.actionPressed('board')) {
      this.interaction.deskLetGoAll();
      this.send('leave', 1);
    }
    if (this.pad.pressed('y') && !this.interaction.deskLetGoAll()) this.send('leave', 1);
  }
  private keyStarter = false;
  private keyHorn = false;
  private keyWinch = 0;

  /** Sends the pedals (and the keys' wheel) when they have changed. */
  private sendPedals(throttle: number, brake: number, steer: number | null): void {
    const s = this.sent;
    if (Math.abs(throttle - s.throttle) > 0.02 || (throttle === 0 && s.throttle !== 0)) {
      this.send('throttle', throttle);
      s.throttle = throttle;
    }
    if (Math.abs(brake - s.brake) > 0.02 || (brake === 0 && s.brake !== 0)) {
      this.send('brake', brake);
      s.brake = brake;
    }
    if (steer !== null && Math.abs(steer - s.steer) > 0.004) {
      this.send('steer', steer);
      s.steer = steer;
    }
  }

  /** Grab-the-world in the seat (VR): a free hand's grip shifts you in the cab, within reach of where you sat. */
  private seatShift(hands: Record<Handedness, HandSample>, busy: Record<Handedness, boolean>): void {
    const grabbing: Record<Handedness, THREE.Vector3 | null> = { left: null, right: null };
    for (const h of HANDS) if (hands[h].tracked && hands[h].gripDown && !busy[h]) grabbing[h] = this.rig.carrier.worldToLocal(hands[h].pos.clone());
    const g = this.seatGrab.update(grabbing);
    for (const h of HANDS) if (this.seatGrab.started[h]) this.xrInput.pulse(h, 0.3, 30);
    this.seatOffset.x += g.dx;
    this.seatOffset.y += g.dy;
    this.seatOffset.z += g.dz;
    const off = this.seatOffset.clone().sub(this.seatOffset0);
    const reach = CONFIG.locomotion.grab.seatReach;
    if (off.length() > reach) this.seatOffset.copy(this.seatOffset0).add(off.setLength(reach));
  }

  // ---- on foot -----------------------------------------------------------------------------------

  /** Things you can't walk through: the posts and trees, and the truck. */
  /** Whether you are under a truck's body (within its outline, a little in from its edge: CONFIG.desktop.lie.margin): no room to get up there. */
  private underTruck(): boolean {
    const me = this.loco.position;
    const M = CONFIG.desktop.lie.margin;
    for (const tr of Object.values(this.sim.state.trucks)) {
      if (len2(tr.pos[0] - me.x, tr.pos[2] - me.z) > 12) continue;
      const R = specOf(tr).body.rub;
      const d = worldToDesign(tr, [me.x, tr.pos[1], me.z]);
      if (Math.abs(d[0]) < R.half - M && d[2] > R.ends[0] + M && d[2] < R.ends[1] - M) return true;
    }
    return false;
  }

  private obstacles(pose: Posed): Obstacle[] {
    // (Only those near you: there are thousands of trees.)
    const out: Obstacle[] = [...obstaclesNear(this.loco.position.x, this.loco.position.z, 8)];
    // The truck: her cab and bed keep you out. Nothing stands round her front wheels, wings and
    // bumper, so you can step in beside the engine and lean over it (owner); on desktop the
    // engine itself is solid (you cannot lean, so you would walk through it), in VR not even
    // that; and climbed above her bonnet and bed (grab-the-world) nothing of her is in your way.
    const vr = this.renderer.xr.isPresenting;
    if (vr && this.loco.lift > CONFIG.locomotion.grab.over) return out;
    // (Up on her bed you are standing on her: her posts don't keep you off.)
    if (vr && this.vrBed) return out;
    // (Lying on your back you slide under her: her body is above you. Change set 238.)
    if (this.lieOn) return out;
    // (Down in the barn's pit, change set 284: she is over your head.)
    if (inPit(this.loco.position.x, this.loco.position.z, this.loco.feet)) return out;
    const B = specOf(pose).body;
    // (A post whose body is all off her is gone: you walk in among her frame. sim/parts.ts footPostStands.)
    const ts = this.truckState;
    for (let i = 0; i < B.footVR.length; i++) {
      if (ts && ts.spec === pose.spec && !footPostStands(ts, i)) continue;
      const p = designToWorld(pose, [0, 0, B.footVR[i]]);
      out.push({ x: p[0], z: p[2], r: B.footRadius });
    }
    if (!vr) {
      for (const z of B.footEngine.z) {
        const p = designToWorld(pose, [0, 0, z]);
        out.push({ x: p[0], z: p[2], r: B.footEngine.r });
      }
    }
    return out;
  }

  /**
   * Desktop: up on a truck's front wing (owner, 11 Nov 2026: desktop players "need the ability
   * to climb up on the wing and crouch down to get to areas"). Space beside her front climbs
   * up; there you can walk about over her front wings and bonnet, crouch (C) to lean down over
   * the engine; walking off her steps you down (Space jumps you onto her: see the jump below). She is followed if she moves.
   */
  private deskOn: string | null = null;
  /** Desktop: the truck whose bed you are standing on (`deskOn` too), or null (on her wing, or on the ground). */
  private deskBed: string | null = null;

  private climbDesktop(dt: number): void {
    const C = CONFIG.desktop.climb;
    const feet = this.loco.position;
    const where = (id: string) => {
      const tr = this.sim.state.trucks[id];
      if (!tr || tr.carried) return null;
      const d = worldToDesign(tr, [feet.x, groundHeight(feet.x, feet.z), feet.z]);
      const S = specOf(tr);
      return { tr, d, front: S.body.rub.ends[0], back: S.axles.front.z + C.behindAxle, half: S.body.rub.half };
    };
    // Her bed or deck (spec.loadFloor): up from behind her or beside it, onto its floor (owner, 20 Nov 2026:
    // "there's no way to jump onto the rear bed to take any of the stuff out").
    const floorOf = (id: string) => {
      const tr = this.sim.state.trucks[id];
      const F = tr && !tr.carried ? specOf(tr).loadFloor : null;
      if (!tr || !F) return null;
      return { tr, F, d: worldToDesign(tr, [feet.x, groundHeight(feet.x, feet.z), feet.z]) };
    };
    // THE JUMP (owner, 21 Nov 2026: "just have a jump button, and if you want to get up onto
    // something, you jump onto it"): Space, or a controller's X. Beside a truck's front wing or
    // her bed and facing it, the jump lands you up on it; anywhere else (up there too) it is a
    // hop. Walk off the edge to get down.
    const jumpPressed = (this.keyboard.actionPressed('jump') || this.pad.pressed('x')) && !this.seated && !this.burdened;
    const lookDir = this.camera.getWorldDirection(new THREE.Vector3());
    /** Whether a point on her (her design frame) is ahead of where you look (within about 70 degrees, on the level). */
    const facing = (tr: TruckState, d: readonly number[]): boolean => {
      const w = designToWorld(tr, [d[0], 0, d[2]]);
      const to = new THREE.Vector2(w[0] - feet.x, w[2] - feet.z);
      const ahead = new THREE.Vector2(lookDir.x, lookDir.z);
      return to.lengthSq() < 0.04 || ahead.lengthSq() < 1e-6 || to.normalize().dot(ahead.normalize()) > 0.35;
    };
    if (jumpPressed && this.deskOn) this.loco.jump();
    else if (jumpPressed) {
      {
        for (const id of Object.keys(this.sim.state.trucks)) {
          const b = floorOf(id);
          if (!b || Math.abs(b.d[0]) > b.F.x + C.near || b.d[2] < b.F.z[0] - 0.2 || b.d[2] > b.F.z[1] + C.near) continue;
          // (Inside its edge, where you stood beside it or at its tail.)
          const inside: [number, number, number] = [clamp(b.d[0], -b.F.x + 0.25, b.F.x - 0.25), 0, clamp(b.d[2], b.F.z[0] + 0.3, b.F.z[1] - 0.3)];
          if (!facing(b.tr, inside)) continue;
          const at = designToWorld(b.tr, inside);
          feet.x = at[0];
          feet.z = at[2];
          this.deskOn = this.deskBed = id;
          break;
        }
      }
      if (!this.deskOn) {
        for (const id of Object.keys(this.sim.state.trucks)) {
          const w = where(id);
          if (!w || w.d[2] < w.front - C.near || w.d[2] > w.back || Math.abs(w.d[0]) > w.half + C.near) continue;
          // On her: stepped in over the wing, a little inside her side.
          const inside = Math.sign(w.d[0] || 1) * Math.min(Math.abs(w.d[0]), w.half - 0.15);
          const onto: [number, number, number] = [inside, 0, Math.min(w.back - 0.1, Math.max(w.front + 0.2, w.d[2]))];
          if (!facing(w.tr, onto)) continue;
          this.deskOn = id;
          const at = designToWorld(w.tr, onto);
          feet.x = at[0];
          feet.z = at[2];
          break;
        }
      }
      // Nothing here to land on: a plain jump (CONFIG.locomotion.jump).
      if (!this.deskOn) this.loco.jump();
    }
    let lift = 0;
    if (this.deskOn && this.deskBed) {
      // On her bed: its floor under your feet; walked off its edge, down you get.
      const b = floorOf(this.deskBed);
      if (!b || Math.abs(b.d[0]) > b.F.x + 0.25 || b.d[2] < b.F.z[0] - 0.25 || b.d[2] > b.F.z[1] + 0.35) this.deskOn = this.deskBed = null;
      else lift = designToWorld(b.tr, [b.d[0], b.F.y, b.d[2]])[1] - groundHeight(feet.x, feet.z);
    } else if (this.deskOn) {
      const w = where(this.deskOn);
      const rig = this.rigs.get(this.deskOn);
      // Walked off her front, side or back: down you get.
      if (!w || !rig || w.d[2] < w.front - 0.1 || w.d[2] > w.back + 0.1 || Math.abs(w.d[0]) > w.half + 0.25) this.deskOn = null;
      else lift = designToWorld(w.tr, [w.d[0], rig.view.W.wing.front, w.d[2]])[1] - groundHeight(feet.x, feet.z);
    }
    // (Up and down in a moment, not at once.)
    const now = this.loco.lift;
    this.loco.pullUp(clamp(lift - now, -C.speed * dt, C.speed * dt));
  }

  /**
   * VR: standing on a truck's bed or deck (owner, 21 Nov 2026: "I can't get onto the bed of the truck. If I jump
   * close by, it's not a high enough jump ... I want to put it in the bed"). The A button (the jump) beside a bed,
   * or at her tail, lands you up on its floor; the floor is under your feet while you stand over it, and walking
   * off its edge brings you down. Anywhere else the jump is a hop.
   */
  private vrBed: string | null = null;

  private bedFloor(id: string): { tr: TruckState; F: NonNullable<ReturnType<typeof specOf>['loadFloor']>; d: readonly number[] } | null {
    const tr = this.sim.state.trucks[id];
    const F = tr && !tr.carried ? specOf(tr).loadFloor : null;
    if (!tr || !F) return null;
    const f = this.loco.position;
    return { tr, F, d: worldToDesign(tr, [f.x, groundHeight(f.x, f.z), f.z]) };
  }

  /** The jump button, beside a bed: up onto it. Returns whether it did. */
  private hopOntoBed(): boolean {
    if (this.vrBed) return false;
    const C = CONFIG.xr.bedHop;
    const feet = this.loco.position;
    let best: { id: string; d: number; inside: [number, number, number]; tr: TruckState } | null = null;
    for (const id of Object.keys(this.sim.state.trucks)) {
      const b = this.bedFloor(id);
      if (!b || Math.abs(b.d[0]) > b.F.x + C.near || b.d[2] < b.F.z[0] - C.near || b.d[2] > b.F.z[1] + C.near) continue;
      const inside: [number, number, number] = [clamp(b.d[0], -b.F.x + 0.3, b.F.x - 0.3), 0, clamp(b.d[2], b.F.z[0] + 0.3, b.F.z[1] - 0.3)];
      const away = len2(b.d[0] - inside[0], b.d[2] - inside[2]);
      if (!best || away < best.d) best = { id, d: away, inside, tr: b.tr };
    }
    if (!best) return false;
    const at = designToWorld(best.tr, best.inside);
    feet.x = at[0];
    feet.z = at[2];
    this.vrBed = best.id;
    return true;
  }

  /** Every frame in VR: the bed's floor under your feet, eased; off its edge, down you come. */
  private followVrBed(dt: number): void {
    if (!this.vrBed) return;
    const b = this.bedFloor(this.vrBed);
    const C = CONFIG.xr.bedHop;
    let want = 0;
    if (!b || Math.abs(b.d[0]) > b.F.x + 0.3 || b.d[2] < b.F.z[0] - 0.3 || b.d[2] > b.F.z[1] + 0.35) this.vrBed = null;
    else want = designToWorld(b.tr, [b.d[0], b.F.y, b.d[2]])[1] - groundHeight(this.loco.position.x, this.loco.position.z);
    this.loco.pullUp(clamp(want - this.loco.lift, -C.speed * dt, C.speed * dt));
  }

  /** How far the dug ground has your feet above or below the surveyed ground just now (m), eased. */
  private feetDug = 0;

  /**
   * HEAVY IN THE HANDS (docs/CONTROLS_PLAN.md 13; `CONFIG.inventory.heavyKg`, `heavyPace`): with
   * more than `heavyKg` of tools and supplies in your hands (a full jerry can, the batteries, the
   * jack) you walk slower and cannot run or jump. Reckoned from the world, so it is the same in VR.
   */
  private get burdened(): boolean {
    // (Off since change set 270, the owner: "I don't want that any of them slow down the player": `heavyKg` null.)
    const most = CONFIG.inventory.heavyKg;
    return most !== null && handsKg(this.sim.state, this.playerId) > most;
  }
  private get pace(): number {
    const heavy = this.burdened ? CONFIG.inventory.heavyPace : 1;
    // Pushing a field generator on its wheels (CONFIG.generator.wheels): only as fast as you can push it over this ground; not at all in a bog.
    // (Pushing a workshop crane: at her pace, sim/workCrane.ts.)
    const crane = (this.cranes?.pushing ? CONFIG.workCrane.pace / CONFIG.desktop.walkSpeed : 1) * (this.lieOn && !this.renderer.xr.isPresenting ? CONFIG.desktop.lie.pace : 1);
    // (The small one is carried, not pushed on wheels: change set 283.)
    const gen = Object.values(this.sim.state.parts).some((o) => o.kind === 'generator' && !isSmallGen(o) && o.where === 'held' && o.holder === this.playerId);
    if (!gen) return Math.min(heavy, crane);
    const me = this.loco.position;
    return Math.min(heavy, pushPace(groundSoftness(me.x, me.z), CONFIG.desktop.walkSpeed));
  }

  private walk(dt: number, inXR: boolean, pose: Posed): void {
    const obstacles = this.obstacles(pose);
    // THE JET SUIT (docs/JET_SUIT_PLAN.md): lit, or still in the air, its flight places you; on the ground lit, you stand.
    const jetOn = this.jetHands.lit || this.jetHands.airborne;
    if (jetOn) {
      // (While the headless checks fly it with `jetSim`, the frames only draw it where it got.)
      if (this.jetScripted ? this.jetHands.airborne : this.jetHands.fly(dt, this.loco.position, this.jetEnv)) {
        const jet = this.jetHands.jet!;
        const p = jet.pos;
        this.loco.airAt(p[0], p[1], p[2]);
        // (The arms' thrust twists you round (flight.ts): the rig turned about your head, as a snap
        // turn is, and the flight carried on from where that puts your feet.)
        if (jet.turned !== 0) {
          if (inXR) {
            const head = this.camera.getWorldPosition(this.jetTurnHead);
            this.loco.turnAbout(jet.turned, head.x, head.z);
            p[0] = this.loco.position.x;
            p[2] = this.loco.position.z;
          }
          jet.turned = 0;
        }
      }
      if (this.jetHands.said) {
        this.say(this.jetHands.said, 3);
        this.jetHands.said = null;
      }
    } else if (this.jetHands.spinning && !this.jetScripted) {
      // (Shut down on the ground: you walk again, while its turbines run down (their sound with them;
      // owner, 28 Nov 2026: "the sound doesn't spool down"). It comes off only once they have stopped.)
      this.jetHands.fly(dt, this.loco.position, this.jetEnv);
    }
    if (inXR && jetOn && this.jetHands.airborne) {
      // (In the air the sticks only snap-turn you: your arms fly you.)
      const right = this.xrInput.hands.right.stick;
      if (Math.abs(right[0]) > 0.6) {
        if (this.snapTurnLatch === 0) {
          this.loco.snapTurn(right[0] > 0 ? -1 : 1);
          this.snapTurnLatch = Math.sign(right[0]);
        }
      } else this.snapTurnLatch = 0;
    } else if (!inXR && jetOn) {
      // (Desktop, lit: the keys are its throttle and arms (app/jetSuitHands.ts); the mouse still turns you.)
      const rs = this.pad.stick('right');
      const rate = CONFIG.gamepad.lookRate * dt;
      this.desktop.update(dt, { moveX: 0, moveY: 0, run: false, crouch: false, lie: false, lookYaw: -rs.x * rate, lookPitch: rs.y * rate });
      this.crouchOn = this.lieOn = false;
    } else if (inXR) {
      // (Looking through the drone, the sticks fly it: your body stands where it stood.)
      if (!this.drone.view) this.walkVR(dt, obstacles);
    } else {
      if (this.keyboard.actionPressed('flyMode')) this.desktop.toggleFly();
      const k = this.keyboard;
      const ls = this.pad.stick('left');
      const rs = this.pad.stick('right');
      const rate = CONFIG.gamepad.lookRate * dt;
      // CROUCH, a toggle by default (owner, 22 Nov 2026: "crouch should be default as a toggle"):
      // C or the right stick's click once to crouch, again to stand; a jump stands you up. The
      // menu's Settings can make it a hold again (`deadiron.crouch`).
      // LYING DOWN (CONFIG.desktop.lie): its key, or a controller's LB + the right stick's click, lies
      // you on your back; again, or Jump, gets you up; Crouch gets you up to a crouch. Not up
      // while you are under a truck: there is no room.
      const lieKey = k.actionPressed('lie') || this.pad.combo('rs');
      const rsClick = this.pad.pressed('rs') && !this.pad.down('lb');
      const jumpKey = this.keyboard.actionPressed('jump') || this.pad.pressed('x');
      const crouchPress = k.actionPressed('crouch') || rsClick;
      const wasLying = this.lieOn;
      if (this.lieOn && (lieKey || jumpKey || crouchPress)) {
        if (this.underTruck()) this.say('No room to get up under her: slide out first.', 2);
        else {
          this.lieOn = false;
          this.crouchOn = crouchPress && !this.crouchHold;
        }
      } else if (lieKey && !this.deskOn) this.lieOn = true;
      const crouchKey = (k.action('crouch') || (this.pad.down('rs') && !this.pad.down('lb'))) && !wasLying;
      if (!wasLying && !this.crouchHold && crouchPress) this.crouchOn = !this.crouchOn;
      if (!wasLying && jumpKey) this.crouchOn = false;
      this.desktop.update(dt, {
        moveX: clamp((k.action('right') ? 1 : 0) - (k.action('left') ? 1 : 0) + ls.x, -1, 1) * this.pace,
        moveY: clamp((k.action('forward') ? 1 : 0) - (k.action('back') ? 1 : 0) + ls.y, -1, 1) * this.pace,
        // (The left stick's click is the ping on foot: running is the stick pushed right over.)
        run: (k.action('fast') || len2(ls.x, ls.y) > CONFIG.gamepad.runStick) && !this.burdened && !this.lieOn,
        crouch: this.crouchHold ? crouchKey : this.crouchOn,
        lie: this.lieOn,
        lookYaw: -rs.x * rate,
        lookPitch: rs.y * rate,
      });
      if (this.desktop.mode === 'walk') {
        // Up on her wing her posts don't keep you off: you are standing on her.
        this.loco.walk(this.desktop.walk.x, this.desktop.walk.z, this.deskOn ? obstaclesNear(this.loco.position.x, this.loco.position.z, 8) : obstacles, dt);
        // (Lying, or getting up this frame, Jump is only getting up: no hop, no climbing onto her.)
        if (!wasLying && !this.lieOn) this.climbDesktop(dt);
      }
    }
    // (The free camera sent somewhere by `view` is in world coordinates, not at your feet.)
    if (this.desktop.mode !== 'fly') this.viewWorld = false;
    if (this.viewWorld && !inXR) this.rig.carrier.position.set(0, 0, 0);
    else {
      this.rig.carrier.position.copy(this.loco.position);
      // Your feet go down into ruts and up over the mud beside them (the ground as the
      // wheels have left it, under your head), eased so that stepping across one is not a jolt.
      const ease = CONFIG.dig.feetEase;
      if (ease > 0) {
        const head = this.camera.getWorldPosition(new THREE.Vector3());
        const want = (this.client ? this.client.dig : this.sim.dig).heightAt(head.x, head.z);
        this.feetDug += (want - this.feetDug) * Math.min(1, dt / ease);
        this.rig.carrier.position.y += this.feetDug;
      }
    }
    this.rig.carrier.quaternion.identity();
    this.rig.root.position.set(0, this.seatedLift(inXR, dt), 0);
    this.rig.root.rotation.set(0, this.loco.yaw, 0);
    this.rig.head.position.set(0, 0, 0);
    this.rig.head.quaternion.identity();
  }

  /**
   * VR on foot, playing seated in real life: how far you are lifted so your eyes are at a
   * standing person's height (CONFIG.xr.seated). Measured when you get out or put the headset
   * on, not all the time, so that crouching is still crouching.
   */
  private standLift = 0;
  private measureStand = true;
  private stoodFor = 0;
  private seatedLift(inXR: boolean, dt: number): number {
    const S = CONFIG.xr.seated;
    if (!inXR) {
      this.measureStand = true;
      return 0;
    }
    // (The head's height above your real floor: the camera within the rig.)
    const eye = this.camera.position.y;
    if (this.measureStand && eye > 0.3) {
      this.measureStand = false;
      this.standLift = eye < S.seatedBelow ? S.standEye - eye : 0;
      this.stoodFor = 0;
    }
    // Stood up for real: no more lift.
    if (this.standLift > 0 && eye + this.standLift > S.standEye + S.stoodUp) {
      this.stoodFor += dt;
      if (this.stoodFor > S.stoodFor) this.standLift = Math.max(0, S.standEye - eye);
    } else this.stoodFor = 0;
    return this.standLift;
  }

  private headYaw(): number {
    const f = this.camera.getWorldDirection(new THREE.Vector3());
    return Math.atan2(-f.x, -f.z);
  }

  private walkVR(dt: number, obstacles: Obstacle[]): void {
    const L = CONFIG.locomotion;
    // A hand making a gesture has its stick to itself (player/handGesture.ts).
    const left = this.gestures.ownsStick('left') ? ([0, 0] as const) : this.xrInput.hands.left.stick;
    const right = this.gestures.ownsStick('right') ? ([0, 0] as const) : this.xrInput.hands.right.stick;
    // Grab-the-world: a free hand's grip pulls you along, up or down.
    const grabbing: Record<Handedness, THREE.Vector3 | null> = { left: null, right: null };
    for (const h of HANDS) {
      if (!this.xrInput.isDown(h, XR_BUTTON.grip) || this.hookHand === h || (this.outside.onControl(h) && !this.outside.pointing(h)) || this.gestures.gesturing(h)) continue;
      const p = new THREE.Vector3();
      if (this.controllers.worldPosition(h, p) && !this.nearHook(p) && !this.shelves?.wants(p) && !this.toolkit.wants(this.toolCtx(), h, p) && !this.kit.wants(this.kitCtx(), h, p) && !this.parts.wants(this.kitCtx(), h, p)) grabbing[h] = p;
    }
    const g = this.worldGrab.update(grabbing);
    for (const h of HANDS) if (this.worldGrab.started[h]) this.xrInput.pulse(h, 0.3, 30);
    if (g.turn) this.loco.turnAbout(g.turn, g.pivotX, g.pivotZ);
    if (g.dy) this.loco.pullUp(g.dy);
    // Climbed up (hand over hand): you stay up while a hand has hold, or while you are over a
    // truck (on her cab, her bonnet, her bed); let go anywhere else and you come down again.
    {
      const G = CONFIG.locomotion.grab;
      if (this.loco.lift > G.highest && !grabbing.left && !grabbing.right) {
        const feet = this.camera.getWorldPosition(new THREE.Vector3());
        const over = Object.values(this.sim.state.trucks).some((tr) => [-2.6, -1.3, 0, 1.3, 2.6].some((z) => {
          const p = designToWorld(tr, [0, 0, z]);
          return len2(p[0] - feet.x, p[2] - feet.z) < G.near;
        }));
        if (!over) this.loco.pullUp(Math.max(-G.fall * dt, G.highest - this.loco.lift));
      }
    }
    // Left stick walks, the way the head faces.
    let dx = g.dx;
    let dz = g.dz;
    const mag = len2(left[0], left[1]);
    if (mag > L.stickDeadzone) {
      const run = this.xrInput.isDown('left', XR_BUTTON.stick) && !this.burdened ? L.runMultiplier : this.pace;
      const yaw = this.headYaw();
      const speed = L.stickSpeed * run * Math.min(1, (mag - L.stickDeadzone) / (1 - L.stickDeadzone));
      const ux = left[0] / mag;
      const uy = -left[1] / mag;
      dx += (-Math.sin(yaw) * uy + Math.cos(yaw) * ux) * speed * dt;
      dz += (-Math.cos(yaw) * uy - Math.sin(yaw) * ux) * speed * dt;
    }
    // Grab-the-world is never stopped by anything (owner, 11 Nov 2026: "there shouldn't be any
    // collision physics blocking the VR player from that grab to move motion"): a hand's pull
    // goes through the truck, and anything you are already inside (pulled in by hand) doesn't
    // push you back out; the stick still won't walk you into something new.
    const pulling = !!(grabbing.left || grabbing.right);
    const here = this.loco.position;
    const free = pulling ? [] : obstacles.filter((o) => len2(here.x - o.x, here.z - o.z) >= o.r + 0.35);
    // A on the right controller jumps; the right stick pulled back and held crouches (CONFIG.locomotion.jump, crouch).
    // (A was the pointer's until 21 Nov 2026: the owner moved the pointer to the right stick held in.)
    // (Carrying more than `inventory.heavyKg`: no jump, and no hop up onto a bed either.)
    // LYING DOWN (CONFIG.locomotion.lie): the stick held back on past the crouch lies you down, and
    // you stay down with it let go; pulled back again, or a jump, you get up (not under a truck).
    const back = right[1] > L.crouch.stickBack && Math.abs(right[0]) < 0.5;
    const jumpNow = this.xrInput.wasPressed('right', XR_BUTTON.primary);
    if (!back) this.stickBackFresh = true;
    this.stickBackFor = back && this.stickBackFresh ? this.stickBackFor + dt : 0;
    if (this.lieOn && ((back && this.stickBackFresh) || jumpNow)) {
      this.stickBackFresh = false;
      if (this.underTruck()) this.say('No room to get up under her: slide out first.', 2);
      else this.lieOn = false;
    } else if (!this.lieOn && this.stickBackFor > L.lie.after) {
      this.lieOn = true;
      this.stickBackFresh = false;
    }
    if (jumpNow && !this.lieOn && !this.burdened && !this.hopOntoBed()) this.loco.jump();
    // (How far down lying is: your head's height over your feet now, less where your eyes go.)
    const headUp = this.camera.getWorldPosition(new THREE.Vector3()).y - this.loco.position.y;
    this.loco.crouch(back && this.stickBackFresh, dt, this.lieOn ? Math.max(L.crouch.depth, headUp - L.lie.eye) : 0);
    this.loco.walk(dx, dz, free, dt);
    this.followVrBed(dt);
    // Right stick: left / right snap turns; forward aims a teleport, letting go makes it; back, held, crouches.
    const aiming = right[1] < -L.teleport.stickForward && Math.abs(right[0]) < 0.5;
    if (aiming) this.aimTeleport();
    else {
      if (this.teleportAim) {
        // Arrive with your head over the mark.
        const head = this.camera.getWorldPosition(new THREE.Vector3());
        this.loco.position.x += this.teleportAim.x - head.x;
        this.loco.position.z += this.teleportAim.z - head.z;
        this.loco.settle();
        this.loco.walk(0, 0, obstacles, 1);
        this.xrInput.pulse('right', 0.4, 40);
      }
      this.teleportAim = null;
      this.teleportMark.visible = this.teleportArc.visible = false;
      if (Math.abs(right[0]) > 0.6) {
        if (this.snapTurnLatch === 0) {
          this.loco.snapTurn(right[0] > 0 ? -1 : 1);
          this.snapTurnLatch = Math.sign(right[0]);
        }
      } else this.snapTurnLatch = 0;
    }
  }

  /** The teleport's arc from the right hand: where it lands is where you'd go. */
  private aimTeleport(): void {
    const TP = CONFIG.locomotion.teleport;
    const ray = new THREE.Ray();
    this.teleportAim = null;
    this.teleportMark.visible = this.teleportArc.visible = false;
    if (!this.controllers.worldRay('right', ray)) return;
    const p = ray.origin.clone();
    const v = ray.direction.clone().multiplyScalar(TP.speed);
    const pts = this.teleportArc.geometry.attributes.position as THREE.BufferAttribute;
    const h = 0.05;
    let landed = false;
    for (let i = 0; i < pts.count; i++) {
      pts.setXYZ(i, p.x, p.y, p.z);
      if (landed) continue;
      for (let k = 0; k < 2 && !landed; k++) {
        v.y -= 9.81 * h;
        p.addScaledVector(v, h);
        if (p.y <= groundHeight(p.x, p.z)) landed = true;
      }
    }
    pts.needsUpdate = true;
    const start = this.camera.getWorldPosition(new THREE.Vector3());
    if (!landed || len2(p.x - start.x, p.z - start.z) > TP.range || !inField(p.x, p.z, 2)) return;
    this.teleportAim = new THREE.Vector3(p.x, groundHeight(p.x, p.z), p.z);
    this.teleportMark.position.copy(this.teleportAim).y += 0.04;
    this.teleportMark.visible = this.teleportArc.visible = true;
  }


  private nearHook(hand: THREE.Vector3): boolean {
    return !!this.hookNear(hand, CONFIG.interaction.grabRadius + 0.12);
  }

  /**
   * Every truck's winch hook that is not in someone's hand: whose, and where it is drawn. Not only
   * the focus truck's: standing at a casualty she is the nearest truck, while the hook on her is
   * the winching truck's (owner, 20 Nov 2026: "I can't unhook anything that's hooked on").
   */
  private hooks(): { truck: string; at: THREE.Vector3; anchored: boolean }[] {
    const out: { truck: string; at: THREE.Vector3; anchored: boolean }[] = [];
    for (const [id, rig] of this.rigs) {
      const tr = this.sim.state.trucks[id];
      if (!tr || tr.winch.hook === 'held' || !rig.view.group.visible) continue;
      out.push({ truck: id, at: rig.view.hook.getWorldPosition(new THREE.Vector3()), anchored: tr.winch.hook === 'anchored' });
    }
    return out;
  }

  /** The nearest hook to `p` within `reach` (m), or null. */
  private hookNear(p: THREE.Vector3, reach: number): { truck: string; at: THREE.Vector3; anchored: boolean } | null {
    let best: { truck: string; at: THREE.Vector3; anchored: boolean } | null = null;
    for (const h of this.hooks()) if (h.at.distanceTo(p) < reach && (!best || h.at.distanceTo(p) < best.at.distanceTo(p))) best = h;
    return best;
  }

  /**
   * Everything the hook in your hand could go on: the posts and trees, and the tow points of
   * every truck but the one whose winch it is (her tow hooks, her sides, her roof's edges).
   */
  private hookTargets(): { id: string; at: Vec3 }[] {
    // (Every post and tree within reach of where you stand: the plantation's too.)
    const out = anchorsNear(this.loco.position.x, this.loco.position.z, CONFIG.kit.anchorNear).map((a) => ({ id: a.id, at: anchorPoint(a) }));
    // (Her own tow hooks too, once the cable is through a snatch block: a double line. And not the tree the block is on.)
    const via = this.sim.state.trucks[this.focusId]?.winch.via;
    for (const tr of Object.values(this.sim.state.trucks)) if (tr.id !== this.focusId || via) out.push(...towPoints(tr));
    // (A crane's hook also goes on the lifting eye of a part lying about or on a truck's floor: an engine. Run 2, P7.)
    if (this.sim.state.trucks[this.focusId]?.jib) out.push(...partEyes(this.sim.state));
    const strapped = via ? this.sim.state.kit[via.strap]?.anchor : null;
    return strapped ? out.filter((a) => a.id !== strapped) : out;
  }

  /** The rigged strap whose snatch block is within `reach` of `p` (the hook in your hand), or null. */
  private blockNear(p: THREE.Vector3, reach: number): { id: string; at: Vec3 } | null {
    let best: { id: string; at: Vec3 } | null = null;
    let bd = reach;
    for (const k of Object.values(this.sim.state.kit ?? {})) {
      const at = blockAt(k);
      if (!at) continue;
      const d = len3(p.x - at[0], p.y - at[1], p.z - at[2]);
      if (d < bd) [best, bd] = [{ id: k.id, at }, d];
    }
    return best;
  }
  /** Desktop, carrying the hook: the snatch block you are looking at, if any (a click passes the cable through it). */
  private nearBlock: { id: string; at: Vec3 } | null = null;

  /** The anchor within the hook's reach of a point, nearest first (null: none). */
  private anchorNear(p: THREE.Vector3, reach: number): string | null {
    let best: string | null = null;
    let bd = reach;
    for (const a of this.hookTargets()) {
      const d = len3(p.x - a.at[0], p.y - a.at[1], p.z - a.at[2]);
      if (d < bd) [best, bd] = [a.id, d];
    }
    return best;
  }

  /** On foot: climbing in, and the winch hook in your hand. */
  private onFoot(t: TruckState, hands: Record<Handedness, HandSample>, inXR: boolean, pose: Posed): void {
    const door = new THREE.Vector3(...designToWorld(pose, this.T.doors.driver));
    const feet = inXR ? this.camera.getWorldPosition(new THREE.Vector3()) : this.loco.position;
    // By the driver's door you climb into the driver's seat if it is free; by the other door, into the passenger's.
    const otherDoor = new THREE.Vector3(...designToWorld(pose, this.T.doors.passenger));
    // (Whichever door you are nearer; if that seat is taken, the other one if you can reach it.)
    const toDriver = len2(feet.x - door.x, feet.z - door.z);
    const toPassenger = len2(feet.x - otherDoor.x, feet.z - otherDoor.z);
    const driverFree = !t.driver && toDriver < this.T.boardReach;
    const passengerFree = !t.passenger && toPassenger < this.T.boardReach;
    const asDriver = driverFree && (toDriver <= toPassenger || !passengerFree);
    const asPassenger = !asDriver && passengerFree;
    // (Not from down in the barn's pit, change set 284: her doors are over your head.)
    const canBoard = (asDriver || asPassenger) && !inPit(this.loco.position.x, this.loco.position.z, this.loco.feet);
    const boardAs = asDriver ? 'board' : 'boardPassenger';
    this.boardingAs = asPassenger ? 'passenger' : 'driver';
    this.nearAnchor = null;
    this.interaction.releaseAll();
    this.cabActive = null;
    this.cabLabel = null;
    // The hook has left our hand (hooked on, put down, pulled away by the cable). Our own
    // "take it" needs a tick to reach the simulation, so give it a moment first.
    const now = performance.now() / 1000;
    if (t.winch.hook !== 'held' && now - this.hookTakenAt > 0.4) {
      this.hookHand = null;
      this.hookDesktop = false;
    }
    // Tools and supplies: taking them, carrying them, using them on her.
    const toolHand = (h: Handedness): ToolHand => {
      const grip = hands[h].tracked ? this.controllers.grips[h] : null;
      return { tracked: hands[h].tracked, pos: hands[h].pos, quat: grip ? grip.getWorldQuaternion(new THREE.Quaternion()) : new THREE.Quaternion(), gripDown: hands[h].gripDown, gripPressed: hands[h].gripPressed, triggerPressed: hands[h].triggerPressed, triggerDown: hands[h].triggerDown, grip };
    };
    // The hot bar's keys (CONFIG.inventory.hotbar, 1-based into it); 1 empties your hands, 4 is the drone's (change set 281).
    const hotCodes = CONFIG.inventory.hotbar;
    let digit = this.yardCaptured ? 0 : hotCodes.findIndex((c) => this.keyboard.wasPressed(c) && !(c === 'Digit0' && this.drone.view)) + 1;
    const emptyHands = !this.yardCaptured && !inXR && this.keyboard.wasPressed('Digit1');
    // The controller's bumpers step through the backpack: multimeter, spanner, oil, foot pump, screwdriver, nothing.
    const stepTool = (this.pad.pressed('rb') ? 1 : 0) - (this.pad.pressed('lb') ? 1 : 0);
    if (stepTool && !inXR) {
      // (Along the hot bar's keys that hold something, and empty hands between the last and the first.)
      const inv = this.toolkit.inventory;
      const slots = inv.hot.map((_, k) => k).filter((k) => inv.entry(this.sim.state, this.playerId, k));
      const mine = Object.values(this.sim.state.items).find((it) => it.place === 'held' && it.holder === this.playerId);
      const at = mine ? slots.findIndex((k) => inv.hot[k] === mine.kind || inv.hot[k] === mine.id) : -1;
      const n = slots.length + 1;
      const next = (((at + 1 + stepTool) % n) + n) % n; // 0 is empty hands
      digit = next === 0 ? (at >= 0 ? slots[at] + 1 : 0) : slots[next - 1] + 1;
    }
    // The barn's shelves first (app/shelves.ts): taking off them, putting back, loading a truck.
    if (this.shelves) {
      const r = this.shelves.update({
        state: this.sim.state,
        playerId: this.playerId,
        inXR,
        hands,
        camera: this.camera,
        click: !inXR && this.aiming && this.mouse.leftPressed,
        drop: !inXR && this.aiming && this.mouse.leftPressed,
        designOf: (id) => this.rigs.get(id)?.view.art ?? null,
        send: (control, value, extra) => this.send(control, value, extra),
      });
      for (const h of r.grips) hands[h].gripPressed = false;
      if (r.used) this.mouse.leftPressed = false;
    }
    // A crane's load guided by hand (app/loadGuide.ts; run 2, P7): with empty hands, before the tools and the parts.
    {
      const st = this.sim.state;
      const holds = (hand?: number): boolean =>
        Object.values(st.items).some((it) => it.place === 'held' && it.holder === this.playerId && (hand === undefined || it.hand === hand)) ||
        Object.values(st.parts ?? {}).some((o) => o.where === 'held' && o.holder === this.playerId && (hand === undefined || o.hand === hand));
      if (inXR) {
        const free = (h: Handedness): boolean => this.hookHand !== h && !holds(h === 'left' ? 0 : 1) && !this.toolkit.busy(this.toolCtx(), h) && !this.kit.busy(this.kitCtx(), h) && !this.parts.busy(this.kitCtx(), h);
        const used = this.loadGuide.updateXR(st, {
          left: { tracked: hands.left.tracked, pos: hands.left.pos, gripDown: hands.left.gripDown, gripPressed: hands.left.gripPressed, free: free('left') },
          right: { tracked: hands.right.tracked, pos: hands.right.pos, gripDown: hands.right.gripDown, gripPressed: hands.right.gripPressed, free: free('right') },
        });
        for (const h of used) hands[h].gripPressed = false;
      } else {
        const eye = this.camera.getWorldPosition(new THREE.Vector3());
        const look = this.camera.getWorldDirection(new THREE.Vector3());
        const free = this.aiming && !this.hookDesktop && !holds() && !this.kit.holding(this.kitCtx());
        if (this.loadGuide.updateDesk(st, eye, look, this.mouse.leftPressed && free, this.mouse.left, free)) this.mouse.leftPressed = false;
      }
    }
    // The workshop sheets (view/workshopGuide.ts): looked at on desktop, a click takes one down to read up close.
    if (!inXR) this.updateGuides();
    // A part on a work stand looked at on desktop (sim/stands.ts): R turns it round, Shift+R tips it over, whatever is in your hands.
    this.standHint = null;
    if (!inXR && !this.parts.holding(this.kitCtx())) {
      const o = this.aiming ? this.parts.standPartAimed(this.kitCtx()) : null;
      if (o) {
        const S = CONFIG.restore.stand;
        this.standHint = `R: turn the ${looseLabel(o).toLowerCase()} round     Shift+R: tip it over`;
        if (this.keyboard.wasPressed('KeyR')) {
          const tip = this.keyboard.isDown('ShiftLeft') || this.keyboard.isDown('ShiftRight');
          this.send('standTurn', 1, { ref: o.id, args: [o.yaw + (tip ? 0 : S.step), (o.roll ?? 0) + (tip ? S.step : 0)] });
        }
      }
    }
    // The parts washer (run 3, S3; sim/rebuild.ts): a part off a truck held in it comes clean.
    this.washHint = null;
    {
      const st = this.sim.state;
      const o = heldFit(st, this.playerId);
      if (o?.fit) {
        const w = new THREE.Vector3(...washerAt());
        const grimy = grimeOf(o.fit) > CONFIG.restore.wash.clean;
        if (inXR) {
          const hand = hands[o.hand === 0 ? 'left' : 'right'];
          if (hand.tracked && hand.pos.distanceTo(w) < CONFIG.restore.wash.reach && hand.triggerDown) this.send('wash', this.frameDt, { ref: o.id, args: [hand.pos.x, hand.pos.y, hand.pos.z] });
        } else {
          const eye = this.camera.getWorldPosition(new THREE.Vector3());
          const look = this.camera.getWorldDirection(new THREE.Vector3());
          if (this.aiming && w.distanceTo(eye) < 2.6 && (look.angleTo(w.clone().sub(eye)) * 180) / Math.PI < 18) {
            this.washHint = `Hold left click: wash the ${looseLabel(o).toLowerCase()} in the parts washer (${grimy ? 'grimy' : 'clean'})`;
            if (this.mouse.left) this.send('wash', this.frameDt, { ref: o.id, args: [w.x, w.y, w.z] });
            this.mouse.leftPressed = false;
          }
        }
      }
    }
    // HER KIT, LISTED (CONFIG.kit.list; owner, 22 Nov 2026: "getting it out the truck is hard"): the
    // truck beside you and her kit, for the Tab panel (desktop) and a row under the backpack's ring (VR).
    const near = kitNear(this.sim.state, this.loco.position.x, this.loco.position.z);
    this.toolkit.inventory.kitList = near;
    this.toolkit.inventory.stores = near ? storesNear(this.sim.state, this.loco.position.x, this.loco.position.z) : null;
    // (A picture for each part she carries, made once: App.itemIcon.)
    for (const o of this.toolkit.inventory.stores?.parts ?? []) {
      const key = `part:${o.kind}|${o.place}`;
      if (!this.toolkit.inventory.icons[key] && !this.iconsToMake.includes(key)) this.iconsToMake.push(key);
    }
    this.toolkit.storeTruck = near ? { id: near.truck, name: specOf(this.sim.state.trucks[near.truck]).name } : null;
    // (Pack up, K2: the menu's line beside her, with how many pieces come home and how many stay.)
    if (near) {
      const c = packUpCount(this.sim.state, near.truck, this.playerId);
      this.yard.packUp = { truck: near.truck, name: specOf(this.sim.state.trucks[near.truck]).name, home: c.home.length, stay: c.stay.length };
    } else this.yard.packUp = null;
    this.toolkit.inventory.kitTruckName = near ? specOf(this.sim.state.trucks[near.truck]).name : '';
    const ringKit = new Map<string, THREE.Vector3>();
    if (inXR && near) {
      const L = CONFIG.kit.list;
      const now = performance.now() / 1000;
      near.kinds.forEach((k, i) => {
        const p = this.toolkit.ringRow(i, near.kinds.length, L.ringRow, L.ringSpread, now);
        if (p) ringKit.set(k.id, p);
      });
    }
    this.kit.setRing(ringKit, this.toolkit.ringFacing);
    // A workshop crane's handle (app/craneHands.ts): taken and pushed before anything else is clicked.
    {
      const eyeAt = this.camera.getWorldPosition(new THREE.Vector3());
      const lookAt = this.camera.getWorldDirection(new THREE.Vector3());
      const feetAt = inXR ? eyeAt.clone() : this.loco.position.clone();
      const used = this.cranes.update({
        state: this.sim.state,
        playerId: this.playerId,
        inXR,
        eye: eyeAt,
        look: lookAt,
        feet: feetAt,
        hands: { left: toolHand('left'), right: toolHand('right') },
        taken: { left: this.hookHand === 'left' || this.toolkit.busy(this.toolCtx(), 'left'), right: this.hookHand === 'right' || this.toolkit.busy(this.toolCtx(), 'right') },
        click: !inXR && this.aiming && this.mouse.leftPressed,
        held: !inXR && this.mouse.left,
        seen: (p) => sight.seen(p),
      });
      if (used) this.mouse.leftPressed = false;
    }
    // A field generator's controls (app/generatorHands.ts): before the tools, the kit and the parts, so a
    // click on its cord or a lever, or a can poured into its filler, is the generator's.
    const genCtx = { state: this.sim.state, poseOf: (id: string) => this.parts.poseOfPart(this.kitCtx(), id) };
    const genUsed = this.gens.update({
      ...genCtx,
      playerId: this.playerId,
      inXR,
      camera: this.camera,
      hands: { left: toolHand('left'), right: toolHand('right') },
      taken: { left: this.hookHand === 'left' || (this.toolkit.busy(this.toolCtx(), 'left') && !this.gens.busy('left')), right: this.hookHand === 'right' || (this.toolkit.busy(this.toolCtx(), 'right') && !this.gens.busy('right')) },
      click: !inXR && this.aiming && this.mouse.leftPressed,
      held: !inXR && this.aiming && this.mouse.left,
      work: () => this.desktop.takeWork(),
      steady: this.pad.active || !!this.touch?.active,
      dt: this.frameDt,
    });
    // (Desktop: a generator control looked at, or its cord pulled, has the click; a can poured into it, the button.)
    const genHas = !inXR && (genUsed || !!this.gens.pulling || (!!this.gens.hint && this.gens.hint.includes('click')));
    if (genHas) this.mouse.leftPressed = false;
    // (A grip pressed with a piece of the recovery kit within reach is the kit's, not the backpack's.)
    const forTools = (h: Handedness): ToolHand => {
      const hand = toolHand(h);
      if (hand.gripPressed && (this.gens.busy(h) || this.gens.wants(genCtx, h, hand.pos))) hand.gripPressed = false;
      if (hand.gripPressed && !this.toolkit.busy(this.toolCtx(), h) && (this.kit.wants(this.kitCtx(), h, hand.pos) || this.parts.wants(this.kitCtx(), h, hand.pos))) hand.gripPressed = false;
      return hand;
    };
    const carryingHook = this.hookDesktop && !inXR;
    // (Carrying a piece of the recovery kit on desktop, the click and Q are the kit's.)
    // (Carrying a part off a truck likewise: the click and Q are the part's.)
    const kitInHand = !inXR && (this.kit.holding(this.kitCtx()) || this.parts.holding(this.kitCtx()));
    const partInHand = !inXR && this.parts.holding(this.kitCtx());
    let toolUsed = carryingHook
      ? false
      : this.toolkit.update({
          ...this.toolCtx(),
          // (GE2: a generator's socket in the world, for a power tool's lead.)
          genSocket: (gen: string, k: number) => {
            const pose = this.parts.poseOfPart(this.kitCtx(), gen);
            // (The small one's sockets are on its own panel: change set 283.)
            const small = isSmallGen(this.sim.state.parts[gen]);
            const sockets = small ? SMALL_WORKS.sockets : GEN_WORKS.sockets;
            return pose ? new THREE.Vector3(...sockets[Math.min(k, sockets.length - 1)]).applyMatrix4(genFrame(pose, undefined, small)) : null;
          },
          truck: t,
          inXR,
          hands: { left: forTools('left'), right: forTools('right') },
          click: !inXR && !kitInHand && this.aiming && this.mouse.leftPressed,
          held: !inXR && !kitInHand && !genHas && this.aiming && this.mouse.left,
          // (Left click works what is in your hand where you look; at the ground it puts it down there.)
          toolKey: inXR || kitInHand ? 0 : digit,
          emptyHands,
          pack: inXR
            ? undefined
            : {
                toggle: !this.yardCaptured && this.keyboard.wasPressed('Tab'),
                up: this.toolkit.inventory.open && ['KeyW', 'KeyA', 'ArrowUp', 'ArrowLeft'].some((c) => this.keyboard.wasPressed(c)),
                down: this.toolkit.inventory.open && ['KeyS', 'KeyD', 'ArrowDown', 'ArrowRight'].some((c) => this.keyboard.wasPressed(c)),
                take: this.toolkit.inventory.open && this.keyboard.wasPressed('Enter'),
                shut: this.keyboard.wasPressed('Escape'),
              },
          hinges: this.truck.hinges(),
          wheel: inXR || kitInHand ? 0 : this.wheelNotch(),
          outfit: this.outfit,
          // (Q, a controller's B: put it away. The right button only looks round: docs/RESCUE_KIT_EASE_PLAN.md 6.4.)
          putDown: !inXR && !kitInHand && !this.yardCaptured && !this.outside.deskHeld('left') && (this.keyboard.actionPressed('putDown') || this.pad.pressed('b')),
          dt: this.frameDt,
          surfaceAt: (from, dir, reach) => this.surfaceAt(from, dir, reach),
          partMesh: (id) => this.partsView.meshOf(id),
          paintStep: inXR || this.standHint || kitInHand || this.yardCaptured || !this.keyboard.actionPressed('paintColour') ? 0 : this.keyboard.isDown('ShiftLeft') || this.keyboard.isDown('ShiftRight') ? -1 : 1,
          // (The colour card: a swatch looked at must be seen, nothing in front of it.)
          cardAt: (from, dir, reach) => {
            const pick = this.colourCard?.pick(from, dir, reach) ?? null;
            return pick && (!dir || sight.seen(this.colourCard!.mesh.position)) ? pick : null;
          },
          truckAt: (from, dir, reach) => this.truckAt(from, dir, reach),
          // (The pressure washer, effects FX1: its jet drawn as the splash's drops, and the truck it meets washed.)
          hose: (from, dir, hit, dt) => {
            // (The jet as a sheet of water, view/washJet.ts; with nothing met within its reach, the ground may stop it.)
            let to = hit ? new THREE.Vector3(...hit.where) : null;
            if (!to) {
              // (Stepped along it a hand's width at a time: where it first goes below the ground.)
              for (let d = 0.1; d <= CONFIG.wash.reach; d += 0.1) {
                const p = from.clone().addScaledVector(dir, d);
                if (p.y <= groundHeight(p.x, p.z)) {
                  to = p;
                  break;
                }
              }
            }
            this.washJet.spray(from, dir, to);
            if (hit) this.rigs.get(hit.truck)?.view.washAt(new THREE.Vector3(...hit.design), dt);
          },
          mapKey: !inXR && !this.yardCaptured && (this.keyboard.actionPressed('map') || this.pad.pressed('down')),
          // (A piece of kit looked at more squarely than a supply beside it takes the click: app/kitHands.ts `aimedOff`.)
          kitAim: inXR || kitInHand ? undefined : this.kit.aimedOff(this.kitCtx()),
          drone: { free: !this.drone.active, label: this.drone.state ? `Drone ${Math.round(this.drone.state.battery * 100)}%${this.drone.state.mode === 'home' ? ' (coming home)' : ' (0: home)'}` : 'Drone', inHand: this.droneDesk },
        });
    // What a restoration tool throws off, and its sound (change set 271: view/workEffects.ts, audio/toolAudio.ts).
    {
      const working = carryingHook ? null : this.toolkit.working;
      this.workFx.update(this.frameDt, working, null);
      if (this.audio) this.toolAudio ??= new ToolAudio(this.audio);
      this.toolAudio?.update(this.frameDt, working);
    }
    // A piece of her kit picked in the Tab panel: into your right hand, or (one in hand) back on her.
    const wanted = this.toolkit.kitWanted;
    this.toolkit.kitWanted = null;
    // (Her stowed supplies and equipment, and the parts on her floor: straight into your right hand, as if taken from her by hand.)
    if (wanted?.startsWith('stow:') && near && !carryingHook) this.send('itemTake', 1, { ref: wanted.slice(5), targetId: near.truck });
    if (wanted?.startsWith('part:') && near && !carryingHook) this.send('partTake', 1, { ref: wanted.slice(5), targetId: near.truck });
    const wantedPiece = wanted?.startsWith('kit:') ? this.sim.state.kit?.[wanted.slice(4)] : undefined;
    if (wantedPiece && !carryingHook) {
      if (wantedPiece.place === 'held' && wantedPiece.holder === this.playerId) {
        const back = near?.truck ?? (this.sim.state.trucks[wantedPiece.on] ? wantedPiece.on : null);
        if (back) this.send('kitStow', 1, { ref: wantedPiece.id, targetId: back });
      } else if (wantedPiece.place === 'stowed') this.send('kitTake', 1, { ref: wantedPiece.id });
    }
    // The recovery kit: planks and the shovel (app/kitHands.ts).
    if (!carryingHook) {
      const toolInHand = Object.values(this.sim.state.items).some((it) => it.place === 'held' && it.holder === this.playerId);
      const taken = (h: Handedness): boolean => this.hookHand === h || this.gens.busy(h) || this.toolkit.busy(this.toolCtx(), h) || (!!this.outside.onControl(h) && !this.outside.pointing(h));
      // (Q with the hand on one of her parts lets go of that, and puts nothing down: below.)
      // (Q, a controller's B: put away. Not the right button: it only looks round. Setting down is a click at the ground.)
      const putDown = !this.outside.deskHeld('left') && (this.keyboard.actionPressed('putDown') || this.pad.pressed('b'));
      // (Desktop: a part looked straight at is meant before a piece of kit near it: app/partHands.ts `aimed`.)
      const partAimed = !inXR && !this.kit.holding(this.kitCtx()) && this.parts.aimed(this.kitCtx());
      const kitUsed = this.kit.update({
        ...this.kitCtx(),
        inXR,
        hands: { left: toolHand('left'), right: toolHand('right') },
        taken: { left: taken('left') || this.parts.busy(this.kitCtx(), 'left'), right: taken('right') || this.parts.busy(this.kitCtx(), 'right') },
        click: !inXR && !partInHand && this.aiming && this.mouse.leftPressed && !toolUsed && !this.toolkit.hint,
        drop: !inXR && this.aiming && this.mouse.leftPressed,
        use: !inXR && this.aiming && this.mouse.leftPressed,
        turn: !inXR && kitInHand && this.keyboard.wasPressed('KeyR'),
        held: !inXR && this.mouse.left,
        putDown: !inXR && kitInHand && !partInHand && putDown,
        putBack: !inXR && kitInHand && !partInHand && !this.outside.deskHeld('left') && this.keyboard.actionPressed('putDown'),
        free: !toolInHand && !partInHand && !partAimed,
      });
      // (A piece taken from the backpack's ring in VR: the ring is put away, as when a tool is taken.)
      if (this.kit.tookFromRing) {
        this.toolkit.closeRing();
        this.kit.tookFromRing = false;
      }
      // Parts off the trucks (app/partHands.ts): after the tools and the kit.
      const partUsed = this.parts.update({
        ...this.kitCtx(),
        inXR,
        hands: { left: toolHand('left'), right: toolHand('right') },
        taken: { left: taken('left') || this.kit.busy(this.kitCtx(), 'left'), right: taken('right') || this.kit.busy(this.kitCtx(), 'right') },
        // (A locker door or her tailgate looked at takes the click, unless your hands are full with a part: then it goes over it, into her bed. Run 2, P8.)
        click: !inXR && this.aiming && this.mouse.leftPressed && !toolUsed && !kitUsed && !this.toolkit.hint && !this.kit.hint && (partInHand || !this.lockerDoorAimed()),
        drop: !inXR && this.aiming && this.mouse.leftPressed,
        putDown: !inXR && partInHand && putDown,
        turn: !inXR && partInHand && this.keyboard.wasPressed('KeyR') && !this.keyboard.isDown('ShiftLeft'),
        tip: !inXR && partInHand && this.keyboard.wasPressed('KeyR') && this.keyboard.isDown('ShiftLeft'),
        free: !toolInHand && !this.kit.holding(this.kitCtx()),
      });
      // (A locker door looked at is the click's, not the part round it: its line below says so.)
      if (!inXR && !partInHand && this.lockerDoorAimed()) this.parts.hint = null;
      toolUsed ||= kitUsed || partUsed || kitInHand;
    }
    this.rigging(inXR);
    if (inXR) {
      if (this.hookHand) {
        const h = hands[this.hookHand];
        if (!h.tracked) return;
        this.send('hookAt', 1, { args: [h.pos.x, h.pos.y, h.pos.z] });
        this.nearAnchor = this.anchorNear(h.pos, this.T.winch.hookReach);
        // The other button with the hook at a strap's snatch block (the trigger, or the grip if the trigger holds it): the cable goes through it (again: out of it).
        const block = this.blockNear(h.pos, CONFIG.kit.strap.reeveReach * 0.8);
        if (block && (this.hookByTrigger ? h.gripPressed : h.triggerPressed)) {
          this.send('reeve', 1, { ref: block.id });
          this.xrInput.pulse(this.hookHand, 0.8, 60);
        }
        if (!(this.hookByTrigger ? h.triggerDown : h.gripDown)) {
          // Let go by an anchor: it hooks on. Anywhere else: it's put down (by the bumper, it goes home).
          if (this.nearAnchor) this.send('hookAttach', 1, { ref: this.nearAnchor });
          else this.send('hookDrop', 1);
          this.xrInput.pulse(this.hookHand, 0.6, 40);
          this.hookHand = null;
        }
        return;
      }
      // The bonnet's side panels: a hand on one, and the trigger or the grip, lifts or shuts it.
      const frame = (h: Handedness): HandFrame => ({ tracked: hands[h].tracked, grip: hands[h].pos, ray: hands[h].ray, gripDown: hands[h].gripDown, gripPressed: hands[h].gripPressed, triggerDown: hands[h].triggerDown, triggerPressed: hands[h].triggerPressed, trigger: hands[h].trigger });
      this.outside.updateXR({ left: frame('left'), right: frame('right') });
      for (const h of HANDS) {
        // The grip takes the hook, or the TRIGGER (owner, 19 Nov 2026: climbing to the Drover's hook by grab-to-move,
        // the grip was the world's; "you could move that grab onto the trigger for that hook"). Carried while that
        // button is held; let go of it to hook on or put down.
        const trigger = hands[h].triggerPressed && !hands[h].gripDown && !this.outside.onControl(h);
        const near = hands[h].tracked && (hands[h].gripPressed || trigger) ? this.hookNear(hands[h].pos, CONFIG.interaction.grabRadius + 0.12) : null;
        if (near && !this.toolkit.busy(this.toolCtx(), h) && !this.kit.busy(this.kitCtx(), h) && !this.parts.busy(this.kitCtx(), h)) {
          // (Whichever truck's hook it is: she becomes your truck while you carry it, App.chooseFocus.)
          this.send('hookTake', 1, { targetId: near.truck, args: [hands[h].pos.x, hands[h].pos.y, hands[h].pos.z] });
          this.hookOf = near.truck;
          this.hookByTrigger = !hands[h].gripPressed;
          this.hookHand = h;
          this.hookTakenAt = now;
          this.xrInput.pulse(h, 0.5, 40);
          return;
        }
      }
      // B puts away what your right hand holds (else the left's): into your pack, a backpack tool into the
      // backpack, as reaching behind your head does (docs/CONTROLS_PLAN.md 2).
      if (hands.right.secondaryPressed) {
        const mine = Object.values(this.sim.state.items).filter((it) => it.place === 'held' && it.holder === this.playerId);
        const it = mine.find((x) => x.hand === 1) ?? mine.find((x) => x.hand === 0);
        if (it) this.putAway(it);
      }
      // X gets you in: the driver's seat or the passenger's, by which door you stand at.
      if (canBoard && hands.left.primaryPressed) {
        this.send(boardAs, 1);
        this.xrInput.pulse('left', 0.5, 50);
      }
      return;
    }
    // Desktop: the hook is carried in front of you; a click uses what you look at.
    const eye = this.camera.getWorldPosition(new THREE.Vector3());
    const look = this.camera.getWorldDirection(new THREE.Vector3());
    const P = CONFIG.desktop.pick;
    const inView = (p: THREE.Vector3, reach: number) => {
      const to = p.clone().sub(eye);
      // (And not behind what your look meets: app/sight.ts.)
      return to.length() < reach && (look.angleTo(to) * 180) / Math.PI < P.coneDeg && sight.seen(p);
    };
    if (this.hookDesktop) {
      this.outside.releaseAll();
      this.outsideLabel = null;
      const flat = look.clone().setY(0).normalize();
      const carry = eye.clone().addScaledVector(flat, 0.55);
      carry.y -= 0.55;
      this.send('hookAt', 1, { args: [carry.x, carry.y, carry.z] });
      // The anchor you look at, if it is close enough to reach.
      // (Of those in view the nearest to where you look: a truck has several points close together.)
      let aimed: string | null = null;
      let aimedAt: Vec3 = [0, 0, 0];
      let off = Infinity;
      for (const a of this.hookTargets()) {
        const p = new THREE.Vector3(...a.at);
        if (!inView(p, P.reach)) continue;
        const angle = look.angleTo(p.sub(eye));
        if (angle < off) [aimed, aimedAt, off] = [a.id, a.at, angle];
      }
      this.nearAnchor = aimed;
      this.hookGround = false;
      if (!aimed) {
        for (let d = 0.4; d <= 4; d += 0.08) {
          const p = eye.clone().addScaledVector(look, d);
          const g = groundHeight(p.x, p.z);
          if (p.y <= g) {
            this.hookGround = sight.seen(p.setY(g));
            break;
          }
        }
      }
      // A strap's snatch block looked at more squarely than any anchor: a click passes the cable through it (or takes it out).
      this.nearBlock = null;
      for (const k of Object.values(this.sim.state.kit ?? {})) {
        const at = blockAt(k);
        if (!at) continue;
        const p = new THREE.Vector3(...at);
        if (!inView(p, P.reach)) continue;
        const angle = look.angleTo(p.clone().sub(eye));
        if (angle <= off + 1e-6) {
          this.nearBlock = { id: k.id, at };
          off = angle;
        }
      }
      // A click at a snatch block passes the cable through it; at a post, a tree or another truck's
      // towing eye, it hooks on; at the ground, it is put down there. Q (a controller's B) puts it down.
      if (this.mouse.leftPressed && this.nearBlock) {
        this.send('hookAt', 1, { args: [...this.nearBlock.at] });
        this.send('reeve', 1, { ref: this.nearBlock.id });
      } else if (this.mouse.leftPressed) {
        if (aimed) {
          const [x, y, z] = aimedAt;
          this.send('hookAt', 1, { args: [x, y, z] });
          this.send('hookAttach', 1, { ref: aimed });
          this.hookDesktop = false;
        } else if (this.hookGround) {
          // (Looking at the ground: the hook is put down there.)
          this.send('hookDrop', 1);
          this.hookDesktop = false;
        } else this.say('Carry the hook up to a post, a tree or another truck, look at it and click.');
      }
      if (this.keyboard.actionPressed('putDown') || this.pad.pressed('b')) {
        this.send('hookDrop', 1);
        this.hookDesktop = false;
      }
      return;
    }
    // What the reticle is on outside the cab (a bonnet panel): a click works it.
    const ray = new THREE.Ray(eye, look);
    const click = this.mouse.leftPressed && !toolUsed;
    this.outside.updateDesktop(this.aiming ? ray : null, { left: { pressed: click, down: this.mouse.left && !toolUsed }, right: { pressed: false, down: false } }, { x: 0, y: 0 }, { x: 0, y: 0 }, this.frameDt);
    const work = this.desktop.takeWork();
    this.outside.deskNudge(work.dx, work.dy);
    // Letting go of a part worked from outside (the priming lever, a cap): a click on it again (InteractionSystem), Q or the
    // controller's B, or walking out of arm's reach of it.
    const onPart = this.outside.deskHeld('left');
    if (onPart && (this.keyboard.actionPressed('putDown') || this.pad.pressed('b') || onPart.grabPoint(new THREE.Vector3()).distanceTo(eye) > CONFIG.interaction.desktopReach + CONFIG.interaction.deskLetGo)) this.outside.deskLetGoAll();
    this.outsideLabel = this.outside.desktopHoverLabel;
    // The hook looked at most squarely within reach: any truck's (the one on a casualty is her winching truck's).
    let seen: { truck: string; at: THREE.Vector3; anchored: boolean } | null = null;
    let squarest = Infinity;
    for (const h of this.hooks()) {
      if (!inView(h.at, P.reach)) continue;
      const a = look.angleTo(h.at.clone().sub(eye));
      if (a < squarest) [seen, squarest] = [h, a];
    }
    this.hookSeen = seen;
    this.canTakeHook = !!seen && !this.outsideLabel && !this.toolkit.hint && !this.kit.hint && !this.parts.hint && !this.toolkit.busy(this.toolCtx(), 'right');
    this.canBoard = canBoard;
    if (click && this.canTakeHook && seen) {
      const hook = seen.at;
      this.send('hookTake', 1, { targetId: seen.truck, args: [hook.x, hook.y, hook.z] });
      this.hookOf = seen.truck;
      this.hookDesktop = true;
      this.hookTakenAt = now;
    } else if ((this.keyboard.actionPressed('board') || this.pad.pressed('y')) && canBoard) this.send(boardAs, 1);
  }
  /** What the recovery kit's hands need to know about the world this frame. */
  private kitCtx(): { state: WorldState; playerId: string; camera: THREE.Camera; designOf: (id: string) => THREE.Object3D | null; surface: (x: number, z: number) => number } {
    return { state: this.sim.state, playerId: this.playerId, camera: this.camera, designOf: (id: string) => this.rigs.get(id)?.view.design ?? null, surface: (x: number, z: number) => groundHeight(x, z) + (this.client ? this.client.dig : this.sim.dig).heightAt(x, z) };
  }
  /**
   * Run 3, restoration: the surface of a part a ray meets (a wire brush's bristles, a can's spray,
   * or the desktop's look), within `reach`: on a truck (the place found by sim/restore.ts
   * `placeAt`) or a loose part. The point is given in the kind's design frame as the part sits
   * shut (a hinged panel's own frame, `workFrame`; a loose part's, its grip at the origin).
   */
  /**
   * The first truck met along a ray (the pressure washer's: effects FX1): any of her drawn
   * surface, tyres and running gear too, not only the parts the restoring tools work. Her id, the
   * point in her design frame and in the world, and what it is if it is a place of hers.
   */
  private truckAt(from: THREE.Vector3, dir: THREE.Vector3, reach: number): { truck: string; design: [number, number, number]; where: [number, number, number]; label: string } | null {
    const targets: THREE.Object3D[] = [];
    const owner = new Map<THREE.Object3D, string>();
    for (const [id, rig] of this.rigs) {
      if (!rig.view.group.visible || rig.view.group.position.distanceTo(from) > reach + 10) continue;
      targets.push(rig.view.group);
      owner.set(rig.view.group, id);
    }
    const ray = new THREE.Raycaster(from, dir.clone().normalize(), 0, reach);
    for (const hit of ray.intersectObjects(targets, true)) {
      const mesh = hit.object as THREE.Mesh;
      if (!mesh.isMesh || !mesh.visible) continue;
      let o: THREE.Object3D | null = mesh;
      while (o && !owner.has(o)) o = o.parent;
      const id = o ? owner.get(o)! : null;
      const t = id ? this.sim.state.trucks[id] : null;
      if (!t || !id) continue;
      const d = this.rigs.get(id)!.view.design.worldToLocal(hit.point.clone());
      const design: [number, number, number] = [d.x, d.y, d.z];
      const place = placeAt(t, design);
      const label = place === SHELL ? 'body' : place ? (placeOf(t.spec, place)?.label ?? place).toLowerCase() : 'running gear';
      return { truck: id, design, where: [hit.point.x, hit.point.y, hit.point.z], label };
    }
    return null;
  }

  private surfaceAt(from: THREE.Vector3, dir: THREE.Vector3, reach: number): { truck: string; ref?: string; place: string; design: [number, number, number]; where: [number, number, number]; label: string; workshop: boolean } | null {
    const st = this.sim.state;
    const targets: THREE.Object3D[] = [];
    const owner = new Map<THREE.Object3D, string>();
    for (const [id, rig] of this.rigs) {
      if (!rig.view.group.visible || rig.view.group.position.distanceTo(from) > reach + 10) continue;
      targets.push(rig.view.group);
      owner.set(rig.view.group, id);
    }
    targets.push(this.partsView.group);
    const ray = new THREE.Raycaster(from, dir.clone().normalize(), 0, reach);
    for (const hit of ray.intersectObjects(targets, true)) {
      const mesh = hit.object as THREE.Mesh;
      if (!mesh.isMesh || !mesh.visible || !(mesh.material as THREE.Material & { userData: { paint?: unknown } }).userData?.paint) continue;
      const where = hit.point;
      const workshop = inWorkshop(where.x, where.z);
      // A loose part.
      if (mesh.name.startsWith('part:')) {
        const o = st.parts[mesh.name.slice(5)];
        const p = o ? placeOf(o.kind, o.place) : undefined;
        if (!o || !p || !restorable(p)) return null;
        const l = mesh.worldToLocal(where.clone());
        return { truck: this.focusId, ref: `part:${o.id}`, place: o.place, design: [l.x + p.grip[0], l.y + p.grip[1], l.z + p.grip[2]], where: [where.x, where.y, where.z], label: p.label, workshop };
      }
      // A truck: whose, and where on her as her parts sit shut.
      let o: THREE.Object3D | null = mesh;
      let frame: THREE.Matrix4 | null = null;
      let framed: THREE.Object3D | null = null;
      while (o && !owner.has(o)) {
        if (!frame && o.userData.workFrame) [frame, framed] = [o.userData.workFrame as THREE.Matrix4, o];
        o = o.parent;
      }
      const id = o ? owner.get(o)! : null;
      const t = id ? st.trucks[id] : null;
      if (!t || !id) continue;
      const d = frame && framed ? framed.worldToLocal(where.clone()).applyMatrix4(frame) : this.rigs.get(id)!.view.design.worldToLocal(where.clone());
      const design: [number, number, number] = [d.x, d.y, d.z];
      // (A part drawn as a mesh of its own, a wheel among them, says which it is: change set 290.)
      const own = framed?.userData.workPlace as string | undefined;
      const place = own && !t.gone?.includes(own) ? own : placeAt(t, design);
      if (!place) return null;
      // (Her shell, run 3 S4: her body, cab and frame, the metal of hers that never comes off.)
      return { truck: id, place, design, where: [where.x, where.y, where.z], label: place === SHELL ? 'Body' : (placeOf(t.spec, place)?.label ?? place), workshop };
    }
    return null;
  }

  /** What the toolkit needs to know about the world this frame. */
  private toolCtx(): { state: WorldState; playerId: string; camera: THREE.Camera; design: THREE.Object3D; designOf: (id: string | null) => THREE.Object3D; now: number } {
    return { state: this.sim.state, playerId: this.playerId, camera: this.camera, design: this.truck.art, designOf: (id: string | null) => (id ? this.rigs.get(id)?.view.art : null) ?? this.truck.art, now: performance.now() / 1000 };
  }
  private canTakeHook = false;
  /** What the parts washer would do for the part in your hand (desktop), run 3 S3. */
  private washHint: string | null = null;
  /** Guiding a crane's load by hand (run 2, P7). */
  private readonly loadGuide = new LoadGuide((control, value, extra) => this.send(control, value, extra));
  /** Whose hook you took last (the focus truck while you carry it). */
  private hookOf: string | null = null;
  /** Desktop: the hook the reticle is on (any truck's), for the line at the bottom. */
  private hookSeen: { truck: string; at: THREE.Vector3; anchored: boolean } | null = null;
  private canBoard = false;
  /** Whether the "strapped down on the deck" note has been given for this time she was taken (App.frame). */
  private strapSaid = false;
  private boardingAs: 'driver' | 'passenger' = 'driver';
  private hookTakenAt = -Infinity;

  // ---- the ground under her ------------------------------------------------------------------------

  /**
   * Ruts painted, mud and water thrown, from each wheel's contact this frame. Returns how
   * much she is going through water, for her sound (TruckAudio.update).
   */
  private readonly groundScratch = { fwd: new THREE.Vector3(), right: new THREE.Vector3(), foot: new THREE.Vector3(), mouth: new THREE.Vector3(), vel: new THREE.Vector3(), jet: new THREE.Vector3(), eye: new THREE.Vector3(), size: new THREE.Vector2() };
  private markGround(t: TruckState, pose: Posed, dt: number, rig: TruckRig): { swash: number; plunge: number } {
    const SP = CONFIG.splash;
    let swash = 0;
    let plunge = 0;
    const q = this.drawQuat;
    // (Kept vectors, not new ones: this is every truck, every frame. Change set 264.)
    const G = this.groundScratch;
    const fwd = G.fwd.set(0, 0, -1).applyQuaternion(q);
    const right = G.right.set(1, 0, 0).applyQuaternion(q);
    const mounts = wheelMountsDesign(specOf(t));
    for (let i = 0; i < t.wheels.length; i++) {
      const w = t.wheels[i];
      if (!w.contact) continue;
      const m = mounts[i];
      const foot = designToWorldInto(pose, m[0], m[1] - this.drawLengths[i] - this.T.wheel.radius, m[2], G.foot);
      // Water: a wheel in a burn throws it up and out to its side, more the deeper and the
      // faster; spinning, back as it throws mud; running in fast, a burst. It washes the tyre.
      const surface = waterSurface(foot.x, foot.z);
      const depth = surface === null ? 0 : clamp(surface - foot.y, 0, this.T.wheel.radius * 1.6);
      const was = rig.inWater[i] ?? false;
      rig.inWater[i] = depth > 0.04;
      if (surface !== null && depth > 0.04) {
        const v = Math.abs(t.speed);
        const going = Math.max(v, Math.abs(w.slip));
        const out = right.clone().multiplyScalar(m[0] < 0 ? -1 : 1);
        const at = new THREE.Vector3(foot.x, surface, foot.z);
        const ahead = fwd.clone().multiplyScalar(Math.sign(t.speed || 1));
        const vel = out.clone().multiplyScalar(0.7 + 0.45 * going).addScaledVector(ahead, 0.35 * v).setY(1.1 + 0.6 * going);
        this.splash.burst(at, vel, 0.4 + 0.15 * going, 0.25, SP.rate * depth * going * dt, SP.life);
        if (Math.abs(w.slip) > 0.4) this.splash.burst(at, fwd.clone().multiplyScalar(-Math.sign(w.slip) * Math.min(5, Math.abs(w.slip))).setY(1.5), 0.8, 0.2, SP.rate * 0.5 * depth * Math.abs(w.slip) * dt, SP.life);
        if (!was && v > SP.plunge.speed) {
          const hard = Math.min(1, (depth * v) / 1.2);
          this.splash.burst(at, ahead.clone().multiplyScalar(0.6 * v).setY(2 + 0.5 * v), 1.4, 0.4, SP.plunge.drops * hard, SP.life * 1.3);
          plunge = Math.max(plunge, hard);
        }
        swash += depth * going;
        rig.view.wash(i, SP.wash * (0.4 + going) * dt);
      }
      // Mud leaves a spinning tyre backward (forward, from a wheel spinning in reverse).
      if (Math.abs(w.slip) > 0.4) {
        const dir = fwd.clone().multiplyScalar(-Math.sign(w.slip));
        foot.addScaledVector(dir, this.T.wheel.radius * 0.7);
        foot.y = groundHeight(foot.x, foot.z);
        this.spray.emit(foot, dir, right, w.slip, w.soft, dt);
      }
    }
    // (The PC's) her bow wave, her wake and the water lapping round her (view/waterSpray.ts).
    if (!t.carried && this.splash.lit) {
      const S = specOf(t);
      const R = S.body.rub;
      this.splash.hull(rig.id, { front: new THREE.Vector3(...designToWorld(pose, [0, R.y, R.ends[0]])), rear: new THREE.Vector3(...designToWorld(pose, [0, R.y, R.ends[1]])), half: R.half, vel: new THREE.Vector3(...t.vel), bow: S.water.bow }, dt);
    }
    // Her body washed (owner, 22 Nov 2026): how high the water stands on her, from the deepest
    // of her wheels' feet (her design frame's y = 0 is about there), and how fast it goes past her.
    let onBody = 0;
    for (let i = 0; i < t.wheels.length; i++) {
      const m = mounts[i];
      const foot = designToWorldInto(pose, m[0], m[1] - this.drawLengths[i] - this.T.wheel.radius, m[2], G.foot);
      const surface = waterSurface(foot.x, foot.z);
      if (surface !== null) onBody = Math.max(onBody, surface - foot.y);
    }
    if (onBody > 0.05) rig.view.washBody(onBody, Math.abs(t.speed), dt);
    // Smoke at the stack, as the engine model says.
    const ex = this.T.exhaust as unknown as Vec3;
    const mouth = this.truck.design.localToWorld(G.mouth.set(ex[0], ex[1], ex[2]));
    const stackVel = dt > 0 && this.stackWas.lengthSq() > 0 ? G.vel.copy(mouth).sub(this.stackWas).divideScalar(dt) : G.vel.set(0, 0, 0);
    if (stackVel.length() > 30) stackVel.set(0, 0, 0); // she was moved (a teleport), not driven
    this.stackWas.copy(mouth);
    const sm = exhaustSmoke(t);
    // A stack blows up; a tailpipe (an exhaust that ends low down) blows out behind her and a little down.
    const tail = (this.T.exhaust as unknown as Vec3)[1] < CONFIG.smoke.tailBelow;
    const jet = tail ? G.jet.set(0, -0.12, 1).normalize().transformDirection(this.truck.design.matrixWorld) : undefined;
    const size = this.renderer.getDrawingBufferSize(G.size);
    const eye = this.camera.getWorldPosition(G.eye);
    this.smoke.update(dt, sm.white, sm.black, mouth, stackVel, Math.abs(t.engine.rpm), size.y, this.camera.fov, eye, exhaustSize(this.T), jet);
    // Boiling: steam from the radiator's cap, more the hotter she is.
    const K = this.T.cooling;
    const boil = clamp((t.systems.temp - (K.boilAt - 4)) / 12, 0, 1) * (t.systems.coolant > 0.02 ? 1 : 0.3);
    const rad = workOf(this.truck.kind).radiator;
    const capAt = this.truck.design.localToWorld(G.mouth.set(rad[0], rad[1], rad[2]));
    const capVel = dt > 0 && this.steamWas.lengthSq() > 0 ? G.vel.copy(capAt).sub(this.steamWas).divideScalar(dt) : G.vel.set(0, 0, 0);
    if (capVel.length() > 30) capVel.set(0, 0, 0);
    this.steamWas.copy(capAt);
    this.steam.update(dt, boil, 0, capAt, capVel, 300 + 900 * boil, size.y, this.camera.fov, eye);
    return { swash, plunge };
  }

  // ---- the screen (desktop) ------------------------------------------------------------------------

  /** Moves the view from behind nearer (less than 0) or further (more than 0), as a share of where it is. */
  private zoomBehind(by: number): void {
    const [near, far] = CONFIG.thirdPerson.zoom;
    this.behindZoom = Math.min(far, Math.max(near, this.behindZoom * Math.exp(by * CONFIG.thirdPerson.zoomRate)));
  }

  private desktopKeys(): void {
    // A controller's D-pad up and down, on foot: the view from behind nearer and further.
    // Teleport into a free seat (`teleportToSeat`): the arrow keys, or a controller's LB + D-pad
    // left / right, on foot AND from a seat (owner, 22 Nov 2026: "when you're in a vehicle, you
    // can't teleport ... left bumper and then left and right on the D-pad", which frees the plain
    // D-pad on foot).
    if (!this.yardCaptured && !this.ended) {
      if (this.keyboard.actionPressed('teleportPrev') || this.pad.combo('left')) this.teleportToSeat(-1);
      else if (this.keyboard.actionPressed('teleportNext') || this.pad.combo('right')) this.teleportToSeat(1);
    }
    // The help card: F1; a controller's D-pad up on foot (in the seat its D-pad up is the transfer lever, so there Menu).
    const padHelp = (!this.seated && !this.yardCaptured && this.pad.pressed('up')) || (this.seated && !this.ended && !this.pad.down('back') && this.pad.pressed('start'));
    if (this.keyboard.actionPressed('toggleHelp') || padHelp) this.helpOn = !this.helpOn;
    if (this.keyboard.actionPressed('toggleOverlay')) {
      this.overlayOn = !this.overlayOn;
      store('deadiron.readout', this.overlayOn ? 'on' : 'off');
    }
    // (A controller's Y on foot does the same; in the seat its Y cycles the seat's own views.)
    if (this.keyboard.actionPressed('view') && this.seated) {
      // O in the seat: the cab or from behind (the seat's own; on foot's is kept for getting out).
      this.seatBehind = !this.seatBehind;
      if (this.seatCam.view !== 'inside') this.seatCam.reset();
      this.say(this.seatBehind ? `The view from behind (${keyName('view')}: back to the cab; mouse wheel: nearer, further)` : 'In the cab');
    } else if (this.keyboard.actionPressed('view') || (!this.seated && this.pad.pressed('back'))) {
      this.thirdPerson = !this.thirdPerson;
      this.say(this.thirdPerson ? `The view from behind (${keyName('view')}: back to your own eyes; mouse wheel or D-pad up / down: nearer, further)` : 'Your own eyes');
      try {
        localStorage.setItem('deadiron.view', this.thirdPerson ? 'third' : 'first');
      } catch {
        /* not saved */
      }
    }
    // The map held up to read (on desktop you carry a copy: there is no leaning in to a sheet with a mouse):
    // on foot it is in your hand (M, its hot bar key or the Tab list: app/toolkit.ts); in the seat M puts it up and away.
    if (this.seated) {
      this.toolkit.mapInHand = false;
      if (this.keyboard.actionPressed('map')) this.seatMapUp = !this.seatMapUp;
    } else this.seatMapUp = false;
    // (Looking down at where it will be rolled out, it is lowered out of the way: `updatePlan`, `mapGhost`.)
    this.heldMap.visible = !this.renderer.xr.isPresenting && (this.seated ? this.seatMapUp : this.toolkit.mapInHand && !this.mapGhost);
  }

  /**
   * VR: the paper map in your hand (taken from the backpack's ring, after the drone: app/toolkit.ts
   * `mapHand`), turned to your eyes to read while its grip is held; hanging in the ring while the
   * backpack is open. Nobody else's: not in the simulation.
   */
  private updateHandMap(samples: Record<Handedness, HandSample>): void {
    const M = this.handMap;
    const inXR = this.renderer.xr.isPresenting;
    if (inXR && this.seated) {
      // In a seat (change set 294, docs/MAP_FEATURE_PLAN.md M1): the small map only, no ring and no table.
      // A grip reached behind your head takes it; let go and it is back in the backpack.
      const held = this.toolkit.mapHand;
      if (held && !samples[held].gripDown) this.toolkit.mapHand = null;
      if (!this.toolkit.mapHand)
        for (const hh of HANDS) {
          const sm = samples[hh];
          if (sm.tracked && sm.gripPressed && this.toolkit.behindHead(this.camera, sm.pos)) {
            this.toolkit.mapHand = hh;
            sm.gripPressed = false;
            this.toolkit.pulse(hh, 0.4, 30);
            break;
          }
        }
    }
    const h = inXR ? this.toolkit.mapHand : null;
    const grip = h ? this.controllers.grips[h] : null;
    const eye = this.camera.getWorldPosition(new THREE.Vector3());
    if (grip) {
      // (Above the hand, turned to face you: it reads as you raise it.)
      grip.getWorldPosition(M.position);
      M.position.y += 0.1;
      M.scale.setScalar(1);
      M.lookAt(eye);
      M.visible = true;
      return;
    }
    const ring = inXR && !this.seated ? this.toolkit.ringSlot(BACKPACK.length + 1, performance.now() / 1000) : null;
    if (ring) {
      M.position.copy(ring);
      M.scale.setScalar(0.45);
      M.rotation.set(0.3, this.toolkit.ringFacing, 0);
      M.visible = true;
      return;
    }
    M.visible = false;
  }

  /**
   * Desktop: the workshop sheet the reticle is on (within `guide.reach`), and the one taken down
   * to read: a click takes it down, held up before your eyes; a click, Q, or walking away puts it
   * back. Nothing else is worked by that click.
   */
  /**
   * (W5) A field gate across an old road, opened and shut by hand: in VR a hand at its latch
   * (the free end) and the trigger; on desktop, looked at within `reach` m with empty hands, a
   * click. The gate itself is the world's (intent `gate`); a shut one is solid to a truck.
   */
  private updateFieldGates(samples: Record<Handedness, HandSample>, inXR: boolean): void {
    this.gateAimed = null;
    const gates = REGION.fieldGates ?? [];
    if (!gates.length) return;
    const eye = this.camera.getWorldPosition(new THREE.Vector3());
    for (const g of gates) {
      const latch = this.fieldGates.latch(g.id);
      if (!latch || latch.distanceTo(eye) > 6) continue;
      const open = !!this.sim.state.gates?.[g.id];
      if (inXR) {
        for (const h of HANDS) {
          const s = samples[h];
          if (s.tracked && s.triggerPressed && s.pos.distanceTo(latch) < 0.35) this.send('fieldGate', open ? 0 : 1, { ref: g.id, targetId: g.id });
        }
        continue;
      }
      if (!this.aiming) continue;
      const look = this.camera.getWorldDirection(new THREE.Vector3());
      const mid = new THREE.Vector3(g.x, latch.y, g.z);
      const to = mid.clone().sub(eye);
      if (to.length() > 4 || to.normalize().dot(look) < 0.8) continue;
      const holding = Object.values(this.sim.state.items).some((it) => it.place === 'held' && it.holder === this.playerId);
      if (holding) continue;
      this.gateAimed = g.id;
      if (this.mouse.leftPressed) {
        this.mouse.leftPressed = false;
        this.send('fieldGate', open ? 0 : 1, { ref: g.id, targetId: g.id });
      }
    }
  }

  /** A truck's pose as drawn this frame (for what lies on her: the plan boards). */
  private drawnPose(id: string): { pos: Vec3; quat: Quat; spec: string } | null {
    const rig = this.rigs.get(id);
    const t = this.sim.state.trucks[id];
    if (!rig || !t) return null;
    return { pos: [rig.drawPos.x, rig.drawPos.y, rig.drawPos.z], quat: [rig.drawQuat.x, rig.drawQuat.y, rig.drawQuat.z, rig.drawQuat.w], spec: t.spec };
  }

  /** The menu's line asked for the plan board to be rolled out or up (done on the next frame on foot). */
  private planWanted = false;
  /** Your map was in your hand last frame (taken again while it is out by you, it is rolled up). */
  private mapWasHeld = false;
  /** The pale sheet is showing where your map will be rolled out (desktop: the held map lowered out of the way). */
  private mapGhost = false;

  /**
   * The plan boards (docs/PLAN_BOARD_PLAN.md PB1; app/planHands.ts). On foot: the board's key (or
   * the menu's line) rolls yours out where you look, or up if you are by it. VR: the pen's tip or
   * pointer on a sheet and the trigger draw (that hand's trigger is the board's while it is on
   * one). Desktop: a sheet looked at and clicked, you lean over it (`PlanDesk`).
   */
  private updatePlan(samples: Record<Handedness, HandSample>, inXR: boolean, dt: number, free: boolean): void {
    const st = this.sim.state;
    this.planAimed = null;
    if (this.planDesk.closed) {
      this.planDesk.closed = false;
      // (The mouse back to the view, as it was before leaning over the sheet.)
      if (!inXR && !this.touch?.active) {
        try {
          this.renderer.domElement.requestPointerLock?.();
        } catch {
          /* the next click takes it */
        }
      }
    }
    if (!free && this.planDesk.open) this.planDesk.close();
    const key = free && !inXR && !this.yardCaptured && !this.planDesk.open && this.keyboard.actionPressed('plan');
    if (key || this.planWanted) {
      this.planWanted = false;
      if (free) this.togglePlan();
    }
    let hover: { board: string; x: number; z: number } | null = null;
    // Your map in your hand on foot (change set 294, docs/MAP_FEATURE_PLAN.md M1): aimed at the ground or a
    // bonnet, a pale sheet shows where it will lie, and a click or the trigger rolls it out there as your table.
    // Taken back in hand while it is out by you, it is rolled up.
    const mapHand = inXR ? this.toolkit.mapHand : null;
    const holding = free && (inXR ? !!mapHand : this.toolkit.mapInHand);
    const mine = st.plans?.[planId(this.playerId)];
    if (holding && !this.mapWasHeld && mine && !mine.rolled && this.byMyBoard()) {
      this.send('planRoll', 0, { ref: mine.id });
      this.say(mine.table ? 'Your map: rolled up, back in your hand.' : 'The plan board: rolled up.', 2);
    }
    this.mapWasHeld = holding;
    let ghost: PlanPlace | null = null;
    if (free && inXR) {
      const hands = HANDS.map((h) => {
        const sm = samples[h];
        // (The pen's tip: a few centimetres out along the controller's pointing line.)
        const tip = sm.ray ? sm.ray.origin.clone().addScaledVector(sm.ray.direction, 0.04) : sm.pos.clone();
        // (The hand holding the map aims it, and draws nothing.)
        return { hand: h, tracked: sm.tracked && h !== mapHand, tip, ray: sm.ray, triggerDown: sm.triggerDown, triggerPressed: sm.triggerPressed };
      });
      const r = this.planPen.vr(this.planView, st, hands);
      for (const h of r.used) samples[h].triggerPressed = samples[h].triggerDown = false;
      hover = r.hover;
      const sm = mapHand ? samples[mapHand] : null;
      if (holding && sm?.ray) {
        ghost = this.planPlace(sm.ray.origin, sm.ray.direction, true);
        if (ghost && sm.triggerPressed) {
          sm.triggerPressed = sm.triggerDown = false;
          this.rollOutMap(ghost);
          this.toolkit.mapHand = null;
          this.toolkit.pulse(mapHand!, 0.7, 60);
          ghost = null;
        }
      }
    } else if (free && this.aiming && !this.planDesk.open) {
      const eye = this.camera.getWorldPosition(new THREE.Vector3());
      const look = this.camera.getWorldDirection(new THREE.Vector3());
      const hit = this.planView.hit(new THREE.Ray(eye, look), CONFIG.plan.reach);
      if (hit && sight.seen(hit.point)) {
        this.planAimed = hit.board;
        if (this.mouse.leftPressed) {
          this.mouse.leftPressed = false;
          this.planDesk.show(hit.board);
        }
      } else if (holding) {
        ghost = this.planPlace(eye, look, true);
        if (ghost && this.mouse.leftPressed) {
          this.mouse.leftPressed = false;
          this.rollOutMap(ghost);
          this.toolkit.mapInHand = false;
          ghost = null;
        }
      }
    } else if (this.planPen.drawing && !this.planDesk.open) this.planPen.end();
    this.mapGhost = !!ghost;
    this.planView.showGhost(ghost?.at ?? null, ghost?.q, ghost?.on ? CONFIG.plan.map.on : CONFIG.plan.map.ground);
    this.planPen.update(dt, st);
    this.planDesk.update();
    this.planView.pen = this.planPen.pen;
    this.planView.nexts = this.planPen.nexts;
    this.planView.update(st, dt, { truckPose: (id) => this.drawnPose(id), colour: playerColor, me: this.playerId, pending: this.planPen.pending, hover });
  }

  /** Your board or map is out within a few steps of you. */
  private byMyBoard(): boolean {
    const at = this.planView.sheetWorld(planId(this.playerId));
    const feet = this.camera.getWorldPosition(new THREE.Vector3());
    return !!at && at.getWorldPosition(new THREE.Vector3()).distanceTo(feet) < 8;
  }

  /** Your map rolled up if it is out near you; otherwise rolled out where you look (the board's key and the menu's line: the same as the map in your hand). */
  private togglePlan(): void {
    const mine = this.sim.state.plans?.[planId(this.playerId)];
    if (mine && !mine.rolled && this.byMyBoard()) {
      this.send('planRoll', 0, { ref: mine.id });
      this.say(mine.table ? 'Your map: rolled up.' : 'The plan board: rolled up.', 2);
      return;
    }
    const eye = this.camera.getWorldPosition(new THREE.Vector3());
    const p = this.planPlace(eye, this.camera.getWorldDirection(new THREE.Vector3()), false);
    if (p) this.rollOutMap(p);
  }

  /**
   * Where your map would lie along a line (the look, or a VR hand's pointer): on the surface it meets
   * within `lay` m if that is a truck's and flat enough (her bonnet, a wing, a roof), else on the
   * ground there, standing on its trestle legs. `strict`: only where the line meets something;
   * otherwise, meeting nothing, a step ahead of you. It is set to the ground: north to the north,
   * tilted only as the surface is. The place and turn are the world's.
   */
  private planPlace(eye: THREE.Vector3, look: THREE.Vector3, strict: boolean): PlanPlace | null {
    const P = CONFIG.plan;
    const ray = new THREE.Raycaster(eye, look, 0, P.lay);
    const near = [...this.rigs.values()].filter((r) => r.view.group.visible && r.drawPos.distanceTo(eye) < 15);
    const hit = ray.intersectObjects(near.map((r) => r.view.group), true).find((h) => (h.object as THREE.Mesh).isMesh && h.object.visible && !!h.face);
    let on: string | null = null;
    const at = new THREE.Vector3();
    const n = new THREE.Vector3(0, 1, 0);
    const flat = Math.cos((P.steep * Math.PI) / 180);
    if (hit?.face) {
      const normal = hit.face.normal.clone().transformDirection(hit.object.matrixWorld);
      if (normal.y < 0) normal.negate();
      const rig = near.find((r) => {
        for (let o: THREE.Object3D | null = hit.object; o; o = o.parent) if (o === r.view.group) return true;
        return false;
      });
      if (rig && normal.y >= flat) {
        on = rig.id;
        at.copy(hit.point);
        n.copy(normal);
      } else if (strict) return null;
    }
    if (!on) {
      // The ground along the line, or a step ahead of your feet.
      let found = false;
      const p = new THREE.Vector3();
      for (let d = 0.2; d <= P.lay; d += 0.1) {
        p.copy(eye).addScaledVector(look, d);
        if (p.y <= groundHeight(p.x, p.z)) {
          found = true;
          break;
        }
      }
      if (!found && strict) return null;
      if (!found) p.copy(eye).add(new THREE.Vector3(look.x, 0, look.z).normalize().multiplyScalar(1.1));
      at.set(p.x, groundHeight(p.x, p.z), p.z);
      // (On the ground it stands level on its folding trestle legs, at table height: clear of the grass, and drawn on standing.)
      n.set(0, 1, 0);
      at.y += P.table;
    }
    at.addScaledVector(n, 0.003);
    return { on, at, q: new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0, 1, 0), n) };
  }

  /** Your map rolled out there as your table (sim/planBoard.ts `layPlan`, value 2): on her in her design frame, or on the ground. */
  private rollOutMap(p: PlanPlace): void {
    const st = this.sim.state;
    const t = p.on ? st.trucks[p.on] : null;
    if (t) {
      const d = worldToDesign(t, [p.at.x, p.at.y, p.at.z]);
      const qd = new THREE.Quaternion(...t.quat).invert().multiply(p.q);
      this.send('planLay', 2, { ref: t.id, args: [...d, qd.x, qd.y, qd.z, qd.w] });
    } else this.send('planLay', 2, { ref: '', args: [p.at.x, p.at.y, p.at.z, p.q.x, p.q.y, p.q.z, p.q.w] });
    this.say(`Your map, rolled out${t ? ' on her' : ' on its legs'}: draw a route on it${this.renderer.xr.isPresenting ? ' with the trigger' : ' (click it to lean over)'}. ${this.renderer.xr.isPresenting ? 'Take the map from your backpack again' : `${keyName('map')} or ${keyName('plan')}`} to roll it up.`, 5);
  }

  private updateGuides(): void {
    const C = CONFIG.guide;
    this.guideAimed = null;
    const eye = this.camera.getWorldPosition(new THREE.Vector3());
    if (this.guideHeld !== null) {
      // (Put back: a click, Q, or a few steps away from the wall.)
      const near = this.guideRows.some((r) => r.getWorldPosition(new THREE.Vector3()).distanceTo(eye) < GUIDES.length * C.spacing);
      if (this.mouse.leftPressed || this.keyboard.actionPressed('putDown') || this.keyboard.wasPressed('Escape') || !near || !this.aiming) {
        this.guideHeld = null;
        this.heldGuide.visible = false;
        this.mouse.leftPressed = false;
      }
      return;
    }
    if (!this.aiming || this.hookDesktop || !this.guideRows.length) return;
    const ray = new THREE.Raycaster(eye, this.camera.getWorldDirection(new THREE.Vector3()), 0, C.reach);
    const hit = ray.intersectObjects(this.guideRows, true).find((h) => h.object.name === 'guideSheet');
    if (!hit) return;
    // (Only with empty hands: a tool, a part or the map in them has its own use for the click.)
    const holding = this.toolkit.mapInHand || Object.values(this.sim.state.items).some((it) => it.place === 'held' && it.holder === this.playerId) || this.parts.holding(this.kitCtx()) || this.kit.holding(this.kitCtx());
    if (holding) return;
    const i = hit.object.userData.guide as number;
    this.guideAimed = i;
    if (this.mouse.leftPressed) {
      this.mouse.leftPressed = false;
      this.guideHeld = i;
      this.guideAimed = null;
      const sheet = this.heldGuide.children.find((c) => c.name === 'guideSheet') as THREE.Mesh;
      ((sheet.material as THREE.MeshBasicMaterial).map = guideTexture(i)), ((sheet.material as THREE.MeshBasicMaterial).needsUpdate = true);
      // (As big as fits the view's height, whatever the window's shape.)
      const fov = ((this.camera as THREE.PerspectiveCamera).fov ?? 70) * (Math.PI / 180);
      const tall = 2 * C.hold.distance * Math.tan(fov / 2) * 0.94;
      this.heldGuide.scale.setScalar(tall / (C.hold.size * C.aspect));
      this.heldGuide.visible = true;
    }
  }

  private updateHud(t: TruckState, now: number): void {
    const lines: string[] = [];
    if (this.note && now < this.noteUntil) lines.push(this.note);
    if (this.host) lines.push(`Room ${this.host.code}: ${this.host.playerCount} in the game`);
    if (!this.aiming && !this.toolkit.inventory.open) lines.push('Click to look around');
    else if (this.drone.view) lines.push('DRONE · W A S D fly · Space / C up, down · mouse: turn, tilt · Shift: sport · right button: cine · left button: photo · 4: your eyes · R: home');
    else if (this.droneDesk) lines.push('Left click: throw the drone up     Q: put it back');
    else if (!this.seated && this.jetHands.worn && this.jetHands.hint) lines.push(this.jetHands.hint);
    else if (this.seated) {
      if (this.riding) lines.push("In the passenger's seat: the hand controls are yours too; the pedals are the driver's     Q: get out");
      if (this.cabLabel) lines.push(this.cabActive ? `${this.cabLabel.split(':')[0]}  ·  mouse, or ${this.cabActive.keyHint}  ·  hold right button: look  ·  click: let go` : `${this.cabLabel}   (click)`);
      const e = t.engine;
      const engine = e.running ? `${Math.round(Math.abs(e.rpm) / 10) * 10} rpm` : e.cranking ? 'cranking' : !t.master ? `master switch off (${keyName('master')})` : `engine stopped: start her (hold ${keyName('starter')})`;
      // (A big truck's tyres, with her AIR lever: their pressure, and which way it is going.)
      const air = specOf(t).ctis ? ` · tyres ${((t.wheels.reduce((a, w) => a + w.pressure, 0) / t.wheels.length) * specOf(t).dash.tyreBar).toFixed(1)} bar${t.ctis < 0 ? ' going DOWN' : t.ctis > 0 ? (t.engine.running ? ' going UP' : ' (UP needs the engine)') : ''}` : '';
      // (A tracked vehicle has no range, front axle or differential lock to report.)
      const drive = specOf(t).track ? 'tracks' : `${t.range >= 1 ? 'high' : 'LOW'} · ${t.fourWD ? '4WD' : 'rear-wheel drive'}${t.diffLock ? ' · diff LOCKED' : ''}`;
      // (With the driving HUD up, it shows all of this in pictures: app/drivingHud.ts. Only what to do next is said.)
      if (!this.drivingHud.wanted(true, false, this.seatBehind || this.seatCam.view !== 'inside')) lines.push(`${gearName(t.gear)} ${drive}${t.handbrake ? ` · HANDBRAKE ON (${keyName('handbrake')})` : ''} · ${Math.abs(t.speed * 3.6).toFixed(0)} km/h${air} · ${engine}`);
      else if (!e.running && !e.cranking) lines.push(engine);
      // The winch's controls while her hook is out of its place (on a tree, another truck or a
      // load, or lying out): owner, 25 Nov 2026, change set 262. (A controller's X and D-pad down,
      // drawn for it by app/promptBar.ts.) She winches in only with her engine running (sim/winch.ts).
      const hook = t.winch.hook;
      if (!specOf(t).noWinch && (hook !== 'home' || t.winch.load)) {
        const fast = hook === 'anchored' || !!t.winch.load;
        const why = fast && !e.running ? ' (the winch wants the engine running)' : '';
        lines.push(`Winch hook ${fast ? 'on' : 'out'}${why}     Hold ${keyName('winchIn')}: winch in     Hold ${keyName('winchOut')}: pay out`);
      }
    } else if (this.hookDesktop && this.riggingStep && !this.nearBlock && !this.nearAnchor) lines.push(this.riggingStep, `${keyName('putDown')}: put the hook down`);
    else if (this.hookDesktop) {
      const q = `${keyName('putDown')}: put the hook down`;
      lines.push(...(this.riggingStep ? [this.riggingStep] : []), this.nearBlock ? (t.winch.via?.strap === this.nearBlock.id ? `Click: take the cable out of the block     ${q}` : `Click: pass the cable through the snatch block     ${q}`) : this.nearAnchor ? `Click: hook on here     ${q}` : this.hookGround ? `Left click: put the hook down here     ${q}` : `Carrying the winch hook: take it to a post, a tree or another truck's towing eye     ${q}`);
    }
    else {
      const can: string[] = [];
      if (this.standHint) can.push(this.standHint);
      const aimed = this.planAimed ? this.sim.state.plans?.[this.planAimed] : null;
      if (aimed?.table && aimed.owner === this.playerId) can.push(`Left click: lean over your map to draw a route on it     ${keyName('plan')}: roll it up`);
      else if (aimed?.table) can.push(`Left click: lean over ${aimed.owner ? 'the map' : 'the map table'} to draw a route on it`);
      else if (this.mapGhost) can.push(`Left click: roll your map out here as a table     ${keyName('putDown')}: put it away`);
      else if (this.toolkit.mapInHand && !this.seated) can.push('Your map: look down at the ground or a bonnet near you to roll it out there');
      else if (aimed) can.push(`Left click: lean over the plan board to draw on it${aimed.owner === this.playerId ? `     ${keyName('plan')}: roll it up` : ''}`);
      else if (this.gateAimed) can.push(`Left click: ${this.sim.state.gates?.[this.gateAimed] ? 'shut' : 'open'} the gate`);
      else if (this.guideHeld !== null) can.push('Reading a workshop sheet     Click or Q: put it back');
      else if (this.guideAimed !== null) can.push(`Left click: take the sheet down to read it (${GUIDES[this.guideAimed].title.toLowerCase()})`);
      else if (this.shelves?.hint) can.push(this.shelves.hint);
      else if (this.loadGuide.hint) can.push(this.loadGuide.hint);
      else if (this.washHint) can.push(this.washHint);
      else if (this.shopAimed) can.push('Click a line on the board');
      else if (this.cranes.hint) can.push(this.cranes.hint);
      else if (this.gens.hint) can.push(this.gens.hint);
      else if (this.jetHands.hint) can.push(this.jetHands.hint);
      else if (this.toolkit.hint) can.push(this.toolkit.hint);
      else if (this.kit.hint) can.push(this.kit.hint);
      else if (this.parts.hint) can.push(this.parts.hint);
      else if (this.outsideLabel && this.outside.deskHeld('left')) can.push(`${this.outsideLabel.split(':')[0]}  ·  mouse works it  ·  hold right button: look  ·  click or Q: let go`);
      else if (this.outsideLabel) can.push(`Click: ${this.outsideLabel}`);
      // (What holds the part you look at on: only when there is nothing to click.)
      if (!can.length && !this.canTakeHook && this.parts.note) can.push(this.parts.note);
      const hung = this.hookSeen ? this.sim.state.trucks[this.hookSeen.truck]?.winch.load : null;
      if (this.canTakeHook) can.push(hung ? (hung.rest ? 'Click: take the hook off the load' : 'The load hangs on the hook: let it down before the hook comes off') : this.hookSeen?.anchored ? 'Click: take the hook off' : 'Click: take the winch hook');
      // (The next step with the strap and snatch block, while one is about: the rigging guide.)
      if (this.riggingStep) lines.push(this.riggingStep);
      if (this.canBoard) can.push(this.boardingAs === 'passenger' ? `${keyName('board')}: climb in (the passenger's seat)` : `${keyName('board')}: climb in`);
      if (can.length) lines.push(can.join('     '));
    }
    // (On a touchscreen the prompts speak of fingers and its buttons, not keys.)
    const touching = !!this.touch?.active;
    const said = lines.join('\n');
    // (The prompts as key caps, or a controller's buttons while one is in use: app/promptBar.ts.)
    if (!touching) this.setHtml(this.hud, promptHtml(lines, this.inputMode, this.seated));
    else this.setText(this.hud, touching ? said.replace(/\b(Left click|Click)\b/g, 'Tap').replace(new RegExp(`\\b${keyName('board')}: climb in`, 'g'), 'Get in: climb in').replace(/ \((Space|[A-Z]|[A-Z]: back to your own eyes)\)/g, '') : said);
    const help: string[] = [];
    if (this.helpOn && touching) help.push(...TOUCH_HELP);
    else if (this.helpOn) {
      help.push(...keyHelp(this.seated));
      if (this.pad.active) help.push('', ...PAD_HELP);
    }
    // The short line at the top (not with the controls' list up): for the device in use, with the money.
    const short = !this.helpOn && !touching;
    const money = this.sim.state.rewards ? `Money ${this.sim.state.rewards.total < 0 ? '\u2212' : ''}£${Math.abs(this.sim.state.rewards.total).toLocaleString('en-GB')}` : '';
    if (this.overlayOn) {
      help.push('', ...readoutLines(t), ...this.perfLines());
    }
    if (short) {
      const rest = help.join('\n').replace(/[&<>]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;' })[c]!);
      this.setHtml(this.help, `${topHtml(this.inputMode, this.seated, keyName)}${money ? `<span style="display:inline-block;width:22px"></span>${money}` : ''}${rest ? `\n${rest}` : ''}`);
    } else this.setText(this.help, help.join('\n'));
  }

  /** Set an element's plain text (and forget its last HTML, so setHtml writes again). */
  private setText(el: HTMLElement, text: string): void {
    delete el.dataset.html;
    el.textContent = text;
  }

  /** Set an element's HTML only when it has changed (the prompts are made every frame; the page's layout need not be). */
  private setHtml(el: HTMLElement, html: string): void {
    if (el.dataset.html === html) return;
    el.dataset.html = html;
    el.innerHTML = html;
  }

  /**
   * The rigging guide (owner, 17 Nov 2026): what the next step is with the tree strap and its
   * snatch block, ringed in the world with dots flowing to it, and in words (desktop):
   *   1. the strap in your hand: the nearest tree or post it could go round;
   *   2. a strap up near you, the winch's hook still on her: the hook, to take it;
   *   3. the hook in your hand: the block, to pass the cable through it;
   *   4. the cable through the block: her own front tow hook, for a double pull;
   *   5. hooked on through the block: words only, to wind in.
   * Nothing is shown when there is no strap about.
   */
  private rigging(inXR: boolean): void {
    const s = this.sim.state;
    const t = this.truckState;
    const eye = this.camera.getWorldPosition(new THREE.Vector3());
    const now = performance.now() / 1000;
    const G = CONFIG.kit.guide;
    const me = this.loco.position;
    let from: THREE.Vector3 | null = null;
    let to: THREE.Vector3 | null = null;
    let step: string | null = null;
    const straps = Object.values(s.kit ?? {}).filter((k) => k.kind === 'strap');
    const held = straps.find((k) => k.place === 'held' && k.holder === this.playerId);
    // (The rigged strap nearest you, within the winch's cable of her.)
    let block: THREE.Vector3 | null = null;
    let blockId: string | null = null;
    for (const k of straps) {
      const at = blockAt(k);
      if (!at) continue;
      const p = new THREE.Vector3(...at);
      if (p.distanceTo(me) < this.T.winch.maxCable && (!block || p.distanceTo(me) < block.distanceTo(me))) [block, blockId] = [p, k.id];
    }
    const hookInHand = inXR ? !!this.hookHand : this.hookDesktop;
    const hookAt = this.truck.hook.getWorldPosition(new THREE.Vector3());
    const via = t.winch.via;
    // THE LINE BEFORE IT IS MADE (docs/RESCUE_KIT_EASE_PLAN.md K3): with an end in hand aimed at a
    // place (K1's aim, `KitHands.aimedAt`), the dots run where the cable, rope or wire will run.
    const aimed = this.kit.aimedAt();
    let inLineTree = false;
    const other = Object.values(s.kit ?? {}).find((k) => k.place === 'held' && k.holder === this.playerId && (k.kind === 'rope' || k.kind === 'puller'));
    if (held) {
      if (aimed) {
        // The tree aimed at; the dots from her winch's fairlead, if her cable reaches it.
        to = new THREE.Vector3(...aimed.at);
        if (!specOf(t).noWinch && carriesKit(t.id)) {
          const f = new THREE.Vector3(...designToWorld(t, fairleadDesign(t)));
          if (f.distanceTo(to) <= this.T.winch.maxCable) from = f;
        }
      } else {
        const used = new Set(straps.filter((k) => k.place === 'rigged').map((k) => k.anchor));
        // WHICH TREE (K3): the one most in line with the way she must come out (ahead of her nose;
        // on her side, her underside's side), within her cable; else the nearest to you, as before.
        const free = anchorsNear(t.pos[0], t.pos[2], this.T.winch.maxCable).filter((a) => !used.has(a.id)).map((a) => ({ id: a.id, at: anchorPoint(a) }));
        const lined = inLine(free, [t.pos[0], t.pos[2]], wayOut(t.quat), this.T.winch.maxCable);
        if (lined) {
          to = new THREE.Vector3(...lined.at);
          inLineTree = true;
        } else {
          let best = Infinity;
          for (const a of anchorsNear(me.x, me.z, G.strapNear)) {
            if (used.has(a.id)) continue;
            const p = new THREE.Vector3(...anchorPoint(a));
            const d = p.distanceTo(me);
            if (d < best) [to, best] = [p, d];
          }
        }
      }
      step = from
        ? 'Strap and block, 1 of 3: the dots show where her cable will run to this tree (click; VR: trigger)'
        : inLineTree
          ? 'Strap and block, 1 of 3: the ringed tree is in line with the way she comes out (look at it, click; VR: trigger)'
          : 'Strap and block, 1 of 3: the strap round a tree or post beyond the load (look at it, click; VR: trigger)';
    } else if (other && aimed && (other.kind === 'rope' ? !!other.ends[0] : !!other.anchor)) {
      // A rope with one end on a hook, or a hand winch slung round its tree: the dots from there to the place aimed at.
      to = new THREE.Vector3(...aimed.at);
      if (other.kind === 'rope') {
        const a = towPointWorld(s.trucks, other.ends[0]);
        if (a) from = new THREE.Vector3(...a.at);
        step = 'Rope: the dots show where it will run (click to hook this end on; VR: trigger)';
      } else {
        const a = anchorById(other.anchor!);
        if (a) from = new THREE.Vector3(...anchorPoint(a));
        step = "Hand winch: the dots show where its wire will run (click to hook it on; VR: trigger)";
      }
    } else if (hookInHand && via) {
      const own = towPoints(t).find((p) => p.id.endsWith('/front'));
      if (own) to = new THREE.Vector3(...own.at);
      from = new THREE.Vector3(...via.at);
      step = 'Strap and block, 3 of 3: hook back on her own front tow hook (ringed): a double pull. Or on the load';
    } else if (hookInHand && block) {
      to = block;
      from = hookAt;
      step = 'Strap and block, 2 of 3: the hook to the block (ringed); click to pass the cable through (VR: trigger)';
    } else if (t.winch.hook === 'anchored' && via) {
      step = 'Rigged through the block: wind in from the cab (the winch lever, or Z)';
    } else if (block && blockId && t.winch.hook === 'home' && !t.winch.via && hookAt.distanceTo(me) < CONFIG.kit.guide.hookNear) {
      to = hookAt;
      step = 'Strap and block: the strap is up; take the winch hook (ringed) to the block';
    }
    if (to) this.guide.show(from, to, eye, now);
    else this.guide.hide();
    this.riggingStep = inXR ? null : step;
  }

  /**
   * How loud a truck's dry hinges are squealing now (sim/hinges.ts): each hinged panel by how
   * dry it is and how fast it is swinging (the loudest one), and her kingpins by how dry they
   * are and how fast the wheel is being turned, loudest turning standing still (the weight on
   * them, nothing rolling the wheels round). Its note: the panel's, or the kingpins' lower one.
   */
  private hingeSqueal(rig: TruckRig, t: TruckState, dt: number): { level: number; pitch: number } {
    const H = CONFIG.audio.layers.hinge;
    let level = 0;
    let pitch: number = H.pitch;
    for (const h of rig.view.hinges()) {
      if (!h.shown) continue;
      const l = dryness(t, h.id) * Math.min(1, h.swing * 1.2);
      if (l > level) level = l;
    }
    const was = rig.lastSteer ?? t.steer;
    rig.lastSteer = t.steer;
    const turn = dt > 0 ? Math.abs(t.steer - was) / dt : 0;
    const kp = dryness(t, 'steering') * Math.min(1, turn * 1.5) * (Math.abs(t.speed) < 2 ? 1 : 0.35);
    if (kp > level) [level, pitch] = [kp, H.kingpin];
    return { level, pitch };
  }

  /**
   * Calling the yard (app/yardRadio.ts): the card, and what is picked on it done. Desktop: N
   * opens and shuts it (the controller's Menu); while it is open its keys, the wheel and the click
   * are its. VR: the left hand raised to the face shows it over the wrist.
   */
  /**
   * The barn's shop board, on foot (app/shopBoard.ts): looked at and clicked on desktop, pointed
   * at with either hand's beam and its trigger pulled in VR. What is picked is sent to the host
   * (sim/shop.ts). A click or a trigger on the board is not also used on anything else.
   */
  private shopAimed = false;
  /**
   * Desktop: the reticle is on one of the focus truck's locker doors (or a chest's lid, or the Ranger's tailgate), within
   * reach. A part behind or round it (the Ranger's canopy hoops over her chest) does not take the
   * click then: the door does (owner, 19 Nov 2026, the gear in the lockers).
   */
  private lockerDoorAimed(): boolean {
    const doors = this.outside.controls.filter((c) => /^locker\d$|^gate$/.test(c.id) && c.root.visible).flatMap((c) => c.hitObjects);
    if (!doors.length) return false;
    const eye = this.camera.getWorldPosition(new THREE.Vector3());
    this.tagRay.set(eye, this.camera.getWorldDirection(new THREE.Vector3()));
    this.tagRay.far = CONFIG.interaction.desktopReach;
    return this.tagRay.intersectObjects(doors, true).length > 0;
  }

  /** VR: the right stick was held in last frame (the laser pointer aiming). */
  private tagAiming = false;
  private readonly tagRay = new THREE.Raycaster();

  /**
   * The laser pointer (sim/tags.ts, view/tagView.ts; owner, 19 Nov 2026). VR: hold the right
   * thumbstick in (owner, 21 Nov 2026: it was A, which is now the jump), a beam from that hand
   * shows where it points; let go and the place is tagged. (Both sticks held in is the way home,
   * `recoverHold`: then no beam.)
   * Desktop on foot: T tags what the reticle is on. Tagging one of your own tags again takes it away.
   */
  private updateTagging(samples: Record<Handedness, HandSample>, inXR: boolean, free: boolean): void {
    this.tags.update(this.sim.state, performance.now() / 1000);
    if (inXR) {
      const r = samples.right;
      // (The left stick in as well: on the way home, not pointing. The beam goes, nothing is tagged.)
      if (this.xrInput.isDown('left', XR_BUTTON.stick)) {
        this.tags.aim(null, null, null);
        this.tagLast = null;
        this.tagAiming = false;
        return;
      }
      const held = free && r.tracked && !!r.ray && this.xrInput.isDown('right', XR_BUTTON.stick);
      const hit = held ? this.tagHit(r.ray!.origin, r.ray!.direction) : null;
      this.tags.aim(held ? r.ray!.origin : null, held ? r.ray!.direction : null, hit);
      if (this.tagAiming && !held && free && this.tagLast) this.send('tag', 1, { args: [this.tagLast.x, this.tagLast.y, this.tagLast.z] });
      this.tagLast = held ? hit : null;
      this.tagAiming = held;
      return;
    }
    this.tags.aim(null, null, null);
    // (A controller: the D-pad's right, on foot. A touchscreen: its Tag button, which is T.)
    // (A controller: the left stick's click, on foot. A touchscreen: its Tag button, which is T.)
    const pad = this.pad.pressed('ls');
    if (!free || !(pad || (this.keyboard.actionPressed('tag') && (this.aiming || this.touch?.active)))) return;
    const eye = this.camera.getWorldPosition(new THREE.Vector3());
    const hit = this.tagHit(eye, this.camera.getWorldDirection(new THREE.Vector3()));
    if (hit) this.send('tag', 1, { args: [hit.x, hit.y, hit.z] });
  }
  /** Where the beam last met something while it was held (VR): tagged when it is let go. */
  private tagLast: THREE.Vector3 | null = null;

  /** Where a line from `from` along `dir` first meets a truck or the ground, within the pointer's range; null: nothing. */
  private tagHit(from: THREE.Vector3, dir: THREE.Vector3, R: number = CONFIG.tags.range, groundOnly = false): THREE.Vector3 | null {
    this.tagRay.set(from, dir.clone().normalize());
    this.tagRay.far = R;
    const near = groundOnly ? [] : [...this.rigs.values()].filter((r) => r.view.group.visible && r.drawPos.distanceTo(from) < R + 10).map((r) => r.view.group);
    const truck = near.length ? this.tagRay.intersectObjects(near, true).find((h) => (h.object as THREE.Mesh).isMesh && h.object.visible) : undefined;
    const limit = truck ? truck.distance : R;
    // The ground: walked along the line, then found to a few centimetres between the last two steps.
    const p = new THREE.Vector3();
    let was = 0;
    for (let d = 0.25; d <= limit; d += 0.25) {
      p.copy(from).addScaledVector(this.tagRay.ray.direction, d);
      if (p.y <= groundHeight(p.x, p.z)) {
        let lo = was;
        let hi = d;
        for (let k = 0; k < 8; k++) {
          const m = (lo + hi) / 2;
          p.copy(from).addScaledVector(this.tagRay.ray.direction, m);
          if (p.y <= groundHeight(p.x, p.z)) hi = m;
          else lo = m;
        }
        return p.copy(from).addScaledVector(this.tagRay.ray.direction, hi).setY(groundHeight(p.x, p.z));
      }
      was = d;
    }
    return truck ? truck.point.clone() : null;
  }

  /**
   * The hands' lasers (view/handLaser.ts, CONFIG.xr.laser): VR only, from each tracked hand that
   * is free (not on a control, not holding a tool, kit or part), and ONLY while its ray is on
   * something to click from a distance: the menu card, the barn's board, a plan board's sheet
   * (looked for every `every` frames), within `range` (owner, 23 Nov 2026: not "permanent laser
   * pointers"; for working the menu on foot). A hand whose blue beam is on a switch, or that is
   * aiming the tag pointer, shows that instead.
   */
  private updateLaser(samples: Record<Handedness, HandSample>, inXR: boolean, flying: boolean): void {
    const L = CONFIG.xr.laser;
    const st = this.sim.state;
    for (const [n, h] of (['left', 'right'] as const).entries()) {
      const s = samples[h];
      const holds = (o: { holder: string | null; hand: number }, place: boolean) => place && o.holder === this.playerId && o.hand === n;
      const busy =
        !!this.interaction.onControl(h) ||
        !!this.outside.onControl(h) ||
        (h === 'right' && this.tagAiming) ||
        Object.values(st.items).some((it) => holds(it, it.place === 'held')) ||
        Object.values(st.kit ?? {}).some((k) => holds(k, k.place === 'held')) ||
        Object.values(st.parts ?? {}).some((p) => holds(p, p.where === 'held'));
      if (!inXR || flying || !this.laserOn || !s.tracked || !s.ray || busy) {
        this.laser.hide(h);
        this.laserFar[h].age = 99;
        continue;
      }
      const from = s.ray.origin;
      const dir = s.ray.direction.clone().normalize();
      let d: number = L.range;
      let hit = false;
      // The menu card, when it is up.
      if (this.yard.mesh.visible) {
        const m = this.yard.mesh;
        const plane = new THREE.Plane().setFromNormalAndCoplanarPoint(m.getWorldDirection(new THREE.Vector3()), m.position);
        const p = new THREE.Ray(from, dir).intersectPlane(plane, new THREE.Vector3());
        if (p) {
          const q = m.worldToLocal(p.clone());
          const at = p.distanceTo(from);
          if (Math.abs(q.x) < 0.5 && Math.abs(q.y) < 0.5 && at < d) {
            d = at;
            hit = true;
          }
        }
      }
      // The barn's board (a single flat panel), and the plan boards' sheets (the laser shows where the pen will draw).
      const far = this.laserFar[h];
      if (++far.age >= L.every) {
        far.age = 0;
        this.tagRay.set(from, dir);
        this.tagRay.far = L.range;
        const panels: THREE.Object3D[] = [this.planView.group];
        if (this.shop) panels.push(this.shop.mesh);
        const found = this.tagRay.intersectObjects(panels, true).find((x) => (x.object as THREE.Mesh).isMesh && x.object.visible);
        far.d = found ? found.distance : Infinity;
      }
      if (far.d < d) {
        d = far.d;
        hit = true;
      }
      // Only when it is on something to click (owner, 23 Nov 2026: "only supposed to show up when you're close to clicking a button").
      if (!hit) {
        this.laser.hide(h);
        continue;
      }
      this.laser.set(h, from, dir, d, hit);
    }
  }

  private updateShop(samples: Record<Handedness, HandSample>, inXR: boolean): void {
    this.shopAimed = false;
    if (!this.shop) return;
    const rays: { ray: THREE.Ray; click: boolean; reach: number }[] = [];
    if (inXR) {
      for (const h of ['left', 'right'] as const) {
        const r = samples[h].ray;
        if (samples[h].tracked && r) rays.push({ ray: r, click: samples[h].triggerPressed, reach: 3.5 });
      }
    } else {
      const eye = this.camera.getWorldPosition(new THREE.Vector3());
      rays.push({ ray: new THREE.Ray(eye, this.camera.getWorldDirection(new THREE.Vector3())), click: this.mouse.leftPressed, reach: 4.5 });
    }
    const { pick, aimed } = this.shop.update(this.sim.state, rays, performance.now() / 1000);
    this.shopAimed = aimed && !inXR;
    if (aimed) {
      if (inXR) for (const h of ['left', 'right'] as const) samples[h].triggerPressed = false;
      else this.mouse.leftPressed = false;
    }
    if (!pick) return;
    if (pick.kind === 'buy') this.send('buy', 1, { ref: pick.truck, args: [pick.colour, CONDITIONS.indexOf(pick.condition), pick.kit ? 1 : 0] });
    else if (pick.kind === 'sell') this.send('sell', 1, { ref: pick.id });
    else if (pick.kind === 'report') this.send('report', pick.cls, { ref: pick.id, targetId: pick.id });
    else this.send('partOrder', GRADES.indexOf(pick.grade), { ref: `${pick.truck}|${pick.place}` });
  }

  private updateYard(samples: Record<Handedness, HandSample>, inXR: boolean, dt: number): void {
    let pick: YardChoice | null = null;
    const wasOpen = this.yard.open;
    // (The trucks in trouble, for the scout's report: run 2, P6.)
    const st = this.sim.state;
    this.yard.jobs = outTrucks(st)
      .filter((t) => t.found)
      .map((t) => ({ id: t.id, name: jobName(t.id), report: st.reports?.[t.id] ?? 0, open: reportOpen(t), access: this.yard.open ? accessLine(st, t) : undefined }));
    // (The trucks the yard sent out, for sending back: sim/shop.ts.)
    this.yard.called = Object.values(st.trucks)
      .filter((t) => t.called)
      .map((t) => ({ id: t.id, kind: t.spec, why: cannotSendBack(st, t.id), refund: t.calledAt != null && st.time - t.calledAt <= CONFIG.call.refund }));
    // (The forecast: run 3, W1.)
    {
      const fc = forecastCard(st.weather, st.clock);
      this.yard.forecast = fc.lines;
      this.yard.summary = fc.summary;
    }
    if (this.yard.open) this.menuLines(inXR);
    // (The radio's page: sim/rumours.ts.)
    this.yard.radioOn = !!REGION.rumours;
    if (this.yard.radioOn && this.yard.open) {
      const tips = Object.values(st.rumours ?? {});
      this.yard.tips = tips.map((r) => ({ id: r.id, title: r.title, found: !!r.found }));
      const why = radioRefusal(st, this.playerId);
      const out = tips.filter((r) => !r.found).length;
      this.yard.radioNote = why ? `${why}` : nextTip(st) ? 'Hear what people are saying about old trucks' : out ? `${out} heard of and not found yet: find one first` : 'Nothing more to hear';
    }
    {
      const mine = st.plans?.[planId(this.playerId)];
      this.yard.planOut = !!mine && !mine.rolled;
    }
    if (inXR) {
      const ray = samples.right.ray;
      pick = this.yard.updateXR(this.scene, {
        // (Y opens and shuts it: docs/CONTROLS_PLAN.md 4. The wrist still does.)
        toggle: samples.left.secondaryPressed,
        left: samples.left.tracked ? samples.left.pos : null,
        right: samples.right.tracked ? samples.right.pos : null,
        rightDir: ray ? ray.direction : null,
        trigger: samples.right.triggerPressed,
        // (In the driving seat the trigger is a pedal: there only a touch picks.)
        triggerPicks: !(this.seated && !this.riding),
        eye: this.camera.getWorldPosition(new THREE.Vector3()),
        look: this.camera.getWorldDirection(new THREE.Vector3()),
        dt,
      });
      this.yardCaptured = false;
    } else {
      const k = this.keyboard;
      // (The controller's Menu opens it on foot: in the seat Menu winds the winch in.)
      // (In the seat Start is the help: there LB + Start opens the menu.)
      const toggle = (k.actionPressed('menu') && !this.drone.view) || (this.pad.pressed('start') && !this.pad.down('back') && !this.ended && !this.seated) || (this.pad.combo('start') && !this.ended);
      const open = this.yard.open || toggle;
      const digit = open ? ([1, 2, 3, 4, 5, 6, 7, 8, 9].find((n) => k.wasPressed(`Digit${n}`)) ?? 0) : 0;
      const move = open ? this.wheelNotch() + (this.pad.pressed('down') ? 1 : 0) - (this.pad.pressed('up') ? 1 : 0) : 0;
      const clicked = open && (this.mouse.leftPressed || k.wasPressed('Enter') || this.pad.pressed('a'));
      // (While it is open the mouse's movement is the card's, not your view's: App.frame's handOnMouse.)
      const point = open && this.yard.open ? this.desktop.takeWork().dy : 0;
      pick = this.yard.updateDesk(this.camera, { toggle, digit, move, pick: clicked, shut: k.wasPressed('Escape') || this.pad.pressed('b'), point });
      this.yardCaptured = open || wasOpen;
      // (While the card is open the lit line is the pointer: the ring in the middle would only mislead.)
      this.reticle.style.visibility = this.yard.open ? 'hidden' : '';
      if (this.yardCaptured) {
        // (Its click is not also a click on the world or the cab.)
        this.mouse.leftPressed = false;
        this.toolWheel = 0;
      }
    }
    if (!pick) return;
    if (pick.kind === 'home') this.goHome();
    else if (pick.kind === 'bench') this.startBench();
    else if (pick.kind === 'report') this.send('report', pick.cls, { ref: pick.id, targetId: pick.id });
    else if (pick.kind === 'hint') this.menuAsked = true;
    else if (pick.kind === 'listen') this.listenIn();
    else if (pick.kind === 'tip') {
      const r = this.sim.state.rumours?.[pick.id];
      if (r) [this.radioText, this.radioFor, this.radioShown] = [r.text, CONFIG.rumours.say, ''];
    }
    else if (pick.kind === 'plan') this.planWanted = true;
    else if (pick.kind === 'packUp') this.send('kitPackUp', 1, { targetId: pick.truck });
    else if (pick.kind === 'help') this.showHelp(inXR);
    else if (pick.kind === 'setting') this.menuSetting(pick.id, inXR);
    else if (pick.kind === 'debug') this.menuDebug(pick.id);
    else if (pick.kind === 'call') this.callTruck(pick.truck);
    else if (pick.kind === 'sendBack') this.send('sendBack', 1, { ref: pick.id, targetId: pick.id });
  }

  /**
   * The menu's settings and debug pages, as they stand now (docs/CONTROLS_PLAN.md, "the system
   * menu"): each line says the setting's value; picking it changes it (`menuSetting`,
   * `menuDebug`). Settings are the player's own (kept in this browser); nothing here changes
   * the simulation but the debug clock, and that only on the host.
   */
  private menuLines(inXR: boolean): void {
    const pct = (v: number) => `${Math.round(v * 100)}%`;
    const tier = (() => {
      try {
        return localStorage.getItem('deadiron.tier') ?? 'auto';
      } catch {
        return 'auto';
      }
    })();
    this.yard.settings = [
      ...(inXR ? [] : [{ id: 'view', text: `Your view: ${this.thirdPerson ? 'from behind' : 'your own eyes'}`, note: `(${keyName('view')})` }]),
      ...(inXR ? [] : [{ id: 'crouch', text: `Crouch: ${this.crouchHold ? 'hold the key' : 'press once, again to stand'}`, note: `(${keyName('crouch')}; a controller: the right stick's click)` }]),
      ...(inXR ? [] : [{ id: 'keys', text: 'Your keys…', note: 'Change any key: the list of everything, click one and press the new key', shut: true }]),
      ...(inXR ? [] : [{ id: 'hud', text: `Driving display: ${{ always: 'always, in the cab too', outside: 'views from outside the cab', off: 'off' }[this.drivingHud.mode]}`, note: 'Revs, gear, speed, roll and pitch, gauges and lamps, in the corner while you drive' }]),
      { id: 'spots', text: `Where tools go: ${this.toolkit.spotsOn ? 'shown' : 'hidden'}`, note: 'With a tool or a can in hand, its places on the truck beside you are ringed and named' },
      { id: 'sound', text: `Sound: ${pct(mixer.get('master'))}`, note: 'Pick again for quieter (round to full)' },
      { id: 'engine', text: `Engines: ${pct(mixer.get('engine'))}`, note: 'Her engine against everything else' },
      ...(inXR ? [{ id: 'fpstag', text: `Frame rate in view: ${this.fpsTag ? 'on' : 'off'}`, note: 'A small card low in front of your eyes: the frame rate and the game\'s own time a frame' }] : []),
      ...(inXR ? [{ id: 'laser', text: `Pointing lasers: ${this.laserOn ? 'on' : 'off'}`, note: 'A red line from each hand to what it points at' }] : []),
      ...(inXR ? [{ id: 'turn', text: `Snap turn: ${CONFIG.locomotion.snapTurnDeg}°`, note: 'Each push of the stick' }] : []),
      ...(this.shadows.on ? [{ id: 'shadows', text: `Sun shadows: ${this.shadows.enabled ? 'on' : 'off'}`, note: 'Shadows from the sun and moon (a PC setting): off to compare, or for more frames' }] : []),
      ...(this.post.on && !inXR ? [{ id: 'post', text: `Soft shade and glow: ${this.post.enabled ? 'on' : 'off'}`, note: 'Shading in corners and under trucks, a glow round the sun (a PC setting, flat screen): off to compare, or for more frames' }] : []),
      { id: 'mud', text: `Mud on the trucks: ${MUD_LOOK.value ? 'thrown by the wheels' : 'the old tide line'}`, note: 'Where mud shows on a truck: off to compare, or to check the frame rate' },
      { id: 'tier', text: `Quality: ${tier === 'auto' ? `found for this device (${TIER ?? 'light'})` : tier}`, note: 'From the next start (the first page has it too)' },
    ];
    const host = !this.client;
    // (What the shared game has noticed, newest first: net/netLog.ts.)
    const notes = this.client || this.host ? [...netNotes()].reverse().slice(0, 6) : [];
    this.yard.debug = [
      ...notes.map((n, i) => ({ id: `net:${i}`, text: `${Math.max(0, Math.round((performance.now() / 1000 - n.at) / 60))} min ago: ${n.text}`, note: 'What the shared game noticed (newest first). Tell Claude these words if something vanished' })),
      { id: 'readout', text: `The engineer's readout: ${this.overlayOn ? 'on' : 'off'}`, note: inXR ? 'In the cab on her dash; on foot the frame rate on your left wrist' : `Speeds, slip, sinkage, the frame rate (${keyName('toggleOverlay')})` },
      { id: 'bench', text: 'Check the frame rate here', note: 'Round this estate\'s busiest places for a minute and a half', shut: true },
      ...(host ? [{ id: 'soft', text: `Bendable bodywork: ${SOFT.on ? 'on' : 'off'}`, note: 'Panels that crumple in a roll. Off to compare the frame rate (the readout\'s last line)' }] : []),
      ...(host ? [{ id: 'clock', text: `The clock: ${String(Math.floor(this.sim.state.clock)).padStart(2, '0')}:${String(Math.floor((this.sim.state.clock % 1) * 60)).padStart(2, '0')}`, note: 'Pick: three hours on' }] : []),
      ...(!this.seated ? outTrucks(this.sim.state).slice(0, 4).map((t) => ({ id: `to:${t.id}`, text: `Go to ${jobName(t.id)}`, note: 'Stood a few metres off her', shut: true })) : []),
      ...(!this.seated ? wrecks(this.sim.state).filter((t) => unseen(this.sim.state, t)).slice(0, 1).map((t) => ({ id: `to:${t.id}`, text: 'Go to a wreck not found yet', note: 'Spoils the search: for testing', shut: true })) : []),
      ...(!inXR ? [{ id: 'fly', text: 'Free-fly camera', note: `${keyName('flyMode')} again to walk`, shut: true }] : []),
    ];
  }

  private menuSetting(id: string, inXR: boolean): void {
    if (id === 'view') this.keyboard.inject(KEYS.view.codes[0], true), this.keyboard.inject(KEYS.view.codes[0], false);
    if (id === 'keys') this.keyPanel.show();
    if (id === 'shadows') this.shadows.toggle();
    if (id === 'spots') this.toolkit.setSpots(!this.toolkit.spotsOn);
    if (id === 'fpstag') {
      this.fpsTag = !this.fpsTag;
      store('deadiron.fpstag', this.fpsTag ? 'on' : 'off');
    }
    if (id === 'laser') {
      this.laserOn = !this.laserOn;
      store('deadiron.laser', this.laserOn ? 'on' : 'off');
    }
    if (id === 'mud') {
      MUD_LOOK.value = MUD_LOOK.value ? 0 : 1;
      store('deadiron.mud', MUD_LOOK.value ? 'spatter' : 'line');
    }
    if (id === 'post') this.post.toggle();
    if (id === 'crouch') {
      this.crouchHold = !this.crouchHold;
      this.crouchOn = false;
      store('deadiron.crouch', this.crouchHold ? 'hold' : 'toggle');
    }
    if (id === 'hud') {
      const order: HudMode[] = ['outside', 'always', 'off'];
      this.drivingHud.setMode(order[(order.indexOf(this.drivingHud.mode) + 1) % order.length]);
    }
    const down = (v: number) => (v <= 0.05 ? 1 : Math.max(0, v - 0.2));
    if (id === 'sound') mixer.set('master', down(mixer.get('master')));
    if (id === 'engine') mixer.set('engine', down(mixer.get('engine')));
    if (id === 'turn') {
      const steps: readonly number[] = CONFIG.menu.snapTurns;
      (CONFIG.locomotion as { snapTurnDeg: number }).snapTurnDeg = steps[(steps.indexOf(CONFIG.locomotion.snapTurnDeg) + 1) % steps.length];
      store('deadiron.snapTurn', String(CONFIG.locomotion.snapTurnDeg));
    }
    if (id === 'tier') {
      const order = ['auto', 'light', 'high'];
      let was = 'auto';
      try {
        was = localStorage.getItem('deadiron.tier') ?? 'auto';
      } catch {
        /* none */
      }
      const next = order[(order.indexOf(was) + 1) % order.length];
      try {
        if (next === 'auto') localStorage.removeItem('deadiron.tier');
        else localStorage.setItem('deadiron.tier', next);
      } catch {
        /* not kept */
      }
    }
    this.menuLines(inXR);
  }

  private menuDebug(id: string): void {
    if (id === 'readout') {
      this.overlayOn = !this.overlayOn;
      store('deadiron.readout', this.overlayOn ? 'on' : 'off');
    }
    else if (id === 'bench') this.startBench();
    else if (id === 'clock' && !this.client) this.sim.state.clock = (this.sim.state.clock + 3) % 24;
    else if (id === 'soft' && !this.client) {
      SOFT.on = !SOFT.on;
      store('deadiron.soft', SOFT.on ? 'on' : 'off');
    }
    else if (id === 'fly') this.desktop.toggleFly();
    else if (id.startsWith('to:')) {
      const t = this.sim.state.trucks[id.slice(3)];
      if (!t) return;
      // (Six metres off her to the side, facing her.)
      const x = t.pos[0] + 6;
      const z = t.pos[2] + 2;
      this.teleport(x, z, Math.atan2(-(t.pos[0] - x), -(t.pos[2] - z)));
    }
  }

  /** The menu's "The controls": desktop, the F1 list; VR, the controllers' list on the notice board. */
  private showHelp(inXR: boolean): void {
    if (!inXR) {
      this.helpOn = !this.helpOn;
      return;
    }
    this.hintOn = false;
    this.notice.hide();
    this.xrHelpLeft = CONFIG.menu.helpFor;
  }

  /**
   * A truck of this kind called out to you (sim/simulation.ts `callTruck`, CONFIG.call): on the
   * nearest clear, firm, level ground round you, facing the truck you are with if she is near (so
   * her winch is toward her), else facing you.
   */
  private callTruck(kind: string): void {
    const C = CONFIG.call;
    const me = this.seated ? new THREE.Vector3(...this.truckState.pos) : this.loco.position.clone();
    const mine = this.truckState;
    const toward = len2(mine.pos[0] - me.x, mine.pos[2] - me.z) < 40 ? new THREE.Vector3(...mine.pos) : me;
    const trucks = Object.values(this.sim.state.trucks).filter((o) => o.id !== `truck-${C.idFrom + Object.keys(SPECS).indexOf(kind)}`);
    const seen: Obstacle[] = [];
    const fits = (x: number, z: number): boolean => {
      if (!inField(x, z) || softnessAt(x, z) > C.soft || waterDepth(x, z) > 0.05) return false;
      const d = 2.5;
      const sx = (groundHeight(x + d, z) - groundHeight(x - d, z)) / (2 * d);
      const sz = (groundHeight(x, z + d) - groundHeight(x, z - d)) / (2 * d);
      if (len2(sx, sz) > C.slope) return false;
      if (obstaclesNear(x, z, C.clear + 1, seen).some((o) => len2(o.x - x, o.z - z) < C.clear + o.r)) return false;
      return !trucks.some((o) => len2(o.pos[0] - x, o.pos[2] - z) < C.apart);
    };
    for (let r = C.near; r <= C.far; r += 4) {
      // (Round you, the side away from the truck you are with first: she comes up behind you.)
      const away = Math.atan2(me.x - toward.x, me.z - toward.z);
      for (let k = 0; k < 16; k++) {
        const a = away + (k % 2 ? 1 : -1) * Math.ceil(k / 2) * (Math.PI / 8);
        const x = me.x + Math.sin(a) * r;
        const z = me.z + Math.cos(a) * r;
        if (!fits(x, z)) continue;
        const face = toward === me ? me : toward;
        const yaw = Math.atan2(-(face.x - x), -(face.z - z));
        this.send('callTruck', 1, { ref: kind, args: [x, z, yaw] });
        this.say(`The yard is sending the ${(SPECS[kind] as { name?: string }).name ?? kind} out to you.`, 4);
        return;
      }
    }
    this.say('The yard can find nowhere near you to put a truck down: try from more open, firmer ground.', 5);
  }

  /** The mouse wheel turned since last asked, on foot: a notch (+1 on, -1 back) once it has turned far enough, and no more often than `CONFIG.tools.wheel` s; else 0. */
  private toolWheel = 0;
  private toolWheelAt = 0;
  private wheelNotch(): number {
    const now = performance.now() / 1000;
    const W = CONFIG.tools.wheel;
    if (Math.abs(this.toolWheel) < W.notch || now - this.toolWheelAt < W.every) return 0;
    const step = Math.sign(this.toolWheel);
    this.toolWheel = 0;
    this.toolWheelAt = now;
    return step;
  }

  // ---- for the headless checks and the console (window.app) -------------------------------------

  /** Put the player at (x, z) on foot, looking `yaw` (0 faces north), `pitch`. */
  teleport(x: number, z: number, yaw: number, pitch = -0.1): void {
    this.loco.position.set(x, groundHeight(x, z), z);
    this.loco.settle();
    this.loco.walk(0, 0, [], 1);
    this.desktop.setLook(yaw, pitch);
  }

  /** The seat last teleported to (sim/seats.ts `seatRing`'s keys): the D-pad steps on from it round the ring. */
  private seatCursor: string | null = null;

  /**
   * On foot: teleport into the previous (`dir` -1) or next (+1) free seat round the ring of seats
   * (sim/seats.ts: the trucks by id, each one's driver's place then her passenger's). You land at
   * the place you would get out of that seat, and climb in: the same board intent as Y at the door,
   * so the simulation's rules hold (a taken seat is passed by; a tipped cab or a trailer has none).
   */
  private teleportToSeat(dir: 1 | -1): void {
    const ring = seatRing(this.sim.state);
    const n = ring.length;
    if (!ring.some((s) => s.free)) return this.say('No free seat to teleport to');
    const i = this.seatCursor ? ring.findIndex((s) => s.key === this.seatCursor) : -1;
    let target: Seat | null = null;
    // (From where the last teleport was, or from the start of the ring: right the first free seat, left the last.)
    for (let step = 1; step <= n && !target; step++) {
      const at = i < 0 ? (dir > 0 ? step - 1 : n - step) : (((i + dir * step) % n) + n) % n;
      if (ring[at].free) target = ring[at];
    }
    if (!target) return;
    const t = this.sim.state.trucks[target.truck];
    const landing = seatLanding(t, target.seat);
    this.seatCursor = target.key;
    // (From a seat: out of this one first, in the same tick, so the next is boarded from on foot.)
    if (this.seated) this.send('leave', 1, { targetId: this.truckState.id });
    this.teleport(landing.at[0], landing.at[2], landing.yaw);
    this.send(target.seat === 'driver' ? 'board' : 'boardPassenger', 1, { targetId: target.truck });
    this.say(`Into the ${target.seat === 'driver' ? 'driver\'s' : 'passenger\'s'} seat of ${specOf(t).name}`);
  }

  /** Put the free camera at a point, looking `yaw`, `pitch` (for pictures; J goes back to walking). */
  /** How far your look meets something solid this frame (m; Infinity: nothing within reach): for the headless checks (app/sight.ts). */
  get sightDepth(): number {
    return sight.depth;
  }

  /** The place (for the headless checks: where its burns and tracks are). */
  get region(): typeof REGION {
    return REGION;
  }

  view(x: number, y: number, z: number, yaw: number, pitch: number): void {
    this.desktop.flyTo(x, y, z);
    this.desktop.setLook(yaw, pitch);
    this.viewWorld = true;
  }
  private viewWorld = false;

  /** How muddy the truck is drawn, 0..1 (wheels, body): to look at it without driving. */
  /** Tests and pictures (run 3, W1): holds the weather in a spell, with the ground's wetness and the burns' spate if given. */
  setWeather(kind: WeatherKind, wet?: number, flood?: number): void {
    const w = this.sim.state.weather;
    if (!w) return;
    w.spells = [{ kind, from: w.hours, to: w.hours + 1000 }];
    if (wet !== undefined) Object.assign(w, { open: wet, forest: wet * 0.8 + 0.07 });
    if (flood !== undefined) w.flood = flood;
  }

  setDirt(wheels: number, body: number, wet = 1): void {
    this.truck.setDirt(wheels, body, wet);
  }

  /** Debug: show or hide the twin (your own figure, in front of you). */
  showTwin(on: boolean): void {
    this.twinOn = on;
    this.twinPivot.y = -1e6;
  }

  /** Debug: the controllers' own axes drawn on your VR hands. */
  showHandAxes(on: boolean): void {
    this.hands.showAxes = on;
  }

  /** Turn the desktop view (in the seat: relative to the truck). */
  look(yaw: number, pitch: number): void {
    this.desktop.setLook(yaw, pitch);
  }

  /** Send the truck an intent, as the controls do. */
  intent(control: string, value = 1, extra: Partial<Intent> = {}): void {
    this.send(control, value, extra);
  }

  /** As if a mouse button went down or up while the view is captured (headless Chromium has no pointer lock). */
  setMouse(down: boolean, button: 'left' | 'right' = 'left'): void {
    if (button === 'left') {
      this.mouse.left = down;
      if (down) this.mouse.leftPressed = true;
    } else {
      this.mouse.right = down;
      if (down) this.mouse.rightPressed = true;
    }
  }

  /**
   * The headless checks (docs/JET_SUIT_PLAN.md): fly the jet suit you wear `seconds` at once, at a steady
   * throttle (0..1) and arm swing (`fwd`, `right`, -1..1), lighting it first if it is shut down. You are
   * put where it got to. Returns where, how fast, the fuel left and whether you are in the air.
   */
  jetSim(seconds: number, throttle: number, fwd = 0, right = 0): ReturnType<JetSuitHands['simulate']> {
    const jet = this.jetHands.jet;
    if (!jet) return null;
    this.jetScripted = true;
    if (jet.lit === 'off') {
      jet.lit = 'running';
      jet.spool = [CONFIG.jetSuit.idle, CONFIG.jetSuit.idle, CONFIG.jetSuit.idle];
    }
    if (!jet.airborne) jet.pos = [this.loco.position.x, this.loco.position.y, this.loco.position.z];
    const r = this.jetHands.simulate(seconds, throttle, fwd, right, this.headYaw(), this.jetEnv);
    if (r) this.loco.airAt(r.pos[0], r.pos[1], r.pos[2]);
    return r;
  }

  /** The headless checks: the jet suit's own throttle and arms held (desktop's), as if the keys held them. */
  jetHold(throttle: number): void {
    this.jetHands.deskThrottle = throttle;
  }

  /** The headless checks: give the flight back to the frames (after `jetSim`). */
  jetFree(): void {
    this.jetScripted = false;
  }
  private jetScripted = false;

  stats(): Record<string, number | string> {
    const info = this.renderer.info.render;
    return { tier: TIER ?? 'light', weather: this.weatherLine(), calls: info.calls, triangles: info.triangles, mirrors: this.mirrorsDrawn, mirrorCalls: this.mirrorCalls, merged: this.truck.mergedNow.on ? `yes (${this.truck.mergedNow.builds} made, last ${this.truck.mergedNow.ms.toFixed(1)} ms)` : 'no', fps: Math.round(this.fps), time: this.sim.state.time, xr: this.renderer.xr.isPresenting ? xrSessionInfo(this.renderer) : 'desktop' };
  }
}

/** Your look: ?look=<number> in the address, else the one kept from last time, else a new one. */
function ownLook(): number {
  const KEY = 'deadiron.look';
  const asked = Number(new URLSearchParams(location.search).get('look') ?? NaN);
  let look = Number.isFinite(asked) ? Math.abs(Math.floor(asked)) : NaN;
  try {
    if (!Number.isFinite(look)) look = Number(localStorage.getItem(KEY) ?? NaN);
    if (!Number.isFinite(look)) look = randomLook();
    localStorage.setItem(KEY, String(look));
  } catch {
    if (!Number.isFinite(look)) look = randomLook();
  }
  return look;
}

/**
 * The state the truck starts in. Each game hides one of the faults, picked at random and
 * not told. From the address: ?fault=batteries, fuel, stop, starter (a seized starter motor)
 * weakstarter (a worn-out one), leak (a leaking radiator), water (water in the fuel filter), worn (low compression: starting
 * spray gets her going), seized (a seized engine: not mended in the field), for the petrol Scout coil, points, cap or plugs,
 * the running gear's selector, brakes, tyre, perished, notyre or broken, or stripped (a stripped gearbox: she
 * drives nowhere), or for the Scout gummed (a gummed carburettor) picks it; ?fault=none is a
 * truck that has stood but will start; ?fault=sound one with everything right and warm;
 * ?bodge=jumped or rushed starts with a hurried fix already made.
 */
/** One condition for each truck: one truck on your own, three in a hosted room (CONFIG.net.trucks), or ?trucks=1..3. */
function startConditions(hosting: boolean): Condition[] {
  const asked = Number(new URLSearchParams(location.search).get('trucks') ?? NaN);
  // (On a made estate with no truck chosen: none. You start on foot in the barn and buy them at its shop.)
  const n = Number.isFinite(asked) ? Math.min(3, Math.max(0, Math.floor(asked))) : !startTruck && REGION.barn ? 0 : hosting ? CONFIG.net.trucks : 1;
  // (And one more for each kind named by ?with=: a trailer has nothing to be wrong with her.)
  const more = withKinds();
  return [...Array.from({ length: more.length ? Math.max(1, n) : n }, () => startCondition()), ...more.map((k): Condition => (SPECS[k]?.trailer ? 'healthy' : startCondition()))];
}

/** `?with=sixty,thane` in the address: more vehicles standing beside the first at the start, of these kinds (for trying a trailer and a load on the test field). */
function withKinds(): string[] {
  return (new URLSearchParams(location.search).get('with') ?? '').split(',').filter((k) => !!SPECS[k]);
}

/** The landing page's testing tick box: every truck starts with nothing wrong with her (and so does a new game). */
let workingTrucks = false;
/** The kind of truck chosen to start with (none: buy them at the barn's shop). */
let startTruck = '';
/** The landing page's other testing box: plenty of money. */
let richGame = false;

/** The money a game starts with (CONFIG.shop): the budget; plenty with the testing box or `?money=rich`; `?money=<n>` any sum. */
function startMoney(): number {
  const q = new URLSearchParams(location.search).get('money');
  if (q === 'rich' || richGame) return CONFIG.shop.rich;
  const n = Number(q);
  return q !== null && Number.isFinite(n) ? Math.floor(n) : CONFIG.shop.budget;
}

/** The faults a start truck may have (one, at random): flat batteries, no fuel, a seized stop lever, a seized or a worn-out starter motor, water in the fuel filter. (A leaking radiator does not stop her starting: it is for the wrecks.) */
const START_FAULTS: readonly Condition[] = ['batteries', 'fuel', 'stop', 'starter', 'weakStarter', 'water', 'worn', 'coil', 'points', 'cap', 'plugs', 'selector', 'perished', 'noTyre', 'broken', 'gummed'];

function startCondition(): Condition {
  if (workingTrucks) return 'healthy';
  const q = new URLSearchParams(location.search);
  const bodge = q.get('bodge');
  if (bodge === 'jumped' || bodge === 'rushed') return bodge;
  const fault = q.get('fault');
  if (fault === 'batteries' || fault === 'fuel' || fault === 'stop' || fault === 'starter' || fault === 'leak' || fault === 'water' || fault === 'worn' || fault === 'seized' || fault === 'coil' || fault === 'points' || fault === 'cap' || fault === 'plugs' || fault === 'selector' || fault === 'brakes' || fault === 'tyre' || fault === 'perished' || fault === 'broken' || fault === 'stripped' || fault === 'gummed' || fault === 'drowned' || fault === 'handbrake') return fault;
  if (fault === 'oilleak') return 'oilLeak';
  if (fault === 'notyre') return 'noTyre';
  // (A tracked vehicle's: run 4, H2.)
  if (fault === 'thrown' || fault === 'link') return fault;
  if (fault === 'roadwheel') return 'roadWheel';
  if (fault === 'weakstarter') return 'weakStarter';
  if (fault === 'none') return 'neglected';
  if (fault === 'sound') return 'healthy';
  // (Those the start truck's kind can have: a petrol Scout's ignition, a diesel's fuel pump.)
  const pool = START_FAULTS.filter((c) => conditionFits(c, startTruck || DEFAULT_SPEC));
  return pool[Math.floor(Math.random() * pool.length)];
}

/**
 * The number the start trucks' wear is dealt from: a new one each game (so each game's truck
 * is worn her own way); `?wear=<number>` picks one, `?wear=none` gives trucks as new.
 */
function startWear(): number | null {
  const q = new URLSearchParams(location.search).get('wear');
  if (q === 'none') return null;
  const n = Number(q);
  return q !== null && Number.isFinite(n) ? Math.floor(n) : Math.floor(Math.random() * 1e9);
}

/** A setting kept in this browser (nothing if storage is refused). */
function readKept(key: string): string | null {
  try {
    return localStorage.getItem(key);
  } catch {
    return null;
  }
}

function store(key: string, value: string): void {
  try {
    localStorage.setItem(key, value);
  } catch {
    /* not kept */
  }
}

/** The snap turn kept from the menu (deadiron.snapTurn), laid on when the game loads. */
{
  try {
    const n = Number(localStorage.getItem('deadiron.snapTurn'));
    if ((CONFIG.menu.snapTurns as readonly number[]).includes(n)) (CONFIG.locomotion as { snapTurnDeg: number }).snapTurnDeg = n;
  } catch {
    /* none */
  }
}

/** The VR controllers, for the menu's "The controls" (on the notice board). */
const XR_FOOT_HELP = [
  'Left stick: walk (click: run). Right stick: turn, push forward to teleport, pull back to crouch (keep holding: lie down; pull back again to get up), click and hold to point and tag.',
  'Grips: take things, grab the world. Triggers: use a tool, press a switch. A: jump. B: put away what your right hand holds. X: get in by a door. Y: the menu. Reach behind your head: the backpack. Both sticks held in: back to the yard.',
];
const XR_SEAT_HELP = [
  'Right stick: steer (or hold the wheel with a grip). Right trigger: accelerator; left trigger: foot brake. A: handbrake. X: get out. Y: the menu.',
  'Grips: hold the wheel and levers, shift in the seat. Left stick: turn in the seat (click: re-centre). Every switch and lever: by hand. Both sticks held in: back to the yard with her.',
];

/**
 * The keys' help (F1), laid out by where you are (docs/CONTROLS_PLAN.md 10): the keys for
 * where you are now first (in the seat or on foot), then those that work anywhere, then the
 * other place's under a line. Read from core/keybindings.ts, so it is never out of date.
 */
function keyHelp(seated: boolean): string[] {
  const here = seated ? 'seat' : 'foot';
  const there = seated ? 'foot' : 'seat';
  // (W A S D are one line, and the hot bar's keys "1 to 0".)
  const moving = ['forward', 'back', 'left', 'right'];
  const rows = (where: string) =>
    Object.keys(KEYS)
      .filter((a) => KEYS[a as KeyAction].where === where && !moving.includes(a))
      .map((a) => `  ${(a === 'tools' ? '1 to 0' : keyNames(a as KeyAction)).padEnd(16)} ${KEYS[a as KeyAction].description}`);
  return [
    seated ? 'In the seat:' : 'On foot:',
    ...rows(here),
    'Anywhere:',
    `  ${moving.map((m) => keyName(m as KeyAction)).join(' ').padEnd(16)} ${seated ? 'Accelerator, brake, steering' : 'Walk'}; with a hand on a control: work it`,
    ...rows('both'),
    '  Mouse            Look. Left click: use what you look at; in the cab, put a hand on a control',
    `  (${there === 'seat' ? 'In the seat' : 'On foot'} the keys are others: get ${there === 'seat' ? 'in' : 'out'} and press ${keyName('toggleHelp')} again.)`,
  ];
}

/** The makes' names, for the parts yard's boards. */
const YARD_NAMES: Record<string, string> = Object.fromEntries(Object.entries(SPECS).map(([k, s]) => [k, s.name]));

/**
 * A controller in the seat, laid out as the driving games are (owner, 19 Nov 2026: "like GTA,
 * i.e. Y to get in and out"): RT and LT the pedals, Y out (let go of a control first: Q's job),
 * B the handbrake, LB / RB the gears, View the camera (below), the D-pad the transfer box's
 * levers and the winch out, X the winch in; A presses what the ring is on, as on foot. LB is
 * gear down as a TAP; held, it is the modifier (player/gamepad.ts), whose combos are worked in
 * `driveFromSeat` (owner, 22 Nov 2026: the starter, master, lamps, stop, horn, hand throttle, AIR).
 */
const PAD_SEAT: Partial<Record<KeyAction, PadButton>> = {
  handbrake: 'b',
  gearUp: 'rb',
  gearDown: 'lb',
  range: 'up',
  fourWD: 'left',
  diffLock: 'right',
  winchIn: 'x',
  winchOut: 'down',
  lookAhead: 'rs',
  lean: 'ls',
};

const TOUCH_HELP = [
  'Touchscreen:',
  '  Drag a finger over the picture     Look round',
  '  Tap a thing                        Turn to it and use it (a switch, a lever, a panel, a tool\'s place, the hook)',
  '  Press and hold a thing             The same, kept hold of (the starter button, pouring a can, the pump)',
  '  The stick (left thumb)             Walk; in the seat: steer; with a hand on a lever: work it',
  'On foot:',
  '  USE                                Use what the ring in the middle is on (hold to pour)',
  '  Get in                             Climb in (stand by a door)',
  '  Tool < >                           Take the next or last tool; Put back: put it away',
  '  Jump                               Facing her front wing or bed, close: up onto it; Crouch to lean over the engine',
  'In the seat:',
  '  GO / BRAKE                         The pedals: touch higher up to press further',
  '  Gear up / down, Handbrake, Low / high, 4WD, Diff lock, Winch in / out (hold), Starter (hold)',
  '  Master, Stop knob, Lamps           Or tap the switch itself on the dash',
  '  View                               In the seat: the cab, from behind, round her (drag to swing the camera), a fly-past',
  '  Let go / out                       Let go of a lever; again: get out',
  'Menu, then The controls: this list away again.',
];

const PAD_HELP = [
  'Controller (laid out as the driving games are: Y in and out), in the cab:',
  '  Left stick      Steer            Right stick   Look (click: look ahead)',
  '  RT / LT         Accelerator / foot brake',
  '  RB / LB (tap)   Next gear up / down (LB held is the modifier: below)',
  '  Y               Let go of a lever, then get out',
  '  B               Handbrake',
  '  A               Press the switch or take the lever you look at (hold: the starter)',
  '  View            The camera: the cab, from behind, round her (right stick swings it; held in and pushed up / down: zoom), a fly-past',
  '  X (hold)        Winch in          D-pad down (hold)   Winch out',
  '  D-pad up        High / low range  D-pad left / right  Four-wheel drive / differential lock',
  '  Menu            This help, away again',
  '  LB held, with:  A (hold) the starter   B master switch   X headlamps   Y engine stop (choke)',
  '                  RB (hold) the horn     D-pad up / down hand throttle   D-pad left / right  teleport to another seat',
  '                  Left / right stick click  AIR lever down / up     Menu  the menu',
  'Controller, on foot:',
  '  Left stick      Walk (push it right over: run)   Right stick   Look (click: crouch, again to stand; LB + click: lie down)',
  '  Left stick click   Tag (ping) what you look at, for everyone to see',
  '  Y               Get in (by a door)    X   Jump (facing her wing or bed: up onto it)',
  '  A               Use what you look at; carrying: use it where you look (at the ground: put it down there)',
  '  RB / LB (tap)   Next / last tool      B   Put back what you carry',
  '  LB + B          Ask the old mechanic',
  '  View            The view from behind (right stick held with RT / LT: nearer, further)',
  '  LB + D-pad left / right   Teleport into the previous / next free seat, round the trucks (from a seat too)',
  '  D-pad up        This help, away again     D-pad down   The paper map',
  '  Menu            The menu: the yard, the old mechanic, settings, debug',
];

/**
 * Where you stand at the start, and which way you face (rad about +y, 0 north): seven metres
 * out from the shed's open front, looking into it, or with no shed a few steps from the truck,
 * looking at her.
 */
function startPlace(): { x: number; z: number; yaw: number } {
  // In the barn, facing its back wall: the shop's board, the map, the shelves.
  if (REGION.barn) return barnStart(REGION.barn);
  const S = REGION.shed;
  if (S) return { x: S.x - Math.sin(S.yaw) * 7, z: S.z - Math.cos(S.yaw) * 7, yaw: S.yaw + Math.PI };
  const s = REGION.start;
  const x = s.x - 5 * Math.cos(s.yaw) + 7 * Math.sin(s.yaw);
  const z = s.z + 5 * Math.sin(s.yaw) + 7 * Math.cos(s.yaw);
  return { x, z, yaw: Math.atan2(-(s.x - x), -(s.z - z)) };
}
