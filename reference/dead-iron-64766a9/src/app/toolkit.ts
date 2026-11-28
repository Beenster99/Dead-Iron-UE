import { keyName } from '../core/keybindings';
import { faultIn, slotOf } from '../sim/catalogue';
import { isPetrol, sparkAtLead } from '../sim/ignition';
import * as THREE from 'three';
import { lampLit } from '../sim/generator';
import { heldPose } from './heldPose';
import { CONFIG } from '../config';
import { dentLeftNear, dentMarks, refusal, rustyHoleAt, thickAt, truckDentMarks, workShares, workSpot, type DentMark } from '../sim/restore';
import { DentMarksView } from '../view/dentMarksView';
import type { Working } from '../audio/toolAudio';
import { rebuildRefusal } from '../sim/rebuild';
import { looseLabel, placeOf } from '../sim/parts';
import type { Intent } from '../core/intents';
import type { Handedness } from '../player/xrInput';
import { BACKPACK, isBackpackTool, ownTool, packKg, packRefusal, stowable } from '../sim/items';
import { inWorkshop } from '../sim/restore';
import { sight } from './sight';
import type { ItemKind, ItemState, LoosePart, TruckState, WorldEvent, WorldState } from '../sim/world';
import { groundHeight } from '../sim/terrain';
import { ITEM_NAMES, LEAD_ROOTS, lockerOf, POINTS, roomOn, stowSlot, stowSpot, type ItemsView, type Lead } from '../view/itemsView';
import { easeInOut, easeOutBack, Spring } from '../view/toolMotion';
import { handGeometries } from '../view/avatarOutfits';
import { figureMaterial } from '../view/avatarView';
import { workOf } from '../view/truck/liveParts';
import { specOf } from '../sim/specs';
import { designToWorld, wheelMountsDesign } from '../sim/vehicle';
import type { Bolting } from './bolting';
import { Inventory, MAP_REF } from './inventory';
import { standOf } from '../sim/stands';
import { workSpots, type WorkSpot } from './workSpots';
import { oilPlaces, panUnder } from '../sim/oilChange';
import { WorkSpotsView } from '../view/workSpotsView';
import { len2 } from '../core/math';

/**
 * Your tools and what your hands do with them (build step 6), after Workboat World's hand
 * tools plan: a toolbar on desktop, a backpack in VR, one thing per hand, and a thing let go
 * of goes back where it lives.
 *
 * VR
 *   - Backpack: squeeze a grip with that hand behind your head. Your three tools (multimeter,
 *     spanner, penetrating oil) hang in the air in front of you; take one with a grip.
 *   - The bench's things (booster pack, charged batteries, jerry can, water, engine oil) are
 *     taken with a grip where they stand.
 *   - A thing stays in the hand while the grip is held. Let go and it goes home, unless it is
 *     the booster pack or the batteries let go at the open battery locker: those go on.
 *   - A tool does its job held on the right part: the spanner's jaws on the bleed screw and a
 *     turn of the wrist; the oil can's nozzle at the stop lever and the trigger; a can tipped
 *     over its open filler; the multimeter brought to the batteries.
 *   - The drone hangs with the tools (the fourth along): take it with a grip, and the trigger
 *     throws it up off your hand (the app flies it: drone/).
 * Desktop
 *   - 1, 2, 3 and 5 take a tool (4 is the drone) (the same key, or Q, puts it away). Click a thing on the bench to
 *     carry it; Q puts it back.
 *   - Left click uses what you hold on the part you are looking at; hold it to pour.
 *
 * How each moves as it works (CONFIG.tools.motion; docs/TOOLS_REVIEW.md stage T2): the oil
 * can's thumb lever and its squirt of drops, the pump's treadle and gauge and its hose on the
 * valve, the meter's probes on their leads and its needle on its spring, a can tipped smoothly,
 * a tool coming up into view on desktop; the spanner's and the screwdriver's pulls are
 * app/bolting.ts's. Drawn and heard only.
 *
 * This class decides only where things are and when they are used; what using them does is
 * the simulation's (sim/items.ts, sim/systems.ts), reached by intents. Nothing here knows
 * what is wrong with the truck.
 */
const TL = CONFIG.tools;
/** What the oil can's prompt calls each hinge (sim/hinges.ts). */
const HINGE_NAMES: Record<string, string> = { doorL: "the driver's door's hinges", doorR: "the passenger's door's hinges", bonnetL: "the bonnet panel's hinge", bonnetR: "the bonnet panel's hinge", lid: "the bonnet's hinges" };
const MO = CONFIG.tools.motion;
/**
 * Draws nothing to the picture, only clears its depths wherever the shape covers, to the far
 * distance: what is drawn next there (the tool in your desktop hand) is then in front of all.
 */
const ERASE = new THREE.ShaderMaterial({
  vertexShader: 'void main() { gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); gl_Position.z = gl_Position.w * 0.9999; }',
  fragmentShader: 'void main() { gl_FragColor = vec4(0.0); }',
  colorWrite: false,
  depthWrite: true,
  depthFunc: THREE.AlwaysDepth,
});
const HANDS: Handedness[] = ['left', 'right'];

export interface ToolHand {
  tracked: boolean;
  pos: THREE.Vector3;
  quat: THREE.Quaternion;
  gripDown: boolean;
  gripPressed: boolean;
  triggerPressed: boolean;
  /** The trigger held (a bolt is turned while it is: app/bolting.ts). */
  triggerDown?: boolean;
  /** The controller's grip, to hang a held thing on. */
  grip: THREE.Object3D | null;
}

export interface ToolFrame {
  state: WorldState;
  /** GE2: a generator's socket (`k` 0 or 1) in the world, as drawn, for a power tool's lead; null if it is not drawn. */
  genSocket?: (gen: string, k: number) => THREE.Vector3 | null;
  truck: TruckState;
  playerId: string;
  inXR: boolean;
  /** The truck's design frame (the parts' places are in it), and any truck's by her id (a fitted thing rides on the one it is on). */
  design: THREE.Object3D;
  designOf: (id: string | null) => THREE.Object3D;
  camera: THREE.Camera;
  hands: Record<Handedness, ToolHand>;
  /** Desktop: the left button went down this frame / is down; a tool key (1..3) pressed, or 0; Q pressed. */
  click: boolean;
  held: boolean;
  /**
   * Desktop's hold to carry (owner, 21 Nov 2026: "hold down the mouse to grab things and let go
   * to drop"): `drop` is the left button (a controller's RT) up, which puts down a thing grabbed
   * from the world; `use` / `useHeld` the right button (a controller's A) pressed / down, which
   * works it (pours a can, sprays). A tool taken by its hot bar key is not grabbed: it stays in
   * hand and the left button works it, as before.
   */
  drop?: boolean;
  use?: boolean;
  useHeld?: boolean;
  toolKey: number;
  /** Desktop: key 1 this frame: whatever is in your hands put away (change set 281). */
  emptyHands?: boolean;
  /** Desktop: the mouse wheel turned a notch this frame (+1 on, -1 back, 0 not): the next or the last tool, or empty hands. */
  wheel?: number;
  /** The focus truck's hinged panels: which hinge (sim/hinges.ts), where (world), and whether drawn (TruckView.hinges). */
  hinges?: { id: string; at: THREE.Vector3; shown: boolean }[];
  /** Your outfit (view/avatarOutfits.ts): the desktop hand's glove is its colour. */
  outfit?: number;
  putDown: boolean;
  /**
   * Desktop: how squarely (degrees off the look) a piece of the recovery kit is looked at, if one
   * could be taken (app/kitHands.ts `aimedOff`): a supply lying by it is picked up only if looked at
   * more squarely still, so the click goes to what you look at (the Scout's rope beside her jack).
   */
  kitAim?: number;
  /** Desktop, the inventory panel's keys this frame (app/inventory.ts): Tab, W / S, Enter, Esc. */
  pack?: { toggle: boolean; up: boolean; down: boolean; take: boolean; shut: boolean };
  dt: number;
  now: number;
  /** The drone (drone/): in the backpack to take (not out flying); what the toolbar says of it; in your hand on desktop. */
  drone?: { free: boolean; label: string; inHand: boolean };
  /** Desktop: P pressed this frame: the map in hand, or put away (app/inventory.ts MAP_REF). */
  mapKey?: boolean;
  /**
   * Run 3, restoration: the part's surface met along a ray from `from` (world) within `reach`:
   * on which truck (or, `ref`, which loose part: `part:<id>`), the point in its kind's design
   * frame as it sits shut, its name, whether it is in the workshop, and how its work stands.
   */
  /**
   * The pressure washer (effects FX1): water sprayed this frame from `from` along `dir`, and the
   * truck it meets (`truck`, the point in her design frame), if any: the app draws the spray and
   * washes her mud (view/truckView.ts `washAt`).
   */
  hose?: (from: THREE.Vector3, dir: THREE.Vector3, hit: { truck: string; design: [number, number, number]; where: [number, number, number] } | null, dt: number) => void;
  /** The first truck met along a ray (the pressure washer's): her id, the point in her design frame and in the world, what it is. */
  truckAt?: (from: THREE.Vector3, dir: THREE.Vector3, reach: number) => { truck: string; design: [number, number, number]; where: [number, number, number]; label: string } | null;
  surfaceAt?: (from: THREE.Vector3, dir: THREE.Vector3, reach: number) => { truck: string; ref?: string; place: string; design: [number, number, number]; where: [number, number, number]; label: string; workshop: boolean } | null;
  /**
   * The colour card in the barn (change set 271): the swatch met along a ray from `from` within
   * `reach` m (desktop), or (`dir` null) the one within `reach` m of the point `from` (a VR hand's can).
   */
  cardAt?: (from: THREE.Vector3, dir: THREE.Vector3 | null, reach: number) => { index: number; name: string } | null;
  /** Desktop: the paint can's colour stepped this frame (change set 271; the key, +1 the next, -1 the one before), or 0. */
  paintStep?: number;
  /** A loose part's mesh as drawn (view/partsView.ts `meshOf`), for the hammer's dots on it (change set 299). */
  partMesh?: (id: string) => THREE.Object3D | undefined;
}

export class Toolkit {
  /**
   * PUT AWAY (desktop Q, VR B or the backpack, the hot bar's key again; and everything you hold
   * on getting into a seat or flying the drone): a backpack tool back in the backpack; a truck's
   * own thing back on her; anything else into your pack if it goes (sim/items.ts `packRefusal`:
   * not large, not over the pack's weight). What will not go is put back on the shelves if you
   * are in the barn and it is theirs, else set down at your feet (docs/CONTROLS_PLAN.md 12).
   * `eye`, `look`: where you are and which way you face. Not `atFeet` (into a seat, flying the
   * drone): what will not go in the pack goes where it lives.
   */
  putAway(state: WorldState, playerId: string, x: ItemState, eye: THREE.Vector3, look: THREE.Vector3, atFeet = true, seat?: { id: string; name: string }): void {
    // (The pressure washer's lance is on its hose: put away, it goes back on the bench.)
    if (BACKPACK.includes(x.kind) || x.id.includes('@') || x.kind === 'lance') {
      this.send('itemDrop', 0, { ref: x.id });
      return;
    }
    const why = packRefusal(state, x, playerId);
    if (!why) {
      this.send('itemPack', 1, { ref: x.id });
      return;
    }
    // (Getting into a seat with it in your hands: it goes into that truck's stores where there is room, so the
    // welder or the grinder rides with you. Owner, 27 Nov 2026: "Need a way to take welder and grinder with
    // player in the vehicle"; it went back to the bench in the barn. Change set 283.)
    if (!atFeet && seat && stowable(x)) {
      const room = roomOn(state, seat.id, state.trucks[seat.id]?.spec ?? '', x.kind);
      if (room >= 0) {
        this.send('itemStow', 1, { ref: x.id, targetId: seat.id, args: [room] });
        this.inventory.said = `${ITEM_NAMES[x.kind]}: stowed on the ${seat.name}`;
        return;
      }
    }
    // (Getting into a seat or flying the drone: what will not go in the pack goes where it lives, as it always did.)
    if (!atFeet) {
      this.send('itemDrop', 0, { ref: x.id });
      return;
    }
    // On the truck beside you, if there is one (docs/RESCUE_KIT_EASE_PLAN.md 6.3, I2): a thing off the shelves
    // or another truck's goes into her stores (her lockers, else her floor: sim/shop.ts stowSupply).
    // (Change set 270: only where there is room for it, which `roomOn` finds: her lockers first, then her floor.)
    const room = this.storeTruck && stowable(x) ? roomOn(state, this.storeTruck.id, state.trucks[this.storeTruck.id]?.spec ?? '', x.kind) : -1;
    if (this.storeTruck && room >= 0) {
      this.send('itemStow', 1, { ref: x.id, targetId: this.storeTruck.id, args: [room] });
      this.inventory.said = `${ITEM_NAMES[x.kind]}: stowed on the ${this.storeTruck.name}`;
      return;
    }
    if (x.shelf && inWorkshop(eye.x, eye.z)) {
      this.send('itemShelf', 1, { ref: x.id });
      this.inventory.said = `${ITEM_NAMES[x.kind]}: back on the shelves`;
      return;
    }
    // (Half a metre in front of your feet, square to you.)
    const flat = new THREE.Vector3(look.x, 0, look.z);
    if (flat.lengthSq() < 1e-6) flat.set(0, 0, -1);
    flat.normalize();
    const yaw = Math.atan2(-flat.x, -flat.z);
    this.send('itemLay', 1, { ref: x.id, args: [eye.x + flat.x * 0.5, eye.z + flat.z * 0.5, yaw] });
    this.inventory.said = this.storeTruck && stowable(x) ? `No room on the ${this.storeTruck.name} for the ${ITEM_NAMES[x.kind].toLowerCase()}: put down at your feet` : why === 'truck' ? `The ${ITEM_NAMES[x.kind].toLowerCase()} lives on a truck or in the barn, not in the backpack: put down at your feet` : why === 'large' ? `The ${ITEM_NAMES[x.kind].toLowerCase()} is too big for the backpack: put down at your feet` : `The backpack is full (${packKg(state, playerId).toFixed(1)} of ${CONFIG.inventory.packKg} kg): the ${ITEM_NAMES[x.kind].toLowerCase()} is put down at your feet`;
  }

  /** The thing last taken by a hot bar key, the wheel or the pack (desktop): in hand, not carried by the button (`carried`). */
  private keyTaken: string | null = null;
  /** VR: the backpack's tools are out in front of you until this time. */
  private ringUntil = 0;
  private readonly ringAt = new THREE.Vector3();
  private readonly ringRight = new THREE.Vector3();
  private ringYaw = 0;
  /** The spanner's turn: the hand's attitude when its jaws went on the screw. */
  private spannerOn: THREE.Quaternion | null = null;
  /** A grip that was pressed for the toolkit (opening the backpack, taking a thing): it is not also a pull on the world. */
  private readonly claimed: Record<Handedness, boolean> = { left: false, right: false };
  private readonly bar: HTMLDivElement;
  /** What you carry, and the hot bar (app/inventory.ts). */
  readonly inventory = new Inventory();
  /** VR: the drone is in this hand (held while its grip is). */
  droneHand: Handedness | null = null;
  /** VR: the paper map is in this hand (held while its grip is; it hangs in the backpack's ring after the drone). */
  mapHand: Handedness | null = null;
  /** Desktop: the paper map is in your hand, held up before you. */
  get mapInHand(): boolean {
    return this.inventory.mapInHand;
  }
  set mapInHand(on: boolean) {
    this.inventory.mapInHand = on;
  }
  private droneThrown: Handedness | null = null;
  private droneFree = false;
  /** The truck beside you (docs/RESCUE_KIT_EASE_PLAN.md 6.3): what will not go in your backpack goes into her stores (set by the app each frame). */
  storeTruck: { id: string; name: string } | null = null;
  /** A thing of a truck's stores picked in the inventory panel this frame (`kit:<id>`, `stow:<item>`, `part:<part>`), for the app to take or put back (app/inventory.ts). */
  kitWanted: string | null = null;
  /** A can is pouring this frame (for its sound). */
  pouring = false;
  /** What a restoration tool is working this frame (change set 271: its sound and what it throws off, App), or null. */
  working: Working | null = null;
  /** The hammer's blows (s since the last), the grinder's disc (its speed, a share of full, and turn) and the brush's stroke. */
  private strikeT = 0;
  private disc = 0;
  private discTurn = 0;
  private strokeT = 0;
  private swing = 0;
  private canHex: number | undefined = undefined;
  /** The colour the can was last tinted, shown for a moment wherever you are (change set 271). */
  tinted: { name: string; until: number } | null = null;
  /** What the left click would do now (desktop), for the prompt line. */
  hint: string | null = null;
  /** Bolts and screws, with the spanner or the screwdriver (app/bolting.ts; set by the app). */
  bolting: Bolting | null = null;
  // ---- how the tools move (drawn only) ----
  /** The meter's needle and the pump's gauge, each on its spring. */
  private readonly needle = new Spring(MO.needle.hz, MO.needle.zeta);
  private readonly gauge = new Spring(MO.needle.hz * 1.3, MO.needle.zeta);
  /** The meter's probes were on the terminals last frame; the pump's chuck on a valve (which wheel, or -1). */
  private probesOn = false;
  private chuckOn = -1;
  /** The pump's stroke: seconds since the treadle was last trodden (Infinity: at rest), and desktop's beat. */
  private stroke = Infinity;
  private beat = 0;
  /** The starting spray's hiss: time to its next breath. */
  private sprayFor = 0;
  /** Desktop: the click was last held on a wheel to pump it, at this time (the pump stays set down by it a moment). */
  private pumpedAt = -Infinity;
  /** The oil can's thumb: seconds since it was pressed. */
  private thumb = Infinity;
  /** Desktop: a can's tip, 0 upright to 1 pouring. */
  private tilt = 0;
  private tilting = false;
  /** Desktop: the thing in hand and how long it has been (it comes up into view); the tool just put away and how long ago (it goes down out of view). */
  private shown: ItemKind | null = null;
  private shownFor = 0;
  private away: { kind: ItemKind; t: number } | null = null;
  /** Desktop: the tool the mouse wheel last asked for (null: empty hands), and when. */
  private wheeled: { kind: ItemKind | null; at: number } | null = null;
  /** The stop lever oiled, when it was first seen so (the truck's id: s on the clock), and the next drip. */
  private readonly oiled = new Map<string, number>();
  private nextDrip = 0;

