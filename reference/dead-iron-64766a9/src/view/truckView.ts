import { TruckMerge } from './truckMerge';
import { MUD_WHEELS } from './pixelPaint';
import { isPetrol } from '../sim/ignition';
import * as THREE from 'three';
import { CONFIG } from '../config';
import { Button } from '../controls/Button';
import type { Control } from '../controls/Control';
import { GearStick } from '../controls/GearStick';
import { HingedPanel } from '../controls/HingedPanel';
import { NotchLever } from '../controls/NotchLever';
import { CarHandbrake } from '../controls/CarHandbrake';
import { PullKnob } from '../controls/PullKnob';
import { Toggle } from '../controls/Toggle';
import { Wheel } from '../controls/Wheel';
import { SteerLever } from '../controls/SteerLever';
import { clamp, type Vec3 } from '../core/math';
import { gaugeReadings, incline } from '../sim/gauges';
import { groundHeight } from '../sim/terrain';
import { comDesign, fairleadDesign, hookRestDesign, wheelMountsDesign } from '../sim/vehicle';
import { SPECS, specOf, type VehicleSpec } from '../sim/specs';
import { surveyorRearParts } from './truck/surveyor';
import { carrierRamps, carrierRearParts } from './truck/carrier';
import { CRANE_BUTTONS, CRANE_WORDS, droverCraneHead, droverLeg, droverEngineParts, droverFan, droverJib, droverParts, PENDANT, RAM, TILT_BUTTON } from './truck/drover';
import { droverCabParts } from './truck/droverCab';
import { scoutEngineParts, scoutFan, scoutParts } from './truck/scout';
import { wayfarerEngineParts, wayfarerFan, wayfarerParts } from './truck/wayfarer';
import { THANE_RUN, thaneEngineParts, thaneFan, thaneParts, thaneWheel } from './truck/thane';
import { TrackGear, type TrackLook, type TrackRun } from './truck/tracks';
import { SIXTY_BUTTONS, sixtyBar, sixtyParts, sixtyRamps } from './truck/sixty';
import { KELSO_BOX, KELSO_BUTTONS, KELSO_RAM, KELSO_WORDS, kelsoBoom, kelsoHead, kelsoParts, kelsoWheel } from './truck/kelso';
import { colossusEngineParts, colossusFan, colossusParts } from './truck/colossus';

/** The kinds drawn whole as cars are: a body with a one-piece bonnet lid, her own engine and fan (view/truck/scout.ts, wayfarer.ts). */
/** (A tracked kind is drawn the same way: her hull is her body, her engine deck's lid her bonnet; `wheel` is one of her road wheels and `run` her tracks' run: view/truck/tracks.ts.) */
type CarParts = Omit<ReturnType<typeof scoutParts>, 'lid'> & { lid: ReturnType<typeof scoutParts>['lid'] & { open?: number } };
const CARS: Record<string, { parts: () => CarParts; engine: () => THREE.BufferGeometry[]; fan: () => THREE.BufferGeometry[]; wheel?: () => THREE.BufferGeometry[]; run?: TrackRun }> = {
  scout: { parts: scoutParts, engine: scoutEngineParts, fan: scoutFan },
  wayfarer: { parts: wayfarerParts, engine: wayfarerEngineParts, fan: wayfarerFan },
  thane: { parts: thaneParts, engine: thaneEngineParts, fan: thaneFan, wheel: thaneWheel, run: THANE_RUN },
  colossus: { parts: colossusParts, engine: colossusEngineParts, fan: colossusFan },
  // (A trailer: her deck and frame are her body; she has no bonnet, engine or fan.)
  sixty: { parts: sixtyParts, engine: () => [], fan: () => [] },
  // (The workshop's engine crane: her base, legs, mast and handle are her body; her own small wheels. Change set 222.)
  kelso: { parts: kelsoParts, engine: () => [], fan: () => [], wheel: kelsoWheel },
};
import type { PartLook, TruckState, WorkMap } from '../sim/world';
import { kitMount, ownLook, placeOf } from '../sim/parts';
import { applyLook } from './partLook';
import { dentScale, flatSign, showWork, workSign } from './workMask';
import { conditionOf, SHELL } from '../sim/restore';
import { settle } from './settle';
import { holey, mergeParts, paintedMaterial, part } from './geometry';
import { holderGeometry } from './kitHolders';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';
import { paintIndex } from './pixelPaint';
import { dealDents, DENTS, goneGlass, knockDents, pressDents, pressSoft, pressSoftSteps, type Dent } from './truck/wreckage';
import { snorkelParts } from './truck/snorkel';
import { workLightGlow, workLightParts, workTakesHeadlamps } from './truck/workLights';
import { makeLabels, type LabelSpec } from './labels';
import type { PaintControls } from './pixelPaint';
import { bedParts } from './truck/bed';
import { bonnetParts, bonnetTopHalf, engineParts, fanParts, sidePanelParts } from './truck/bonnet';
import { cabParts } from './truck/cab';
import { chassisParts } from './truck/chassis';
import { BED, PAINT, WING } from './truck/layout';
import { dashPointOf, worksOf, type Works } from './truck/works';
import { dialPanel, type LampId } from './truck/dials';
import { buildLiveParts, type LiveParts } from './truck/liveParts';
import { DAY } from './skyView';
import { axleParts, shaftParts, springParts, wheelParts } from './truck/running';
import { mirrored, span } from './truck/shapes';
import { capFlow, stepCap, type CapState } from './stackCap';

/**
 * This draws the Ranger, and the kinds that share her cab, bonnet and front end (sim/specs.ts):
 * the Surveyor is the Ranger forward of the cab's back wall and her own behind it (a second rear
 * axle, truck/surveyor.ts in place of the cargo bed). A kind that shares nothing gets a view of
 * its own (app/App.ts `viewFor`).
 */
const Z_AXIS = new THREE.Vector3(0, 0, 1);
const Y_AXIS = new THREE.Vector3(0, 1, 0);
/** (Her body's work is drawn in her design frame's own numbers.) */
const IDENTITY = new THREE.Matrix4();

/**
 * The truck as drawn. Her body is built in modules (view/truck/: chassis, bonnet and engine,
 * cab, bed) and merged into one painted mesh; her running gear (wheels, axles, leaf springs,
 * prop shafts) moves with the simulation's springs; the bonnet's two side panels lift on
 * their hinges; the cab's controls are src/controls/, worked through the interaction
 * system; and the winch's hook and cable are drawn from its state.
 *
 * `group` sits at her centre of mass with her attitude; inside it `design` is the design
 * frame (config.ts), so everything is placed by the same numbers the simulation uses.
 *
 * Draw calls: body 1, glass 1, lettering 1, wheels 4, axles 2, springs 4, shafts 2, bonnet
 * panels 2, then the cab's controls (a few small meshes each), hook and cable.
 */
/** How much fatter a tyre is drawn when quite flat (a fraction of its width): the bulge of a let-down sidewall. */
const T_BULGE = 0.5;
/** Each kind's body parts, made once and settled (`bodyParts`), by kind. */
const SETTLED = new Map<string, THREE.BufferGeometry[]>();
/** A short sign of her knocks as they are (sim/damage.ts): changed by a new knock or a deeper one. */
const knockSign = (t: TruckState): string => (t.knocks?.length ? `${t.knocks.length}:${t.knocks.reduce((s, k) => s + k.depth, 0).toFixed(3)}` : '') + (t.soft?.length ? `|soft ${t.soft.length}:${t.soft.reduce((s, v) => s + Math.abs(v), 0)}` : '');
/** A moving part's pieces merged into one shape, their flush faces settled first (view/settle.ts). */
const merged = (parts: THREE.BufferGeometry[]): THREE.BufferGeometry => mergeParts(settle(parts));

/** Each wheel's slot's name, made once (asked for every wheel every frame). */
const WHEEL_SLOTS: readonly string[] = Array.from({ length: 16 }, (_, i) => `wheel${i}`);
/** A kept vector for the prop shafts' and the ram's ends (`update`). */
const SHAFT_END = new THREE.Vector3();

export class TruckView {
  readonly group = new THREE.Group();
  readonly design = new THREE.Group();
  /** The hook and cable when they are away from her: in world coordinates (add to the scene). */
  readonly world = new THREE.Group();
  /** The cab's controls (worked from the seat). */
private readonly lampGlow: THREE.Mesh;
  /** Her lockers' doors that are in a part that comes off (CONFIG lockers `place`), hidden with it. */
  private readonly lockerDoors: { control: HingedPanel; place: string }[] = [];
  /** The parts her kit's holders are on that are off her now. */
  private readonly holdersGone = new Set<string>();
  /** Her work lamps' glass lit (view/truck/workLights.ts), where she has work lights: shown while WORK and her master switch are on. */
  private readonly workGlow: THREE.Mesh | null = null;
  private readonly body: THREE.Mesh;
  /** Her body's paint (her colour and her rust): a part off her wears it (view/partsView.ts). */
  get bodyMaterial(): THREE.Material {
    return this.body.material as THREE.Material;
  }
  private readonly glass: THREE.Mesh;
  /** Her far shape: everything of her in one mesh (see `setFar`). */
  private readonly baked: THREE.Mesh;
  private bakedAs = '';
  private far = false;
  private readonly fan: THREE.Mesh;
    readonly controls: Control[] = [];
  /** The cab's two doors (they are in both lists: worked from the seat and from outside). */
  private readonly doors: HingedPanel[] = [];
  /** What can be worked from outside, on foot: the bonnet's side panels. */
  readonly outside: Control[] = [];
  private readonly live: LiveParts;
  /** Her steering wheel; null on a tracked vehicle, who has her two steering levers instead (change set 220). */
  readonly steeringWheel: Wheel | null;
  /** A tracked vehicle's two steering levers, [left, right] (none on wheels). */
  readonly steerLevers: SteerLever[] = [];
  /** Each wheel's holder (where it is, which way it is steered, and its tyre's squash), and in it the wheel that turns. */
  private readonly wheels: THREE.Group[] = [];
  private readonly tyres: THREE.Mesh[] = [];
  /** How far each tyre is drawn let down, 0 at road pressure (eased toward the model's). */
  private readonly squash: number[] = [];
  private readonly axles: THREE.Mesh[] = [];
  private readonly springs: THREE.Mesh[] = [];
  private readonly shafts: THREE.Mesh[] = [];
  private readonly spin: number[] = [];
  /** Which kind she is, her description, her centre of mass and where her springs are mounted (design frame). */
  private readonly spec: VehicleSpec;
  private readonly com: Vec3;
  private readonly mounts: Vec3[];
  private readonly needles: THREE.Mesh[] = [];
  private readonly needleNow = [0, 0, 0, 0, 0, 0];
  /** The inclinometer's two dials (faces, and the silhouettes that tilt), and what they show now (eased, degrees). */
  private readonly inclineFaces: THREE.Mesh[] = [];
  private readonly inclineShapes: THREE.Mesh[] = [];
  private readonly inclineNow = { roll: 0, pitch: 0 };
  /** A big truck's tyre gauge face (lit with the others). */
  private tyreFace: THREE.Mesh | null = null;
  private lightDials: (faces: number, on: Record<LampId, boolean>) => void = () => {};
  private readonly dials: THREE.Mesh;
  readonly hook: THREE.Mesh;
  /** The cable: a string of short cylinders (one draw call), thick enough to see in the headset. */
  private readonly cable: THREE.InstancedMesh;
  private readonly cablePoints = 14;
  // Mud: how caked each wheel, the underside and the body are (0 clean .. 1).
  private readonly wheelDirt: PaintControls[] = [];
  private readonly underDirt: PaintControls;
  private readonly bodyDirt: PaintControls;

