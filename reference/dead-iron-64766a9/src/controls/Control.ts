/**
 * Base class for the truck's physical controls (wheel, levers, switches, buttons), ported
 * from Workboat World's bridge controls (owner: "controls a bit more like we've got in
 * Workboat World").
 *
 * A control is a little Three.js object tree living in the TRUCK's frame (a child of her
 * model), so it rides her exactly; all interaction maths is in the control's own local frame,
 * which her motion cannot jolt.
 *
 * Data flow (multiplayer-ready):
 *   - user input moves the control -> control calls ctx.emit(channel, absoluteValue)
 *     -> the app turns that into an intent -> simulation -> TruckState
 *   - every frame `sync(state)` sets the visual from the authoritative state, EXCEPT while
 *     a local hand holds the control (then the hand wins, so it never lags or fights).
 *
 * Two kinds:
 *   'grab'  (wheel, levers, the gear stick): grip to grab; the handle follows the hand within
 *           its limits. Desktop: click and drag.
 *   'press' (switches, buttons, the key): trigger (or grip) with the hand on it, or a click.
 * A control lights up green while a hand (or the desktop reticle) is on it.
 */
import * as THREE from 'three';
import { CONFIG } from '../config';
import type { TruckState } from '../sim/world';
import { solidGeometry, solidMaterial, type Piece } from './solid';

/** (What a grab shape is drawn with: nothing.) */
const UNSEEN = new THREE.MeshBasicMaterial({ visible: false });

export interface ControlContext {
  /** Send an intent for this control's channel with an absolute value. */
  emit(channel: string, value: number): void;
  /** Haptic pulse on the hand working the control (no-op on desktop). */
  haptic(intensity: number, durationMs: number): void;
}

/** A hand (or the desktop mouse) as seen by a control. */
export interface Pointer {
  /** World position of the hand (grip). */
  position: THREE.Vector3;
  /** VR: the hand's thumb button (A / X) is held (a car handbrake's release: controls/CarHandbrake.ts). */
  thumb?: boolean;
}

export abstract class Control {
  readonly root = new THREE.Group();
  abstract readonly kind: 'grab' | 'press';
  /** Objects the desktop reticle can hit. */
  readonly hitObjects: THREE.Object3D[] = [];
  hovered = false;
  held = false;
  /** Whether it can be worked now (a part behind a shut bonnet panel can't be). */
  enabled = true;
  /** Whether the holding hand's thumb button (A / X) is this control's own (a car handbrake's release), not its usual job. */
  readonly usesThumb: boolean = false;
  /** Whether two hands may hold it at once (the wheel). */
  readonly multiGrab: boolean = false;
  /** Short label for hover feedback (desktop). */
  abstract readonly label: string;
  protected ctx: ControlContext | null = null;
  private readonly highlightMaterials: THREE.MeshLambertMaterial[] = [];
  private pendingUntil = 0;

  constructor(
    readonly id: string,
    /** Intent channel this control drives ('steer', 'gear', 'key'...). */
    readonly channel: string,
  ) {
    this.root.name = `control:${id}`;
  }

  /**
   * We just set this control ourselves: for a moment `sync` must not snap it back to the
   * state's older value (a crew-mate driving sees the host's state a round trip later).
   */
  protected markPending(): void {
    this.pendingUntil = performance.now() + CONFIG.interaction.pendingMs + Control.joinedWait;
  }

  /** More wait (ms) for a joined player's controls: the round trip to the host (set by the app; `interaction.pendingJoinedMs`). */
  static joinedWait = 0;

  /** In `sync`: true while our own change is still on its way (skip the sync). */
  protected awaiting(agrees: boolean): boolean {
    if (agrees) this.pendingUntil = 0;
    return !agrees && performance.now() < this.pendingUntil;
  }

  bind(ctx: ControlContext): void {
    this.ctx = ctx;
  }