  constructor(
    private readonly view: ItemsView,
    private readonly send: (control: string, value: number, extra?: Partial<Intent>) => void,
    readonly pulse: (hand: Handedness, intensity: number, ms: number) => void,
    /** A tool's sound at a truck (her own audio, as for her events). */
    private readonly sound: (truck: string, ev: WorldEvent) => void = () => {},
  ) {
    this.bar = document.createElement('div');
    this.bar.id = 'toolbar';
    // (The hot bar: it wraps onto a second line on a narrow window rather than running off its edges.)
    this.bar.style.cssText = 'position:fixed;left:2vw;right:2vw;bottom:10px;display:none;flex-wrap:wrap;justify-content:center;gap:4px;font:12px system-ui,sans-serif;color:#e8ead8;pointer-events:none;z-index:5';
    document.body.appendChild(this.bar);
    this.view.group.add(this.spots.group);
    this.view.group.add(this.dents.mesh);
    try {
      this.spotsOn = localStorage.getItem('deadiron.spots') !== 'off';
    } catch {
      /* none kept */
    }
  }

  /** Where the thing in your hand goes, drawn (app/workSpots.ts). `spotsOn`: the menu's setting (kept as `deadiron.spots`). */
  private readonly spots = new WorkSpotsView();
  spotsOn = true;
  setSpots(on: boolean): void {
    this.spotsOn = on;
    try {
      localStorage.setItem('deadiron.spots', on ? 'on' : 'off');
    } catch {
      /* not kept */
    }
  }

  /**
   * Rings the places on the truck beside you where the things in your hands (`kinds`; none: empty
   * hands) work, within `spots.near` m of your eyes, each kind's first one tagged. Desktop
   * (`look`): returns the words for the place you look at most squarely, if any is near your look.
   */
  private showSpots(f: ToolFrame, kinds: (ItemKind | null)[], look: THREE.Vector3 | null): string | null {
    const S = TL.spots;
    this.spots.begin(f.dt);
    if (!this.spotsOn) {
      this.spots.end();
      return null;
    }
    const eye = f.camera.getWorldPosition(new THREE.Vector3());
    const seen = new Set<string>();
    const all: WorkSpot[] = [];
    for (const k of kinds) for (const sp of workSpots(k, f.truck)) if (!all.some((o) => o.name === sp.name && o.at.every((v, i) => v === sp.at[i]))) all.push(sp);
    let said: string | null = null;
    let best: number = S.aimDeg;
    for (const sp of all) {
      const at = this.place(f.design, sp.at);
      if (at.distanceTo(eye) > S.near) continue;
      this.spots.ring(at, eye, !sp.shut);
      if (!seen.has(sp.name)) {
        seen.add(sp.name);
        this.spots.tag(at, eye, sp.name, sp.shut ? `${sp.shut} first` : sp.how, !sp.shut);
      }
      if (look) {
        const off = (look.angleTo(at.clone().sub(eye)) * 180) / Math.PI;
        if (off < best) [said, best] = [`${sp.name}: ${sp.shut ? `${sp.shut} first` : sp.how}`, off];
      }
    }
    this.spots.end();
    return said;
  }

  /**
   * WHERE TO HIT (change set 299; sim/restore.ts `dentMarks`): with the hammer in either hand, the
   * dots on everything near still pressed in (the truck beside you, loose parts by you), worked out
   * again every `marks.every` s. `dentSets`: the last ones, by the truck's id or `part:<id>`, in
   * the frame the hammer's work is reckoned in, for what the hammer meets (`dentLeftNear`).
   */
  private readonly dents = new DentMarksView();
  private readonly dentSets = new Map<string, DentMark[]>();
  private dentWait = 0;
  private dentsShown = false;
  private showDents(f: ToolFrame, on: boolean): void {
    const M = CONFIG.restore.hammer.marks;
    if (!on || !this.spotsOn) {
      if (this.dentsShown) {
        this.dents.hide();
        this.dentSets.clear();
        this.dentsShown = false;
      }
      return;
    }
    this.dentWait -= f.dt;
    if (this.dentsShown && this.dentWait > 0) return;
    this.dentWait = M.every;
    this.dentsShown = true;
    this.dentSets.clear();
    this.dents.begin();
    const eye = f.camera.getWorldPosition(new THREE.Vector3());
    const p = new THREE.Vector3();
    const dots = (list: DentMark[], frame: THREE.Object3D, grip: readonly number[]): void => {
      for (const mk of list) {
        frame.localToWorld(p.set(mk.at[0] - grip[0], mk.at[1] - grip[1], mk.at[2] - grip[2]));
        if (p.distanceTo(eye) > M.near) continue;
        this.dents.dot(p, mk.left, mk.size, eye);
      }
    };
    // (The truck beside you: her shell, the parts on her, her soft body's bends.)
    const t = f.truck;
    const frame = f.designOf(t.id);
    if (frame.getWorldPosition(p).distanceTo(eye) < M.near + 5) {
      const list: DentMark[] = [];
      const me = frame.worldToLocal(eye.clone());
      truckDentMarks(t, list, M.most, { p: [me.x, me.y, me.z], r: M.near });
      this.dentSets.set(t.id, list);
      dots(list, frame, [0, 0, 0]);
    }
    // (Loose parts by you: lying, on a work stand, on a truck's floor.)
    for (const o of Object.values(f.state.parts ?? {})) {
      if (!o.look?.dents || (o.where !== 'lying' && o.where !== 'stand' && o.where !== 'carried')) continue;
      const mesh = f.partMesh?.(o.id);
      const pl = placeOf(o.kind, o.place);
      if (!mesh || !mesh.visible || !pl || mesh.getWorldPosition(p).distanceTo(eye) > M.near + 1) continue;
      const list: DentMark[] = [];
      const me = mesh.worldToLocal(eye.clone());
      dentMarks({ part: o }, list, M.most, { p: [me.x + pl.grip[0], me.y + pl.grip[1], me.z + pl.grip[2]], r: M.near });
      this.dentSets.set(`part:${o.id}`, list);
      dots(list, mesh, pl.grip);
    }
    this.dents.end();
  }

  private mine(f: ToolFrame, hand: number): ItemState | null {
    for (const it of Object.values(f.state.items)) if (it.place === 'held' && it.holder === f.playerId && it.hand === hand) return it;
    return null;
  }

  /** A VR hand holds a thing, or its grip is the toolkit's this press. */
  /**
   * Desktop: the thing in your hand if it was grabbed from the world (carried while the button is
   * held), not a tool on your belt or one taken by its key; else null.
   */
  grabbed(s: WorldState, player: string): ItemState | null {
    const it = Object.values(s.items).find((o) => o.place === 'held' && o.holder === player);
    if (!it) return null;
    return !isBackpackTool(it) && it.id !== this.keyTaken && it.kind !== this.keyTaken ? it : null;
  }

  /** Desktop: where a grabbed thing is (world), for the elastic hand (App); null if none. */
  handPoint(s: WorldState, player: string, out: THREE.Vector3): THREE.Vector3 | null {
    const it = this.grabbed(s, player);
    if (!it) return null;
    // (Not one in your desktop hand with its glove round it: that glove IS your hand, and the
    // orange elastic one reaching to it as well looked like two hands. Owner, 28 Nov 2026, change set 301.)
    const m = this.view.modelOf(it);
    return m.userData.onTop ? null : m.getWorldPosition(out);
  }

  busy(f: { state: WorldState; playerId: string }, h: Handedness): boolean {
    const idx = h === 'left' ? 0 : 1;
    return this.claimed[h] || this.droneHand === h || Object.values(f.state.items).some((it) => it.place === 'held' && it.holder === f.playerId && it.hand === idx);
  }

  /** Whether a grip pressed with the hand here would be the toolkit's (so it must not pull you along). */
  wants(f: { state: WorldState; playerId: string; camera: THREE.Camera; design: THREE.Object3D; designOf: (id: string | null) => THREE.Object3D; now: number }, h: Handedness, pos: THREE.Vector3): boolean {
    const drone = this.droneFree ? this.ringSlot(BACKPACK.length, f.now) : null;
    const map = this.ringSlot(BACKPACK.length + 1, f.now);
    return this.busy(f, h) || this.mapHand === h || this.behindHead(f.camera, pos) || !!this.nearest(f, pos) || (!!drone && drone.distanceTo(pos) < TL.reach) || (!!map && map.distanceTo(pos) < TL.reach);
  }

  /** VR: where the backpack's `slot`-th thing hangs while the backpack is open (world), else null. The drone is the one after the tools. */
  /** VR: where a thing in your pack is while the backpack's ring is out: a second row under the tools, in the pack's order. */
  private packSlot(s: WorldState, it: ItemState, now: number): THREE.Vector3 | null {
    if (now >= this.ringUntil || !it.holder) return null;
    const mine = Object.values(s.items).filter((o) => o.place === 'packed' && o.holder === it.holder).sort((a, b) => (a.id < b.id ? -1 : 1));
    const k = mine.indexOf(it);
    return this.ringAt.clone().addScaledVector(this.ringRight, (k - (mine.length - 1) / 2) * TL.backpack.spread * 1.4).add(new THREE.Vector3(0, -0.3, 0));
  }

  /**
   * VR: the `k`-th of `n` places in a row `drop` m under the backpack's ring, `spread` m apart, while
   * it is out (world), else null. Her kit hangs in one (app/kitHands.ts `setRing`).
   */
  ringRow(k: number, n: number, drop: number, spread: number, now: number): THREE.Vector3 | null {
    return now < this.ringUntil ? this.ringAt.clone().addScaledVector(this.ringRight, (k - (n - 1) / 2) * spread).add(new THREE.Vector3(0, -drop, 0)) : null;
  }
  /** VR: the ring is put away (a piece of her kit was taken from it). */
  closeRing(): void {
    this.ringUntil = 0;
  }

  /**
   * VR: where the backpack's `slot`-th thing hangs while it is out (world), else null: the tools, then the
   * drone, then the map. Since change set 270 (twelve tools, the hand restoration tools among them) they hang
   * in two rows in front of you, centred, the first `TL.backpack.rowUp` m over the second, rather than in one
   * row running off to your right.
   */
  ringSlot(slot: number, now: number): THREE.Vector3 | null {
    if (now >= this.ringUntil) return null;
    const n = BACKPACK.length + 2;
    const per = Math.ceil(n / 2);
    const row = slot < per ? 0 : 1;
    const col = row ? slot - per : slot;
    const inRow = row ? n - per : per;
    return this.ringAt.clone().addScaledVector(this.ringRight, (col - (inRow - 1) / 2) * TL.backpack.spread).add(new THREE.Vector3(0, row ? 0 : TL.backpack.rowUp, 0));
  }
  /** The way the open backpack's things face (rad about the upright). */
  get ringFacing(): number {
    return this.ringYaw;
  }
  /** The hand the drone was thrown from this frame (asked once), or null. */
  takeLaunch(): Handedness | null {
    const h = this.droneThrown;
    this.droneThrown = null;
    return h;
  }

  behindHead(camera: THREE.Camera, pos: THREE.Vector3): boolean {
    const l = camera.worldToLocal(pos.clone());
    return l.z > TL.backpack.behind && l.y > -TL.backpack.below && Math.abs(l.x) < 0.45;
  }

  private place(design: THREE.Object3D, p: readonly number[]): THREE.Vector3 {
    return design.localToWorld(new THREE.Vector3(p[0], p[1], p[2]));
  }

  /** Where a thing that can be taken is now (world), or null if it can't be. */
  /** The ground where you look, if your look meets it within `reach` m and nothing stands in front (app/sight.ts); else null. */
  private groundLooked(eye: THREE.Vector3, look: THREE.Vector3, reach = 4): THREE.Vector3 | null {
    for (let d = 0.4; d <= reach; d += 0.08) {
      const p = eye.clone().addScaledVector(look, d);
      const g = groundHeight(p.x, p.z);
      if (p.y <= g) return sight.seen(p.setY(g)) ? p : null;
    }
    return null;
  }

  private takeable(f: { state: WorldState; design: THREE.Object3D; designOf: (id: string | null) => THREE.Object3D; now: number; playerId?: string }, it: ItemState): THREE.Vector3 | null {
    if (it.place === 'held') return null;
    // (Lying on the ground where it was put down: picked up from there.)
    if (it.place === 'ground') return it.at ? new THREE.Vector3(it.at[0], it.at[1] + 0.15, it.at[2]) : null;
    if (it.place === 'fitted' && it.kind === 'jack') {
      // (Its pump handle's end, out ahead of the wheel near the ground: where it is worked and taken.)
      const tt = f.state.trucks[it.on ?? ''];
      if (!tt) return null;
      // (Its handle's grip, out beside the wheel: J1.)
      return this.jackPose(f.designOf(tt.id), tt, it.wheel ?? 0)?.grip ?? null;
    }
    // (A drain pan under a truck: taken by its rim, where it stands.)
    if (it.place === 'fitted' && it.kind === 'drainPan') return it.at ? new THREE.Vector3(it.at[0], groundHeight(it.at[0], it.at[2]) + 0.08, it.at[2]) : null;
    if (it.place === 'fitted' && (it.kind === 'gauge' || it.kind === 'tester')) {
      const inj = workOf(f.state.trucks[it.on ?? '']?.spec ?? 'ranger').injectors[it.cyl ?? 0];
      return inj ? this.place(f.designOf(it.on), inj).add(new THREE.Vector3(0, 0.1, 0)) : null;
    }
    // (The booster pack, or the battery charger beside where it would stand: GE2.)
    if (it.place === 'fitted') return it.kind === 'booster' || it.kind === 'charger' ? this.place(f.designOf(it.on), this.boosterAt(f.state.trucks[it.on ?? '']?.spec ?? 'ranger', it.kind)).add(new THREE.Vector3(0, 0.26, 0)) : null;
    // (One of a truck's own: where it stands on her load floor.)
    if (it.place === 'stowed') {
      // (In a shut locker: out of reach until its door is opened.)
      const t = it.stow ? f.state.trucks[it.stow] : undefined;
      const locker = t ? lockerOf(t.spec, stowSlot(f.state, it)) : -1;
      if (locker >= 0 && !t?.lockers?.[locker]) return null;
      // (Inside a closed body, the Scout's or the Wayfarer's: only with her tail door or a door open. Owner, 21 Nov 2026.)
      if (t && (t.spec === 'scout' || t.spec === 'wayfarer') && locker < 0 && !t.gate && !t.doors[0] && !t.doors[1]) return null;
      const at = it.stow ? stowSpot(f.state.trucks[it.stow]?.spec ?? '', it.kind, stowSlot(f.state, it)) : null;
      return at && it.stow ? this.place(f.designOf(it.stow), at) : null;
    }
    if (it.place === 'packed') return it.holder === f.playerId ? this.packSlot(f.state, it, f.now) : null;
    const slot = BACKPACK.indexOf(it.kind);
    if (slot >= 0) return this.ringSlot(slot, f.now);
    // (A jet suit worn is on someone, not to be taken: docs/JET_SUIT_PLAN.md. It has no home on the bench.)
    if (it.place === 'worn') return null;
    return this.view.homes[it.kind]?.clone() ?? null;
  }