  /** Her recovery kit's holders, by the part of hers they are on (null: one that stays). */
  private readonly holders: { mesh: THREE.Mesh; mount: string | null }[] = [];
  constructor(readonly kind: string = 'ranger') {
    this.spec = SPECS[kind] ?? SPECS.ranger;
    this.com = comDesign(this.spec);
    this.W = worksOf(kind);
    // Her recovery kit's holders on her outside (view/kitHolders.ts, change set 270): brackets, clips, pegs and cradles, one mesh.
    // (A mesh for those on each part of hers that comes off, hidden with it: change set 300.)
    const steel = new THREE.MeshLambertMaterial({ vertexColors: true, flatShading: true });
    const mounts = [...new Set((['plank', 'shovel', 'strap', 'rope', 'puller', 'bag', 'ramp'] as const).map((k) => kitMount(kind, k)))];
    for (const mount of mounts) {
      const geo = holderGeometry(kind, mount);
      if (!geo) continue;
      const mesh = new THREE.Mesh(geo, steel);
      mesh.name = 'kitHolders';
      this.design.add(mesh);
      this.holders.push({ mesh, mount });
    }
    const W = this.W;
    const CAB = W.cab;
    const DASH = CAB.dash;
    const STEERING = CAB.steering;
    this.mounts = wheelMountsDesign(this.spec);
    const N = this.mounts.length;
    this.group.name = 'truck';
    this.design.position.set(-this.com[0], -this.com[1], -this.com[2]);
    this.group.add(this.design);

    // ---- the body: every module's parts in one painted mesh, and the glass in another ----
    // (Put together again for a wreck from the panels she still has: `showDecay`.)
    const cab = this.cabParts();
    const bodyMat = this.painted('height');
    this.bodyDirt = bodyMat.userData.paint;
    const body = new THREE.Mesh(mergeParts(this.bodyParts(NOTHING, false)), bodyMat);
    body.name = 'truckBody';
    const glass = new THREE.Mesh(mergeParts(cab.glass), new THREE.MeshBasicMaterial({ color: PAINT.glass, transparent: true, opacity: CONFIG.decay.wreck.glassClear, depthWrite: false }));
    glass.name = 'truckGlass';
    glass.renderOrder = 2;
    this.body = body;
    this.glass = glass;
    // All that is the cab's (its glass, doors, controls, dials) goes in a frame of its own, in
    // the design frame's own numbers; a cab that tips turns about its hinge, so that frame
    // hangs in one on the hinge line.
    const tilt = this.spec.cabTilt;
    if (tilt) this.cabTip.position.set(0, tilt.hinge[0], tilt.hinge[1]);
    this.cab.position.copy(this.cabTip.position).negate();
    this.cabTip.add(this.cab);
    this.art.add(body, this.cabTip);
    this.cab.add(glass);
    // The rain cap on her vertical stack, on its hinge, lifted by her exhaust (view/stackCap.ts).
    // (The kinds drawn on the Ranger's chassis: the stack is its.)
    const C = this.spec.stackCap;
    if (C && !CARS[this.kind] && this.kind !== 'drover') {
      const [w, th, len] = C.size;
      this.cap = new THREE.Group();
      this.cap.position.set(C.hinge[0], C.hinge[1], C.hinge[2]);
      // A round flap, as a real one is (owner, 27 Nov 2026: it was square), its back edge on the
      // hinge, with a little ear there that the hinge pin goes through. One mesh, as before.
      const disc = new THREE.CylinderGeometry(w / 2, w / 2, th, 24).translate(0, th / 2, -len / 2);
      const ear = new THREE.BoxGeometry(0.03, th * 2, 0.02).translate(0, th, 0.004);
      this.cap.add(new THREE.Mesh(mergeParts([part(disc, PAINT.exhaust, 'rust'), part(ear, PAINT.exhaust, 'rust')]), this.painted('height')));
      this.art.add(this.cap);
    }
    if (tilt) {
      // (Her cab's shell is then a mesh of its own, to go up with it; and a button on the frame behind the cab tips it.)
      this.cabShell = new THREE.Mesh(mergeParts(this.shellParts(NOTHING)), this.painted('height'));
      // (Its work, her shell's, is drawn and found in its own frame as it sits shut: the design frame's numbers. S4.)
      this.cabShell.userData.workFrame = new THREE.Matrix4();
      this.cab.add(this.cabShell);
      const control = new Button('cabTilt', 'cabTilt', 'Cab: tip forward off the engine / let down', 'pulse', 0xc9a227);
      const at = TILT_BUTTON as unknown as Vec3;
      control.root.rotation.z = Math.PI / 2;
      control.root.position.set(...at);
      this.art.add(control.root);
      this.art.add(makeLabels([{ text: 'CAB TILT', pos: [at[0] + 0.005, at[1] + 0.07, at[2]], rot: [0, -Math.PI / 2, 0], w: 0.16, h: 0.035 }], { cellW: 256, cellH: 128 }));
      this.outside.push(control);
    }
    // (The far shape: made when she is first far off, `setFar`.)
    this.baked = new THREE.Mesh(new THREE.BufferGeometry(), this.painted('height'));
    this.baked.name = 'truckFar';
    this.baked.visible = false;
    this.baked.position.copy(this.design.position);
    this.group.add(this.baked);

    // ---- running gear ----
    const tracked = !!this.spec.track;
    const wheelGeo = mergeParts(CARS[this.kind]?.wheel ? CARS[this.kind].wheel!() : wheelParts(this.spec.wheel.radius, this.spec.wheel.width, W.wheel));
    this.fullWheel = wheelGeo;
    // (A tracked kind's road wheels share one paint: they are drawn together, with her tracks: `TrackGear`.)
    const roadPaint = tracked ? this.painted('radial') : null;
    // (A wheel with no tyre on it: the same less everything drawn in rubber but its valve.)
    const rubber = paintIndex('rubber');
    this.bareWheel = mergeParts(wheelParts(this.spec.wheel.radius, this.spec.wheel.width, W.wheel).filter((g) => (g.getAttribute('paint')?.getX(0) ?? -1) !== rubber));
    for (let i = 0; i < N; i++) {
      this.spin.push(0);
      const mat = roadPaint ?? this.painted('radial');
      this.wheelDirt.push(mat.userData.paint);
      const m = new THREE.Mesh(wheelGeo, mat);
      m.visible = !tracked;
      // (Its work, change set 290: drawn in the wheel's own frame, so it turns with it; that frame
      // into her design frame is the wheel as it stands at rest, as the parts register has it.)
      const wp = tracked ? undefined : placeOf(this.kind, `wheel${i}`);
      if (wp?.wheel !== undefined) {
        m.userData.workPlace = wp.id;
        m.userData.workFrame = new THREE.Matrix4().makeTranslation(wp.grip[0], wp.grip[1], wp.grip[2]).multiply(new THREE.Matrix4().makeRotationY(wp.side === 0 ? Math.PI : 0));
      }
      // (The holder is steered and squashed; the wheel turns inside it, so a let-down tyre's flat stays at the bottom.)
      const holder = new THREE.Group();
      holder.add(m);
      this.tyres.push(m);
      this.wheels.push(holder);
      this.art.add(holder);
    }
    const underMat = this.painted('height');
    this.underDirt = underMat.userData.paint;
    // (An axle for each pair of wheels: the front one, then each rear.)
    if (tracked && CARS[this.kind]?.run) {
      this.trackGear = new TrackGear(this.spec, CARS[this.kind].run!, wheelGeo, roadPaint!);
      this.art.add(this.trackGear.root);
    }
    // (None under a tracked vehicle: her road wheels hang on arms from the hull.)
    // (Nor under a workshop crane: her wheels are in forks and castors on her frame.)
    const bare = !!this.spec.crane?.hand;
    for (let a = 0; a < (tracked || bare ? 0 : N / 2); a++) {
      const front = a === 0;
      const m = new THREE.Mesh(mergeParts(axleParts(front, this.spec.axles.front.halfTrack, this.spec.wheel.width, W)), underMat);
      this.axles.push(m);
      this.art.add(m);
    }
    const springGeo = mergeParts(springParts(W.spring));
    const SPRING = W.spring;
    const TRANSFER = W.transfer;
    const shaftGeo = mergeParts(shaftParts());
    for (let i = 0; i < (tracked || bare ? 0 : N); i++) {
      const m = new THREE.Mesh(springGeo, underMat);
      m.position.set((i % 2 ? 1 : -1) * SPRING.x, SPRING.eyeY, this.mounts[i][2]);
      this.springs.push(m);
      this.art.add(m);
    }
    // (Nor under a trailer: nothing drives her wheels.)
    for (let i = 0; i < (tracked || this.spec.trailer ? 0 : 2); i++) {
      const m = new THREE.Mesh(shaftGeo, underMat);
      const at = i === 0 ? TRANSFER.front : TRANSFER.rear;
      m.position.set(at[0], at[1], at[2]);
      this.shafts.push(m);
      this.art.add(m);
    }

    // ---- the bonnet's side panels, each on its hinge along the bonnet's shoulder ----
    const panel = sidePanelParts();
    // (A cab that tips needs none: the cab is her bonnet.)
    for (const side of this.spec.cabTilt || CARS[this.kind] ? [] : [-1, 1]) {
      const parts = side > 0 ? panel.parts : panel.parts.map(mirrored);
      const a = new THREE.Vector3(side * panel.hingeFront[0], panel.hingeFront[1], panel.hingeFront[2]);
      const b = new THREE.Vector3(side * panel.hingeRear[0], panel.hingeRear[1], panel.hingeRear[2]);
      // The hinge's own frame: x along the hinge, z out of the panel's face.
      const x = b.clone().sub(a).normalize();
      const y = new THREE.Vector3().crossVectors(new THREE.Vector3(side, 0, 0), x).normalize();
      const z = new THREE.Vector3().crossVectors(x, y);
      const frame = new THREE.Matrix4().makeBasis(x, y, z).setPosition(a);
      const inverse = frame.clone().invert();
      const mat = this.painted('height');
      const mesh = new THREE.Mesh(holey(merged(parts.map((p) => p.clone())).applyMatrix4(inverse)), mat);
      const handle = new THREE.Vector3(side * (panel.hingeFront[0] + panel.hingeRear[0]) / 2 + side * 0.04, 1.38, (panel.hingeFront[2] + panel.hingeRear[2]) / 2).applyMatrix4(inverse);
      // (Under a cab that stands over the engine they are hatches: they lift only until they stand out level, under the cab's floor.)
      const over = false;
      const control = new HingedPanel(side < 0 ? 'bonnetLeft' : 'bonnetRight', side < 0 ? 'bonnetLeft' : 'bonnetRight', side < 0 ? `${over ? 'Engine hatch' : 'Bonnet side panel'} (the fuel side): lift / shut` : `${over ? 'Engine hatch' : 'Bonnet side panel'} (exhaust and electrics): lift / shut`, mesh, handle, side * (over ? 1.35 : 2.45), (t) => t.bonnet[side < 0 ? 0 : 1]);
      frame.decompose(control.root.position, control.root.quaternion, control.root.scale);
      this.art.add(control.root);
      // (Its dents are reckoned in her frame: before it is hung on a fold's hinge, below.)
      this.keepForDents(control.root, mesh);
      // A TWO-HINGED BONNET (CONFIG.truck.bonnetFold; owner, 21 Nov 2026): the panel hangs on its
      // half of the top, which turns about the centre hinge. Shut, the half is drawn as part of
      // her body; while a half is up, both are drawn here and the body is drawn without its top.
      if (this.spec.bonnetFold) {
        const halfDef = bonnetTopHalf(side < 0 ? -1 : 1);
        const a0 = new THREE.Vector3(...halfDef.axisFront);
        const along = new THREE.Vector3(...halfDef.axisRear).sub(a0).normalize();
        const up = new THREE.Vector3(0, 1, 0).addScaledVector(along, -along.y).normalize();
        const foldFrame = new THREE.Matrix4().makeBasis(along, up, new THREE.Vector3().crossVectors(along, up)).setPosition(a0);
        const hinge = new THREE.Group();
        foldFrame.decompose(hinge.position, hinge.quaternion, hinge.scale);
        const pivot = new THREE.Group();
        hinge.add(pivot);
        const toFold = foldFrame.clone().invert();
        const halfMat = this.painted('height');
        const half = new THREE.Mesh(merged(halfDef.parts).applyMatrix4(toFold), halfMat);
        half.visible = false;
        pivot.add(half);
        toFold.clone().multiply(frame).decompose(control.root.position, control.root.quaternion, control.root.scale);
        pivot.add(control.root);
        this.art.add(hinge);
        const i = side < 0 ? 0 : 1;
        control.fold = { channel: side < 0 ? 'bonnetFoldLeft' : 'bonnetFoldRight', read: (t) => !!t.bonnetUp?.[i] };
        // (Folded up, the panel's handle is high overhead: the half itself takes the click that folds it down.)
        control.hitObjects.push(half);
        this.folds.push({ i, sign: side > 0 ? 1 : -1, pivot, half, mat: halfMat, angle: 0 });
      }
      this.outside.push(control);
      this.panels.push(control);
      this.placeMeshes.set(side < 0 ? 'bonnetL' : 'bonnetR', mesh);
      mesh.userData.workFrame = frame.clone();
    }

    // ---- the scout's bonnet: one flat lid, hinged across her at the scuttle ----
    if (CARS[this.kind] && CARS[this.kind].parts().lid.parts.length) {
      const lid = CARS[this.kind].parts().lid;
      const mesh = new THREE.Mesh(holey(merged(lid.parts.map((p) => p.translate(-lid.hinge[0], -lid.hinge[1], -lid.hinge[2])))), this.painted('height'));
      const [nose, ...sides] = lid.handles.map((h) => new THREE.Vector3(h[0] - lid.hinge[0], h[1] - lid.hinge[1], h[2] - lid.hinge[2]));
      const control = new HingedPanel('bonnetLid', 'bonnetLid', tracked ? 'Engine deck: lift / shut' : 'Bonnet: lift / shut', mesh, nose, lid.open ?? CONFIG.lidOpen, (t) => t.bonnet[0], sides);
      control.root.position.set(...lid.hinge);
      this.design.add(control.root);
      this.outside.push(control);
      this.folding.push(control);
      this.lid = control;
      this.keepForDents(control.root, mesh);
      this.placeMeshes.set('lid', mesh);
      mesh.userData.workFrame = new THREE.Matrix4().makeTranslation(lid.hinge[0], lid.hinge[1], lid.hinge[2]);
    }

    // ---- a wrecker's crane: its head turning on the slewing ring, the jib on its pivot in that, the ram between them; and the six buttons at her tail ----
    // (A workshop crane's: her boom on the mast's pin and its ram, and the pump's four buttons on her mast facing her handle. Change set 222.)
    if (this.spec.crane?.hand) {
      const C = this.spec.crane;
      const turn = new THREE.Group();
      turn.name = 'crane';
      turn.position.set(C.pivot[0], C.pivot[1], C.pivot[2]);
      const mat = this.painted('height');
      turn.add(new THREE.Mesh(merged(kelsoHead()), mat));
      this.jib = new THREE.Group();
      this.jib.add(new THREE.Mesh(merged(kelsoBoom()), mat));
      this.ram = new THREE.Mesh(mergeParts([part(new THREE.CylinderGeometry(0.035, 0.035, 0.4, 8).translate(0, 0.2, 0), PAINT.chassis, 'chassis'), part(new THREE.CylinderGeometry(0.018, 0.018, 0.45, 8).translate(0, 0.55, 0), PAINT.steel, 'bare')]), mat);
      this.ram.position.set(KELSO_RAM.foot[0], KELSO_RAM.foot[1], KELSO_RAM.foot[2]);
      this.ramAt = KELSO_RAM;
      turn.add(this.jib, this.ram);
      this.jibTurn = turn;
      this.art.add(turn);
      const box = new THREE.Group();
      box.position.set(KELSO_BOX.x, KELSO_BOX.y, KELSO_BOX.z);
      box.rotation.y = Math.PI;
      const labels: LabelSpec[] = [];
      for (const b of KELSO_BUTTONS) {
        const control = new Button(b.channel, b.channel, b.label, 'momentary', b.color);
        control.root.rotation.x = Math.PI / 2;
        control.root.position.set(b.x, b.y, 0);
        box.add(control.root);
        this.outside.push(control);
      }
      for (const [text, x] of KELSO_WORDS) labels.push({ text, pos: [x, 0.09, 0.004], w: 0.1, h: 0.03 });
      box.add(makeLabels(labels, { cellW: 256, cellH: 128 }));
      this.art.add(box);
    } else if (this.spec.crane) {
      const C = this.spec.crane;
      const turn = new THREE.Group();
      turn.name = 'crane';
      turn.position.set(C.pivot[0], C.pivot[1], C.pivot[2]);
      const mat = this.painted('height');
      turn.add(new THREE.Mesh(merged(droverCraneHead()), mat));
      this.jib = new THREE.Group();
      this.jib.add(new THREE.Mesh(merged(droverJib()), mat));
      // (The ram: a bright rod in a barrel, drawn between its foot on the head and its lug under the jib.)
      this.ram = new THREE.Mesh(mergeParts([part(new THREE.CylinderGeometry(0.075, 0.075, 0.55, 8).translate(0, 0.275, 0), PAINT.oliveDark, 'army'), part(new THREE.CylinderGeometry(0.04, 0.04, 0.5, 8).translate(0, 0.75, 0), PAINT.steel, 'bare')]), mat);
      this.ram.position.set(RAM.foot[0], RAM.foot[1], RAM.foot[2]);
      turn.add(this.jib, this.ram);
      this.jibTurn = turn;
      this.art.add(turn);
      // The button box on her left side (drover.ts PENDANT): built facing +z, then turned to look out to her left.
      const box = new THREE.Group();
      box.position.set(PENDANT.x, PENDANT.y, PENDANT.z);
      box.rotation.y = -Math.PI / 2;
      const labels: LabelSpec[] = [];
      for (const b of CRANE_BUTTONS) {
        const control = new Button(b.channel, b.channel, b.label, 'momentary', b.color);
        // (A button's cap faces along its own y: turned to face out of the box.)
        control.root.rotation.x = Math.PI / 2;
        control.root.position.set(b.x, b.y, 0);
        box.add(control.root);
        this.outside.push(control);
      }
      for (const [text, x] of CRANE_WORDS) labels.push({ text, pos: [x, 0.14, 0.004], w: 0.12, h: 0.035 });
      box.add(makeLabels(labels, { cellW: 256, cellH: 128 }));
      this.art.add(box);
      // Her two stabiliser legs: each a beam that slides out and a jack that goes down (moved in update()).
      for (const side of [-1, 1]) {
        const leg = droverLeg();
        const shape = (g: typeof leg.beam) => merged(side < 0 ? g.map(mirrored) : g);
        const beam = new THREE.Mesh(shape(leg.beam), mat);
        const ram = new THREE.Mesh(shape(leg.ram), mat);
        const g = new THREE.Group();
        g.position.set(side * C.legs.at[0], C.legs.at[1], C.legs.at[2]);
        g.add(beam, ram);
        this.art.add(g);
        this.legs.push({ beam, ram, root: g });
      }
    }

    // ---- the winch's own buttons outside her, by the winch (works.ts `winchBox`): held, as a crane's are ----
    if (W.winchBox) {
      const B = W.winchBox;
      // (Built facing +z, then turned to look the way the box looks.)
      const box = new THREE.Group();
      box.position.set(...B.at);
      box.rotation.y = { aft: 0, fore: Math.PI, left: -Math.PI / 2, right: Math.PI / 2 }[B.face];
      box.add(new THREE.Mesh(new THREE.BoxGeometry(0.17, 0.1, 0.035).translate(0, 0, -0.0175), new THREE.MeshLambertMaterial({ color: 0x23282c, flatShading: true })));
      const labels: LabelSpec[] = [{ text: 'WINCH', pos: [0, 0.036, 0.003], w: 0.07, h: 0.018 }];
      for (const [channel, label, x, color, word] of [
        ['hoistIn', 'Winch: wind in (hold; the engine must be running)', -0.04, 0x2f6b34, 'IN'],
        ['hoistOut', 'Winch: pay out (hold)', 0.04, 0x8e2b22, 'OUT'],
      ] as [string, string, number, number, string][]) {
        const control = new Button(`winchBox-${channel}`, channel, label, 'momentary', color);
        control.root.rotation.x = Math.PI / 2;
        control.root.position.set(x, -0.004, 0);
        box.add(control.root);
        this.outside.push(control);
        labels.push({ text: word, pos: [x, -0.04, 0.003], w: 0.04, h: 0.014 });
      }
      box.add(makeLabels(labels, { cellW: 256, cellH: 72 }));
      this.art.add(box);
    }

    // ---- a TRAILER (run 4, H3): her drawbar, swinging on the turntable; and two buttons on her headboard, the coupling and her parking brake ----
    if (this.spec.trailer && !this.spec.crane?.hand) {
      const TRL = this.spec.trailer;
      this.drawbar = new THREE.Mesh(merged(sixtyBar()), this.painted('height'));
      this.drawbar.position.set(TRL.pivot[0], TRL.pivot[1], TRL.pivot[2]);
      this.art.add(this.drawbar);
      const labels: LabelSpec[] = [];
      for (const [channel, label, at, color, word] of [
        ['hitch', "Drawbar: uncouple (she couples herself when a truck's tow hook comes to the bar's eye)", SIXTY_BUTTONS.hitch, 0xc9a227, 'COUPLING'],
        ['trailerBrake', 'Parking brake: on / off', SIXTY_BUTTONS.brake, 0x8e2b22, 'BRAKE'],
      ] as [string, string, Vec3, number, string][]) {
        const control = new Button(channel, channel, label, 'pulse', color, channel === 'hitch' ? (t) => !!t.hitch : (t) => t.handbrake);
        // (On her left side, facing out.)
        control.root.rotation.z = Math.PI / 2;
        control.root.position.set(...at);
        this.art.add(control.root);
        this.outside.push(control);
        this.hitchControls.push(control);
        labels.push({ text: word, pos: [at[0] - 0.005, at[1] + 0.07, at[2]], rot: [0, -Math.PI / 2, 0], w: 0.16, h: 0.035 });
      }
      this.art.add(makeLabels(labels, { cellW: 256, cellH: 128 }));
    }

    const side0 = (d: string): number => (d === 'left' ? -1 : 1);
    // ---- the Ranger's tailgate, on its hinges along the bed's tail: let down, you reach in (and step up) from behind ----
    if (this.kind === 'ranger') {
      const parts = bedParts().filter((g) => g.userData.panel === 'tailgate');
      const hinge = new THREE.Vector3(0, BED.floor, BED.rear);
      const mesh = new THREE.Mesh(holey(merged(parts.map((g) => g.clone().translate(-hinge.x, -hinge.y, -hinge.z)))), this.painted('height'));
      const top = BED.side;
      const control = new HingedPanel('gate', 'gate', 'Tailgate: let down / put up', mesh, new THREE.Vector3(0, top, 0), CONFIG.truck.gateOpenDeg * (Math.PI / 180), (t) => !!t.gate, [new THREE.Vector3(-0.7, top, 0), new THREE.Vector3(0.7, top, 0)]);
      control.root.position.copy(hinge);
      this.art.add(control.root);
      this.outside.push(control);
      this.folding.push(control);
      this.keepForDents(control.root, mesh);
      this.placeMeshes.set('tailgate', mesh);
      mesh.userData.workFrame = new THREE.Matrix4().makeTranslation(hinge.x, hinge.y, hinge.z);
      this.gateControl = control;
    }

    // ---- the Scout's tail door, on its upright hinge down her left rear corner: opened, her load floor is to hand (owner, 21 Nov 2026) ----
    if (this.kind === 'scout') {
      const sp = scoutParts();
      const parts = sp.body.filter((g) => g.userData.panel === 'tailgate');
      // (Its own frame: x up the hinge, y across the door toward her right, z out of her back face's inside.)
      const frame = new THREE.Matrix4().makeBasis(new THREE.Vector3(0, 1, 0), new THREE.Vector3(1, 0, 0), new THREE.Vector3(0, 0, -1)).setPosition(...sp.tailHinge!);
      const inverse = frame.clone().invert();
      const mesh = new THREE.Mesh(holey(mergeParts(parts.map((g) => g.clone())).applyMatrix4(inverse)), this.painted('height'));
      const pane = new THREE.Mesh(sp.tailGlass!.clone().applyMatrix4(inverse), glass.material);
      pane.renderOrder = 2;
      mesh.add(pane);
      const handle = new THREE.Vector3(...sp.tailHandle!).applyMatrix4(inverse);
      // (Out from her back: about its hinge the other way to the cab doors.)
      const control = new HingedPanel('gate', 'gate', 'Tail door: open / shut', mesh, handle, -CONFIG.truck.doorOpenDeg * (Math.PI / 180), (t) => !!t.gate);
      frame.decompose(control.root.position, control.root.quaternion, control.root.scale);
      this.art.add(control.root);
      this.outside.push(control);
      this.folding.push(control);
      this.keepForDents(control.root, mesh);
      this.placeMeshes.set('tailgate', mesh);
      mesh.userData.workFrame = frame.clone();
      this.gateControl = control;
    }

    // ---- her lockers (CONFIG lockers): a chest's walls where she has none drawn, and every locker's door on its hinge ----
    (this.spec.lockers ?? []).forEach((L, k) => {
      const [x0, x1, y0, y1, z0, z1] = L.box;
      const T = 0.025;
      const paint = this.painted('height');
      if (L.door !== 'top' && this.kind === 'carrier') {
        // An under-deck locker (none drawn for her): its back, top, floor and ends; its door on her side.
        const inner = side0(L.door) < 0 ? x1 : x0;
        const walls = [span(inner - (side0(L.door) < 0 ? 0 : T), inner + (side0(L.door) < 0 ? T : 0), y0, y1, z0, z1, PAINT.oliveDark, 'army'), span(x0, x1, y1, y1 + T, z0 - T, z1 + T, PAINT.oliveDark, 'army'), span(x0, x1, y0 - T, y0, z0 - T, z1 + T, PAINT.oliveDark, 'army'), span(x0, x1, y0, y1, z0 - T, z0, PAINT.oliveDark, 'army'), span(x0, x1, y0, y1, z1, z1 + T, PAINT.oliveDark, 'army')];
        // (Two hangers up to the frame.)
        for (const z of [z0 + 0.15, z1 - 0.15]) walls.push(span(inner - 0.02, inner + 0.02, y1, 1.32, z - 0.03, z + 0.03, PAINT.chassis, 'chassis'));
        this.art.add(new THREE.Mesh(merged(walls), paint));
      }
      if (L.door === 'top') {
        // A tool chest standing on her bed or deck: its four walls (the floor is hers).
        const walls = [span(x0 - T, x1 + T, y0, y1, z0 - T, z0, PAINT.oliveDark, 'army'), span(x0 - T, x1 + T, y0, y1, z1, z1 + T, PAINT.oliveDark, 'army'), span(x0 - T, x0, y0, y1, z0, z1, PAINT.oliveDark, 'army'), span(x1, x1 + T, y0, y1, z0, z1, PAINT.oliveDark, 'army')];
        // (Two carrying handles on its ends.)
        for (const x of [x0 - T - 0.02, x1 + T + 0.02]) walls.push(span(x - 0.012, x + 0.012, y1 - 0.12, y1 - 0.09, (z0 + z1) / 2 - 0.08, (z0 + z1) / 2 + 0.08, PAINT.steel, 'bare'));
        this.art.add(new THREE.Mesh(merged(walls), paint));
      }
      // The door: a side door hinged upright at its front edge, or the chest's lid hinged at its front edge.
      const side = L.door === 'left' ? -1 : 1;
      const top = L.door === 'top';
      const face = side > 0 ? x1 + T : x0 - T;
      const hinge = top ? new THREE.Vector3(0, y1, z0 - T) : new THREE.Vector3(face, y0, z0 - 0.01);
      const frame = top
        ? new THREE.Matrix4().makeTranslation(hinge.x, hinge.y, hinge.z)
        : new THREE.Matrix4().makeBasis(new THREE.Vector3(0, 1, 0), new THREE.Vector3(0, 0, 1), new THREE.Vector3(1, 0, 0)).setPosition(hinge);
      const inverse = frame.clone().invert();
      const leaf = top
        ? [span(x0 - T - 0.01, x1 + T + 0.01, y1, y1 + 0.03, z0 - T, z1 + T + 0.01, PAINT.olive, 'army'), span(-0.09, 0.09, y1 + 0.03, y1 + 0.05, z1 - 0.06, z1 - 0.02, PAINT.steel, 'bare')]
        : [span(Math.min(face, face + side * 0.014), Math.max(face, face + side * 0.014), y0 + 0.03, y1, z0 - 0.01, z1 + 0.01, PAINT.oliveDark, 'army'), span(Math.min(face + side * 0.014, face + side * 0.036), Math.max(face + side * 0.014, face + side * 0.036), (y0 + y1) / 2 - 0.02, (y0 + y1) / 2 + 0.02, z1 - 0.16, z1 - 0.04, PAINT.steel, 'bare')];
      // (Its own material: a hand on it lights the door alone, not the chest round it.)
      const mesh = new THREE.Mesh(merged(leaf).applyMatrix4(inverse), this.painted('height'));
      const handle = (top ? new THREE.Vector3(0, y1 + 0.05, z1 - 0.04) : new THREE.Vector3(face + side * 0.03, (y0 + y1) / 2, z1 - 0.1)).applyMatrix4(inverse);
      const channel = `locker${k}`;
      const name = top ? 'Tool chest: open / shut' : `Locker (${side < 0 ? 'her left' : 'her right'}): open / shut`;
      const control = new HingedPanel(channel, channel, name, mesh, handle, top ? -1.9 : side * 1.75, (t) => !!t.lockers?.[k]);
      if (L.place) this.lockerDoors.push({ control, place: L.place });
      frame.decompose(control.root.position, control.root.quaternion, control.root.scale);
      this.art.add(control.root);
      this.outside.push(control);
      this.folding.push(control);
    });

    // ---- a transporter's two ramps, folding as one on the hinge at her tail ----
    if (this.kind === 'carrier' || this.kind === 'sixty') {
      const r = this.kind === 'sixty' ? sixtyRamps() : carrierRamps();
      const mesh = new THREE.Mesh(merged(r.parts), this.painted('height'));
      const control = new HingedPanel('ramps', 'ramps', 'Ramps: let down / fold up', mesh, r.handles[0], r.open, (t) => t.ramps, r.handles.slice(1));
      control.root.position.set(...r.hinge);
      this.art.add(control.root);
      this.outside.push(control);
      this.folding.push(control);
    }

    // ---- the cab's doors, each on its upright hinge at its front edge ----
    // (Worked from the seat as well as from outside: to see down to the front wheel, open the door.)
    // (A kind with no doors drawn, a tank, has none.)
    for (const side of cab.door.length ? [-1, 1] : []) {
      const parts = side > 0 ? cab.door : cab.door.map(mirrored);
      const frame = new THREE.Matrix4().makeBasis(new THREE.Vector3(0, 1, 0), new THREE.Vector3(0, 0, 1), new THREE.Vector3(1, 0, 0)).setPosition(side * cab.doorHinge[0], cab.doorHinge[1], cab.doorHinge[2]);
      const inverse = frame.clone().invert();
      const mesh = new THREE.Mesh(holey(merged(parts.map((p) => p.clone())).applyMatrix4(inverse)), this.painted('height'));
      const pane = new THREE.Mesh((side > 0 ? cab.doorGlass.right : cab.doorGlass.left).clone().applyMatrix4(inverse), glass.material);
      pane.renderOrder = 2;
      mesh.add(pane);
      const [inside, outside] = cab.doorHandles.map((h) => new THREE.Vector3(side * h[0], h[1], h[2]).applyMatrix4(inverse));
      const name = side < 0 ? 'doorLeft' : 'doorRight';
      const control = new HingedPanel(name, name, side < 0 ? "Driver's door: open / shut" : "Passenger's door: open / shut", mesh, inside, side * CONFIG.truck.doorOpenDeg * (Math.PI / 180), (t) => t.doors[side < 0 ? 0 : 1], [outside]);
      frame.decompose(control.root.position, control.root.quaternion, control.root.scale);
      this.cab.add(control.root);
      this.outside.push(control);
      this.doors.push(control);
      this.keepForDents(control.root, mesh);
      this.placeMeshes.set(side < 0 ? 'doorL' : 'doorR', mesh);
      mesh.userData.workFrame = frame.clone();
    }

    // ---- the parts worked by hand to find and fix a fault ----
    this.live = buildLiveParts(this.art, W);
    this.outside.push(...this.live.controls);

    // ---- the cab's controls ----
    // (A tracked vehicle has no wheel: two steering levers, each slowing its own track. Change set 220.)
    const SL = CAB.steerLevers;
    if (tracked && SL) {
      this.steeringWheel = null;
      for (const side of [0, 1] as const) {
        const l = new SteerLever(side ? 'leverR' : 'leverL', side ? 'leverR' : 'leverL', SL.length, side);
        l.root.position.set(side ? SL.pivot[0] : -SL.pivot[0], SL.pivot[1], SL.pivot[2]);
        this.steerLevers.push(l);
      }
    } else {
      this.steeringWheel = new Wheel('wheel', STEERING.radius, this.spec.steering.turns);
      this.steeringWheel.root.position.set(STEERING.centre[0], STEERING.centre[1], STEERING.centre[2]);
      this.steeringWheel.root.rotation.x = STEERING.tilt;
    }
    const steering: Control[] = this.steeringWheel ? [this.steeringWheel] : this.steerLevers;
    const gear = new GearStick('gear', CAB.gear.length, CAB.gear.planeAngle, CAB.gear.depthAngle, this.spec.gearbox.gears.length - 2);
    gear.root.position.set(...(CAB.gear.pivot as unknown as Vec3));
    const lever = (id: string, at: { pivot: readonly number[]; length: number }, o: Omit<ConstructorParameters<typeof NotchLever>[1], 'length'>) => {
      const l = new NotchLever(id, { ...o, length: at.length });
      l.root.position.set(at.pivot[0], at.pivot[1], at.pivot[2]);
      return l;
    };
    // Forward is the lower angle. Range: forward HIGH. Drive: forward 2WD. Diff: forward OPEN.
    const range = lever('range', CAB.range, { label: 'Range: forward HIGH, back LOW (in neutral or stopped)', channel: 'range', knobColor: 0xd9b327, notches: [{ angle: -0.35, value: 1 }, { angle: 0.35, value: 0 }], read: (t) => t.range });
    const fourWD = lever('fourWD', CAB.fourWD, { label: 'Front axle: forward rear-wheel drive, back FOUR-WHEEL DRIVE', channel: 'fourWD', knobColor: 0xb8402c, notches: [{ angle: -0.35, value: 0 }, { angle: 0.35, value: 1 }], read: (t) => (t.fourWD ? 1 : 0) });
    const diffLock = lever('diffLock', CAB.diffLock, { label: this.spec.diffLock.front ? 'Differentials, front and rear: forward open, back LOCKED' : 'Rear differential: forward open, back LOCKED', channel: 'diffLock', knobColor: 0x3d6fa8, notches: [{ angle: -0.35, value: 0 }, { angle: 0.35, value: 1 }], read: (t) => (t.diffLock ? 1 : 0) });
    // (A car's handbrake pulls up, a click a tooth, and only goes down with its button in: change set 285.)
    const handbrake = CAB.carHandbrake ? new CarHandbrake('handbrake', CAB.handbrake.length) : lever('handbrake', CAB.handbrake, { label: 'Handbrake: back ON', channel: 'handbrake', knobColor: 0x8a8d90, notches: [{ angle: -0.15, value: 0 }, { angle: CAB.handbrakeOn ?? 0.5, value: 1 }], read: (t) => (t.handbrake ? 1 : 0) });
    if (CAB.carHandbrake) handbrake.root.position.set(CAB.handbrake.pivot[0], CAB.handbrake.pivot[1], CAB.handbrake.pivot[2]);
    const handThrottle = lever('handThrottle', CAB.handThrottle, {
      label: 'Hand throttle: back for more revs',
      channel: 'handThrottle',
      knobColor: 0x4f8a4a,
      notches: [0, 0.25, 0.5, 0.75, 1].map((value, i) => ({ angle: -0.4 + i * 0.2, value })),
      read: (t) => Math.round(t.handThrottle * 4) / 4,
    });
    const winch = lever('winch', CAB.winch, { label: 'Winch: back to WIND IN, forward to pay out (hold)', channel: 'winch', knobColor: 0xd9792a, home: 1, notches: [{ angle: -0.4, value: -1 }, { angle: 0, value: 0 }, { angle: 0.4, value: 1 }], read: (t) => t.winchLever });

    // The dash's switches: each stands out of the dash's face.
    const dash = new THREE.Group();
    dash.position.set(0, DASH.y, DASH.z);
    dash.rotation.x = DASH.tilt;
    const onDash = <C extends Control>(c: C, at: { x: number; u: number }): C => {
      c.root.position.set(at.x, at.u, 0);
      c.root.rotation.x = Math.PI / 2;
      dash.add(c.root);
      return c;
    };
    const master = onDash(new Toggle('master', 'master', 'Battery master switch', (t) => t.master), CAB.master);
    const lamps = onDash(new Toggle('lights', 'lights', 'Headlamps', (t) => t.lights), CAB.lamps);
    const starter = onDash(new Button('starter', 'starter', 'Starter (hold)', 'momentary', 0x2f6b34, (t) => t.engine.cranking), CAB.starter);
    // (On a petrol engine this knob is her CHOKE: sim/ignition.ts. Her ignition, the master switch, stops her.)
    const petrol = isPetrol(this.spec);
    const stop = onDash(new PullKnob('stop', 'stop', petrol ? 'Choke: pull out to start her cold, push in once she is warm' : 'Engine stop: pull to stop her, push back in to run', petrol ? 0x3a3c3e : 0xa32e24, (t) => t.stop), CAB.stop);
    // (A tracked vehicle has no range, front axle or differential lock to work; a vehicle with no winch, no winch lever.)
    const drive = tracked ? [] : [range, fourWD, diffLock];
    const levers = [gear, ...drive, handbrake, handThrottle, ...(this.spec.noWinch ? [] : [winch])];
    this.controls.push(...steering, ...levers, master, lamps, starter, stop, ...this.doors);
    // A big truck's WORK switch: her work lights over her deck (CONFIG.truck.workLights).
    const work = this.spec.workLights && CAB.work ? onDash(new Toggle('workLights', 'workLights', 'Work lights (over her deck)', (t) => !!t.workLights), CAB.work) : null;
    if (work) {
      work.root.userData.noInk = true;
      this.controls.push(work);
    }
    // A big truck's AIR lever (central tyre inflation): forward lets the tyres down, back pumps them up, the middle holds. It stays where it is put.
    if (this.spec.ctis && CAB.ctis) {
      const air = lever('ctis', CAB.ctis, { label: 'AIR (tyres): forward to let them DOWN, back to pump them UP (engine running), middle to hold', channel: 'ctis', knobColor: 0xe8e4d8, notches: [{ angle: -0.4, value: -1 }, { angle: 0, value: 0 }, { angle: 0.4, value: 1 }], read: (t) => t.ctis });
      this.cab.add(air.root);
      this.controls.push(air);
    }
    for (const c of [...steering, ...levers]) this.cab.add(c.root);

    // The instruments (truck/dials.ts): the faces and warning lamps as one mesh, and a needle each
    // (oil, water, volts, fuel, then the rev counter's, longer). The bezels are part of the body.
    const G = CAB.gauges;
    const dialsPanel = dialPanel(
      [{ x: G.rev.x, u: G.rev.u, r: G.rev.radius }, ...G.x.map((x) => ({ x, u: G.u, r: G.radius }))],
      (['oil', 'temp', 'charge'] as const).map((id, i) => ({ id, x: G.x[i], u: G.lampU })),
      G.lampRadius,
    );
    dialsPanel.mesh.position.z = 0.0088;
    this.dials = dialsPanel.mesh;
    this.lightDials = dialsPanel.light;
    dash.add(dialsPanel.mesh);
    const needleMat = new THREE.MeshBasicMaterial({ color: 0xe8e2cc });
    const needle = (x: number, u: number, r: number): void => {
      const n = new THREE.Mesh(new THREE.BoxGeometry(0.0045, r * 0.86, 0.002).translate(0, r * 0.3, 0), needleMat);
      n.position.set(x, u, 0.0105);
      n.userData.noInk = true;
      dash.add(n);
      this.needles.push(n);
    };
    G.x.forEach((x) => needle(x, G.u, G.radius));
    needle(G.rev.x, G.rev.u, G.rev.radius);
    // A big truck's tyre gauge: its face, and its own needle (the sixth).
    const TG = CAB.tyreGauge;
    if (this.spec.ctis && TG) {
      const face = tyreGaugeFace(TG.radius);
      face.position.set(TG.x, TG.u, 0.0088);
      dash.add(face);
      this.tyreFace = face;
      needle(TG.x, TG.u, TG.radius);
    }
    // The inclinometer (owner, 22 Nov 2026): ROLL (her from behind) and PITCH (her from the
    // side), each a white silhouette of a truck that tilts as she does, against a fixed scale.
    const IN = CAB.incline;
    if (IN && !this.spec.trailer) {
      (['roll', 'pitch'] as const).forEach((which, i) => {
        const x = IN.x + i * IN.step;
        const face = inclineFace(which, IN.radius);
        face.position.set(x, IN.u, 0.0088);
        dash.add(face);
        this.inclineFaces.push(face);
        const shape = new THREE.Mesh(inclineShape(which, IN.radius), needleMat);
        shape.position.set(x, IN.u, 0.0105);
        shape.userData.noInk = true;
        dash.add(shape);
        this.inclineShapes.push(shape);
      });
    }
    // (The dash's switches are small things: an ink line would swamp them in the cel-shaded look.)
    for (const c of [master, lamps, starter, stop]) c.root.userData.noInk = true;
    this.cab.add(dash);
    this.fan = new THREE.Mesh(mergeParts(CARS[this.kind] ? CARS[this.kind].fan() : this.kind === 'drover' ? droverFan() : fanParts()), bodyMat);
    this.fan.position.set(W.engine.fan[0], W.engine.fan[1], W.engine.fan[2]);
    this.art.add(this.fan);
    // The headlamps' lenses lit: a bright disc over each (they make their own light, so they show in the dark).
    this.lampGlow = new THREE.Mesh(lensGlow(W, NOTHING), new THREE.MeshBasicMaterial({ color: CONFIG.day.lamps.colour, fog: false }));
    this.lampGlow.visible = false;
    this.art.add(this.lampGlow);
    // Her work lamps' glass lit (a big truck's: CONFIG.truck.workLights).
    const workGlow = workLightGlow(this.kind);
    if (workGlow) {
      this.workGlow = new THREE.Mesh(workGlow, new THREE.MeshBasicMaterial({ color: CONFIG.workLights.colour, fog: false }));
      this.workGlow.visible = false;
      this.workGlow.userData.noInk = true;
      this.art.add(this.workGlow);
    }
    this.cab.add(makeLabels(this.cabLabels(), { cellW: 256, cellH: 128 }));

    // The winch's hook and cable.
    this.hook = new THREE.Mesh(mergeParts([part(new THREE.TorusGeometry(0.075, 0.02, 6, 12, Math.PI * 1.5).rotateY(Math.PI / 2), PAINT.steel, 'bare'), part(new THREE.BoxGeometry(0.05, 0.12, 0.05).translate(0, 0.13, 0), PAINT.steel, 'bare')]), this.painted('height'));
    this.hook.name = 'hook';
    this.cable = new THREE.InstancedMesh(new THREE.CylinderGeometry(0.011, 0.011, 1, 5, 1, true).translate(0, 0.5, 0), new THREE.MeshLambertMaterial({ color: 0x55585c }), this.cablePoints - 1);
    this.cable.frustumCulled = false;
    this.cable.name = 'cable';
    this.world.add(this.hook, this.cable);
    // Her merged shape near (view/truckMerge.ts): all but what moves on its own while she is
    // driven; and, while you sit in her, her cab's controls and dials (under your hands and eyes).
    // (Her body is one mesh already: left as it is, so making the merged shape never copies its tens of thousands of faces.)
    const live = new Set<THREE.Object3D>([this.body, ...this.wheels, ...this.axles, ...this.springs, ...this.shafts, this.fan, this.lampGlow]);
    if (this.workGlow) live.add(this.workGlow);
    if (this.cap) live.add(this.cap);
    if (this.trackGear) live.add(this.trackGear.root);
    this.merge = new TruckMerge(this.art, this.body, live, new Set<THREE.Object3D>([...this.needles, ...this.inclineShapes, ...this.controls.map((c) => c.root), ...this.steerLevers.map((c) => c.root)]));
  }
  /** Her merged shape near (view/truckMerge.ts): the app says when she may be merged (`mergeNear`). */
  private readonly merge: TruckMerge;
  /**
   * Each frame while she is drawn near: merged if `may` (nobody working on her) and nothing on
   * her has changed for a moment, else in her own parts. True when it was made again this frame.
   */
  mergeNear(may: boolean, seated: boolean, now: number): boolean {
    if (this.far) return false;
    this.merge.seated = seated;
    return this.merge.step(may && !CONFIG.merge.off, now);
  }
  /** Merged now (for the checks), and how long its last making took (ms). */
  get mergedNow(): { on: boolean; ms: number; builds: number } {
    return { on: this.merge.merged, ms: this.merge.lastBuildMs, builds: this.merge.builds };
  }