  /**
   * An unseen shape round a small control, larger than it is drawn, for the desktop's aim and
   * the VR pointer to find it by (owner, 17 Nov 2026: the controls drawn nearer real size, "the
   * grab geometry, which is invisible, is big enough that it's easy to grab"). Added to
   * `parent` (so it moves with the knob) and to what the aim looks for, after the drawn parts.
   * (A VR hand takes hold by distance to the control's handle, `distanceTo`, not by shape.)
   */
  protected grabShape(parent: THREE.Object3D, geo: THREE.BufferGeometry): THREE.Mesh {
    const m = new THREE.Mesh(geo, UNSEEN);
    m.userData.noInk = true;
    parent.add(m);
    this.hitObjects.push(m);
    return m;
  }

  /** Distance (m) from a world point to the part you'd grab or press. */
  abstract distanceTo(world: THREE.Vector3): number;

  /**
   * Where a hand holds this control (world), for the desktop's elastic hand (player/desktopHand.ts):
   * the first of its parts to grab by default (a lever's knob); the wheel says its rim.
   */
  grabPoint(out: THREE.Vector3): THREE.Vector3 {
    return (this.grip ?? this.hitObjects[0] ?? this.root).getWorldPosition(out);
  }

  /**
   * Where the hand holds it, when its parts are one mesh (a lever's knob is then no mesh of its
   * own to find): an empty marker riding the part, made by `gripMark`.
   */
  protected grip: THREE.Object3D | null = null;

  /** An empty marker at `at` on `parent`, where a hand holds this control (`grabPoint`). */
  protected gripMark(parent: THREE.Object3D, at: THREE.Vector3): THREE.Object3D {
    const o = new THREE.Object3D();
    o.position.copy(at);
    parent.add(o);
    this.grip = o;
    return o;
  }

  /** Visual from the authoritative state (subclasses skip it while held). */
  abstract sync(state: TruckState): void;

  grabStart(_p: Pointer): void {}
  grabMove(_p: Pointer): void {}
  grabEnd(_p: Pointer): void {}
  /** Desktop drag: mouse movement in pixels. */
  nudge(_dx: number, _dy: number): void {}

  /** Which of W A S D a desktop hand on it works: x (A / D), y (W / S); the rest still drive. */
  readonly keyAxes: { x: boolean; y: boolean } = { x: false, y: false };
  /** What W A S D do on it (for the prompts). */
  get keyHint(): string {
    return '';
  }
  /**
   * Desktop, a sticky hand on it (docs/DESKTOP_PLAN.md): W A S D or the left stick work it.
   * `move`: held, -1..1 (x right, y forward); `step`: a press this frame, -1, 0 or 1.
   */
  keyWork(_move: { x: number; y: number }, _step: { x: number; y: number }, _dt: number): void {}
  pressStart(): void {}
  pressEnd(): void {}

  /** Hover glow. */
  setHover(on: boolean): void {
    if (on === this.hovered) return;
    this.hovered = on;
    for (const m of this.highlightMaterials) m.emissive.setHex(on ? 0x335533 : 0x000000);
  }

  /**
   * Pieces that move together drawn as ONE mesh, one draw call (change set 273; `solid.ts`):
   * their colours in the vertices, one material, which glows when the control is hovered
   * (unless `glow` is false: a part that stands still while the rest moves).
   */
  protected solid(pieces: readonly Piece[], glow = true): THREE.Mesh {
    const m = solidMaterial();
    if (glow) this.highlightMaterials.push(m);
    return new THREE.Mesh(solidGeometry(pieces), m);
  }

  /** A flat-shaded material that lights up when the control is hovered. */
  protected material(color: number): THREE.MeshLambertMaterial {
    const m = new THREE.MeshLambertMaterial({ color, flatShading: true });
    this.highlightMaterials.push(m);
    return m;
  }

  /** Point (world) -> this control's local frame. */
  protected toLocal(world: THREE.Vector3, out = new THREE.Vector3()): THREE.Vector3 {
    return this.root.worldToLocal(out.copy(world));
  }
}