  private nearest(f: { state: WorldState; design: THREE.Object3D; designOf: (id: string | null) => THREE.Object3D; now: number }, pos: THREE.Vector3): ItemState | null {
    let best: ItemState | null = null;
    let bestD: number = TL.reach;
    for (const it of Object.values(f.state.items)) {
      const at = this.takeable(f, it);
      if (!at) continue;
      // (A big thing is taken by its handle, which `at` is.)
      const d = at.distanceTo(pos);
      if (d < bestD) [best, bestD] = [it, d];
    }
    return best;
  }

  /**
   * What the spark tester's bulb shows on a truck now, from the model (sim/ignition.ts): lit only
   * while she turns, as bright as the spark that reaches the lead, missing the sparks a cracked cap
   * sends to earth. `strong`: enough to fire a plug (blue-white), else a weak orange.
   */
  private sparkShown(t: TruckState | undefined): { glow: number; strong: boolean; turning: boolean; spark: number; misses: number } {
    if (!t) return { glow: 0, strong: false, turning: false, spark: 0, misses: 0 };
    const turning = Math.abs(t.engine.rpm) > 40;
    const spark = sparkAtLead(t, t.systems.volts);
    const misses = faultIn(t, 'distributor', 'cap');
    const glow = turning && spark > 0.05 && Math.random() >= misses ? spark * (0.6 + 0.4 * Math.random()) : 0;
    return { glow, strong: spark >= specOf(t).engine.ignition.spark.fires, turning, spark, misses };
  }

  /** The tester's bulb in words, for the desktop's line (what is seen: never what is wrong). */
  private sparkWords(t: TruckState | undefined): string {
    const s = this.sparkShown(t);
    if (!s.turning) return 'dark (she is not turning)';
    if (s.spark <= 0.05) return 'nothing at all, however she turns';
    if (!s.strong) return 'a faint orange flicker';
    if (s.misses > 0.15) return 'bright flashes, but it misses some';
    return 'a bright blue flash with every spark';
  }

  /** Where the booster pack stands by her batteries (her design frame); the battery charger a little along from it (GE2). */
  private boosterAt(spec: string, kind: string): [number, number, number] {
    const b = workOf(spec).boosterStand;
    return kind === 'charger' ? [b[0], b[1], b[2] + 0.32] : [b[0], b[1], b[2]];
  }

  /**
   * THE JACKING POINT and how the jack stands at it (docs/JACK_PLAN.md J1; owner, 23 Nov 2026: "a
   * jack point at some place where the handle sticks out to the side, as it would in real life").
   * Each wheel's point is on her frame just inboard of the wheel and just beside it, in the gap to
   * the next axle (behind a front wheel, ahead of a rear one; a wheel of a close-set pair takes the
   * open side): there the jack's handle runs straight out to her side, clear of the tyre, its grip
   * out past the tyre's face. (Drawn only: the model's lift is at that wheel's axle end, as before.)
   * Returns the jack's foot on the ground (world), its turn (the model's handle is its +x), the
   * saddle's rise to the frame, and the handle's grip (world).
   */
  private jackPose(design: THREE.Object3D, tt: TruckState, wheel: number): { pos: THREE.Vector3; yaw: number; up: number; grip: THREE.Vector3 } | null {
    const w = tt.wheels[wheel];
    if (!w) return null;
    const sp = specOf(tt);
    const mounts = wheelMountsDesign(sp);
    const mt = mounts[wheel];
    const side = Math.sign(mt[0] || 1);
    const R = sp.wheel.radius;
    const half = sp.wheel.width / 2;
    // Which way along her the gap is: toward the nearest other axle if there is room between the tyres, else away from it.
    let near = Infinity;
    for (const o of mounts) if (Math.sign(o[0] || 1) === side && Math.abs(o[2] - mt[2]) > 0.05 && Math.abs(o[2] - mt[2]) < Math.abs(near)) near = o[2] - mt[2];
    const along = Number.isFinite(near) ? (Math.abs(near) - 2 * R > 0.7 ? Math.sign(near) : -Math.sign(near)) : 1;
    const z = mt[2] + along * (R + 0.16);
    const axleY = mt[1] - w.length;
    const foot = design.localToWorld(new THREE.Vector3(mt[0] - side * (half + 0.12), axleY - 0.06, z));
    const out = design.localToWorld(new THREE.Vector3(mt[0] + side * (half + 1), axleY - 0.06, z));
    const ground = groundHeight(foot.x, foot.z);
    const pos = new THREE.Vector3(foot.x, ground, foot.z);
    const yaw = Math.atan2(-(out.z - foot.z), out.x - foot.x);
    // (The grip: the model's handle end, (0.88, 0.24, 0) in its own frame.)
    const grip = new THREE.Vector3(0.88, 0.24, 0).applyAxisAngle(new THREE.Vector3(0, 1, 0), yaw).add(pos);
    return { pos, yaw, up: Math.max(0, foot.y - ground - 0.22), grip };
  }

  /** The point of a jack under a wheel nearest your look (world): along it from its saddle, up against the axle, out to its handle's end. */
  private jackLooked(f: { state: WorldState; designOf: (id: string | null) => THREE.Object3D }, it: ItemState, eye: THREE.Vector3, look: THREE.Vector3): THREE.Vector3 | null {
    const tt = f.state.trucks[it.on ?? ''];
    const pose = tt ? this.jackPose(f.designOf(tt.id), tt, it.wheel ?? 0) : null;
    if (!pose) return null;
    // (Its body: from its foot to its saddle, which rises with the lift; then along the handle.)
    const saddle = pose.pos.clone().add(new THREE.Vector3(0, 0.2 + pose.up, 0));
    const ray = new THREE.Ray(eye, look);
    const onRay = new THREE.Vector3();
    const onBody = new THREE.Vector3();
    const onHandle = new THREE.Vector3();
    const body = ray.distanceSqToSegment(pose.pos.clone().add(new THREE.Vector3(0, 0.05, 0)), saddle, onRay, onBody);
    const handle = ray.distanceSqToSegment(saddle.clone().setY(pose.pos.y + 0.2), pose.grip, onRay, onHandle);
    return body <= handle ? onBody : onHandle;
  }

  /**
   * A jack under a truck: which way working it goes now. Up while its wheel is off her or its nuts
   * are out (to lift her clear); down once the wheel is on and tight; nothing to do (0) once it is
   * down with the wheel tight: it can be taken away.
   */
  private jackWork(s: WorldState, it: ItemState): { dir: number; take: boolean; clear: boolean } | null {
    const t = s.trucks[it.on ?? ''];
    const k = it.wheel ?? -1;
    if (!t || t.jacks?.[k] == null) return null;
    const slot = `wheel${k}`;
    const tight = !t.gone.includes(slot) && !(t.unbolted?.[slot] ?? 0);
    const lift = t.jacks[k];
    const most = specOf(t).running.jack.most;
    // Whether the wheel is clear of the ground (her model: it bears on nothing), and whether it has
    // been this time round (remembered here, so after the wheel is back on and tight she comes down).
    const clear = lift > 0.005 && !t.wheels[k]?.contact;
    if (clear || !tight) this.jackClear.add(it.id);
    if (lift <= 0) this.jackClear.delete(it.id);
    const done = tight && this.jackClear.has(it.id) && (clear || t.wheels[k]?.contact);
    // (Up while her wheel still bears on the ground with its nuts in, or is off, or its nuts are out;
    // down once it has been clear and is back on and tight; it may be taken away down with the wheel tight.)
    const dir = lift >= most - 0.001 ? (tight ? -1 : 0) : !tight || lift <= 0 ? 1 : done ? -1 : 1;
    return { dir, take: tight && lift <= 0, clear };
  }
  /** Jacks whose wheel has been clear of the ground (or off, or its nuts out) since they went up. */
  private readonly jackClear = new Set<string>();

  /** Where the jack in your hand would stand this frame (the pale jack), or null. */
  private jackGhost: { pos: THREE.Vector3; yaw: number } | null = null;
  /** VR: a jack's handle gripped by each hand: the hand's height last frame, and where the grip began (pulled out that far sideways, the jack comes away). */
  private jackGrip: Partial<Record<Handedness, { id: string; lastY: number; from: THREE.Vector3; stroke: number }>> = {};

  /** Desktop: the click that went down on a jack (how long held, which way it works it). VR: the way each hand's trigger is working one. */
  private jackPress: { held: number; dir: number; id: string } | null = null; // (`held`: seconds held since the click)
  private jackHand: Partial<Record<Handedness, { dir: number; id: string }>> = {};

  /**
   * VR (docs/JACK_PLAN.md; owner: "pump it like a real one"): a jack under a truck is worked by its
   * handle. GRIPPED, each downward stroke of the hand pumps her up by its length (`jack.perMetre`
   * seconds of work a metre of stroke), the up strokes nothing; the handle drawn pulled out sideways
   * more than `pullOut` m takes the jack away, once she is down with her wheel tight. The TRIGGER
   * held at its handle is the release valve: it lets her down.
   */
  private vrJacks(f: ToolFrame): void {
    const J = CONFIG.truck.running.jack;
    for (const h of HANDS) {
      const hand = f.hands[h];
      const grip = this.jackGrip[h];
      if (!hand.tracked || !hand.gripDown) {
        delete this.jackGrip[h];
      } else {
        if (!grip && hand.gripPressed) {
          let best: ItemState | null = null;
          let bestD = 0.3;
          for (const it of Object.values(f.state.items)) {
            if (it.kind !== 'jack' || it.place !== 'fitted') continue;
            const at = this.takeable(f, it);
            if (at && at.distanceTo(hand.pos) < bestD) [best, bestD] = [it, at.distanceTo(hand.pos)];
          }
          if (best) {
            this.jackGrip[h] = { id: best.id, lastY: hand.pos.y, from: hand.pos.clone(), stroke: 0 };
            this.pulse(h, 0.4, 30);
          }
        }
        const g = this.jackGrip[h];
        const it = g ? f.state.items[g.id] : undefined;
        if (g && it?.place === 'fitted') {
          const work = this.jackWork(f.state, it);
          const down = g.lastY - hand.pos.y;
          g.lastY = hand.pos.y;
          // Pulled out sideways (and not pumped): the jack comes away, once it may.
          const sideways = len2(hand.pos.x - g.from.x, hand.pos.z - g.from.z);
          if (work?.take && sideways > J.pullOut && Math.abs(hand.pos.y - g.from.y) < 0.2) {
            this.send('itemTake', h === 'left' ? 0 : 1, { ref: it.id });
            delete this.jackGrip[h];
            this.pulse(h, 0.6, 50);
            continue;
          }
          // A downward stroke pumps her up (a real jack's handle lifts the ram on its down stroke).
          if (down > 0 && work && (work.dir > 0 || work.take)) {
            this.send('jack', down * J.perMetre, { targetId: it.on ?? undefined, args: [it.wheel ?? 0] });
            g.stroke += down;
            if (g.stroke > 0.08) {
              g.stroke = 0;
              this.pulse(h, 0.3, 25);
              this.sound(it.on ?? '', { seq: 0, kind: 'ratchet', mag: 0.35 });
            }
          }
          continue;
        }
      }
    }
    // The trigger at the handle: its release valve, letting her down.
    for (const h of HANDS) {
      const hand = f.hands[h];
      const holding = Object.values(f.state.items).some((i) => i.place === 'held' && i.holder === f.playerId && i.hand === (h === 'left' ? 0 : 1));
      if (!hand.tracked || holding || !hand.triggerDown) {
        delete this.jackHand[h];
        continue;
      }
      let latch = this.jackHand[h];
      if (!latch) {
        let best: ItemState | null = null;
        let bestD = 0.3;
        for (const it of Object.values(f.state.items)) {
          if (it.kind !== 'jack' || it.place !== 'fitted') continue;
          const at = this.takeable(f, it);
          if (at && at.distanceTo(hand.pos) < bestD) [best, bestD] = [it, at.distanceTo(hand.pos)];
        }
        const work = best ? this.jackWork(f.state, best) : null;
        // (Only down: up is pumped by the handle, gripped.)
        if (!best || !work || work.dir >= 0) continue;
        latch = this.jackHand[h] = { dir: work.dir, id: best.id };
      }
      const it = f.state.items[latch.id];
      if (!it || it.place !== 'fitted') continue;
      this.send('jack', latch.dir * f.dt, { targetId: it.on ?? undefined, args: [it.wheel ?? 0] });
      if (Math.random() < f.dt * 4) this.pulse(h, 0.25, 20);
    }
  }

  /** Where a loose part lies (world, its grip): on the ground, or on a truck's load floor. */
  private loosePartAt(f: ToolFrame, o: LoosePart): THREE.Vector3 | null {
    if (o.where === 'lying') return new THREE.Vector3(o.at[0], groundHeight(o.at[0], o.at[1]) + 0.2, o.at[1]);
    // (On a work stand: its clamp.)
    const st = o.where === 'stand' ? standOf(o.on) : undefined;
    if (st) return new THREE.Vector3(st.x, st.y, st.z);
    const t = o.on ? f.state.trucks[o.on] : null;
    const F = t ? specOf(t).loadFloor : null;
    if (!t || !F) return null;
    return new THREE.Vector3(...designToWorld(t, [o.at[0], F.y + 0.2, o.at[1]]));
  }

  /** The tyre gauge's last reading (share of road pressure), for its needle. */
  private tyreRead = 0;