  /** The gauges: a bright rim round each dial and each warning lamp (merged into the body; the faces are truck/dials.ts's picture). */
  private gaugeFaces(): THREE.BufferGeometry[] {
    const out: THREE.BufferGeometry[] = [];
    const D = this.W.cab.dash;
    const rim = (x: number, u: number, r: number, deep: number): void => {
      // (A bezel: a tube and the ring on its front, round the dial and not over it: a solid
      // drum's front face lay within a millimetre of the dial's and the two flickered.)
      out.push(part(new THREE.CylinderGeometry(r + 0.007, r + 0.01, deep, 18, 1, true).rotateX(Math.PI / 2).rotateX(D.tilt).translate(...dashPointOf(D, x, u, 0.002)), 0xb9b7ae, 'bare'));
      out.push(part(new THREE.RingGeometry(r, r + 0.007, 18).translate(0, 0, deep / 2).rotateX(D.tilt).translate(...dashPointOf(D, x, u, 0.002)), 0xb9b7ae, 'bare'));
    };
    const G = this.W.cab.gauges;
    for (const x of G.x) rim(x, G.u, G.radius, 0.012);
    rim(G.rev.x, G.rev.u, G.rev.radius, 0.012);
    const TG = this.W.cab.tyreGauge;
    if (this.spec.ctis && TG) rim(TG.x, TG.u, TG.radius, 0.012);
    const IN = this.W.cab.incline;
    if (IN && !this.spec.trailer) for (const i of [0, 1]) rim(IN.x + i * IN.step, IN.u, IN.radius, 0.012);
    for (const x of G.x.slice(0, 3)) rim(x, G.lampU, G.lampRadius - 0.004, 0.012);
    return out;
  }