  /** Each frame on foot. Returns whether the desktop's click was used up by a tool. */
  update(f: ToolFrame): boolean {
    const t = f.truck;
    const leads: Lead[] = [];
    const heldAt = new Map<string, THREE.Vector3>();
    this.jackGhost = null;
    const say = (kind: WorldEvent['kind'], mag = 1): void => this.sound(t.id, { seq: 0, kind, mag });
    let pumpGauge = 0;
    let stroked = false;
    let stream: { from: THREE.Vector3; to: THREE.Vector3; kind: ItemKind } | null = null;
    let volts: number | null = null;
    let used = false;
    this.hint = null;
    // (The hammer in either hand: the dots where she is still pressed in. Change set 295.)
    this.showDents(f, Object.values(f.state.items).some((it) => it.kind === 'hammer' && it.place === 'held' && it.holder === f.playerId));
    // The restoration tools at work, drawn from what they did last frame (change set 271): the
    // grinder's disc running up and coasting down, the hammer swung back between blows and down
    // onto the panel, the brush pushed back and forth; the paint can its colour.
    {
      const w = this.working;
      const R = CONFIG.restore;
      const grinding = w?.kind === 'grinder';
      this.disc += ((grinding ? 1 : 0) - this.disc) * Math.min(1, f.dt * (grinding ? 5 : 0.7));
      // (Drawn turning at a speed the eye can follow, not its real 180 turns a second, which would strobe.)
      this.discTurn = (this.discTurn + this.disc * f.dt * 47) % (Math.PI * 2);
      this.view.setWork('grinder', this.discTurn);
      const k = this.strikeT / R.hammer.strike;
      const swing = w?.kind === 'hammer' ? (k < 0.75 ? 0.8 * Math.sin((k / 0.75) * Math.PI * 0.5) : 0.8 * (1 - (k - 0.75) / 0.25)) : 0;
      this.swing += (swing - this.swing) * Math.min(1, f.dt * 30);
      this.view.setWork('hammer', this.swing);
      if (w?.kind === 'brush') this.strokeT += f.dt;
      this.view.setWork('brush', w?.kind === 'brush' ? 0.025 * Math.sin(this.strokeT * 2.9 * Math.PI * 2) : 0);
      if (w?.kind !== 'hammer') this.strikeT = 0;
      const can = Object.values(f.state.items).find((it) => it.kind === 'paint' && it.place === 'held' && it.holder === f.playerId);
      const hex = can ? R.colours[can.colour ?? 0]?.colour : undefined;
      if (hex !== this.canHex) this.view.setCanColour(hex === undefined ? null : new THREE.Color(hex));
      this.canHex = hex;
    }
    this.working = null;
    this.droneFree = !!f.drone?.free;
    if (!this.droneFree || !f.inXR) this.droneHand = null;
    // (Where the tools are used on THIS kind of vehicle; and whether her engine is a petrol one.)
    const WORK = workOf(t.spec);
    const petrol = isPetrol(specOf(t));
    // (Her sump plug and oil filter: the oil change, change set 233.)
    const OIL = oilPlaces(t.spec);
    const batteriesAt = this.place(f.design, WORK.batteries);
    const terminals = WORK.terminals.map((p) => this.place(f.design, p));

    /** What a held thing does where it is. `use`: the trigger (VR) or a click (desktop) this frame; `aimed`: desktop, the part looked at counts as reached. */
    const work = (it: ItemState, m: THREE.Object3D, hand: Handedness | null, use: boolean, pouring: boolean, aim: ((p: THREE.Vector3, reach: number, small?: boolean) => boolean) | null): void => {
      const tip = m.localToWorld(new THREE.Vector3(...POINTS[it.kind]));
      // (GE2: where a power tool in hand is drawn, for its lead.)
      heldAt.set(it.id, m.getWorldPosition(new THREE.Vector3()));
      const reaches = (p: THREE.Vector3, vr: number, desk: number, small = false) => (aim ? aim(p, desk, small) : tip.distanceTo(p) < vr);
      // (Desktop: the oil change's places are under her, reached by feel round her wings and wheels: looked at
      // squarely within reach, through her bodywork; they are ringed, so you see where. Change set 233.)
      const byFeel = (p: THREE.Vector3): boolean => {
        const eye = f.camera.getWorldPosition(new THREE.Vector3());
        const d = p.clone().sub(eye);
        return d.length() < CONFIG.oilChange.reach && (f.camera.getWorldDirection(new THREE.Vector3()).angleTo(d) * 180) / Math.PI < CONFIG.tools.spots.aimDeg;
      };
      switch (it.kind) {
        case 'multimeter':
          // The probes out on their leads, their points on the two terminals; the needle swings to the reading.
          if (t.parts.locker && reaches(batteriesAt, 0.45, 1.8)) {
            volts = t.systems.volts;
            const roots = LEAD_ROOTS.multimeter!.map((r) => m.localToWorld(new THREE.Vector3(...r)));
            leads.push({ from: roots[0], to: terminals[0], color: 0xc8301f, end: 'probe' }, { from: roots[1], to: terminals[1], color: 0x18191a, end: 'probe' });
            if (!this.probesOn) {
              say('probe');
              if (hand) this.pulse(hand, 0.35, 20);
            }
          }
          break;
        case 'pump': {
          // The foot pump: its hose to the nearest wheel that is down. Desktop: held on the wheel, it pumps; VR: each pull of the trigger is a stroke.
          const mounts = wheelMountsDesign(specOf(t));
          let wheel = -1;
          let best = Infinity;
          t.wheels.forEach((w, i) => {
            if (w.pressure >= 1) return;
            const hub = this.place(f.design, [mounts[i][0], mounts[i][1] - w.length, mounts[i][2]]);
            const d = tip.distanceTo(hub);
            if ((aim ? aim(hub, 2.6) : d < TL.pump.reach) && d < best) [wheel, best] = [i, d];
          });
          if (wheel < 0) break;
          if (aim) this.hint = 'Hold left click: pump the tyre up';
          const gain = aim ? (pouring ? TL.pump.perSecond * f.dt : 0) : use ? TL.pump.perStroke : 0;
          if (gain > 0) {
            this.send('inflate', gain, { args: [wheel] });
            if (hand) this.pulse(hand, 0.5, 50);
            used = true;
          }
          // The hose to the tyre's valve (on the wheel's outer face), its chuck snapped on; the gauge reads her pressure.
          const mt = mounts[wheel];
          const w = t.wheels[wheel];
          const valve = this.place(f.design, [mt[0] + Math.sign(mt[0] || 1) * 0.16, mt[1] - w.length + 0.06, mt[2]]);
          if (aim && pouring) this.pumpedAt = f.now;
          if (aim && f.now - this.pumpedAt < 0.8) {
            // Desktop, pumping: the pump set down on the ground beside the wheel, facing it, and trodden at a steady beat.
            const out = valve.clone().sub(this.place(f.design, [0, mt[1] - w.length + 0.06, mt[2]])).setY(0).normalize();
            const at = valve.clone().addScaledVector(out, MO.pump.ground);
            if (m.parent !== this.view.group) this.view.group.add(m);
            m.position.set(at.x, groundHeight(at.x, at.z) + 0.065, at.z);
            m.rotation.set(0, Math.atan2(out.x, out.z), 0);
            m.updateWorldMatrix(true, false);
            if (pouring) {
              this.beat += f.dt / MO.pump.beat;
              if (this.beat >= 1 || this.stroke > MO.pump.beat * 1.5) {
                this.beat %= 1;
                stroked = true;
              }
            }
          } else if (use && gain > 0) stroked = true;
          if (aim && f.now - this.pumpedAt >= 0.8) break; // (desktop: the hose goes on only while the pump is set down)
          const from = m.localToWorld(new THREE.Vector3(...POINTS.pump));
          leads.push({ from, to: valve, color: 0x1c1e20, end: 'chuck' });
          if (this.chuckOn !== wheel) say('probe', 0.8);
          this.chuckOn = wheel;
          pumpGauge = w.pressure;
          break;
        }
        case 'screwdriver':
        case 'spanner': {
          // A tracked vehicle's TRACK TENSIONERS (run 4, H2): the big nut by each idler. A click (VR: the trigger, the jaws on it) backs it off or does it up.
          const TRK = specOf(t).track;
          if (TRK && it.kind === 'spanner') {
            let done = false;
            for (const side of [0, 1]) {
              const nut = this.place(f.design, [(side ? 1 : -1) * (TRK.halfTrack + TRK.width / 2 + 0.03), 0.72, TRK.stations[0] - 0.62]);
              if (!reaches(nut, 0.22, 2.4, true)) continue;
              const slack = !!t.slack?.on[side];
              if (aim) this.hint = slack ? 'Left click: do the track tensioner up' : 'Left click: back the track tensioner off (the track goes slack)';
              if (use) {
                this.send('trackSlack', slack ? 0 : 1, { args: [side] });
                say('clink', 0.8);
                if (hand) this.pulse(hand, 0.8, 60);
                used = true;
              }
              done = true;
              break;
            }
            if (done) break;
          }
          // The HANDBRAKE'S ADJUSTER (change set 229): the square on the drum behind her transfer
          // box, under her (crouch by her side, or stand under her on the drive-up ramps). A click
          // (VR: the trigger, the jaws on it) is a turn: it takes up the slack in a handbrake that
          // does not hold (`handbrakeAdjust`), and does nothing to one that does.
          if (it.kind === 'spanner' && WORK.handbrake && slotOf(t, 'axleRear')) {
            const adj = this.place(f.design, WORK.handbrake);
            if (reaches(adj, 0.2, 2.4, true)) {
              if (aim) this.hint = "Left click: turn the handbrake's adjuster with the spanner";
              if (use) {
                this.send('handbrakeAdjust', 1);
                say('clink', 0.8);
                if (hand) this.pulse(hand, 0.8, 60);
                used = true;
              }
              break;
            }
          }
          // A diesel's INJECTORS (W2): each pipe nut is undone and done up with the spanner as a
          // bolt is (owner, 21 Nov 2026: "I don't see the nuts ... to undo for the injectors"),
          // shown and ringed with her engine open: cracked, the water blows out as she turns over.
          const nuts =
            it.kind === 'spanner' && !petrol && (t.bonnet[0] || t.bonnet[1]) && !t.gone?.includes('engine')
              ? WORK.injectors.map((p, k) => {
                  const mask = t.systems.crackedNuts ?? (t.systems.cracked ? (1 << WORK.injectors.length) - 1 : 0);
                  return {
                    at: this.place(f.design, p),
                    out: !!(mask & (1 << k)),
                    label: `injector ${k + 1}`,
                    turn: (undo: boolean) => {
                      this.send('crack', undo ? 1 : 0, { args: [k] });
                      say('clink', 0.8);
                    },
                  };
                })
              : undefined;
          // On a bolt (or a screw) of a part that comes off: turning it is all the tool does.
          if (this.bolting) {
            const on = this.bolting.work({
              state: f.state,
              playerId: f.playerId,
              tool: it.kind,
              designOf: (id) => f.designOf(id),
              tip: aim ? null : tip,
              eye: f.camera.getWorldPosition(new THREE.Vector3()),
              look: f.camera.getWorldDirection(new THREE.Vector3()),
              holding: aim ? pouring : !!(hand && f.hands[hand].triggerDown),
              hand,
              dt: f.dt,
              other: it.kind === 'spanner' && t.bonnet[0] && !petrol ? this.place(f.design, WORK.bleedScrew) : null,
              nuts,
            });
            if (on) {
              if (aim) this.hint = this.bolting.hint;
              if (use || pouring) used = true;
              if (this.bolting.turning) {
                const b = this.bolting;
                if (it.kind === 'screwdriver') {
                  // A twist of the wrist, then a re-grip: about its own shank, pressed in a little as it turns.
                  m.rotateZ(-b.swing * b.arc);
                  m.translateZ(-0.006 * b.swing);
                } else if (aim) {
                  // Desktop: the handle pulled through its arc about the jaws, which stay on the bolt.
                  const jaw = new THREE.Vector3(...POINTS.spanner);
                  m.position.add(jaw.clone().applyQuaternion(m.quaternion));
                  m.rotateY((b.swing - 0.5) * b.arc);
                  m.position.sub(jaw.applyQuaternion(m.quaternion));
                } else m.rotateY((b.swing - 0.5) * ((MO.spanner.vrArcDeg * Math.PI) / 180)); // VR: your hand does the pulling
              }
              this.spannerOn = null;
              break;
            }
          }
          // (Not on a bolt: what the guide says of the part pointed at, unless the spanner's own job says more below.)
          if (aim && this.bolting?.hint) this.hint = this.bolting.hint;
          // HER SUMP PLUG (the oil change, change set 233): the spanner on it, a click (VR: the trigger) takes it out or puts it back.
          if (it.kind === 'spanner' && OIL && !t.gone?.includes('engine')) {
            const plug = this.place(f.design, OIL.plug);
            if (aim ? byFeel(plug) : tip.distanceTo(plug) < 0.12) {
              if (aim) this.hint = t.systems.sumpOpen ? 'Left click: the sump plug back in' : `Left click: the sump plug out (her oil runs out${panUnder(f.state, t) ? ' into the pan' : ': put a drain pan under her first'})`;
              if (use) {
                this.send('sumpPlug', t.systems.sumpOpen ? 0 : 1);
                if (hand) this.pulse(hand, 0.8, 60);
                used = true;
              }
              this.spannerOn = null;
              break;
            }
          }
          if (it.kind === 'screwdriver') {
            // A petrol engine's distributor: the screwdriver to its points (the cap off) cleans them while it is held there.
            if (!petrol || !WORK.distributor || !(t.bonnet[0] || t.bonnet[1])) break;
            const dist = this.place(f.design, WORK.distributor);
            if (!reaches(dist, 0.15, 2.2, true)) break;
            if (aim && !this.bolting?.hint) this.hint = 'Hold left click: clean the distributor\'s points with the screwdriver';
            const working = aim ? pouring : !!(hand && f.hands[hand].triggerDown);
            if (working) {
              this.send('cleanPoints', f.dt);
              if (Math.random() < f.dt * 4) say('tink', 0.4);
              if (hand && Math.random() < 0.2) this.pulse(hand, 0.2, 15);
              used = true;
            }
            break;
          }
          if (petrol) break;
          const screw = this.place(f.design, WORK.bleedScrew);
          const on = t.bonnet[0] && reaches(screw, TL.spanner.reach, 2.2, true);
          if (aim) {
            if (on) this.hint = `Left click: turn the bleed screw with the spanner`;
            if (on && use) {
              this.send('bleed', t.systems.bleedOpen ? 0 : 1);
              used = true;
            }
          } else if (on && hand) {
            const q = m.getWorldQuaternion(new THREE.Quaternion());
            if (!this.spannerOn) {
              this.spannerOn = q;
              this.pulse(hand, 0.3, 20); // the jaws are on
            } else if ((this.spannerOn.angleTo(q) * 180) / Math.PI > TL.spanner.turnDeg) {
              this.send('bleed', t.systems.bleedOpen ? 0 : 1);
              this.spannerOn = q;
              this.pulse(hand, 0.8, 60);
            }
          } else this.spannerOn = null;
          break;
        }
        case 'oilcan': {
          // Where the oil can goes: the pump's stop lever (bonnet open), and every hinge of hers
          // (sim/hinges.ts): her doors', her bonnet's, and her steering's kingpins at the front wheels.
          const spots: { at: THREE.Vector3; hinge: string | null; name: string }[] = [];
          if (t.bonnet[0] && !petrol) spots.push({ at: this.place(f.design, WORK.stopLever), hinge: null, name: 'the stop lever' });
          // (The gear selector on the gearbox's top, under her: reached crouching by her side.)
          spots.push({ at: this.place(f.design, WORK.selector), hinge: 'selector', name: 'the gear selector' });
          // (A tracked vehicle's road wheels: the middle one each side is the one that seizes. Run 4, H2.)
          const TRO = specOf(t).track;
          if (TRO) {
            const k = Math.floor(TRO.stations.length / 2) - 1;
            for (const side of [0, 1]) spots.push({ at: this.place(f.design, [(side ? 1 : -1) * (TRO.halfTrack + 0.2), specOf(t).wheel.radius, TRO.stations[k]]), hinge: `roadWheel${side}`, name: 'the road wheel\'s hub' });
          }
          for (const h of f.hinges ?? []) if (h.shown) spots.push({ at: h.at, hinge: h.id, name: HINGE_NAMES[h.id] ?? 'the hinge' });
          const mounts = wheelMountsDesign(specOf(t));
          for (const i of [0, 1]) {
            const m0 = mounts[i];
            if (!m0 || !t.wheels[i]) continue;
            // (The kingpin: just inboard of the wheel, up at the top of its hub.)
            spots.push({ at: this.place(f.design, [m0[0] - Math.sign(m0[0] || 1) * 0.18, m0[1] - t.wheels[i].length + 0.14, m0[2]]), hinge: 'steering', name: 'the steering\'s kingpin' });
          }
          let spot: (typeof spots)[number] | null = null;
          let bestD = Infinity;
          const eye = f.camera.getWorldPosition(new THREE.Vector3());
          const look = f.camera.getWorldDirection(new THREE.Vector3());
          const off = (p: THREE.Vector3): number => look.angleTo(p.clone().sub(eye));
          for (const sp of spots) {
            if (!reaches(sp.at, TL.sprayReach, 2.2, true)) continue;
            const d = aim ? off(sp.at) : tip.distanceTo(sp.at);
            if (d < bestD) [spot, bestD] = [sp, d];
          }
          if (aim && spot) this.hint = `Left click: a squirt of penetrating oil (${spot.name})`;
          if (spot && use) {
            if (spot.hinge === 'selector') this.send('selectorOil', 1);
            else if (spot.hinge?.startsWith('roadWheel')) this.send('wheelOil', 1, { args: [Number(spot.hinge.slice(9))] });
            else if (spot.hinge) this.send('oilHinge', 1, { ref: spot.hinge });
            else this.send('stopOil', 1);
            if (hand) this.pulse(hand, 0.4, 80);
            used = true;
          }
          // The thumb lever pressed: a squirt of drops from the spout, to the part if it is there, else out ahead (VR only: on desktop a click elsewhere is not the oil can's).
          if (use && (spot || !aim)) {
            this.thumb = 0;
            const nozzle = m.localToWorld(new THREE.Vector3(...POINTS.oilcan));
            const ahead = nozzle.clone().sub(m.localToWorld(new THREE.Vector3(0, 0.055, 0))).normalize();
            this.view.squirt(nozzle, spot ? spot.at : nozzle.clone().addScaledVector(ahead, 0.35), MO.oil.drops, MO.oil.flight);
            say('squirt');
          }
          break;
        }
        case 'jerry':
        case 'water':
        case 'engineOil': {
          const [at, open] = it.kind === 'jerry' ? [WORK.fuelFiller, t.parts.fuelCap] : it.kind === 'water' ? [WORK.radiator, t.parts.radCap] : [WORK.oilFiller, t.parts.oilCap];
          const filler = this.place(f.design, at);
          let over: boolean;
          if (aim) {
            over = aim(filler, 1.6);
            if (over && open && it.amount > 0) this.hint = 'Hold left click: pour';
          } else {
            const tilt = (new THREE.Vector3(0, 1, 0).applyQuaternion(m.getWorldQuaternion(new THREE.Quaternion())).angleTo(new THREE.Vector3(0, 1, 0)) * 180) / Math.PI;
            pouring = tilt > TL.pourTilt;
            over = len2(tip.x - filler.x, tip.z - filler.z) < TL.pourReach && tip.y > filler.y - 0.05 && tip.y < filler.y + 0.6;
          }
          if (over && open && pouring && it.amount > 0) {
            this.send('pour', TL.cans.pour[it.kind] * f.dt, { ref: it.id });
            // (Desktop: the stream shows once the can is tipped most of the way.)
            if (!aim || this.tilt > 0.6) stream = { from: aim ? filler.clone().add(new THREE.Vector3(0, 0.22, 0)) : tip, to: filler, kind: it.kind };
            if (aim) this.tilting = true;
            if (hand && Math.random() < 0.2) this.pulse(hand, 0.15, 20);
            used = true;
          }
          break;
        }
        case 'jack': {
          // The jack, carried: set it under her at the jacking point beside the wheel you look at
          // (desktop: any part of its tyre; VR: brought near the tyre), none there already. The
          // pale jack shows where it will stand first (docs/JACK_PLAN.md J2). The tyre's outer face
          // is what is aimed at, not the hidden middle of the wheel: the tyre itself is in sight.
          const sp = specOf(t);
          const mounts = wheelMountsDesign(sp);
          let wheel = -1;
          let bestD = Infinity;
          let taken = false;
          const eye = f.camera.getWorldPosition(new THREE.Vector3());
          const look = f.camera.getWorldDirection(new THREE.Vector3());
          t.wheels.forEach((w, i) => {
            const face = this.place(f.design, [mounts[i][0] + Math.sign(mounts[i][0] || 1) * (sp.wheel.width / 2 + 0.02), mounts[i][1] - w.length, mounts[i][2]]);
            const dist = face.distanceTo(eye);
            let d: number;
            if (aim) {
              if (dist > 3.2 || !sight.near(face, 0.6)) return;
              // (Anywhere on the tyre: within its radius of its middle, as seen from here.)
              const deg = (look.angleTo(face.clone().sub(eye)) * 180) / Math.PI;
              if (deg > Math.max(14, (Math.atan2(sp.wheel.radius, dist) * 180) / Math.PI + 2)) return;
              d = deg;
            } else {
              d = tip.distanceTo(face);
              if (d > 0.7) return;
            }
            if (d >= bestD) return;
            if (t.jacks?.[i] != null) {
              taken = true;
              return;
            }
            [wheel, bestD] = [i, d];
          });
          if (wheel < 0) {
            if (aim && taken) this.hint = 'There is a jack under this wheel already';
            break;
          }
          const ghost = this.jackPose(f.design, t, wheel);
          if (ghost) this.jackGhost = { pos: ghost.pos, yaw: ghost.yaw };
          if (aim) this.hint = 'Left click: set the jack under her here, beside this wheel';
          if (use) {
            this.send('jackOn', wheel, { ref: it.id });
            if (hand) this.pulse(hand, 0.4, 40);
            used = true;
          }
          break;
        }
        case 'tyreGauge': {
          // The tyre gauge: its chuck on a wheel's valve, its needle reads the tyre's pressure.
          const mounts = wheelMountsDesign(specOf(t));
          let wheel = -1;
          let bestD = Infinity;
          t.wheels.forEach((w, i) => {
            if (t.gone?.includes(`wheel${i}`)) return;
            const mt = mounts[i];
            const valve = this.place(f.design, [mt[0] + Math.sign(mt[0] || 1) * 0.16, mt[1] - w.length + 0.06, mt[2]]);
            const d = tip.distanceTo(valve);
            if ((aim ? aim(valve, 2.6) : d < 0.12) && d < bestD) [wheel, bestD] = [i, d];
          });
          if (wheel < 0) break;
          const bar = t.wheels[wheel].pressure * specOf(t).dash.tyreBar;
          this.tyreRead = t.wheels[wheel].pressure;
          if (aim) this.hint = `The tyre gauge on the valve reads ${bar.toFixed(1)} bar`;
          break;
        }
        case 'tester':
        case 'gauge': {
          // The compression gauge: screwed in at an injector of hers (her bonnet up), it stays,
          // and its needle holds the highest the cylinder squeezes to while she is cranked. The
          // spark tester (a petrol engine's): clipped between a plug and its lead, it stays, and
          // its bulb lights with each spark that reaches it.
          if (!(t.bonnet[0] || t.bonnet[1]) || (it.kind === 'tester' && !petrol)) break;
          let cyl = -1;
          let bestD = Infinity;
          const eye = f.camera.getWorldPosition(new THREE.Vector3());
          const look = f.camera.getWorldDirection(new THREE.Vector3());
          WORK.injectors.forEach((p, i) => {
            const at = this.place(f.design, p);
            if (!reaches(at, 0.12, 2.2, true)) return;
            const d = aim ? look.angleTo(at.clone().sub(eye)) : tip.distanceTo(at);
            if (d < bestD) [cyl, bestD] = [i, d];
          });
          if (cyl < 0) break;
          if (aim) this.hint = it.kind === 'tester' ? `Left click: clip the spark tester on this plug's lead (plug ${cyl + 1} of ${WORK.injectors.length})` : `Left click: screw the gauge in at this ${petrol ? 'plug hole' : 'injector'} (cylinder ${cyl + 1} of ${WORK.injectors.length})`;
          if (use) {
            this.send('gaugeOn', cyl, { ref: it.id });
            say('tink', 0.7);
            if (hand) this.pulse(hand, 0.5, 40);
            used = true;
          }
          break;
        }
        case 'link': {
          // SPARE TRACK LINKS (run 4, H2): held at a parted track (by its idler, where it lies off her), a click joins it.
          const TRL = specOf(t).track;
          if (!TRL) break;
          for (const side of [0, 1]) {
            const at = this.place(f.design, [(side ? 1 : -1) * (TRL.halfTrack + TRL.width / 2), 0.5, TRL.stations[0] - 0.4]);
            if (!reaches(at, 0.35, 2.6, true)) continue;
            const parted = (t.fit?.[side ? 'trackR' : 'trackL']?.faults.broken ?? 0) > 0;
            if (aim) this.hint = !parted ? 'This track is whole' : it.amount > 0 ? 'Left click: join the track with a spare link and its pin' : 'No links left';
            if (use && parted && it.amount > 0) {
              this.send('trackLink', 1, { ref: it.id, args: [side] });
              say('clink', 0.9);
              if (hand) this.pulse(hand, 0.9, 80);
              used = true;
            }
            break;
          }
          break;
        }
        case 'spray': {
          // Starting spray: held at her air intake (under the bonnet; the Drover's stands behind
          // her cab), the trigger or the click held squirts it in.
          if (!WORK.intakeOutside && !(t.bonnet[0] || t.bonnet[1])) break;
          const intake = this.place(f.design, WORK.intake);
          if (!reaches(intake, 0.2, 2.2, true)) break;
          const squirting = aim ? pouring : !!(hand && f.hands[hand].triggerDown);
          if (aim) this.hint = it.amount > 0 ? 'Hold left click: starting spray into the air intake (a second or two)' : 'The can is empty';
          if (squirting && it.amount > 0) {
            this.send('ether', f.dt, { ref: it.id });
            // (A steady aerosol hiss: one of the spray's breaths every `sprayGap` s, overlapping.)
            this.sprayFor -= f.dt;
            if (this.sprayFor <= 0) {
              say('spray', 1.3);
              this.sprayFor = 0.15;
            }
            if (hand && Math.random() < 0.3) this.pulse(hand, 0.2, 20);
            used = true;
          }
          break;
        }
        case 'lance': {
          // THE PRESSURE WASHER (effects FX1; CONFIG.wash): its hose runs from the machine under the
          // bench to the lance; held, the trigger or the click held, it sprays water along the lance
          // (desktop: where you look), washing the mud off what it meets within `reach` m. The hose is
          // `hose` m long: beyond that the lance will not go (it is left where it stopped).
          const W = CONFIG.wash;
          const machine = this.view.homes.lance.clone().add(new THREE.Vector3(0, -0.6, 0));
          leads.push({ from: machine, to: m.localToWorld(new THREE.Vector3(0, -0.1, 0.03)), color: 0x1c1e20, end: 'hose' });
          const far = machine.distanceTo(tip) > W.hose;
          let from: THREE.Vector3;
          let dir: THREE.Vector3;
          if (aim) {
            // (Desktop: from the nozzle, toward the point you look at.)
            from = tip.clone();
            const eye = f.camera.getWorldPosition(new THREE.Vector3());
            const look = f.camera.getWorldDirection(new THREE.Vector3());
            dir = eye.addScaledVector(look, W.reach).sub(from).normalize();
          } else {
            from = tip.clone();
            dir = new THREE.Vector3(0, 0, -1).transformDirection(m.matrixWorld);
          }
          const onTruck = f.truckAt ? f.truckAt(aim ? f.camera.getWorldPosition(new THREE.Vector3()) : from, aim ? f.camera.getWorldDirection(new THREE.Vector3()) : dir, aim ? W.reach + 1.5 : W.reach) : null;
          if (aim) this.hint = far ? `The hose won't reach so far: ${W.hose} m from the washer under the bench` : onTruck ? `Hold left click: wash the mud off the ${onTruck.label}` : 'Hold left click: spray water (point it at a muddy truck)';
          const spraying = aim ? pouring : !!(hand && f.hands[hand].triggerDown);
          if (spraying && !far) {
            f.hose?.(from, dir, onTruck, f.dt);
            if (Math.random() < f.dt * 8) say('spray', 0.9);
            if (hand && Math.random() < 0.5) this.pulse(hand, 0.15, 16);
            used = true;
          }
          break;
        }
        case 'brush':
        case 'primer':
        case 'paint':
        case 'grinder':
        case 'welder':
        case 'hammer':
        case 'patchKit': {
          // RESTORATION (run 3; sim/restore.ts): the brush's bristles, the grinder's disc, the
          // torch's nozzle, the hammer's face, a can's spray or the filler's spreader on a part:
          // held there, the trigger or the click held, it works the part's surface under it.
          if (!f.surfaceAt) break;
          const R = CONFIG.restore;
          const down = it.kind === 'brush' || it.kind === 'grinder';
          // The paint can's colour changed anywhere (change set 271; owner: "choose a colour when I'm out in the field"):
          // desktop, its key; VR, the other hand's trigger with that hand on the can (turning its tint ring).
          if (it.kind === 'paint') {
            const other = hand === 'left' ? 'right' : hand === 'right' ? 'left' : null;
            const oh = other ? f.hands[other] : null;
            const step = aim ? (f.paintStep ?? 0) : oh?.tracked && oh.triggerPressed && oh.pos.distanceTo(m.getWorldPosition(new THREE.Vector3())) < CONFIG.restore.card.ring ? 1 : 0;
            if (step) {
              const n = R.colours.length;
              const next = ((((it.colour ?? 0) + step) % n) + n) % n;
              this.send('paintColour', next, { ref: it.id });
              if (hand) this.pulse(hand, 0.3, 25);
              this.tinted = { name: R.colours[next].name, until: f.now + 2.5 };
            }
          }
          // The paint can tinted at the colour card in the barn (change set 271): the swatch looked at (or touched with the can), the click or trigger.
          if (it.kind === 'paint' && f.cardAt) {
            const pick = aim ? f.cardAt(f.camera.getWorldPosition(new THREE.Vector3()), f.camera.getWorldDirection(new THREE.Vector3()), R.card.reach) : f.cardAt(tip, null, R.card.touch);
            if (pick) {
              const is = (R.colours[it.colour ?? 0]?.name ?? '').toLowerCase();
              if (aim) this.hint = pick.index === (it.colour ?? 0) ? `The can is ${is}` : `Left click: tint the can ${pick.name.toLowerCase()} (it is ${is})`;
              if (use && pick.index !== (it.colour ?? 0)) {
                this.send('paintColour', pick.index, { ref: it.id });
                if (hand) this.pulse(hand, 0.4, 30);
              }
              used = true;
              break;
            }
          }
          const sprays = it.kind === 'primer' || it.kind === 'paint';
          let from: THREE.Vector3;
          let dir: THREE.Vector3;
          let reach: number;
          if (aim) {
            from = f.camera.getWorldPosition(new THREE.Vector3());
            dir = f.camera.getWorldDirection(new THREE.Vector3());
            reach = R.reach;
          } else {
            // (VR: from just behind the working end, down through the bristles or the disc; a can's spray, a torch, a hammer, forward.)
            dir = new THREE.Vector3(0, down ? -1 : 0, down ? 0 : -1).transformDirection(m.matrixWorld);
            from = tip.clone().addScaledVector(dir, -0.04);
            reach = sprays ? 0.45 : 0.1;
          }
          const hit = f.surfaceAt(from, dir, reach);
          if (!hit) {
            if (aim && it.kind === 'paint') this.hint = `The can is ${(R.colours[it.colour ?? 0]?.name ?? '').toLowerCase()}   ${keyName('paintColour')}: another colour`;
            break;
          }
          const o = hit.ref ? f.state.parts[hit.ref.slice(5)] : null;
          const tt = f.state.trucks[hit.truck];
          const target = o ? { part: o } : tt ? { truck: tt, place: hit.place } : null;
          if (!target) break;
          const no = refusal(target, it, hit.where, f.state);
          const name = hit.label.toLowerCase();
          // (The hammer: how much is still to come out where it meets her, by the dots: change set 299.)
          const marks = it.kind === 'hammer' ? this.dentSets.get(o ? `part:${o.id}` : hit.truck) : undefined;
          const hammerLeft = marks ? dentLeftNear(marks, hit.design, hit.place) : 0;
          const DO: Record<string, string> = {
            brush: `wire-brush the ${name} back to bare metal`,
            grinder: `grind the ${name} back to bare metal`,
            primer: `prime the bare metal of the ${name}`,
            paint: `paint the primed ${name}`,
            welder: `weld patch panels over the holes in the ${name}`,
            patchKit: `fill the holes in the ${name}`,
            hammer: `beat the dents out of the ${name}`,
          };
          if (aim)
            this.hint =
              no === 'workshop'
                ? `${ITEM_NAMES[it.kind]}: the workshop's job. Bring the ${name} into the barn`
                : no === 'power'
                  ? `The welder wants power out here: plug its lead into a running generator (within ${CONFIG.generator.lead} m)`
                  : no === 'volts'
                    ? "The welder's lead is in, but no power: start the generator, or push its breaker back in"
                : no === 'flat'
                  ? `The grinder's battery is flat: put it back on the bench in the barn, or plug its charger into a running generator (put it down there while it charges)`
                : no === 'charging'
                  ? `The grinder is on the generator's charger (${Math.round(it.amount * 100)}%): click the socket to take it off`
                : no === 'empty'
                  ? 'The can is empty'
                  : no === 'gone'
                    ? `The ${name} is rusted through too far to save (the dark gaps are holes): take it off and fit a new one from the board`
                    : no === 'big'
                      ? `The holes in the ${name} are too big for filler: they want welding, in the barn`
                      : no === 'straight'
                        ? `The ${name} has no dents to beat out`
                      : it.kind === 'hammer'
                        ? hammerLeft > 0.5
                          ? `Hold left click: beat the dent in the ${name} out (deep here)`
                          : hammerLeft > 0
                            ? `Hold left click: beat the dent in the ${name} out (nearly flat here)`
                            : `The ${name} is straight here: hit where the dots are (red is deepest)`
                        : no === 'plastic'
                          ? `The ${name} is black plastic: nothing on it to rust or paint`
                        : `Hold left click and move over it: ${DO[it.kind]}`;
          // How far on she is, and what is in the way (owner, 21 Nov 2026: "I couldn't figure out what these black patches were").
          if (aim && it.kind === 'grinder' && !no) this.hint += `   (battery ${Math.round(it.amount * 100)}%)`;
          if (aim && it.kind === 'paint') this.hint += `   (the can is ${(R.colours[it.colour ?? 0]?.name ?? '').toLowerCase()}; ${keyName('paintColour')}: another colour)`;
          if (aim && no !== 'workshop') {
            const sh = workShares(target);
            // (Each hole counted as one, however ragged: change set 271.)
            const n = sh.groups;
            // (Change set 290, the owner's order: grind the rust off round them, then weld the clean holes.)
            const gaps = sh.open > 0 ? `\n${n === 1 ? 'One hole' : `${n} holes`} rusted through: ${sh.rusty > 0 ? 'grind the rust back to clean metal round them, then weld' : 'ground clean, ready to weld'}; then prime and paint` : '';
            const done = sh.painted > 0 ? `   (${Math.round(sh.painted * 100)}% painted)` : '';
            this.hint += done + gaps;
          }
          // (Thick scale under the brush: say what will take it. Change set 271.)
          if (aim && !no && (it.kind === 'welder' || it.kind === 'patchKit') && rustyHoleAt(target, hit.design)) this.hint = `Rust round this hole in the ${name}: ${it.kind === 'welder' ? 'the weld' : 'filler'} won't take on it. Grind it back to clean metal first`;
          if (aim && !no && it.kind === 'brush' && thickAt(target, hit.design)) this.hint = `The rust on the ${name} is thick scale here: the wire brush only scratches it. Take it off with the grinder, in the barn`;
          const working = aim ? pouring : !!(hand && f.hands[hand].triggerDown);
          if (working && !no) {
            this.send('restore', f.dt, { targetId: hit.truck, ref: hit.ref, args: hit.design });
            // What it meets there, for its sound and what it throws off (change set 271: audio/toolAudio.ts, view/workEffects.ts).
            const spot = workSpot(target, hit.design);
            let strike = 0;
            if (it.kind === 'hammer') {
              this.strikeT += f.dt;
              if (this.strikeT >= R.hammer.strike) {
                this.strikeT = 0;
                strike = 0.7 + 0.3 * Math.random();
              }
            }
            const biting = !(down && spot.surface === 'bare') && !(it.kind === 'primer' && spot.surface === 'rust');
            const where = new THREE.Vector3(...hit.where);
            const toward = where.clone().sub(sprays ? tip : from).normalize();
            this.working = { kind: it.kind, at: where, from: tip.clone(), dir: toward, surface: spot.surface, biting, strike, dent: it.kind === 'hammer' ? hammerLeft : 0, colour: it.kind === 'paint' ? new THREE.Color(R.colours[it.colour ?? 0]?.colour ?? 0x56603d) : undefined };
            // (A blow on a dent thumps the hand hard; on straight metal it only rings: change set 299.)
            if (hand && (strike || (it.kind !== 'hammer' && Math.random() < 0.4))) this.pulse(hand, strike ? (it.kind === 'hammer' && hammerLeft <= 0 ? 0.3 : 0.8) : it.kind === 'grinder' ? 0.5 : down ? 0.35 : 0.12, strike ? 30 : 16);
            used = true;
          }
          break;
        }
        case 'kitStarter':
        case 'kitCarb':
        case 'kitDistributor':
        case 'kitRadiator':
        case 'kitEngine': {
          // A REBUILD KIT (run 3, S3; sim/rebuild.ts): worked on a part of its kind lying in the
          // workshop (clean), the click or the trigger held for its time.
          const kit = CONFIG.restore.kits[it.kind];
          let best: { o: LoosePart; at: THREE.Vector3 } | null = null;
          let bestD = Infinity;
          for (const o of Object.values(f.state.parts)) {
            if (!o.fit || (o.where !== 'lying' && o.where !== 'carried' && o.where !== 'stand')) continue;
            const at = this.loosePartAt(f, o);
            if (!at) continue;
            const ok = aim ? aim(at, 2.6) : tip.distanceTo(at) < 0.5;
            const d = aim ? at.distanceTo(f.camera.getWorldPosition(new THREE.Vector3())) : tip.distanceTo(at);
            if (ok && d < bestD) [best, bestD] = [{ o, at }, d];
          }
          if (!best) {
            if (aim) this.hint = `${ITEM_NAMES[it.kind]}: lay the part it is for down in the workshop, and work it there`;
            break;
          }
          const no = rebuildRefusal(f.state, it, best.o);
          const name = looseLabel(best.o).toLowerCase();
          if (aim)
            this.hint =
              no === 'wrong'
                ? `This kit is not for the ${name}`
                : no === 'workshop'
                  ? `Rebuilding is the workshop's job: bring the ${name} into the barn`
                  : no === 'dirty'
                    ? `The ${name} is too grimy to rebuild: clean it in the parts washer first`
                    : no === 'down'
                      ? `Lay the ${name} down to work on it`
                      : `Hold left click: rebuild the ${name} with ${kit.name} (${Math.min(100, Math.round((it.amount / kit.time) * 100))}%)`;
          const working = aim ? pouring : !!(hand && f.hands[hand].triggerDown);
          if (working && !no) {
            this.send('rebuild', f.dt, { ref: best.o.id });
            if (Math.random() < f.dt * 3) say('clink', 0.4);
            used = true;
          }
          break;
        }
        case 'oilFilter': {
          // THE OIL FILTER (change set 233): at her filter's place, a click (VR: the trigger) unscrews the old one, then screws this one on.
          if (!OIL || t.gone?.includes('engine')) break;
          const at = this.place(f.design, OIL.filter);
          if (aim ? !byFeel(at) : tip.distanceTo(at) >= 0.15) break;
          const off = !!t.systems.filterOff;
          if (aim) this.hint = off ? 'Left click: screw the new oil filter on' : 'Left click: unscrew her old oil filter (it is thrown away)';
          if (use) {
            this.send('oilFilter', off ? 0 : 1, off ? { ref: it.id } : {});
            say('take', 0.8);
            if (hand) this.pulse(hand, 0.6, 50);
            used = true;
          }
          break;
        }
        case 'drainPan': {
          // THE DRAIN PAN (change set 233): at the ground under her sump plug (desktop: looking at the plug or the ground under it), a click sets it down there.
          if (!OIL || panUnder(f.state, t)) break;
          const plug = this.place(f.design, OIL.plug);
          const floor = plug.clone().setY(groundHeight(plug.x, plug.z) + 0.05);
          const near = aim ? byFeel(plug) || byFeel(floor) : tip.distanceTo(floor) < 0.4 || tip.distanceTo(plug) < 0.4;
          if (!near) break;
          if (aim) this.hint = 'Left click: set the drain pan down under her sump plug';
          if (use) {
            this.send('panUnder', 1, { ref: it.id });
            if (hand) this.pulse(hand, 0.4, 40);
            used = true;
          }
          break;
        }
        case 'booster':
        case 'batteries':
        case 'charger':
          if (aim && t.parts.locker && aim(batteriesAt, 2)) {
            this.hint = it.kind === 'booster' ? 'Left click: clamp the leads on the batteries' : it.kind === 'charger' ? `Left click: clamp the charger on her batteries${it.plug ? '' : " (plug its lead into a generator's socket first)"}` : 'Left click: fit the charged batteries';
            if (use) {
              this.send('itemDrop', 1, { ref: it.id });
              used = true;
            }
          }
          break;
      }
    };

    if (f.inXR) {
      this.bar.style.display = 'none';
      this.inventory.close();
      for (const h of HANDS) {
        const hand = f.hands[h];
        const idx = h === 'left' ? 0 : 1;
        if (!hand.gripDown) this.claimed[h] = false;
        if (!hand.tracked) continue;
        if (this.mapHand === h) {
          // The map in this hand: raise it to read; let go and it is back in the backpack.
          if (!hand.gripDown) {
            this.mapHand = null;
            this.pulse(h, 0.2, 20);
          }
          continue;
        }
        if (this.droneHand === h) {
          // The drone in this hand: the trigger throws it up; let go and it is back in the backpack.
          if (!hand.gripDown) {
            this.droneHand = null;
            this.pulse(h, 0.2, 20);
          } else if (hand.triggerPressed) {
            this.droneThrown = h;
            this.droneHand = null;
            this.pulse(h, 0.8, 60);
          }
          continue;
        }
        const it = this.mine(f, idx);
        if (it) {
          const m = this.view.modelOf(it);
          if (hand.grip && m.parent !== hand.grip) hand.grip.add(m);
          m.visible = true;
          m.position.set(0, 0, 0);
          // Held as the hand is turned on the controller (CONFIG.avatar.handTurn): working end along the fingers.
          m.rotation.set((-CONFIG.avatar.handTurn.pitchDeg * Math.PI) / 180, 0, 0);
          m.updateWorldMatrix(true, false);
          if (!hand.gripDown) {
            // Let go: the booster pack and the batteries go on at the open locker; a tool of your belt goes
            // back in your backpack; let go behind your head, into your pack; anything else falls to the
            // ground under your hand and lies there (owner, 21 Nov 2026: "put things down anywhere").
            // (At the shelves or over a truck's lockers or bed the shelves' hands have taken it first: app/shelves.ts.)
            const fit = (it.kind === 'booster' || it.kind === 'batteries' || it.kind === 'charger') && t.parts.locker && hand.pos.distanceTo(batteriesAt) < TL.fitReach;
            const behind = this.behindHead(f.camera, hand.pos);
            const belt = isBackpackTool(it);
            // (Behind your head, a thing too big or too heavy for the pack is set down at your feet: `putAway`.)
            if (!fit && !belt && behind) this.putAway(f.state, f.playerId, it, f.camera.getWorldPosition(new THREE.Vector3()), f.camera.getWorldDirection(new THREE.Vector3()));
            else if (fit || belt) this.send('itemDrop', fit ? 1 : 0, { ref: it.id });
            else {
              const fwd = new THREE.Vector3(0, 0, -1).applyQuaternion(hand.quat);
              this.send('itemLay', 1, { ref: it.id, args: [hand.pos.x, hand.pos.z, Math.atan2(-fwd.x, -fwd.z)] });
            }
            this.pulse(h, fit ? 0.7 : 0.2, fit ? 60 : 20);
            say(fit ? 'clink' : 'take', fit ? 1 : 0.5);
            if (it.kind === 'spanner') this.spannerOn = null;
            continue;
          }
          work(it, m, h, hand.triggerPressed, false, null);
          continue;
        }
        if (!hand.gripPressed) continue;
        const near = this.nearest(f, hand.pos);
        const droneAt = this.droneFree ? this.ringSlot(BACKPACK.length, f.now) : null;
        const nearAt = near ? this.takeable(f, near) : null;
        // (The map hangs in the ring after the drone: run 2, P8's afterthought.)
        const mapAt = this.mapHand ? null : this.ringSlot(BACKPACK.length + 1, f.now);
        if (mapAt && mapAt.distanceTo(hand.pos) < TL.reach && !(nearAt && nearAt.distanceTo(hand.pos) < mapAt.distanceTo(hand.pos)) && !(droneAt && droneAt.distanceTo(hand.pos) < mapAt.distanceTo(hand.pos))) {
          this.mapHand = h;
          this.claimed[h] = true;
          this.ringUntil = 0;
          this.pulse(h, 0.4, 30);
        } else if (droneAt && droneAt.distanceTo(hand.pos) < TL.reach && !(nearAt && nearAt.distanceTo(hand.pos) < droneAt.distanceTo(hand.pos))) {
          this.droneHand = h;
          this.claimed[h] = true;
          this.ringUntil = 0;
          this.pulse(h, 0.5, 40);
        } else if (near && near.kind === 'jack' && near.place === 'fitted') {
          // (A jack under her: its handle gripped is pumped or pulled out, in `vrJacks`. J1.)
          this.claimed[h] = true;
        } else if (near) {
          this.send('itemTake', idx, { ref: near.id });
          this.claimed[h] = true;
          this.pulse(h, 0.5, 40);
          say('take', BACKPACK.includes(near.kind) ? 1 : 0.6);
          if (BACKPACK.includes(near.kind)) this.ringUntil = 0;
        } else if (this.behindHead(f.camera, hand.pos)) {
          // The backpack: the tools come out in front of you, at chest height.
          const head = f.camera.getWorldPosition(new THREE.Vector3());
          const fwd = f.camera.getWorldDirection(new THREE.Vector3()).setY(0).normalize();
          this.ringAt.copy(head).addScaledVector(fwd, TL.backpack.ahead);
          this.ringAt.y -= 0.32;
          this.ringRight.set(-fwd.z, 0, fwd.x);
          this.ringYaw = Math.atan2(-fwd.x, -fwd.z);
          this.ringUntil = f.now + TL.backpack.open;
          this.claimed[h] = true;
          this.pulse(h, 0.6, 50);
        }
      }
      // Where the things in your hands go (none in either: with her bleed screw open, the priming lever).
      this.showSpots(f, (['left', 'right'] as const).map((h) => this.mine(f, h === 'left' ? 0 : 1)?.kind ?? null), null);
    } else {
      // Desktop: one thing carried, in front of you to the right.
      const it = this.mine(f, 1) ?? this.mine(f, 0);
      const eye = f.camera.getWorldPosition(new THREE.Vector3());
      const look = f.camera.getWorldDirection(new THREE.Vector3());
      // A small part (a screw, a lever) must be looked at squarely; a big one (a filler, the locker, a can) less so.
      const off = (p: THREE.Vector3): number => (look.angleTo(p.clone().sub(eye)) * 180) / Math.PI;
      // (Not behind what your look meets: app/sight.ts.)
      const aim = (p: THREE.Vector3, reach: number, small = false): boolean => p.distanceTo(eye) < reach && off(p) < (small ? 7 : 14) && sight.seen(p);
      const feet = f.camera.getWorldPosition(new THREE.Vector3());
      const facing = f.camera.getWorldDirection(new THREE.Vector3());
      const putAway = (x: ItemState): void => this.putAway(f.state, f.playerId, x, feet, facing);
      // Take a thing (a tool by its kind, a thing in your pack by its id) in hand, or put it away if it is in hand.
      // (The map is yours alone, not in the world: in hand, whatever you held is put away; anything else taken, the map goes back.)
      const takeOrAway = (ref: string): void => {
        // A thing from her stores in the panel (app/inventory.ts: `kit:`, `stow:` or `part:`): the app takes it, or puts it back on her.
        if (/^(kit|stow|part):/.test(ref)) {
          this.mapInHand = false;
          if (it) putAway(it);
          this.kitWanted = ref;
          this.inventory.close();
          say('take', 1);
          return;
        }
        if (ref === MAP_REF) {
          this.mapInHand = !this.mapInHand;
          if (this.mapInHand && it) putAway(it);
          say('take', this.mapInHand ? 1 : 0.5);
          return;
        }
        this.mapInHand = false;
        const inHand = it && (it.id === ref || it.kind === ref);
        if (inHand) putAway(it!);
        else {
          this.send('itemTake', 1, { ref });
          this.keyTaken = ref;
        }
        say('take', inHand ? 0.5 : 1);
      };
      if (f.mapKey) takeOrAway(MAP_REF);
      // The inventory panel (Tab): a hot bar key with it open puts the line at the cursor on that key.
      const keys = f.pack ?? { toggle: false, up: false, down: false, take: false, shut: false };
      const open = this.inventory.open;
      const pack = this.inventory.update(f.state, f.playerId, { ...keys, up: keys.up || (open && (f.wheel ?? 0) < 0), down: keys.down || (open && (f.wheel ?? 0) > 0), take: keys.take || (open && f.click), assign: open && f.toolKey >= 1 ? f.toolKey - 1 : -1 });
      if (open) used ||= f.click;
      if (pack.take) takeOrAway(pack.take);
      // The mouse wheel: the hot bar's things in turn, and empty hands between the last and the first.
      const hotRefs = this.inventory.hot.map((_, k) => this.inventory.entry(f.state, f.playerId, k)).filter((r): r is string => !!r);
      if (this.inventory.open) {
        // (The panel has the keys and the wheel.)
      } else if (f.wheel && hotRefs.length) {
        const n = hotRefs.length + 1;
        // (From the one last asked for, if the world has not caught up with it yet.)
        const last = this.wheeled && f.now - this.wheeled.at < 1 ? this.wheeled.kind : this.mapInHand ? MAP_REF : it ? (BACKPACK.includes(it.kind) ? it.kind : it.id) : null;
        const now = last ? hotRefs.indexOf(last) + 1 : 0;
        const next = (now + f.wheel + n) % n;
        if (next === 0) {
          if (it) putAway(it);
          this.mapInHand = false;
        } else if (hotRefs[next - 1] === MAP_REF) {
          if (it) putAway(it);
          this.mapInHand = true;
        } else {
          this.mapInHand = false;
          this.send('itemTake', 1, { ref: hotRefs[next - 1] });
          this.keyTaken = hotRefs[next - 1];
        }
        this.wheeled = { kind: (next ? hotRefs[next - 1] : null) as ItemKind | null, at: f.now };
        say('take', next === 0 ? 0.5 : 1);
      } else if (f.emptyHands) {
        if (it) putAway(it);
        if (it || this.mapInHand) say('take', 0.5);
        this.mapInHand = false;
        this.wheeled = null;
      } else if (f.toolKey >= 1 && f.toolKey <= this.inventory.hot.length) {
        const ref = this.inventory.entry(f.state, f.playerId, f.toolKey - 1);
        if (ref) takeOrAway(ref);
        this.wheeled = null;
      } else if (it && f.putDown) {
        putAway(it);
        say('take', 0.5);
        used = true;
      } else if (this.mapInHand && f.putDown) {
        this.mapInHand = false;
        say('take', 0.5);
        used = true;
      }
      // A tool just put away goes down out of view (drawn after the rest, below).
      if (this.shown && this.shown !== it?.kind) {
        this.away = BACKPACK.includes(this.shown) ? { kind: this.shown, t: 0 } : null;
        this.shown = null;
      }
      if (it) {
        const m = this.view.modelOf(it);
        if (m.parent !== f.camera) f.camera.add(m);
        m.visible = true;
        if (this.shown !== it.kind) {
          this.shown = it.kind;
          this.shownFor = 0;
          this.tilt = 0;
          if (this.away?.kind === it.kind) this.away = null;
        }
        this.shownFor += f.dt;
        const big = it.kind === 'jerry' || it.kind === 'water' || it.kind === 'booster' || it.kind === 'batteries' || it.kind === 'engineOil';
        // Coming up into view from below, with a little overshoot.
        const rise = (1 - easeOutBack(this.shownFor / MO.takeOut)) * 0.3;
        m.position.set(big ? 0.34 : 0.24, (big ? -0.12 : -0.2) - rise, big ? -0.75 : -0.5);
        m.rotation.set(0.15, 0.2, 0);
        this.tilting = false;
        // Grabbed from the world (not a tool on your belt, not taken by its key): carried while
        // the button is held; the right button works it; let go, it is put down where it goes.
        // In your hand, however it came there (owner, 21 Nov 2026: "you pick it up with the left mouse
        // button and then you press the left mouse button again to use it ... the right click puts it
        // down ... anywhere"): the left button works it, the right puts it down where you look.
        const wasUsed = used;
        work(it, m, null, f.click, f.held, aim);
        // (`work` set the hint and `used`: TypeScript cannot see that.)
        let said = this.hint as string | null;
        const worked = used && !wasUsed;
        // (Nothing for it right where you look: what the place nearest your look is, and what to do there.)
        const spotSaid = this.showSpots(f, [it.kind], f.camera.getWorldDirection(new THREE.Vector3()));
        if (!said && spotSaid) said = this.hint = spotSaid;
        // WHERE YOU LOOK DECIDES (docs/RESCUE_KIT_EASE_PLAN.md 6.4, I1): with nothing for it to work on
        // there, a click at the ground puts it down there. Not a tool of your belt: those stay on you (Q puts them away).
        const look = f.camera.getWorldDirection(new THREE.Vector3());
        const ground = !said && !isBackpackTool(it) ? this.groundLooked(eye, look) : null;
        if (ground) {
          this.hint = `Left click: put the ${ITEM_NAMES[it.kind].toLowerCase()} down here`;
          if (f.click && !worked) {
            this.send('itemLay', 1, { ref: it.id, args: [ground.x, ground.z, Math.atan2(-look.x, -look.z)] });
            say('take', 0.5);
            used = true;
          }
        }
        // (Q, a controller's B: put it away. The right button only looks round.)
        this.hint = `${this.hint ? `${this.hint}     ` : ''}${keyName('putDown')}: put it away`;
        // A can tips smoothly up to pour, and back.
        this.tilt += ((this.tilting ? 1 : 0) - this.tilt) * (1 - Math.exp(-f.dt / MO.canTilt));
        if (this.tilt > 0.002 && m.parent === f.camera) m.rotation.set(0.15 + (-1.0 - 0.15) * easeInOut(this.tilt), 0.2, 0);
        // Working a part: the tool is drawn out on your stretching arm to the spot, and springs back (change set 298).
        if (m.parent === f.camera) this.reachOut(m, it.kind, f.camera, f.dt);
        // Your gloved hand round its handle (the same hand as in VR, closed), and the two drawn over the world.
        this.holdOnDesk(m, m.parent === f.camera, f.outfit ?? 0);
        m.updateWorldMatrix(true, false);
      } else {
        // Empty-handed: the thing on the bench you look at most squarely (or the fitted booster pack); a click picks it up.
        let pick: ItemState | null = null;
        let best = 14;
        for (const other of Object.values(f.state.items)) {
          // (Your tools are in your backpack; but a compression gauge screwed into an engine is to be read and taken back.)
          if (BACKPACK.includes(other.kind) && !((other.kind === 'gauge' || other.kind === 'tester') && other.place === 'fitted')) continue;
          // (A thing stowed in a locker or on a floor is looked at by its middle, which is where it
          // stands: lowered as the others' handles are, a jack's point lay on the locker's floor and
          // a spray can's under it, and looked at from close by over its top neither was picked: the
          // owner, 24 Nov 2026, "I can't pick up the jack". Your look landing on it, within
          // `interaction.stowedTol` of its middle, is seeing it.)
          const stowed = other.place === 'stowed';
          // (A jack under a wheel is its body and its long handle: looked at anywhere along them, from
          // its saddle up by the wheel out to the handle's end, the nearest point to your look. Its
          // handle's end alone, lowered into the ground beside the wheel, was almost never looked at:
          // the owner, 24 Nov 2026, "I get the click help for the wheel while pointing at the jack".)
          const jackAt = other.place === 'fitted' && other.kind === 'jack' ? this.jackLooked(f, other, eye, look) : null;
          const at = jackAt ?? this.takeable(f, other)?.add(new THREE.Vector3(0, stowed ? 0 : -0.12, 0));
          // (Not one behind what your look meets, app/sight.ts: the Scout's jack on her far side behind her rope.)
          const seen = at ? (stowed || jackAt ? sight.near(at, CONFIG.interaction.stowedTol) : sight.seen(at)) : false;
          if (at && at.distanceTo(eye) < CONFIG.interaction.pickReach && off(at) < best && off(at) < (f.kitAim ?? Infinity) && seen) [pick, best] = [other, off(at)];
        }
        // (A jack standing right under a wheel takes the click only when looked at squarely, so the
        // wheel above it, or its nuts, can be. Not one stowed in a locker: nothing is above that.)
        if (pick?.kind === 'jack' && pick.place === 'fitted' && best > 7) pick = null;
        const jack = pick?.kind === 'jack' ? this.jackWork(f.state, pick) : null;
        if (pick && jack) {
          // A jack under her: hold the click to pump it up (or let it down); down, with her wheel on
          // and tight, a quick click takes it away. (Which way is settled as the click goes down, so
          // it does not turn round as it passes the axle.)
          // (What the lift has done, from her model: whether that wheel still bears on the ground. J3.)
          const jt = f.state.trucks[pick.on ?? ''];
          const tightNow = !!jt && !jt.gone.includes(`wheel${pick.wheel}`) && !(jt.unbolted?.[`wheel${pick.wheel}`] ?? 0);
          this.hint = jack.take
            ? 'Left click: take the jack away (hold it: pump the jack up)'
            : jack.dir > 0
              ? jack.clear
                ? 'The wheel is clear of the ground: lift it off (hold left click: higher)'
                : 'Hold left click: pump the jack up (the tyre still takes her weight)'
              : jack.dir < 0
                ? jack.clear && tightNow
                  ? 'The wheel is clear, but its nuts are tight: they undo only while she stands on it. Hold left click: let her down'
                  : 'Hold left click: let her down'
                : 'The jack is up as far as it goes';
          // (How long it has been held is counted over the frames it stayed down, not by the clock, so
          // a quick click is still quick on a slow frame.)
          if (f.click) this.jackPress = { held: 0, dir: jack.dir, id: pick.id };
          else if (this.jackPress && f.held) this.jackPress.held += f.dt;
          const press = this.jackPress?.id === pick.id ? this.jackPress : null;
          if (press && f.held && (!jack.take || press.held > 0.25)) {
            this.send('jack', press.dir * f.dt, { targetId: pick.on ?? undefined, args: [pick.wheel ?? 0] });
            // (A stroke of the handle about twice a second: the ratchet's click going up, the valve's hiss coming down.)
            if (Math.random() < f.dt * 2.2) say(press.dir > 0 ? 'ratchet' : 'wheeze', 0.35);
            used = true;
          } else if (press && !f.held) {
            if (jack.take && press.held <= 0.25) this.send('itemTake', 1, { ref: pick.id });
            this.jackPress = null;
            used = true;
          }
          if (f.click) used = true;
        } else if (pick) {
          this.hint =
            pick.kind === 'gauge'
              ? `The compression gauge, in cylinder ${(pick.cyl ?? 0) + 1}, reads ${Math.round(pick.peak ?? 0)} bar. Left click: unscrew it`
              : pick.kind === 'tester'
                ? `The spark tester on plug ${(pick.cyl ?? 0) + 1}'s lead: ${this.sparkWords(f.state.trucks[pick.on ?? ''])}. Left click: unclip it`
                : `Left click: pick up the ${ITEM_NAMES[pick.kind].toLowerCase()}`;
          if (f.click) {
            this.send('itemTake', 1, { ref: pick.id });
            this.keyTaken = null;
            used = true;
          }
        }
      }
      // (Empty-handed: with her bleed screw open, the priming lever.)
      if (!it) this.showSpots(f, [null], null);
      this.drawBar(it, f.drone, f.state, f.playerId);
    }

    // Everything not in a hand: at home, in the backpack's ring, fitted, or stowed on a truck.
    // (And nothing drawn for a thing that is gone: put back on the shelves, used up.)
    this.view.prune(f.state.items);
    for (const it of Object.values(f.state.items)) {
      const m = this.view.modelOf(it);
      if (it.place === 'stowed') {
        if (it.stow) this.view.placeStowed(it, f.designOf(it.stow), f.state.trucks[it.stow]?.spec ?? '', stowSlot(f.state, it));
        continue;
      }
      if (it.place === 'held') {
        if (it.holder === f.playerId) continue;
        // Someone else has it: at their hand, as their pose says (or in front of them, on desktop).
        if (m.parent !== this.view.group) this.view.group.add(m);
        m.visible = heldPose(f.state.players[it.holder ?? '']?.pose, it.hand, { pos: m.position, quat: m.quaternion });
        continue;
      }
      if (it.place === 'fitted' && it.kind === 'jack') {
        // Standing on the ground under her axle end, its ram up to the axle's underside.
        const tt = f.state.trucks[it.on ?? ''];
        if (m.parent !== this.view.group) this.view.group.add(m);
        // (At her jacking point beside the wheel, its handle straight out to her side: J1.)
        const pose = tt ? this.jackPose(f.designOf(tt.id), tt, it.wheel ?? 0) : null;
        m.visible = !!pose;
        if (pose) {
          m.position.copy(pose.pos);
          m.rotation.set(0, pose.yaw, 0);
          this.view.setJack(m, pose.up);
        }
        continue;
      }
      if (it.place === 'fitted' && it.kind === 'tester') {
        // Clipped on its plug, out along the plug's line; its bulb lit by the sparks that reach it.
        const on = f.designOf(it.on);
        if (m.parent !== on) on.add(m);
        const tt = f.state.trucks[it.on ?? ''];
        const inj = tt ? workOf(tt.spec).injectors[it.cyl ?? 0] : undefined;
        m.visible = !!inj;
        if (inj && tt) {
          m.position.set(inj[0] - 0.1, inj[1], inj[2]);
          m.rotation.set(0, -Math.PI / 2, 0);
          const sp = this.sparkShown(tt);
          this.view.setTester(m, sp.glow, sp.strong);
        }
        continue;
      }
      if (it.place === 'fitted' && it.kind === 'drainPan') {
        // Under her sump plug, on the ground where it was set down, the old oil in it.
        if (m.parent !== this.view.group) this.view.group.add(m);
        m.visible = !!it.at;
        if (it.at) {
          m.position.set(it.at[0], groundHeight(it.at[0], it.at[2]) - this.view.bottomOf(it.kind) + 0.005, it.at[2]);
          m.rotation.set(0, 0, 0);
        }
        this.view.setPan(m, it.amount, CONFIG.oilChange.pan.litres);
        continue;
      }
      if (it.place === 'fitted' && it.kind === 'gauge') {
        // Screwed in at its injector: upright on its hose, the dial facing up, the needle at what it holds.
        const on = f.designOf(it.on);
        if (m.parent !== on) on.add(m);
        const inj = workOf(f.state.trucks[it.on ?? '']?.spec ?? t.spec).injectors[it.cyl ?? 0];
        m.visible = !!inj;
        if (inj) {
          m.position.set(inj[0], inj[1] + 0.21, inj[2]);
          m.rotation.set(-Math.PI / 2 + 0.25, 0, 0);
        }
        this.view.setGauge(m, it.peak ?? 0);
        continue;
      }
      if (it.place === 'fitted') {
        const on = f.designOf(it.on);
        if (m.parent !== on) on.add(m);
        m.visible = it.kind === 'booster' || it.kind === 'charger';
        const stand = workOf(f.state.trucks[it.on ?? '']?.spec ?? t.spec);
        const at = this.boosterAt(f.state.trucks[it.on ?? '']?.spec ?? t.spec, it.kind);
        m.position.set(at[0], at[1] + 0.24, at[2]);
        m.rotation.set(0, Math.PI / 2, 0);
        if (it.kind === 'booster' || it.kind === 'charger') {
          const ends = stand.terminals.map((p) => this.place(on, p));
          m.updateWorldMatrix(true, false);
          const roots = LEAD_ROOTS[it.kind]!.map((r) => m.localToWorld(new THREE.Vector3(...r)));
          leads.push({ from: roots[0], to: ends[0], color: 0xc8301f, end: 'clamp' }, { from: roots[1], to: ends[1], color: 0x18191a, end: 'clamp' });
        }
        continue;
      }
      if (it.place === 'ground') {
        // Put down on the ground: lying where it was let go, its foot on the ground.
        if (m.parent !== this.view.group) this.view.group.add(m);
        m.visible = !!it.at;
        if (it.at) {
          m.position.set(it.at[0], it.at[1] - this.view.bottomOf(it.kind) + 0.01, it.at[2]);
          m.rotation.set(0, it.yaw ?? 0, 0);
        }
        continue;
      }
      if (it.place === 'packed') {
        // In a pack: out of sight, but in your own ring while it is out (VR).
        const at = f.inXR && it.holder === f.playerId ? this.packSlot(f.state, it, f.now) : null;
        if (m.parent !== this.view.group) this.view.group.add(m);
        m.visible = !!at;
        if (at) {
          m.position.copy(at);
          m.rotation.set(0.5, this.ringYaw, 0);
        }
        continue;
      }
      this.view.placeHome(it);
      const slot = BACKPACK.indexOf(it.kind);
      const ringAt = slot >= 0 && f.inXR ? this.ringSlot(slot, f.now) : null;
      if (ringAt) {
        m.visible = true;
        m.position.copy(ringAt);
        m.rotation.set(0.5, this.ringYaw, 0);
      }
    }
    // Desktop: the tool just put away, going down out of view.
    if (this.away && !f.inXR) {
      this.away.t += f.dt;
      const m = this.view.models[this.away.kind];
      const held = Object.values(f.state.items).some((i) => i.kind === this.away?.kind && i.place === 'held');
      if (this.away.t > MO.putAway || held) this.away = null;
      else {
        if (m.parent !== f.camera) f.camera.add(m);
        m.visible = true;
        m.position.set(0.24, -0.2 - 0.35 * easeInOut(this.away.t / MO.putAway), -0.5);
        m.rotation.set(0.15 + 0.8 * (this.away.t / MO.putAway), 0.2, 0);
      }
    }
    if (f.inXR) this.away = null;
    // Anything not in your desktop hand now: drawn in the world as anything else is, with no glove.
    for (const kind of Object.keys(this.view.models) as ItemKind[]) {
      const m = this.view.models[kind];
      if (m.parent !== f.camera && m.userData.onTop) this.holdOnDesk(m, false, 0);
    }
    if (this.away && !f.inXR) this.holdOnDesk(this.view.models[this.away.kind], true, f.outfit ?? 0);
    // The meter: probes out or clipped on its sides, and its needle on its spring.
    this.probesOn = leads.some((l) => l.end === 'probe');
    this.view.setProbesStowed(!this.probesOn);
    this.view.setNeedle(this.needle.step(volts ?? 0, f.dt));
    if (f.inXR) this.vrJacks(f);
    // The tyre gauge's needle: the last tyre it read, while it is in your hand.
    const tg = f.state.items[ownTool(f.state, f.playerId, 'tyreGauge')];
    if (tg) this.view.setTyreGauge(this.view.modelOf(tg), tg.place === 'held' ? this.tyreRead : 0);
    this.tyreRead = 0;
    // The pump: each stroke treads the treadle down and lets it spring back, wheezes (a recorded stroke since change set 301), and knocks the gauge's needle.
    if (!leads.some((l) => l.end === 'chuck')) this.chuckOn = -1;
    if (stroked) {
      this.stroke = 0;
      say('pump', 0.8 + 0.4 * Math.random());
      this.gauge.kick(MO.pump.kick);
    }
    this.stroke += f.dt;
    const dn = MO.pump.down;
    const back = MO.pump.beat - dn;
    const tread = this.stroke < dn ? easeInOut(this.stroke / dn) : this.stroke < dn + back ? 1 - easeInOut((this.stroke - dn) / back) : 0;
    this.view.setPump(tread, this.gauge.step(this.chuckOn >= 0 ? pumpGauge : 0, f.dt));
    // The oil can's thumb: pressed quickly, let up slowly.
    this.thumb += f.dt;
    this.view.setThumb(this.thumb < 0.07 ? this.thumb / 0.07 : Math.max(0, 1 - (this.thumb - 0.07) / 0.25));
    // The stop lever, oiled: it drips now and then while it is wet.
    if (t.systems.stopOiled && !this.oiled.has(t.id)) this.oiled.set(t.id, f.now);
    if (!t.systems.stopOiled) this.oiled.delete(t.id);
    const oiledAt = this.oiled.get(t.id);
    if (oiledAt !== undefined && t.bonnet[0] && f.now - oiledAt < MO.oil.wetFor && f.now > this.nextDrip) {
      this.nextDrip = f.now + MO.oil.drip * (0.7 + 0.6 * Math.random());
      this.view.drip(this.place(f.design, WORK.stopLever).add(new THREE.Vector3(0, -0.03, 0)));
    }
    this.view.stepDrops(f.dt);
    this.view.showJackGhost(this.jackGhost);
    // GE2: a work lamp's glass lit by the power its lead brings.
    for (const it of Object.values(f.state.items)) if (it.kind === 'lamp') this.view.setLampLit(this.view.modelOf(it), lampLit(f.state, it));
    // GE2: each power tool's lead, from its generator's socket to the tool (in a hand, as drawn; on the ground, where it lies; in another's hand, at them).
    const sockets = new Map<string, number>();
    for (const it of Object.values(f.state.items)) {
      if (!it.plug || !f.genSocket) continue;
      const k = sockets.get(it.plug) ?? 0;
      sockets.set(it.plug, k + 1);
      const from = f.genSocket(it.plug, k);
      const pose = it.place === 'held' ? f.state.players[it.holder ?? '']?.pose?.position : null;
      const fitted = it.place === 'fitted' ? this.takeable(f, it) : null;
      const to = heldAt.get(it.id) ?? fitted ?? (it.place === 'ground' && it.at ? new THREE.Vector3(...it.at) : pose ? new THREE.Vector3(pose[0], pose[1] - 0.5, pose[2]) : null);
      if (from && to) leads.push({ from, to, color: 0x2a2622, end: 'hose' });
    }
    this.view.setLeads(leads, f.now);
    const s = stream as { from: THREE.Vector3; to: THREE.Vector3; kind: ItemKind } | null;
    this.view.setStream(s?.from ?? null, s?.to ?? null, s?.kind ?? null, f.now);
    this.pouring = !!s;
    return used;
  }