  /** The lettering in the cab (one mesh): a plate under each switch, on the shelf under each small lever, and lying behind each big one. */
  private cabLabels(): LabelSpec[] {
    const CAB = this.W.cab;
    const k = CAB.lettering;
    const flat: [number, number, number] = [-Math.PI / 2, 0, 0];
    const onDash: [number, number, number] = [CAB.dash.tilt, 0, 0];
    const out: LabelSpec[] = [];
    // (6 mm out from the dash's line: at 4, where some dashes' own panels stand, the plates and the paint under them flickered.)
    const dash = (text: string, x: number, u: number, w: number, h: number) => out.push({ text, pos: dashPointOf(CAB.dash, x, u, 0.006), rot: onDash, w: w * k, h: h * k });
    dash('MASTER', CAB.master.x, CAB.master.u - 0.07 * k, 0.11, 0.035);
    dash('LAMPS', CAB.lamps.x, CAB.lamps.u - 0.07 * k, 0.1, 0.035);
    if (this.spec.workLights && CAB.work) dash('WORK', CAB.work.x, CAB.work.u - 0.07 * k, 0.1, 0.035);
    dash('START', CAB.starter.x, CAB.starter.u - 0.07 * k, 0.1, 0.035);
    dash(isPetrol(this.spec) ? 'CHOKE\npull' : 'STOP\npull', CAB.stop.x, CAB.stop.u - 0.07 * k, 0.09, 0.05);
    // The gate's pattern for her own box (4, 5 or 6 forward).
    const forward = this.spec.gearbox.gears.length - 2;
    const odd = ['R'], even = [' '];
    for (let g = 1; g <= forward; g += 2) {
      odd.push(String(g));
      even.push(g + 1 <= forward ? String(g + 1) : ' ');
    }
    const pattern = `${odd.join('  ')}\n${odd.map(() => '|').join('  ')}\n${even.join('  ')}`;
    if (CAB.gearPlate.tunnel) out.push({ text: pattern, pos: [...CAB.gearPlate.tunnel] as [number, number, number], rot: flat, w: 0.045 * odd.length * k, h: 0.09 * k });
    else dash(pattern, CAB.gearPlate.x, CAB.gearPlate.u, 0.045 * odd.length, 0.09);
    // The two small levers under the dash: a plate on their shelf's front edge, facing the driver.
    // (4 mm proud of where the shelf's edge is drawn: on it, on the Scout's, the plate and the shelf flickered.)
    const under = (text: string, p: readonly number[], dx: number, w: number) => out.push({ text, pos: [p[0] + dx * k, p[1] - 0.055 * k, p[2] + 0.085 * k + 0.004], w: w * k, h: 0.035 * k });
    under('HAND THROTTLE', CAB.handThrottle.pivot, -0.02, 0.17);
    if (!this.spec.noWinch) under('WINCH  back = IN', CAB.winch.pivot, 0.05, 0.19);
    // The big levers: a plate lying behind each.
    const behind = (text: string, p: readonly number[], dx: number, dz: number, w: number, h: number) => out.push({ text, pos: [p[0] + dx, p[1] + 0.038, p[2] + dz * k], rot: flat, w: w * k, h: h * k });
    if (!this.spec.track) {
      behind('RANGE\nfwd HIGH\nback LOW', CAB.range.pivot, 0, 0.24, 0.1, 0.085);
      behind('DRIVE\nfwd 2WD\nback 4WD', CAB.fourWD.pivot, 0, 0.24, 0.1, 0.085);
      behind(this.spec.diffLock.front ? 'DIFF F+R\nfwd OPEN\nback LOCK' : 'DIFF\nfwd OPEN\nback LOCK', CAB.diffLock.pivot, 0, 0.24, 0.1, 0.085);
    }
    if (!CAB.carHandbrake) behind('HANDBRAKE\nback = ON', CAB.handbrake.pivot, CAB.handbrakePlate ?? 0.08 * k, -0.13, 0.12, 0.05);
    // (In front of the AIR lever, not behind it: behind, it lay where the range lever stands between it and the driver.)
    if (this.spec.ctis && CAB.ctis) behind('AIR\nfwd DOWN\nback UP', CAB.ctis.pivot, 0, -0.085, 0.1, 0.085);
    return out;
  }

  /**
   * Draws her from the state. `lengths`: the springs' lengths to draw (the app blends the
   * last two ticks). `dt`: the frame's time, for the wheels' turning and the mud.
   */
  /** The rain cap's flap on its hinge (view/stackCap.ts), and how it lies and swings. */
  private cap: THREE.Group | null = null;
  private readonly capNow: CapState = { a: 0, w: 0 };
  /** Her firing's phase the cap has worked to, and the world's phase it started from (a world not yet moved on, the cap goes on from its own). */
  private capPhase: number | null = null;
  private capPhaseFrom = 0;