  /** Desktop reach (change set 298): the tool's place in the camera's frame, its speed, and which tool it is. */
  private readonly reachPos = new THREE.Vector3();
  private readonly reachVel = new THREE.Vector3();
  private readonly reachGoal = new THREE.Vector3();
  private readonly reachTmp = new THREE.Vector3();
  private readonly reachQ = new THREE.Quaternion();
  private readonly reachEnd = new THREE.Vector3();
  private readonly reachUp = new THREE.Vector3(0, 1, 0);
  private reachKind: ItemKind | null = null;
  private reachArm: THREE.Mesh | null = null;

  /**
   * Desktop: THE TOOL REACHES OUT TO THE WORK (change set 298, `CONFIG.tools.motion.reach`). `m` has
   * just been set at its rest place in the camera's frame. While a restoration tool is working a part
   * this frame (`this.working`, set by `work`), its goal is the place that puts its working end
   * (`POINTS`) on the spot; else its rest place. A spring carries it there (stiffer going out, a
   * little overshoot: the rubber band), and an arm is stretched from below your view to the glove.
   * Drawing only.
   */
  private reachOut(m: THREE.Object3D, kind: ItemKind, camera: THREE.Camera, dt: number): void {
    const RC = CONFIG.tools.motion.reach;
    const rest = this.reachTmp.copy(m.position);
    if (this.reachKind !== kind) {
      this.reachKind = kind;
      this.reachPos.copy(rest);
      this.reachVel.set(0, 0, 0);
    }
    const w = this.working;
    const out = !!w && w.kind === kind;
    const goal = this.reachGoal;
    if (out && w) {
      // The working end's goal: on the spot, backed off along the line it came in on.
      const back = kind === 'primer' || kind === 'paint' ? RC.spray : RC.touch;
      goal.copy(w.at).addScaledVector(w.dir, -back);
      camera.worldToLocal(goal);
      // Less the working end's offset from the tool's own origin, turned as the tool is held.
      goal.sub(this.reachEnd.set(...POINTS[kind]).applyQuaternion(m.quaternion));
    } else goal.copy(rest);
    // A damped spring (semi-implicit; dt kept short so a slow frame cannot fling it).
    const hz = out ? RC.outHz : RC.backHz;
    const k = (2 * Math.PI * hz) ** 2;
    const c = 2 * RC.zeta * 2 * Math.PI * hz;
    const h = Math.min(dt, 1 / 30);
    const ax = k * (goal.x - this.reachPos.x) - c * this.reachVel.x;
    const ay = k * (goal.y - this.reachPos.y) - c * this.reachVel.y;
    const az = k * (goal.z - this.reachPos.z) - c * this.reachVel.z;
    this.reachVel.x += ax * h;
    this.reachVel.y += ay * h;
    this.reachVel.z += az * h;
    this.reachPos.addScaledVector(this.reachVel, h);
    const dx = this.reachPos.x - rest.x;
    const dy = this.reachPos.y - rest.y;
    const dz = this.reachPos.z - rest.z;
    const away = Math.sqrt(dx * dx + dy * dy + dz * dz);
    // Back home and still: it sits at its rest place exactly (and follows its rise as it is taken out).
    if (!out && away < 0.002 && this.reachVel.lengthSq() < 1e-4) {
      this.reachPos.copy(rest);
      this.reachVel.set(0, 0, 0);
    }
    m.position.copy(this.reachPos);
    // The arm, from your shoulder below the view to the glove at the tool's origin, in the tool's own frame.
    let arm = this.reachArm;
    if (!arm) {
      const geo = new THREE.CylinderGeometry(RC.thick[1], RC.thick[0], 1, 8, 1, true).translate(0, 0.5, 0);
      arm = this.reachArm = new THREE.Mesh(geo, new THREE.MeshLambertMaterial({ color: RC.sleeve, side: THREE.DoubleSide, forceSinglePass: true }));
      arm.name = 'deskArm';
      arm.userData.noInk = true;
      arm.userData.noShadow = true;
      arm.raycast = () => {};
    }
    if (arm.parent !== m) m.add(arm);
    arm.visible = away > RC.showFrom || out;
    if (!arm.visible) return;
    // The shoulder in the tool's frame: (shoulder - tool) turned back by the tool's turn.
    const sh = arm.position.set(...RC.shoulder).sub(m.position).applyQuaternion(this.reachQ.copy(m.quaternion).invert());
    const len = Math.sqrt(sh.x * sh.x + sh.y * sh.y + sh.z * sh.z);
    if (len < 1e-3) {
      arm.visible = false;
      return;
    }
    arm.quaternion.setFromUnitVectors(this.reachUp, this.reachTmp.copy(sh).multiplyScalar(-1 / len));
    // Thinner as it stretches (a rubber arm): full at arm's length (about 0.5 m), down to `thin`.
    const wide = Math.max(RC.thin, Math.min(1, 0.5 / len));
    arm.scale.set(wide, len, wide);
  }

  /**
   * Desktop: the thing in your hand, with your glove closed round its handle, drawn over the
   * world (`on`), or as anything else is (off). Drawn over: each of its shapes is drawn just
   * after everything solid, and just before it the same shape is drawn invisibly to wipe what
   * is in front of it from the picture's depths (ERASE), so it is never lost inside the
   * truck's wing when you stand close; it still hides itself properly, part behind part.
   * (Never in VR, where your hand is really in the world.)
   */
  private holdOnDesk(m: THREE.Object3D, on: boolean, outfit: number): void {
    let glove = m.getObjectByName('deskGlove') as THREE.Mesh | undefined;
    if (on && !glove) {
      glove = new THREE.Mesh(undefined, figureMaterial());
      glove.name = 'deskGlove';
      glove.userData.noInk = true;
      // (As the tool sits in the VR hand, CONFIG.avatar.handTurn, turned back: the glove where the controller's grip is.)
      glove.rotation.x = (CONFIG.avatar.handTurn.pitchDeg * Math.PI) / 180;
      m.add(glove);
    }
    if (glove) {
      glove.visible = on;
      if (on && glove.userData.outfit !== outfit) {
        glove.geometry = handGeometries(outfit, 1).fist;
        glove.userData.outfit = outfit;
      }
    }
    m.userData.onTop = on;
    // (The stretching arm, change set 298, is only ever your desktop hand's.)
    const arm = m.getObjectByName('deskArm');
    if (arm && !on) arm.visible = false;
    const meshes: THREE.Mesh[] = [];
    m.traverse((o) => {
      if ((o as THREE.Mesh).isMesh && !o.userData.eraser) meshes.push(o as THREE.Mesh);
    });
    for (const mesh of meshes) {
      mesh.renderOrder = on ? 901 : 0;
      if (mesh.userData.inkTwin) continue;
      let wipe = mesh.children.find((c) => c.userData.eraser) as THREE.Mesh | undefined;
      if (on && !wipe) {
        wipe = new THREE.Mesh(mesh.geometry, ERASE);
        wipe.userData.eraser = true;
        wipe.userData.noInk = true;
        wipe.renderOrder = 900;
        wipe.raycast = () => {};
        mesh.add(wipe);
      }
      if (wipe) {
        wipe.visible = on && mesh.visible;
        wipe.geometry = mesh.geometry;
      }
    }
  }