  /** The wheels' spring lengths as drawn (kept: `update`). */
  private readonly drawnLengths: number[] = [];
  update(t: TruckState, lengths: number[], dt: number): void {
    // The rain cap: lifted by her exhaust as she revs, rattling at a slow tick-over (view/stackCap.ts).
    const capSpec = this.spec.stackCap;
    if (this.cap && capSpec && dt > 0) {
      // (Her firing worked on from where this frame's world has her: a joined player's world comes 20 times a second.)
      const flow = capFlow(capSpec, specOf(t), t);
      if (this.capPhase !== null && flow.phase === this.capPhaseFrom) flow.phase = this.capPhase;
      this.capPhaseFrom = t.engine.phase;
      stepCap(capSpec, this.capNow, flow, Math.min(dt, 0.1));
      this.capPhase = flow.phase + flow.rate * Math.min(dt, 0.1);
      this.cap.rotation.x = this.capNow.a;
    }
    // A two-hinged bonnet's halves, up or down about the centre hinge (over about 0.7 s).
    if (this.folds.length) {
      for (const f of this.folds) {
        const want = t.bonnetUp?.[f.i] ? 1 : 0;
        f.angle += Math.max(-dt * 1.4, Math.min(dt * 1.4, want - f.angle));
        const ease = f.angle * f.angle * (3 - 2 * f.angle);
        f.pivot.rotation.x = f.sign * ease * this.spec.bonnetFoldAngle;
      }
      this.foldDrawn = !t.gone?.includes('bonnetTop') && this.folds.some((f) => f.angle > 0 || t.bonnetUp?.[f.i]);
      for (const f of this.folds) f.half.visible = this.foldDrawn;
    }
    this.showDecay(t);
    this.showKnocks(t);
    this.runSoftJob();
    // (Her headlamps' glass is dark while her work lights have the light on the light tier: workTakesHeadlamps.)
    this.lampGlow.visible = t.lights && t.master && !workTakesHeadlamps(t);
    if (this.workGlow) this.workGlow.visible = !!t.workLights && t.master;
    // The fan is belted to the crank: it turns as she does (cranking too), a little faster than the engine.
    this.fan.rotation.z -= ((t.engine.rpm * Math.PI * 2) / 60) * this.spec.fanRatio * dt;
    // (No engine in her, run 2 P7: no fan on it either.)
    this.fan.visible = this.detail && !t.gone?.includes('engine');
    const P = CONFIG.truckPaint;
    const R = this.spec.wheel.radius;
    const { spring: SPRING, axle: AX } = this.W;
    const DIFF_X = AX.diffX;
    const PINION = { y: AX.pinionY, out: AX.pinionOut };
    // (What stands over each wheel: her own wings or arches.)
    const over = (i: number): number => (i < 2 ? this.W.wing.front : this.W.wing.rear);
    // The bump stop, as drawn: a wheel is never shown nearer its wing than `WING.gap`, however
    // far the model's spring has closed (the model lets a spring close further than there is
    // room for under the wings, and the tyre then showed through them).
    // (Into a kept list, not a new one: every truck, every frame. Change set 258.)
    const drawn = this.drawnLengths;
    drawn.length = lengths.length;
    for (let i = 0; i < lengths.length; i++) drawn[i] = Math.max(lengths[i], this.mounts[i][1] - (over(i) - 0.03 - WING.gap - WING.lugs - R));
    lengths = drawn;
    let churn = 0;
    const M = this.mud;
    for (let i = 0; i < this.mounts.length; i++) {
      const m = this.mounts[i];
      const w = t.wheels[i];
      // Turn the wheel smoothly at its speed now (never so fast in a frame that it strobes).
      // (A tracked vehicle's seized road wheel, the middle one of its side, does not turn: run 4, H2.)
      const stuck = this.spec.track && Math.floor(i / 2) === Math.floor(this.spec.track.stations.length / 2) - 1 && (t.fit?.[i % 2 ? 'trackR' : 'trackL']?.faults.seized ?? 0) > 0.5;
      if (!stuck) this.spin[i] += clamp(w.omega * dt, -1.2, 1.2);
      const holder = this.wheels[i];
      const left = i % 2 === 0;
      holder.position.set(m[0], m[1] - lengths[i], m[2]);
      // (Her wheel as a part, run 2 P5: off her, not drawn; no tyre on it, its bare rim; broken, it wobbles.)
      const slot = WHEEL_SLOTS[i] ?? `wheel${i}`;
      holder.visible = !t.gone?.includes(slot);
      const bare = (t.fit?.[slot]?.faults.noTyre ?? 0) > 0.5;
      if (this.tyres[i].geometry !== (bare ? this.bareWheel : this.fullWheel)) this.tyres[i].geometry = bare ? this.bareWheel : this.fullWheel;
      const wobble = (t.fit?.[slot]?.faults.broken ?? 0) > 0.5 ? 0.06 * Math.sin(this.spin[i]) : 0;
      // The wheel's outer face is its +x: the left-hand wheels are turned round.
      holder.rotation.y = -w.steer + (left ? Math.PI : 0) + wobble;
      this.tyres[i].rotation.x = left ? this.spin[i] : -this.spin[i];
      // A tyre let down (WheelState.pressure) squats and bulges: as tall as the model has her
      // hub sitting lower (tyre.flatDrop), so its foot stays on the ground, and that much fatter.
      // Eased, so letting down or pumping up is seen to happen.
      const want = 1 - w.pressure;
      this.squash[i] = (this.squash[i] ?? want) + (want - (this.squash[i] ?? want)) * Math.min(1, dt * 4);
      const drop = this.spec.tyre.flatDrop * this.squash[i];
      const tall = (R - drop) / R;
      holder.scale.set(1 + T_BULGE * this.squash[i], tall, 1 + (1 - tall) * 0.6);
      // Mud: thrown up by wheelspin on soft ground, picked up slowly just rolling through it.
      if (w.contact && w.soft > 0.15) {
        const work = (Math.abs(w.slip) + 0.1 * Math.abs(w.omega * this.spec.wheel.radius)) * w.soft * dt;
        this.wheelDirt[i].dirt.value = Math.min(1, this.wheelDirt[i].dirt.value + work * P.wheelDirtRate);
        churn += Math.abs(w.slip) * w.soft * dt;
        // What this wheel throws up onto her (not a tracked vehicle's road wheels: her tracks' mud is the low film).
        if (i < MUD_WHEELS && !this.trackGear) {
          const more = work * P.thrownRate;
          M.amounts.value[i] = Math.min(1, M.amounts.value[i] + more);
          // (Fresh mud is wet, and covers where water had run the old down.)
          M.wet.value = Math.min(1, M.wet.value + more * 30);
          M.washed.value = Math.max(0, M.washed.value - more * 8);
        }
      }
      if (i < MUD_WHEELS) M.wheels.value[i].copy(holder.position);
    }
    // Her mud dries.
    M.wet.value = Math.max(0, M.wet.value - dt / P.mudDryIn);
    M.radius.value = R;
    // (Once: a hinged part's material is told its place on her, so its mud is found in her frame.)
    if (!this.mudFramed) {
      this.mudFramed = true;
      this.group.traverse((o) => {
        const frame = o.userData.workFrame as THREE.Matrix4 | undefined;
        const paint = ((o as THREE.Mesh).material as (THREE.Material & { userData: { paint?: PaintControls } }) | undefined)?.userData?.paint;
        if (frame && paint) paint.mudFrame.value.copy(frame);
      });
    }
    // Her tracks and road wheels, where the springs have them, each track gone round as far as it has turned.
    if (this.trackGear) {
      // (Each track as it is: on, slack, thrown off its sprocket, or parted. One that is off does not go round.)
      const look = ([0, 1] as const).map((s): TrackLook => {
        const f = t.fit?.[s ? 'trackR' : 'trackL']?.faults;
        return (f?.broken ?? 0) > 0 ? 'broken' : (f?.thrown ?? 0) > 0 ? 'thrown' : t.slack?.on[s] ? 'slack' : 'on';
      });
      this.trackGear.update(this.wheels.map((h) => h.position), this.spin, [look[0] === 'on' || look[0] === 'slack' ? t.wheels[0].omega : 0, look[1] === 'on' || look[1] === 'slack' ? t.wheels[1].omega : 0], dt, this.wheelDirt[0].dirt.value, look);
    }
    this.bodyDirt.dirt.value = Math.min(1, this.bodyDirt.dirt.value + churn * P.bodyDirtRate);
    {
      let most = -Infinity;
      for (const d of this.wheelDirt) most = Math.max(most, d.dirt.value);
      this.underDirt.dirt.value = most;
    }

    for (let a = 0; a < this.axles.length; a++) {
      const l = this.wheels[a * 2].position;
      const r = this.wheels[a * 2 + 1].position;
      const axle = this.axles[a];
      const roll = Math.atan2(r.y - l.y, r.x - l.x);
      const mid = (l.y + r.y) / 2;
      axle.position.set(0, mid, l.z);
      axle.rotation.z = roll;
      // Each leaf spring is squashed or stretched so its middle sits on the axle under it.
      for (let s = 0; s < 2; s++) {
        const spring = this.springs[a * 2 + s];
        const axleY = mid + Math.tan(roll) * spring.position.x;
        spring.scale.y = Math.max(0.06, (SPRING.eyeY - (axleY + SPRING.seat)) / (SPRING.camber + SPRING.pack));
      }
      // The prop shaft runs from the transfer box to the differential's pinion, wherever the axle has got to.
      // (A second rear axle is driven through the first: no shaft of its own is drawn.)
      const shaft = this.shafts[a];
      if (!shaft) continue;
      const out = a === 0 ? PINION.out : -PINION.out;
      const end = SHAFT_END.set(DIFF_X * Math.cos(roll) - PINION.y * Math.sin(roll), mid + DIFF_X * Math.sin(roll) + PINION.y * Math.cos(roll), l.z + out);
      const run = end.sub(shaft.position);
      shaft.scale.z = run.length();
      shaft.quaternion.setFromUnitVectors(Z_AXIS, run.normalize());
    }
    // (A tailgate that has come off is not there to let down.)
    if (this.gateControl) this.gateControl.root.visible = !(t.gone ?? []).includes('tailgate');
    for (const c of this.controls) c.sync(t);
    for (const c of this.outside) c.enabled = !t.parts.tarp;
    // (Her kit's holders on a part that is off her are gone with it. Change set 300.)
    {
      let changed = false;
      for (const h of this.holders) {
        if (!h.mount) continue;
        const off = !!t.gone?.includes(h.mount);
        if (off !== this.holdersGone.has(h.mount)) {
          changed = true;
          if (off) this.holdersGone.add(h.mount);
          else this.holdersGone.delete(h.mount);
        }
      }
      if (changed) for (const h of this.holders) h.mesh.visible = this.detail && !this.holdersGone.has(h.mount ?? '');
    }
    // (A locker whose body is off her: its door is gone with it. Change set 300.)
    for (const { control, place } of this.lockerDoors) {
      const on = !t.gone?.includes(place);
      control.root.visible = on;
      if (!on) control.enabled = false;
    }
    this.live.sync(t, dt);
    for (const c of this.outside) c.sync(t);
    if (this.jib && this.jibTurn && this.ram && t.jib) {
      this.jibTurn.rotation.y = t.jib.slew;
      this.jib.rotation.x = -t.jib.luff;
      // The ram: from its foot to its lug under the jib, wherever the jib has got to.
      const l = t.jib.luff;
      const RA = this.ramAt;
      const to = SHAFT_END.set(0, RA.along * Math.sin(l) - RA.drop * Math.cos(l), RA.along * Math.cos(l) + RA.drop * Math.sin(l)).sub(this.ram.position);
      const len = to.length();
      this.ram.quaternion.setFromUnitVectors(Y_AXIS, to.multiplyScalar(1 / len));
      this.ram.scale.y = len;
    }
    // A wrecker's stabiliser legs: out on the beam, then the jack down (sim/vehicle.ts legFoot).
    if (this.legs.length && t.jib && this.spec.crane) {
      const L = this.spec.crane.legs;
      for (let s = 0; s < 2; s++) {
        const ext = t.jib.legs[s];
        const out = Math.min(ext, L.reach) * (s === 0 ? -1 : 1);
        this.legs[s].beam.position.x = out;
        this.legs[s].ram.position.set(out, -Math.max(0, ext - L.reach), 0);
      }
    }
    // A cab that tips: forward about its hinge, at its own pace.
    const tilt = this.spec.cabTilt;
    if (tilt) {
      const want = t.bonnet[0] ? (tilt.deg * Math.PI) / 180 : 0;
      const step = ((tilt.rate * Math.PI) / 180) * dt;
      this.tipped += clamp(want - this.tipped, -step, step);
      this.cabTip.rotation.x = -this.tipped;
    }
    // The tarpaulin, once it is off, stays where it fell (it is left in the yard, not carried about).
    const sheet = this.live.tarp.sheet;
    if (this.live.tarp.off >= 1 && sheet.parent !== this.world) this.world.attach(sheet);
    else if (this.live.tarp.off <= 0 && sheet.parent !== this.live.tarp.root) {
      this.live.tarp.root.add(sheet);
      sheet.position.set(0, 0, 0);
      sheet.quaternion.identity();
      sheet.scale.set(1, 1, 1);
    }
    if (this.spec.trailer) {
      // A trailer has no cab, engine or dials: all that a truck's view makes of those is kept out of sight and out of reach.
      if (this.drawbar) this.drawbar.rotation.y = -t.wheels[0].steer;
      for (const c of [...this.controls, ...this.live.controls]) c.root.visible = c.enabled = false;
      for (const o of [...this.live.small, ...this.needles, this.dials, this.fan, this.lampGlow, this.cab]) o.visible = false;
      if (this.workGlow) this.workGlow.visible = false;
      for (const c of this.hitchControls) c.root.visible = c.enabled = true;
      return;
    }
    // Cab shake: she rocks on her mountings with each firing stroke, most at a slow lumpy idle,
    // when a cylinder misses, and lugging; it smooths out as the revs rise. Only what is drawn
    // moves: your eyes ride on her true position, so it never shakes the view itself.
    const K = CONFIG.truck.shake;
    const e = t.engine;
    const rpm = Math.abs(e.rpm);
    let amp = 0;
    if (e.running) amp = (K.idle + K.load * e.fuel + K.miss * e.rough) * Math.max(0.15, 1 - rpm / K.fadeRpm);
    else if (e.cranking) amp = K.crank;
    const beat = (e.firing + e.phase) * Math.PI;
    this.design.rotation.z = amp * Math.sin(beat);
    this.design.position.set(-this.com[0], -this.com[1] + amp * 0.4 * Math.sin(beat * 2 + 1), -this.com[2]);
    // Needles: eased, so they swing rather than jump.
    const g = gaugeReadings(t);
    // (The sixth, a big truck's tyre gauge: the tyres' mean pressure, on a 0 to 4 bar scale.)
    const tyres = t.wheels.reduce((a, w) => a + w.pressure, 0) / t.wheels.length;
    const want = [g.oil / 6, (g.coolant - 40) / 80, (g.volts - 16) / 16, g.fuel, g.rpm / this.spec.dash.revMax, (tyres * this.spec.dash.tyreBar) / 4];
    // The faces by daylight, or by the panel's lamps with the master switch on; the warning lamps.
    this.lightDials(t.master ? Math.max(DAY.value, CONFIG.truck.dash.lit) : DAY.value, g.lamps);
    if (this.tyreFace) (this.tyreFace.material as THREE.MeshBasicMaterial).color.setScalar(t.master ? Math.max(DAY.value, CONFIG.truck.dash.lit) : DAY.value);
    for (let i = 0; i < this.needles.length; i++) {
      this.needleNow[i] += (clamp(want[i], 0, 1) - this.needleNow[i]) * Math.min(1, dt * 5);
      this.needles[i].rotation.z = 2.1 - this.needleNow[i] * 4.2;
    }
    // The inclinometer: each silhouette tilts as she does, eased as a liquid-damped instrument
    // settles (CONFIG.truck.dash.inclineEase). Seen from the seat: her right side down turns the
    // ROLL truck clockwise; her nose up turns the PITCH truck (drawn facing right) anticlockwise.
    if (this.inclineShapes.length) {
      const a = incline(t);
      const k = Math.min(1, dt * CONFIG.truck.dash.inclineEase);
      this.inclineNow.roll += (a.roll - this.inclineNow.roll) * k;
      this.inclineNow.pitch += (a.pitch - this.inclineNow.pitch) * k;
      const rad = Math.PI / 180;
      this.inclineShapes[0].rotation.z = -this.inclineNow.roll * rad;
      this.inclineShapes[1].rotation.z = this.inclineNow.pitch * rad;
      const lit = t.master ? Math.max(DAY.value, CONFIG.truck.dash.lit) : DAY.value;
      for (const f of this.inclineFaces) (f.material as THREE.MeshBasicMaterial).color.setScalar(lit);
    }
  }

  /**
   * Fine detail on or off: the cab's levers, switches and needles, and the small parts under
   * the bonnet and round her. A truck that is neither yours nor near is drawn without them
   * (each is its own draw call, and three trucks' worth is too many for a headset).
   */
  /** Every painted material of hers, for what is told to them all (her rust, her livery). */
  private readonly paints: PaintControls[] = [];
  private painted(mud: 'height' | 'radial'): ReturnType<typeof paintedMaterial> {
    const m = paintedMaterial(mud);
    this.paints.push(m.userData.paint);
    this.shareMud(m.userData.paint);
    return m;
  }
  /**
   * HER MUD (docs/EFFECTS_PLAN.md FX1): where her wheels are and how much each has thrown onto
   * her, how wet it is and how far water has run it down. One set, read by every painted
   * material of hers (pixelPaint.ts draws it). `thrown` is per wheel, 0..1.
   */
  private readonly mud = { wheels: { value: Array.from({ length: MUD_WHEELS }, () => new THREE.Vector3()) }, amounts: { value: new Array<number>(MUD_WHEELS).fill(0) }, radius: { value: 0.5 }, wet: { value: 0 }, washed: { value: 0 } };
  private mudFramed = false;
  /** Gives a painted material her mud (before it is first drawn: the shader takes these objects). */
  private shareMud(p: PaintControls): void {
    p.mudWheels = this.mud.wheels;
    p.mudAmounts = this.mud.amounts;
    p.mudRadius = this.mud.radius;
    p.mudWet = this.mud.wet;
    p.mudWashed = this.mud.washed;
  }
  /**
   * The pressure washer's jet on her at `at` (her design frame) for `dt` s (effects FX1;
   * CONFIG.wash): the mud each wheel threw comes off as the jet nears that wheel (all of it within
   * `spot` m of its arch, fading out to `spot` x 2.5 beyond); the tyre too; her sills' film where
   * the jet is low on her. What is left is wet and run down.
   */
  washAt(at: THREE.Vector3, dt: number): void {
    const W = CONFIG.wash;
    const M = this.mud;
    const R = M.radius.value;
    const off = W.rate * dt;
    for (let i = 0; i < this.wheelDirt.length; i++) {
      const c = M.wheels.value[i];
      if (!c) continue;
      const d = Math.max(0, at.distanceTo(c) - R);
      const near = 1 - Math.min(1, Math.max(0, (d - W.spot) / (W.spot * 1.5)));
      if (near <= 0) continue;
      if (i < MUD_WHEELS) M.amounts.value[i] = Math.max(0, M.amounts.value[i] - off * near);
      this.wheelDirt[i].dirt.value = Math.max(0, this.wheelDirt[i].dirt.value - off * near);
    }
    this.underDirt.dirt.value = Math.max(...this.wheelDirt.map((w) => w.dirt.value));
    if (at.y < 0.35 + 0.9 * this.bodyDirt.dirt.value + 0.3) this.bodyDirt.dirt.value = Math.max(0, this.bodyDirt.dirt.value - off * 0.5);
    M.wet.value = 1;
    M.washed.value = Math.min(0.75, M.washed.value + off);
  }
  /** Rain on her (0..1, how hard): her mud stays wet, and is slowly run down and washed off. */
  rainOn(rain: number, dt: number): void {
    if (rain <= 0.02) return;
    const P = CONFIG.truckPaint;
    const M = this.mud;
    M.wet.value = Math.max(M.wet.value, Math.min(1, rain * 1.5));
    const off = P.rainWash * rain * dt;
    let any = false;
    for (let i = 0; i < MUD_WHEELS; i++) {
      if (M.amounts.value[i] > 0) any = true;
      M.amounts.value[i] = Math.max(0, M.amounts.value[i] - off);
    }
    if (any || this.bodyDirt.dirt.value > 0) M.washed.value = Math.min(0.75, M.washed.value + off * 6);
    this.bodyDirt.dirt.value = Math.max(0, this.bodyDirt.dirt.value - off);
  }
  private readonly panels: HingedPanel[] = [];
  /** A two-hinged bonnet's halves (CONFIG.truck.bonnetFold): each turns about the centre hinge, its side panel on it. */
  private readonly folds: { i: number; sign: number; pivot: THREE.Group; half: THREE.Mesh; mat: THREE.Material; angle: number }[] = [];
  /** Whether a half of the top is up (or on its way): the body is then drawn without its top. */
  private foldDrawn = false;
  /** A trailer's drawbar (it swings to where it is drawn from), and her two buttons, which are all of her that is worked (run 4, H3). */
  private drawbar: THREE.Mesh | null = null;
  private readonly hitchControls: Control[] = [];
  /** A tracked kind's road wheels and tracks (view/truck/tracks.ts); null on wheels. */
  private trackGear: TrackGear | null = null;
  /** Her wheels' shapes: whole, and bare rims (a tyre gone: run 2, P5). */
  private fullWheel!: THREE.BufferGeometry;
  private bareWheel!: THREE.BufferGeometry;
  /** The cab's own frame: where her cab stands from the Ranger's (CONFIG.truck.cabShift). Her doors, controls, dials and glass are in it. */
  /** Her own works: where her hands-on parts, controls and running gear are (view/truck/works.ts). */
  readonly W: Works;
  /** (The design frame, by the name the drawing's parts are hung on.) */
  get art(): THREE.Group {
    return this.design;
  }
  private readonly cab = new THREE.Group();
  /** The cab's frame, for what else is placed by the Ranger's cab (the app's readout and dash map). */
  get cabin(): THREE.Group {
    return this.cab;
  }
  /** The frame the cab's frame hangs in: on the hinge line of a cab that tips (CONFIG.truck.cabTilt), turned as it tips. */
  private readonly cabTip = new THREE.Group();
  private tipped = 0;
  /** The Ranger's tailgate on its hinges (null: none drawn on her kind). */
  private gateControl: HingedPanel | null = null;
  /** A wrecker's two stabiliser legs (her left, her right): each a sliding beam and a jack's inner leg. */
  private legs: { beam: THREE.Mesh; ram: THREE.Mesh; root: THREE.Group }[] = [];
  /** Where the jib's ram is fixed: the Drover's, or a workshop crane's (view/truck/kelso.ts). */
  private ramAt: { readonly foot: readonly number[]; readonly along: number; readonly drop: number } = RAM;
  /** A wrecker's jib (it turns on its pivot as her crane is worked), or null. */
  private jib: THREE.Group | null = null;
  /** The crane's head (it turns on the slewing ring; the jib is in it), and the jib's ram. */
  private jibTurn: THREE.Group | null = null;
  private ram: THREE.Mesh | null = null;
  /** Other things of hers that fold and are part of her far shape (a transporter's ramps). */
  private readonly folding: HingedPanel[] = [];
  /** What her decay and her empty places were when she was last drawn for them (`showDecay`). */
  private decayed: string | null = null;
  /** A cab that tips: its shell, a mesh of its own (drawn again without what has come off it). */
  private cabShell: THREE.Mesh | null = null;
  /** Her dents (view/truck/wreckage.ts), and whether all her sheet metal may be rusted through (an old wreck). */
  private dents: Dent[] = [];
  private holeyAll = false;
  /** Her dents as a wreck, dealt from her decay record; her knocks' (sim/damage.ts) are added to them. */
  private decayDents: Dent[] = [];
  /** Her whole body as made, unpressed: what her knocks are put onto (`onSkin`). */
  private skinMesh: THREE.Mesh | null = null;
  /** Where each knock was put on her skin, by its place and number (worked out once). */
  private readonly onSkinAt = new Map<string, THREE.Vector3>();
  /** Her shell's bends as last drawn (sim/softBody.ts, `TruckState.soft`): for the parts with looks of their own on her. */
  private softNow: number[] | undefined;
  /** Her knocks as last drawn, and when (s): pressed again at most every `damage.look.redraw` s. */
  private knocksDrawn = '';
  private knocksAt = -1e9;
  /** Her glass as merged, before her dents are pressed in. */
  private glassUnpressed: THREE.BufferGeometry | null = null;
  /**
   * Set by the app while you sit in her in VR: new knocks are not drawn until you get out (from
   * the cab you cannot see her outside, and a stutter mid-tumble goes unseen: the owner).
   */
  holdDamage = false;
  /** Her body as merged, before her dents are pressed in: kept to press them again as her shell's are beaten out (S4). */
  private bodyUnpressed: THREE.BufferGeometry | null = null;
  /** When her shell's dents were last pressed again (s), to do it at most `CONFIG.restore.repress` a second. */
  private pressedAt = -1e9;
  /** Her hinged sheet metal (doors, bonnet panels, a car's lid): each mesh as drawn new, and the way from the design frame into its own (closed), for the dents. */
  private readonly dentable: { mesh: THREE.Mesh; orig: THREE.BufferGeometry; toLocal: THREE.Matrix4 }[] = [];
  /** A car's one-piece bonnet lid (CARS), which a wreck may have lost. */
  private lid: HingedPanel | null = null;
  private glassGrime: THREE.MeshBasicMaterial | null = null;
  /** Her hinged parts' meshes by their place (sim/parts.ts): a door, a bonnet panel, a car's lid. Each has a paint of its own. */
  private readonly placeMeshes = new Map<string, THREE.Mesh>();
  /** Parts on her with a look of their own (`TruckState.looks`: new from the yard, old off another truck), drawn apart from her body, one mesh for each look. */
  private lookMeshes: THREE.Mesh[] = [];
  /** Panes of glass with a look of their own: a new windscreen is clear. */
  private newGlass: THREE.Mesh | null = null;
  /** Keeps a hinged panel's mesh to be dented, as it stands closed in her design frame's numbers. */
  private keepForDents(root: THREE.Object3D, mesh: THREE.Mesh): void {
    root.updateMatrix();
    mesh.updateMatrix();
    this.dentable.push({ mesh, orig: mesh.geometry.clone(), toLocal: root.matrix.clone().multiply(mesh.matrix).invert() });
  }

  /** Her hinged sheet metal pressed with her dents. (A part with its own look is not dented with her: it carries the dents of the truck it first came off, or none if new.) */
  private pressHinged(t: TruckState, apart: ReadonlySet<string>): void {
    // (Her shell's bending, sim/softBody.ts, is where the part sits on her: a part with a look of its own is bent with her too.)
    for (const k of this.dentable) swapGeometry(k.mesh, pressSoft(this.hingedDented(t, apart, k), t.spec, t.soft, k.toLocal));
  }

  /** A hinged panel with its dents pressed in (not yet her shell's bends). */
  private hingedDented(t: TruckState, apart: ReadonlySet<string>, k: (typeof this.dentable)[number]): THREE.BufferGeometry {
    const looks = t.looks ?? {};
    const own = [...this.placeMeshes].find(([, m]) => m === k.mesh)?.[0];
    const theirs = own && apart.has(own) ? looks[own].dents : undefined;
    // (As deep as they still are: beaten out where the hammer and dolly have been, run 3 S2.)
    const scale = own && apart.has(own) ? dentScale(t.spec, own, t.work?.[own], looks[own]) : null;
    return pressDents(k.orig.clone(), own && apart.has(own) ? (theirs && DENTS.get(theirs)) || [] : this.dents, k.toLocal, scale);
  }

  /**
   * A soft-bodied kind's bends (sim/softBody.ts) drawn a little each frame, never all in one: her
   * body, glass, hinged panels and parts with looks of their own, each cut and bent over as many
   * frames as it takes (`CONFIG.damage.look.budget` ms a frame) and swapped in when done. (All at
   * once after a long roll, it was the stall the owner felt getting out on the Quest.)
   */
  private softJob: Generator<void, void> | null = null;
  /** A tipping cab's shell as drawn, before her bends (the Drover's). */
  private cabUnpressed: THREE.BufferGeometry | null = null;
  private *softSteps(t: TruckState, apart: ReadonlySet<string>): Generator<void, void> {
    const soft = t.soft;
    const spec = t.spec;
    const looks = t.looks ?? {};
    if (this.bodyUnpressed) swapGeometry(this.body, yield* pressSoftSteps(pressDents(this.bodyUnpressed.clone(), this.dents, null, dentScale(spec, SHELL, t.work?.[SHELL], looks[SHELL])), spec, soft));
    if (this.glassUnpressed) swapGeometry(this.glass, yield* pressSoftSteps(pressDents(this.glassUnpressed.clone(), this.dents), spec, soft));
    if (this.cabShell && this.cabUnpressed) swapGeometry(this.cabShell, yield* pressSoftSteps(this.cabUnpressed.clone(), spec, soft));
    for (const k of this.dentable) swapGeometry(k.mesh, yield* pressSoftSteps(this.hingedDented(t, apart, k), spec, soft, k.toLocal));
    this.softNow = soft;
    for (const m of [...this.lookMeshes]) {
      if (!m.userData.unpressed) continue;
      const one = m.userData.one as string | null;
      const g = yield* pressSoftSteps(pressDents((m.userData.unpressed as THREE.BufferGeometry).clone(), m.userData.dents as Dent[], null, dentScale(spec, one ?? '', one ? t.work?.[one] : undefined, m.userData.look as PartLook)), spec, soft);
      // (Unless it was taken off her and made again meanwhile.)
      if (this.lookMeshes.includes(m)) swapGeometry(m, g);
    }
    // (Her far shape made again with them.)
    this.bakedAs = '';
  }
  private runSoftJob(): void {
    if (!this.softJob) return;
    const end = performance.now() + CONFIG.damage.look.budget;
    do {
      if (this.softJob.next().done) {
        this.softJob = null;
        return;
      }
    } while (performance.now() < end);
  }

  /** Her knocks (sim/damage.ts) as dents, each put onto her drawn skin where the way in first meets her. */
  private knockDentsOf(t: TruckState): Dent[] {
    if (!t.knocks?.length) return [];
    const ray = new THREE.Raycaster();
    return knockDents(t.knocks, (at, into) => {
      const key = `${at.x},${at.y},${at.z}`;
      let hit = this.onSkinAt.get(key);
      if (!hit) {
        // (From outside her, along the way in: the first of her it meets. Missing her, where the skin said.)
        ray.set(at.clone().addScaledVector(into, -0.6), into);
        ray.far = 1.6;
        hit = (this.skinMesh && ray.intersectObject(this.skinMesh, false)[0]?.point) || at;
        this.onSkinAt.set(key, hit);
      }
      return hit.clone();
    });
  }

  /**
   * Her knocks pressed into her again (DD2): her body, her glass and her hinged panels from their
   * unpressed shapes, with her wreck's dents and every knock she has now. Not every frame: when
   * her knocks change, at most every `damage.look.redraw` s, and not while you sit in her in VR.
   */
  private showKnocks(t: TruckState): void {
    const sign = knockSign(t);
    // (A soft body's redraw still under way: it finishes first, then the newest shape is drawn.)
    if (sign === this.knocksDrawn || this.holdDamage || this.softJob || !this.bodyUnpressed || !this.glassUnpressed) return;
    const now = performance.now() / 1000;
    if (now - this.knocksAt < CONFIG.damage.look.redraw) return;
    this.knocksAt = now;
    this.knocksDrawn = sign;
    this.dents = [...this.decayDents, ...this.knockDentsOf(t)];
    DENTS.set(t.id, this.dents);
    const looks = t.looks ?? {};
    const gone = new Set(t.gone ?? []);
    const apart = new Set(Object.keys(looks).filter((k) => !gone.has(k) && k !== SHELL));
    if (this.spec.soft) {
      this.softJob = this.softSteps(t, apart);
      this.runSoftJob();
      return;
    }
    swapGeometry(this.body, pressSoft(pressDents(this.bodyUnpressed.clone(), this.dents, null, dentScale(t.spec, SHELL, t.work?.[SHELL], looks[SHELL])), t.spec, t.soft));
    swapGeometry(this.glass, pressSoft(pressDents(this.glassUnpressed.clone(), this.dents), t.spec, t.soft));
    this.pressHinged(t, apart);
    // (And the parts on her with looks of their own: her shell's bends are where they sit.)
    this.softNow = t.soft;
    for (const m of this.lookMeshes) {
      if (!m.userData.unpressed) continue;
      const one = m.userData.one as string | null;
      swapGeometry(m, pressSoft(pressDents((m.userData.unpressed as THREE.BufferGeometry).clone(), m.userData.dents as Dent[], null, dentScale(t.spec, one ?? '', one ? t.work?.[one] : undefined, m.userData.look as PartLook)), t.spec, t.soft));
    }
    // (Her far shape made again with them.)
    this.bakedAs = '';
  }

  /** Her decay, shown (sim/decay.ts): her rust, her paint, what has gone from her. Done once for each wreck (and again if she is another). */
  private showDecay(t: TruckState): void {
    const d = t.decay;
    const looks = t.looks ?? {};
    // (A part's own dents are another truck's: drawn again once hers are known.)
    const key = `${this.foldDrawn ? 'up|' : ''}${d?.seed ?? 'own'}|${(t.gone ?? []).join()}|${JSON.stringify(looks)}|${Object.keys(t.work ?? {}).join()}|${Object.values(looks).filter((l) => l.dents && DENTS.has(l.dents)).length}`;
    if (key === this.decayed) return;
    this.decayed = key;
    // (What has come off her: sim/parts.ts. Her decay record says only how she was found.)
    const gone = new Set(t.gone ?? []);
    const D = CONFIG.decay;
    // Her own look, on all her paint; then each part with a look of its own (renovation step R5's
    // start: a new door from the yard stays new on her, an old one off a wreck stays old).
    for (const p of this.paints) applyLook(p, ownLook(t), !!d);
    // (A wheel with a look of its own, restored or put on from another truck: in it. Change set 290.)
    this.tyres.forEach((m, i) => {
      const own = m.userData.workPlace ? looks[m.userData.workPlace as string] : undefined;
      if (own) applyLook(this.wheelDirt[i], own, true);
    });
    // (Her shell's look is hers, on her body: not a part apart. Run 3, S4.)
    const apart = new Set(Object.keys(looks).filter((k) => !gone.has(k) && k !== SHELL));
    const hide = new Set([...gone, ...apart]);
    // (A two-hinged bonnet with a half up: its top is drawn in its two halves, not in her body.)
    if (this.foldDrawn) hide.add('bonnetTop');
    for (const f of this.folds) applyLook((f.mat as THREE.Material & { userData: { paint: PaintControls } }).userData.paint, apart.has('bonnetTop') ? looks.bonnetTop : ownLook(t), !!d);
    // (Not on her tyres, which turn.)
    for (const w of this.wheelDirt) w.moss.value = 0;
    this.panels.forEach((c, i) => (c.root.visible = c.enabled = !gone.has(i ? 'bonnetR' : 'bonnetL')));
    this.doors.forEach((c, i) => (c.root.visible = c.enabled = !gone.has(i ? 'doorR' : 'doorL')));
    if (this.lid) this.lid.root.visible = this.lid.enabled = !gone.has('lid');
    // Her body, her glass and her lit lenses, from what she still has; then her dents pressed into
    // all of them (view/truck/wreckage.ts), and an old wreck's sheet metal rusted through anywhere.
    // (As her own look stands: a restored shell has none. S4.)
    this.holeyAll = !!d && conditionOf(ownLook(t), true).holes > 0;
    // (Her dents are dealt over her body as drawn whole, so they stay where they are as parts come and go.)
    const whole = mergeParts(this.bodyParts(NOTHING, false));
    this.skinMesh = new THREE.Mesh(whole);
    this.onSkinAt.clear();
    this.decayDents = d ? dealDents(d, whole) : [];
    this.dents = [...this.decayDents, ...this.knockDentsOf(t)];
    this.knocksDrawn = knockSign(t);
    DENTS.set(t.id, this.dents);
    // (As deep as her shell's dents still are, where they have been beaten out: S4.)
    const shellScale = dentScale(t.spec, SHELL, t.work?.[SHELL], looks[SHELL]);
    this.bodyUnpressed = mergeParts(this.bodyParts(hide, false));
    swapGeometry(this.body, pressSoft(pressDents(this.bodyUnpressed.clone(), this.dents, null, shellScale), t.spec, t.soft));
    if (this.cabShell) {
      // (A cab that tips is drawn in her design frame on its hinge: her shell's bends go on it too.)
      this.cabUnpressed = mergeParts(this.shellParts(hide));
      swapGeometry(this.cabShell, pressSoft(this.cabUnpressed.clone(), t.spec, t.soft));
    }
    const glassAll = this.cabParts().glass;
    // (An old pane with a look of its own is grimed as hers are; a new one is drawn clear, apart: `showLooks`.)
    const panes = glassAll.filter((g) => !gone.has(g.userData.panel) && !(apart.has(g.userData.panel) && (looks[g.userData.panel]?.age ?? 1) < 0.3));
    const broken = d ? goneGlass(d, panes.length) : new Set<number>();
    this.glassUnpressed = mergeParts(panes.filter((_, i) => !broken.has(i)));
    swapGeometry(this.glass, pressSoft(pressDents(this.glassUnpressed.clone(), this.dents), t.spec, t.soft));
    this.pressHinged(t, apart);
    for (const [place, mesh] of this.placeMeshes) {
      const look = apart.has(place) ? looks[place] : null;
      if (look) applyLook((mesh.material as THREE.Material & { userData: { paint: PaintControls } }).userData.paint, look);
    }
    this.softNow = t.soft;
    this.showLooks(looks, apart, glassAll, t.work ?? {}, t.spec);
    // (What glass is left is grimed over: the older, the less you see through it.)
    this.glassGrime ??= (this.glass.material as THREE.MeshBasicMaterial).clone();
    this.glass.material = this.glassGrime;
    const grime = d ? D.wreck.grime * d.age : 0;
    this.glassGrime.opacity = D.wreck.glassClear + grime;
    this.glassGrime.color.set(PAINT.glass).lerp(new THREE.Color(0x5a5244), Math.min(1, grime * 3));
    swapGeometry(this.lampGlow, lensGlow(this.W, gone));
    this.bakedAs = '';
  }