  /** In the seat (or the game paused): nothing is used, the toolbar is hidden. */
  idle(state: WorldState): void {
    this.bar.style.display = 'none';
    this.spots.hide();
    this.showDents({ dt: 0 } as ToolFrame, false);
    this.hint = null;
    this.pouring = false;
    this.working = null;
    this.view.setStream(null, null, null);
    this.view.syncHomes(state);
    this.inventory.close();
    // (Others' tools still in their hands while you sit in a cab or fly the drone.)
    for (const it of Object.values(state.items)) {
      if (it.place !== 'held') continue;
      const m = this.view.modelOf(it);
      if (m.parent !== this.view.group) this.view.group.add(m);
      m.visible = heldPose(state.players[it.holder ?? '']?.pose, it.hand, { pos: m.position, quat: m.quaternion });
    }
  }

  private drawn = '';
  private drawBar(held: ItemState | null, drone: { label: string; inHand: boolean } | undefined, state: WorldState, playerId: string): void {
    const inv = this.inventory;
    const keys = CONFIG.inventory.hotbar.map((c) => c.replace('Digit', ''));
    const labels = inv.hot.map((_, k) => inv.label(state, playerId, k));
    const heldRef = held ? (BACKPACK.includes(held.kind) ? held.kind : held.id) : '';
    const key = `${heldRef}|${labels.join()}|${inv.hot.join()}|${drone?.label ?? ''}|${drone?.inHand ? 1 : 0}|${inv.mapInHand ? 1 : 0}|${Object.keys(inv.icons).length}`;
    this.bar.style.display = 'flex';
    if (key === this.drawn) return;
    this.drawn = key;
    // (Each key's thing with its picture, once made: App.itemIcon.)
    const icon = (kind: string | undefined) => (kind && inv.icons[kind] ? `<img src="${inv.icons[kind]}" style="width:22px;height:22px;vertical-align:middle;margin:-4px 2px -4px 0" draggable="false">` : '');
    const kindOf = (ref: string | null) => (!ref ? undefined : BACKPACK.includes(ref as ItemKind) ? ref : state.items[ref]?.kind);
    const cell = (n: string, name: string, on: boolean, kind?: string) => `<span style="white-space:nowrap;max-width:140px;overflow:hidden;text-overflow:ellipsis;padding:4px 6px;border-radius:6px;background:${on ? 'rgba(86,96,52,0.92)' : 'rgba(16,20,15,0.72)'};border:1px solid ${on ? '#cfe6b0' : 'rgba(207,230,176,0.25)'}"><b>${n}</b> ${icon(kind)}${name}</span>`;
    // The hot bar (app/inventory.ts), in the keys' order along the keyboard: 1 empty hands, then each
    // key's thing or an empty key, with the drone's 4 in its place between 3 and 5 (change set 281).
    const order = (n: string) => (n === '0' ? 10 : Number(n));
    const cells: { at: number; html: string }[] = inv.hot.map((ref, k) => ({ at: order(keys[k]), html: cell(keys[k], labels[k] || '<span style="color:#8a8672">empty</span>', !!ref && (ref === heldRef || (ref === MAP_REF && inv.mapInHand)), labels[k] ? kindOf(ref) : undefined) }));
    cells.push({ at: 1, html: cell('1', 'Hands', !held && !inv.mapInHand && !drone?.inHand) });
    if (drone) cells.push({ at: 4, html: cell('4', drone.label, drone.inHand || drone.label !== 'Drone') });
    cells.sort((a, b) => a.at - b.at);
    let html = cells.map((c) => c.html).join('');
    // (The map is P's, wherever else it is put.)
    if (!inv.hot.includes(MAP_REF)) html += cell(keyName('map'), 'Map', inv.mapInHand);
    if (held && !inv.hot.includes(heldRef)) html += cell('', `Carrying: ${ITEM_NAMES[held.kind].toLowerCase()}`, true, held.kind);
    // (What Q will do with it: a tool away, a thing that fits into the pack, a large or too heavy one down at your feet: `putAway`.)
    const q = !held || BACKPACK.includes(held.kind) || held.id.includes('@') ? 'away' : packRefusal(state, held, playerId) ? (this.storeTruck && stowable(held) ? 'on her' : 'put down') : 'pack it';
    html += cell('', `${held || drone?.inHand || inv.mapInHand ? `<b>${keyName('putDown')}</b> ${q} · ` : ''}<b>Tab</b> all`, false);
    this.bar.innerHTML = html;
  }
}