  private workSigns = new WeakMap<THREE.Mesh, string>();
  /**
   * Restoration work drawn on her parts (run 3; view/workMask.ts): each part being worked is a
   * mesh of its own (`showLooks`, or a hinged panel's), its work redrawn when it changes.
   */
  showWorkOn(t: TruckState, now: number): void {
    const meshes: [string, THREE.Mesh][] = [...this.placeMeshes];
    for (const m of this.lookMeshes) if (m.userData.workPlace) meshes.push([m.userData.workPlace as string, m]);
    // (Her wheels, change set 290: each its own paint.)
    for (const m of this.tyres) if (m.userData.workPlace) meshes.push([m.userData.workPlace as string, m]);
    // (Her shell: her body, and a cab that tips its own mesh; both drawn in her design frame's numbers. S4.)
    meshes.push([SHELL, this.body]);
    if (this.cabShell) meshes.push([SHELL, this.cabShell]);
    for (const [place, mesh] of meshes) {
      const map = t.work?.[place];
      if (place === SHELL) {
        // Her body's dents pressed again as her shell's are beaten out: the whole of her, so not every frame.
        const due = mesh === this.body && this.bodyUnpressed && Math.abs(now - this.pressedAt) > CONFIG.restore.repress;
        const flat = due ? flatSign(map) : (mesh.userData.flat ?? 0);
        if (due) this.pressedAt = now;
        if ((mesh.userData.flat ?? 0) !== flat && this.bodyUnpressed) {
          mesh.userData.flat = flat;
          // (A soft-bodied kind's body is drawn again by her bends' job, a little each frame.)
          if (this.spec.soft) this.knocksDrawn = '';
          else swapGeometry(this.body, pressSoft(pressDents(this.bodyUnpressed.clone(), this.dents, null, dentScale(t.spec, SHELL, map, t.looks?.[SHELL])), t.spec, t.soft));
        }
        const holes = conditionOf(ownLook(t), !!t.decay).holes;
        const sign = workSign(map, now, holes);
        if (this.workSigns.get(mesh) === sign) continue;
        this.workSigns.set(mesh, sign);
        const paint = (mesh.material as THREE.Material & { userData: { paint?: PaintControls } }).userData.paint;
        if (paint) showWork(paint, t.spec, SHELL, map, now, IDENTITY, holes);
        continue;
      }
      // Its dents pressed again as they are beaten out (run 3, S2).
      const flat = flatSign(map);
      if ((mesh.userData.flat ?? 0) !== flat) {
        mesh.userData.flat = flat;
        const look = t.looks?.[place];
        const scale = dentScale(t.spec, place, map, look);
        const hinged = this.dentable.find((k) => k.mesh === mesh);
        if (hinged && look?.dents) swapGeometry(mesh, pressSoft(pressDents(hinged.orig.clone(), DENTS.get(look.dents) ?? [], hinged.toLocal, scale), t.spec, t.soft, hinged.toLocal));
        else if (mesh.userData.unpressed) swapGeometry(mesh, pressSoft(pressDents((mesh.userData.unpressed as THREE.BufferGeometry).clone(), mesh.userData.dents as Dent[], null, scale), t.spec, t.soft));
      }
      const holes = conditionOf(t.looks?.[place] ?? ownLook(t), !!t.decay).holes;
      const sign = workSign(map, now, holes);
      if (this.workSigns.get(mesh) === sign) continue;
      this.workSigns.set(mesh, sign);
      const paint = (mesh.material as THREE.Material & { userData: { paint?: PaintControls } }).userData.paint;
      if (paint) showWork(paint, t.spec, place, map, now, (mesh.userData.workFrame as THREE.Matrix4 | undefined) ?? new THREE.Matrix4(), holes);
    }
  }

  /** The parts on her with a look of their own, each look one mesh with its own paint (her mud on it too); and new panes of glass, clear. */
  private showLooks(looks: Record<string, PartLook>, apart: ReadonlySet<string>, glassAll: THREE.BufferGeometry[], work: Record<string, WorkMap> = {}, spec = this.kind): void {
    for (const m of this.lookMeshes) {
      m.removeFromParent();
      m.geometry.dispose();
      (m.material as THREE.Material).dispose();
    }
    this.lookMeshes = [];
    const groups = new Map<string, { look: PartLook; places: Set<string> }>();
    for (const place of apart) {
      if (this.placeMeshes.has(place)) continue;
      // (The bonnet's top while a half of it is up: drawn in its halves, in its look: `folds`.)
      if (place === 'bonnetTop' && this.foldDrawn) continue;
      // (A part being restored is a mesh of its own: its work is drawn on it alone. Run 3.)
      const k = JSON.stringify(looks[place]) + (work[place] ? `|${place}` : '');
      if (!groups.has(k)) groups.set(k, { look: looks[place], places: new Set() });
      groups.get(k)!.places.add(place);
    }
    const body = groups.size ? this.bodyParts(NOTHING, false) : [];
    // (A cab that tips is a mesh of its own: what of a part is the cab's goes up with it.)
    const cabBody = groups.size && this.cabShell ? this.cabParts().body : [];
    for (const { look, places } of groups.values()) {
      for (const [pieces, parent] of [[body, this.design], [cabBody, this.cab]] as const) {
        const mine = pieces.filter((g) => places.has(g.userData.panel));
        if (!mine.length) continue;
        // (Old enough, its sheet metal may be rusted through; its dents are the ones it got on the truck it first came off.)
        if (conditionOf(look).holes > 0) for (const g of mine) holey(g);
        const mat = paintedMaterial('height');
        // (The same mud as her body, since it is on her.)
        mat.userData.paint.dirt = this.bodyDirt.dirt;
        this.shareMud(mat.userData.paint);
        applyLook(mat.userData.paint, look);
        const one = places.size === 1 ? [...places][0] : null;
        const unpressed = mergeParts(mine);
        const dents = (look.dents && DENTS.get(look.dents)) || [];
        const mesh = new THREE.Mesh(pressSoft(pressDents(unpressed.clone(), dents, null, dentScale(spec, one ?? '', one ? work[one] : undefined, look)), spec, this.softNow), mat);
        mesh.name = 'partLook';
        mesh.userData.look = look;
        // (Kept to press its dents again as they are beaten out, and her shell's bends as they change.)
        mesh.userData.unpressed = unpressed;
        mesh.userData.dents = dents;
        mesh.userData.one = one;
        if (one && work[one]) {
          mesh.userData.workPlace = one;
          mesh.userData.workFrame = new THREE.Matrix4();
        }
        parent.add(mesh);
        this.lookMeshes.push(mesh);
      }
    }
    // New glass: clear, not grimed.
    const clear = glassAll.filter((g) => apart.has(g.userData.panel) && (looks[g.userData.panel]?.age ?? 1) < 0.3);
    if (!this.newGlass && clear.length) {
      this.newGlass = new THREE.Mesh(new THREE.BufferGeometry(), new THREE.MeshBasicMaterial({ color: PAINT.glass, transparent: true, opacity: CONFIG.decay.wreck.glassClear, depthWrite: false }));
      this.newGlass.renderOrder = 2;
      this.cab.add(this.newGlass);
    }
    if (this.newGlass) swapGeometry(this.newGlass, clear.length ? mergeParts(clear) : new THREE.BufferGeometry());
  }

  /** Her cab's parts (in the cab's own frame): the Ranger's, or a kind's own (the Drover's: truck/droverCab.ts). */
  private cabParts(): ReturnType<typeof cabParts> {
    return this.kind === 'drover' ? droverCabParts() : CARS[this.kind] ? CARS[this.kind].parts() : cabParts();
  }

  /** The parts of her body she still has (`gone`: the names of what she has lost). `far`: without what cannot be seen from a distance (her engine, her dials' rims). */
  private bodyParts(gone: ReadonlySet<string>, far: boolean): THREE.BufferGeometry[] {
    // (Her whole body is made and its flush faces settled once for her kind, view/settle.ts; the
    // far shape is the same less what is only drawn near, her dials and engine. Each call takes
    // copies of those she has, so nothing done to one drawing reaches another.)
    let all = SETTLED.get(this.kind);
    if (!all) SETTLED.set(this.kind, (all = settle(this.allBodyParts())));
    const own = this.kind !== 'ranger';
    const parts = all.filter((g) => !(far && g.userData.nearOnly) && !gone.has(g.userData.panel) && !(own && g.userData.panel === 'rearEnd') && !((this.kind === 'ranger' || this.kind === 'scout') && g.userData.panel === 'tailgate')).map((g) => {
      const c = g.clone();
      c.userData = { ...g.userData };
      return c;
    });
    // (Her big sheet panels may be rusted through: pixelPaint's holes.)
    for (const g of parts) if (g.userData.holes || this.holeyAll) holey(g);
    return parts;
  }

  /** A cab that tips: her shell's parts (its own mesh), settled once for her kind as her body's are. */
  private shellParts(gone: ReadonlySet<string>): THREE.BufferGeometry[] {
    const key = `${this.kind}|shell`;
    let all = SETTLED.get(key);
    if (!all) SETTLED.set(key, (all = settle([...this.cabParts().body, ...this.gaugeFaces()])));
    return all.filter((g) => !gone.has(g.userData.panel)).map((g) => {
      const c = g.clone();
      c.userData = { ...g.userData };
      return c;
    });
  }

  /** Every part of her body, as made (before her flush faces are settled). */
  private allBodyParts(): THREE.BufferGeometry[] {
    // (Behind the cab: the Ranger's cargo bed and rear end, or the Surveyor's own.)
    const rear = this.kind === 'surveyor' ? surveyorRearParts() : this.kind === 'carrier' ? carrierRearParts() : this.kind === 'ranger' ? bedParts() : [];
    // Her own parts by kind: the Ranger's modules; or a body, engine and chassis drawn for her.
    const hers = this.cabParts() as ReturnType<typeof cabParts> & { fixed?: THREE.BufferGeometry[] };
    // (Her dials and engine are not in her far shape: `nearOnly`.)
    const near = (g: THREE.BufferGeometry[]): THREE.BufferGeometry[] => g.map((p) => ((p.userData.nearOnly = true), p));
    const dials = near(this.gaugeFaces());
    let parts: THREE.BufferGeometry[];
    if (CARS[this.kind]) parts = [...hers.body, ...dials, ...near(CARS[this.kind].engine())];
    // (A cab that tips is a mesh of its own, in the cab's frame: here only what of her front stays on the frame.)
    else if (this.kind === 'drover') parts = [...droverParts(), ...(hers.fixed ?? []), ...near(droverEngineParts())];
    else parts = [...chassisParts(), ...bonnetParts(), ...near(engineParts()), ...hers.body, ...dials, ...rear];
    // (Her snorkel, if she has one on: an add-on part, view/truck/snorkel.ts.)
    parts.push(...snorkelParts(this.kind));
    // (Her work lamps, a big truck's: view/truck/workLights.ts.)
    parts.push(...workLightParts(this.kind));
    return parts;
  }

  /**
   * Far off, or standing with nobody near (the app decides: CONFIG.net.bake), she is drawn as
   * ONE shape with one material: her body without her engine, her doors and bonnet panels as
   * they stand, plain drums for wheels and a bar for each axle, all as she is now. One draw
   * call and about half the triangles, against two dozen calls for the truck in full. The
   * shape is made again only if she has changed since (her decay, a door or panel moved).
   */
  setFar(on: boolean, t: TruckState): void {
    if (on) {
      const looks = t.looks ?? {};
      const as = `${knockSign(t)}|${t.decay?.seed ?? 'own'}|${(t.gone ?? []).join()}|${t.doors.join()}|${t.bonnet.join()}|${this.tipped.toFixed(1)}|${t.ramps}|${t.jib ? `${t.jib.slew.toFixed(1)},${t.jib.luff.toFixed(1)},${t.jib.legs.map((l) => l.toFixed(1)).join()}` : ''}|${JSON.stringify(looks)}`;
      if (as !== this.bakedAs) {
        this.bakedAs = as;
        this.art.updateWorldMatrix(true, true);
        const toDesign = this.art.matrixWorld.clone().invert();
        // (Parts on her with a look of their own, renovated or off another truck, are baked apart:
        // one shape for each look, since one shape has one paint. Run 3, S4.)
        const gone = new Set(t.gone ?? []);
        const apart = new Set(Object.keys(looks).filter((k) => !gone.has(k) && k !== SHELL));
        const parts = this.bodyParts(new Set([...gone, ...apart]), true).map((g) => pressDents(g, this.dents, null, null, false));
        const theirs = new Map<string, { look: PartLook; parts: THREE.BufferGeometry[] }>();
        const placeOfMesh = new Map([...this.placeMeshes].map(([p, m]) => [m, p]));
        const take = (m: THREE.Mesh, look: PartLook | null): void => {
          const g = (m.geometry.index ? m.geometry.toNonIndexed() : m.geometry.clone()).applyMatrix4(toDesign.clone().multiply(m.matrixWorld));
          for (const name of ['normal', 'inkN', 'uv']) g.deleteAttribute(name);
          if (!look) {
            parts.push(g);
            return;
          }
          const key = JSON.stringify(look);
          if (!theirs.has(key)) theirs.set(key, { look, parts: [] });
          theirs.get(key)!.parts.push(g);
        };
        for (const m of this.lookMeshes) if (m.userData.look) take(m, m.userData.look as PartLook);
        // Her doors and bonnet panels, where they are.
        // (A cab that tips goes in whole, as it stands: its shell, and its doors with it.)
        const cabRoots = this.spec.cabTilt ? [this.cabTip] : this.doors.map((c) => c.root);
        for (const root of [...this.panels.map((c) => c.root), ...cabRoots, ...this.folding.map((c) => c.root), ...(this.jibTurn ? [this.jibTurn] : []), ...this.legs.map((l) => l.root)]) {
          if (!root.visible) continue;
          root.traverse((o) => {
            const m = o as THREE.Mesh;
            // (Only her painted sheet metal: the cab's controls and lettering are not part of her far shape; nor a part's own look, taken above.)
            if (!m.isMesh || o.userData.inkTwin || o.name === 'partLook' || !(m.material as THREE.Material & { isMeshLambertMaterial?: boolean }).isMeshLambertMaterial || !m.geometry.getAttribute('color')) return;
            const place = placeOfMesh.get(m);
            take(m, place && apart.has(place) ? looks[place] : null);
          });
        }
        this.bakeLooks(theirs);
        // Wheels as plain drums with a pale centre, axles as bars between them.
        const R = this.spec.wheel.radius;
        const W = this.spec.wheel.width;
        for (let i = 0; i < this.wheels.length; i++) {
          const at = this.wheels[i].position;
          parts.push(part(new THREE.CylinderGeometry(R, R, W, 12).rotateZ(Math.PI / 2).translate(at.x, at.y, at.z), 0x1b1b1a, 'rubber'));
          parts.push(part(new THREE.CylinderGeometry(R * 0.5, R * 0.5, W + 0.02, 8).rotateZ(Math.PI / 2).translate(at.x, at.y, at.z), PAINT.olive, 'army'));
        }
        if (this.trackGear) parts.push(...this.trackGear.bake());
        for (let a = 0; a < this.axles.length; a++) {
          const l = this.wheels[a * 2].position;
          const r = this.wheels[a * 2 + 1].position;
          parts.push(part(new THREE.CylinderGeometry(0.09, 0.09, l.distanceTo(r), 6).rotateZ(Math.PI / 2).translate((l.x + r.x) / 2, (l.y + r.y) / 2, l.z), PAINT.chassis, 'chassis'));
        }
        swapGeometry(this.baked, mergeParts(parts));
      }
      (this.baked.material as THREE.Material & { userData: { paint: PaintControls } }).userData.paint.dirt.value = this.bodyDirt.dirt.value;
    }
    if (on) for (const m of this.bakedLooks) (m.material as THREE.Material & { userData: { paint: PaintControls } }).userData.paint.dirt.value = this.bodyDirt.dirt.value;
    if (on === this.far) return;
    this.far = on;
    this.design.visible = !on;
    this.baked.visible = on;
    for (const m of this.bakedLooks) m.visible = on;
  }

  /** Her far shape's parts of other looks than hers: one mesh for each look (S4). */
  private bakedLooks: THREE.Mesh[] = [];
  private bakeLooks(groups: Map<string, { look: PartLook; parts: THREE.BufferGeometry[] }>): void {
    for (const m of this.bakedLooks) {
      m.removeFromParent();
      m.geometry.dispose();
      (m.material as THREE.Material).dispose();
    }
    this.bakedLooks = [];
    for (const { look, parts } of groups.values()) {
      const mat = paintedMaterial('height');
      applyLook(mat.userData.paint, look);
      this.shareMud(mat.userData.paint);
      const m = new THREE.Mesh(mergeParts(parts), mat);
      m.name = 'truckFarLook';
      m.position.copy(this.design.position);
      m.visible = this.far;
      this.group.add(m);
      this.bakedLooks.push(m);
    }
  }

  /**
   * Her hinged panels by hinge (sim/hinges.ts `HINGES`): how fast each is swinging now, and
   * where its hinge is (world), for the squeal (App) and the oil can (app/toolkit.ts).
   */
  hinges(): { id: string; swing: number; at: THREE.Vector3; shown: boolean }[] {
    const ids: Record<string, string> = { doorLeft: 'doorL', doorRight: 'doorR', bonnetLeft: 'bonnetL', bonnetRight: 'bonnetR', bonnetLid: 'lid' };
    const out: { id: string; swing: number; at: THREE.Vector3; shown: boolean }[] = [];
    for (const c of this.outside) {
      const id = ids[c.id];
      if (!id || !(c instanceof HingedPanel)) continue;
      out.push({ id, swing: c.swing, at: c.root.getWorldPosition(new THREE.Vector3()), shown: c.root.visible });
    }
    return out;
  }

  setDetail(on: boolean): void {
    if (on === this.detail) return;
    this.detail = on;
    for (const c of this.controls) if (!(c instanceof HingedPanel)) c.root.visible = on;
    for (const c of this.outside) if (!(c instanceof HingedPanel) && c !== this.live.tarp) c.root.visible = on;
    for (const n of this.needles) n.visible = on;
    this.dials.visible = on;
    for (const o of this.live.small) o.visible = on;
    this.fan.visible = on;
    for (const h of this.holders) h.mesh.visible = on && !this.holdersGone.has(h.mount ?? '');
  }
  private detail = true;

  /** How caked she is, 0..1: each wheel, and the body. (For the headless checks, and to set it.) */
  /** Water washing the mud off a wheel (`amount`: a fraction of a fully muddy tyre), and a little off her underside. */
  wash(wheel: number, amount: number): void {
    const d = this.wheelDirt[wheel];
    if (!d) return;
    d.dirt.value = Math.max(0, d.dirt.value - amount);
    this.underDirt.dirt.value = Math.max(...this.wheelDirt.map((w) => w.dirt.value));
    // (And what that wheel had thrown up round its arch, more slowly; wet again, and run down.)
    if (wheel < MUD_WHEELS && this.mud.amounts.value[wheel] > 0) {
      this.mud.amounts.value[wheel] = Math.max(0, this.mud.amounts.value[wheel] - amount * 0.4);
      this.mud.wet.value = 1;
      this.mud.washed.value = Math.min(0.75, this.mud.washed.value + amount * 2);
    }
  }
  /**
   * Water standing `depth` m up her body (from her wheels' feet) washes the mud off it, going
   * past at `flow` m/s. The body's mud reaches up to about 0.35 + 0.9 x its dirt m (the paint
   * shader's edge, pixelPaint.ts), so water over that line washes it all at `splash.bodyWash`
   * a second at walking pace, more the faster; lower water washes its share of the band.
   */
  washBody(depth: number, flow: number, dt: number): void {
    const d = this.bodyDirt.dirt.value;
    if (d <= 0 && !this.mud.amounts.value.some((a) => a > 0)) return;
    const share = clamp(depth / (0.35 + 0.9 * d), 0, 1);
    const off = CONFIG.splash.bodyWash * share * (0.4 + flow) * dt;
    this.bodyDirt.dirt.value = Math.max(0, d - off);
    // (What her wheels threw goes with it, and what is left is wet and run down.)
    for (let i = 0; i < MUD_WHEELS; i++) this.mud.amounts.value[i] = Math.max(0, this.mud.amounts.value[i] - off);
    this.mud.wet.value = 1;
    this.mud.washed.value = Math.min(0.75, this.mud.washed.value + off * 3);
  }
  get dirt(): { wheels: number[]; body: number } {
    return { wheels: this.wheelDirt.map((d) => d.dirt.value), body: this.bodyDirt.dirt.value };
  }
  setDirt(wheels: number, body: number, wet = 1): void {
    for (const d of this.wheelDirt) d.dirt.value = wheels;
    this.bodyDirt.dirt.value = body;
    this.mud.amounts.value.fill(this.trackGear ? 0 : body);
    this.mud.washed.value = 0;
    this.mud.wet.value = wet;
  }

  /** The hook and cable, once the truck's own pose for this frame is set. `hookAt`: where the hook is if it is away from her. */
  updateWinch(t: TruckState, hookAt: Vec3 | null, via: Vec3 | null = null): void {
    this.group.updateMatrixWorld(true);
    // (A vehicle with no winch has no hook or cable to draw.)
    this.hook.visible = this.cable.visible = !this.spec.noWinch;
    // (From her bumper's fairlead, or a wrecker's jib head.)
    const fair = this.design.localToWorld(new THREE.Vector3(...fairleadDesign(t)));
    const hook = hookAt ? new THREE.Vector3(...hookAt) : this.design.localToWorld(new THREE.Vector3(...hookRestDesign(t)));
    this.hook.position.copy(hook);
    // Home: it hangs square to her; away: it points back down the cable.
    if (hookAt) this.hook.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), (via ? new THREE.Vector3(...via) : fair.clone()).sub(hook).normalize());
    else this.hook.quaternion.copy(this.group.quaternion).multiply(new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(1, 0, 0), -Math.PI / 2));
    // The cable hangs in a curve when there is slack, and never dips through the ground.
    const d = fair.distanceTo(hook);
    // (W6: wound home with the hook on her bumper there is no cable to see: not drawn.)
    if (!hookAt && d < 0.6) this.cable.visible = false;
    const slack = Math.max(0, (hookAt ? t.winch.cable : d) - d);
    const sag = Math.sqrt(slack * (slack + 2 * d)) * 0.35;
    const a = new THREE.Vector3();
    const b = new THREE.Vector3();
    const m = new THREE.Matrix4();
    const q = new THREE.Quaternion();
    const up = new THREE.Vector3(0, 1, 0);
    // (Through a snatch block: fairlead to block, block to hook, each straight.)
    const block = via && hookAt ? new THREE.Vector3(...via) : null;
    const d1 = block ? fair.distanceTo(block) : 0;
    const d2 = block ? block.distanceTo(hook) : 0;
    const point = (i: number, out: THREE.Vector3) => {
      const k = i / (this.cablePoints - 1);
      if (block) {
        const s = k * (d1 + d2);
        return s <= d1 ? out.lerpVectors(fair, block, d1 > 0 ? s / d1 : 0) : out.lerpVectors(block, hook, d2 > 0 ? (s - d1) / d2 : 0);
      }
      out.set(fair.x + (hook.x - fair.x) * k, fair.y + (hook.y - fair.y) * k - sag * 4 * k * (1 - k), fair.z + (hook.z - fair.z) * k);
      if (i > 0 && i < this.cablePoints - 1) out.y = Math.max(out.y, groundHeight(out.x, out.z) + 0.03);
      return out;
    };
    point(0, a);
    for (let i = 1; i < this.cablePoints; i++) {
      point(i, b);
      const len = a.distanceTo(b);
      q.setFromUnitVectors(up, b.clone().sub(a).multiplyScalar(1 / Math.max(1e-6, len)));
      m.compose(a, q, new THREE.Vector3(1, len, 1));
      this.cable.setMatrixAt(i - 1, m);
      a.copy(b);
    }
    this.cable.instanceMatrix.needsUpdate = true;
  }
}

const NOTHING: ReadonlySet<string> = new Set();

/** The headlamps' lenses as lit discs: for each lamp she still has. */
function lensGlow(W: Works, gone: ReadonlySet<string>): THREE.BufferGeometry {
  const lens = (p: readonly number[]) => new THREE.CircleGeometry(W.lensRadius, 12).rotateY(Math.PI).translate(p[0], p[1], p[2]);
  return mergeParts(W.lenses.filter((_, i) => !gone.has(i === 0 ? 'lampR' : 'lampL')).map((p) => part(lens(p), 0xffffff)));
}

/** A mesh given another shape: the old one let go, and any ink line made for it too (the cel-shaded look makes one afresh for the new shape). */
function swapGeometry(mesh: THREE.Mesh, geo: THREE.BufferGeometry): void {
  mesh.geometry.dispose();
  mesh.geometry = geo;
  for (const c of [...mesh.children]) if (c.userData.inkTwin) mesh.remove(c);
  mesh.userData.inked = false;
}

/**
 * The inclinometer's faces (owner, 22 Nov 2026): a black dial with a scale across its top,
 * 0 at the top and every 10 degrees to 50 each way (red past `CONFIG.truck.dash.inclineRed`:
 * where an army truck's handbook says stop), and its name under. The silhouette (inclineShape)
 * carries a pointer up to the scale. Its own picture, drawn once per kind of dial.
 */
function inclineFace(which: 'roll' | 'pitch', radius: number): THREE.Mesh {
  const mat = new THREE.MeshBasicMaterial({ color: 0xffffff });
  if (typeof document !== 'undefined') {
    const N = 256;
    const cv = document.createElement('canvas');
    cv.width = cv.height = N;
    const g = cv.getContext('2d')!;
    const c = N / 2;
    g.fillStyle = '#16171a';
    g.beginPath();
    g.arc(c, c, c, 0, Math.PI * 2);
    g.fill();
    const red = CONFIG.truck.dash.inclineRed[which];
    // A point at `deg` from straight up, clockwise as you look at it, `r` from the middle.
    const at = (deg: number, r: number): [number, number] => [c + Math.sin((deg * Math.PI) / 180) * r, c - Math.cos((deg * Math.PI) / 180) * r];
    g.lineWidth = 12;
    g.strokeStyle = '#c8321f';
    for (const sgn of [-1, 1]) {
      g.beginPath();
      for (let d = red; d <= 52; d += 2) {
        const [x, y] = at(sgn * d, c * 0.86);
        if (d === red) g.moveTo(x, y);
        else g.lineTo(x, y);
      }
      g.stroke();
    }
    g.strokeStyle = '#ece4cc';
    g.fillStyle = '#ece4cc';
    g.font = 'bold 22px sans-serif';
    g.textAlign = 'center';
    g.textBaseline = 'middle';
    for (let d = -50; d <= 50; d += 10) {
      const [x0, y0] = at(d, c * 0.95);
      const [x1, y1] = at(d, d % 20 === 0 ? c * 0.74 : c * 0.8);
      g.lineWidth = d === 0 ? 6 : 3;
      g.beginPath();
      g.moveTo(x0, y0);
      g.lineTo(x1, y1);
      g.stroke();
      if (d !== 0 && d % 20 === 0) {
        const [tx, ty] = at(d, c * 0.6);
        g.fillText(String(Math.abs(d)), tx, ty);
      }
    }
    g.font = 'bold 30px sans-serif';
    g.fillText(which === 'roll' ? 'ROLL' : 'PITCH', c, c + c * 0.62);
    const tex = new THREE.CanvasTexture(cv);
    tex.colorSpace = THREE.SRGBColorSpace;
    mat.map = tex;
  }
  const m = new THREE.Mesh(new THREE.CircleGeometry(radius, 24), mat);
  m.userData.noInk = true;
  return m;
}

/**
 * The inclinometer's silhouette (one flat white shape, turned about the dial's middle): for ROLL
 * a truck from behind (her body, cab, and two wheels), for PITCH a truck from the side facing
 * right (bonnet, cab, body, two wheels); each with a thin pointer from her roof up to the scale.
 */
function inclineShape(which: 'roll' | 'pitch', radius: number): THREE.BufferGeometry {
  const r = radius;
  const parts: THREE.BufferGeometry[] = [];
  const box = (w: number, h: number, x: number, y: number) => parts.push(new THREE.PlaneGeometry(w * r, h * r).translate(x * r, y * r, 0));
  const wheel = (x: number, y: number, d: number) => parts.push(new THREE.CircleGeometry((d / 2) * r, 12).translate(x * r, y * r, 0));
  if (which === 'roll') {
    box(0.95, 0.32, 0, -0.06);
    box(0.62, 0.26, 0, 0.23);
    wheel(-0.34, -0.3, 0.26);
    wheel(0.34, -0.3, 0.26);
  } else {
    box(0.66, 0.22, -0.18, -0.08);
    box(0.3, 0.34, 0.22, 0.02);
    box(0.26, 0.16, 0.48, -0.07);
    wheel(-0.36, -0.28, 0.26);
    wheel(0.42, -0.28, 0.26);
  }
  // The pointer: from her roof up into the scale.
  box(0.035, 0.42, 0, 0.56);
  return mergeGeometries(parts.map((p) => (p.index ? p.toNonIndexed() : p)).map((p) => {
    p.deleteAttribute('uv');
    p.deleteAttribute('normal');
    return p;
  }))!;
}

/**
 * A big truck's tyre gauge (central tyre inflation): a small black face, 0 to 4 bar, with the
 * pressures marked as such gauges were: ROAD near the top, TRACK, then MUD / SAND low, and red
 * below where the tyre would be on its rim. Its own picture, drawn once (one more draw call, in
 * the trucks that have it).
 */
function tyreGaugeFace(radius: number): THREE.Mesh {
  const mat = new THREE.MeshBasicMaterial({ color: 0xffffff });
  if (typeof document !== 'undefined') {
    const N = 256;
    const cv = document.createElement('canvas');
    cv.width = cv.height = N;
    const g = cv.getContext('2d')!;
    const c = N / 2;
    g.fillStyle = '#16171a';
    g.beginPath();
    g.arc(c, c, c, 0, Math.PI * 2);
    g.fill();
    // A share f of the scale is at 2.1 - 4.2 f radians anticlockwise from straight up (as the needles turn).
    const at = (f: number, r: number): [number, number] => {
      const a = 2.1 - 4.2 * f;
      return [c - Math.sin(a) * r, c - Math.cos(a) * r];
    };
    const band = (f0: number, f1: number, colour: string) => {
      g.strokeStyle = colour;
      g.lineWidth = 16;
      g.beginPath();
      for (let k = 0; k <= 24; k++) {
        const [x, y] = at(f0 + ((f1 - f0) * k) / 24, c * 0.78);
        if (k) g.lineTo(x, y);
        else g.moveTo(x, y);
      }
      g.stroke();
    };
    const bar = (b: number) => b / 4;
    band(0, bar(0.7), '#c8321f');
    band(bar(1.0), bar(1.6), '#d9a02b');
    band(bar(1.8), bar(2.6), '#3f9a4a');
    band(bar(3.2), bar(4), '#d8d4c4');
    g.fillStyle = '#ece4cc';
    g.font = 'bold 30px sans-serif';
    g.textAlign = 'center';
    g.textBaseline = 'middle';
    for (let b = 0; b <= 4; b++) {
      const [x, y] = at(bar(b), c * 0.55);
      g.fillText(String(b), x, y);
    }
    g.font = 'bold 26px sans-serif';
    g.fillText('TYRES', c, c + c * 0.42);
    g.font = '20px sans-serif';
    g.fillText('bar', c, c + c * 0.62);
    const tex = new THREE.CanvasTexture(cv);
    tex.colorSpace = THREE.SRGBColorSpace;
    mat.map = tex;
  }
  const m = new THREE.Mesh(new THREE.CircleGeometry(radius, 24), mat);
  m.userData.noInk = true;
  return m;
}

