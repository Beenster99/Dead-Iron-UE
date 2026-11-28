import * as THREE from 'three';
import { CONFIG } from '../config';
import type { Handedness } from '../player/xrInput';
import type { Control, ControlContext, Pointer } from './Control';

/**
 * Connects hands (VR) and the reticle (desktop) to the truck's controls (from Workboat
 * World's interaction system).
 *
 * Per VR hand, every frame:
 *   1. holding a grab control: keep feeding it the hand while the grip is held;
 *   2. otherwise find what the hand is on: a grab control within `grabRadius` of the grip, a
 *      press control within `touchRadius` of the grip or the controller's tip (the nearest
 *      wins); failing those, a press control (buttons, switches, the bonnet panels) the
 *      hand's short pointer ray reaches within `rayLength` (Workboat World's pointer: a thin
 *      pale blue beam from the controller to the switch shows while it is on one); it lights
 *      up. Levers and the wheel are hand-only;
 *   3. grip on a grab control grabs it; the trigger presses a press control (touching it, the
 *      grip does too).
 * A hand holding or touching a control is "busy": its grip does nothing else.
 *
 * The pointer and the pedals. In the seat the triggers are the accelerator and the brake, and
 * a trigger pulled with the beam on a switch presses the switch instead. Two rules keep the
 * pedals safe (owner asked for the pointer, Nov 2026; without these a hand that drifted across
 * the dash while braking let the brake go, or pressed the starter):
 *   - the beam only takes a switch while that hand's trigger is let go (below
 *     `rayTriggerFree`): a trigger already working a pedal stays a pedal whatever the hand
 *     points at. You point first, see the beam, then pull;
 *   - the app turns the pointer off (`rayOn`) while she is moving faster than a crawl.
 *
 * Desktop: the screen-centre reticle picks the control (lit); a click presses a switch or a
 * button, or puts a hand on a lever or the wheel, where it stays until the next click (sticky
 * hands, updateDesktop); W A S D work it meanwhile.
 */
export interface HandFrame {
  tracked: boolean;
  grip: THREE.Vector3;
  /** The controller's pointing ray (origin at its tip), if known. */
  ray?: THREE.Ray | null;
  gripDown: boolean;
  gripPressed: boolean;
  triggerDown: boolean;
  triggerPressed: boolean;
  /** How far the trigger is pulled, 0..1 (taken from `triggerDown` if not given). */
  trigger?: number;
  /** The thumb's face button (A / X) held. */
  thumbDown?: boolean;
}

interface HandState {
  held: Control | null;
  pressing: Control | null;
  hover: Control | null;
  /** The hand is on `hover` by its pointer ray, not by touch. */
  byRay: boolean;
  /** The beam shown while the pointer ray is on a control. */
  beam: THREE.Line;
}

export class InteractionSystem {
  private readonly owner = new Map<THREE.Object3D, Control>();
  private readonly hitObjects: THREE.Object3D[] = [];
  private readonly raycaster = new THREE.Raycaster();
  private readonly hands: Record<Handedness, HandState> = {
    left: { held: null, pressing: null, hover: null, byRay: false, beam: beamLine() },
    right: { held: null, pressing: null, hover: null, byRay: false, beam: beamLine() },
  };
  /** Whether the pointer ray may be used (the app turns it off in the seat while she is moving). */
  rayOn = true;
  /** The press controls' parts, for the pointer ray. */
  private readonly pressHitObjects: THREE.Object3D[] = [];
  private readonly pointers: Record<Handedness, Pointer> = { left: { position: new THREE.Vector3() }, right: { position: new THREE.Vector3() } };
  /** Desktop: the mouse's hand (the left button; the app no longer gives the right one a hand: it looks round), which stays on what it took hold of. */
  private readonly desk: Record<Handedness, { held: Control | null; pressing: Control | null }> = { left: { held: null, pressing: null }, right: { held: null, pressing: null } };
  /** Desktop: the control W A S D work (the last one a hand went on). */
  private deskActive: Control | null = null;
  private deskHover: Control | null = null;
  private readonly deskPointers: Record<Handedness, Pointer> = { left: { position: new THREE.Vector3() }, right: { position: new THREE.Vector3() } };

  constructor(
    readonly controls: Control[],
    /** Where the controls' values go (the app points it at the frame's intents). */
    public emit: (channel: string, value: number) => void,
    private readonly pulse: (hand: Handedness, intensity: number, ms: number) => void,
  ) {
    for (const c of controls) {
      for (const o of c.hitObjects) {
        this.owner.set(o, c);
        this.hitObjects.push(o);
        if (c.kind === 'press') this.pressHitObjects.push(o);
      }
    }
  }

  private context(hand: Handedness | null): ControlContext {
    return {
      emit: (channel, value) => this.emit(channel, value),
      haptic: (i, ms) => {
        if (hand) this.pulse(hand, i, ms);
      },
    };
  }

  /** VR. Returns, per hand, whether its grip belongs to a control this frame. */
  updateXR(frames: Record<Handedness, HandFrame>): Record<Handedness, boolean> {
    const cfg = CONFIG.interaction;
    const busy = { left: false, right: false };
    for (const hand of ['left', 'right'] as const) {
      const f = frames[hand];
      const h = this.hands[hand];
      const p = this.pointers[hand];
      // Copied into the hand's own vector (a control may key its memory of the hand on the pointer).
      p.position.copy(f.grip);
      p.thumb = !!f.thumbDown;
      if (!f.tracked) {
        this.releaseHand(hand);
        continue;
      }
      if (h.held) {
        if (f.gripDown) h.held.grabMove(p);
        else {
          h.held.grabEnd(p);
          h.held = null;
        }
        busy[hand] = true;
        continue;
      }
      if (h.pressing && !f.triggerDown && !f.gripDown) {
        h.pressing.pressEnd();
        h.pressing = null;
      }
      let best: Control | null = null;
      let bestScore = 1;
      for (const c of this.controls) {
        if (!c.enabled) continue;
        if (c.kind === 'grab' && c.held && !c.multiGrab) continue;
        let s = c.distanceTo(f.grip) / (c.kind === 'grab' ? cfg.grabRadius : cfg.touchRadius);
        if (c.kind === 'press' && f.ray) s = Math.min(s, c.distanceTo(f.ray.origin) / cfg.touchRadius);
        if (s < bestScore) [best, bestScore] = [c, s];
      }
      // Nothing in the hand's reach: the pointer ray, for buttons and switches. It takes one
      // only while the trigger is let go (or was, when it took this one): see the header.
      let rayHit: THREE.Vector3 | null = null;
      const pull = f.trigger ?? (f.triggerDown ? 1 : 0);
      if (!best && f.ray && cfg.rayLength > 0 && this.rayOn && (pull < cfg.rayTriggerFree || h.byRay)) {
        this.raycaster.set(f.ray.origin, f.ray.direction);
        this.raycaster.far = cfg.rayLength;
        const hit = this.raycaster.intersectObjects(this.pressHitObjects, false).find((x) => this.owner.get(x.object)?.enabled);
        if (hit) {
          best = this.owner.get(hit.object) ?? null;
          rayHit = hit.point;
        }
      }
      this.showBeam(h, f.ray ?? null, rayHit);
      if (best !== h.hover) {
        if (best) this.pulse(hand, rayHit ? 0.06 : 0.12, 10); // touched (or pointed at) something
        h.hover = best;
      }
      h.byRay = !!rayHit;
      if (best?.kind === 'grab') {
        busy[hand] = true;
        if (f.gripPressed) {
          best.bind(this.context(hand));
          best.grabStart(p);
          h.held = best;
          this.pulse(hand, 0.4, 25);
        }
      } else if (best?.kind === 'press') {
        // (Pointing at a switch doesn't take the hand's grip: it can still shift or pull you.)
        if (!rayHit) busy[hand] = true;
        if ((f.triggerPressed || (f.gripPressed && !rayHit)) && !h.pressing) {
          best.bind(this.context(hand));
          best.pressStart();
          h.pressing = best;
        }
      }
    }
    this.refreshHover();
    return busy;
  }

  private showBeam(h: HandState, ray: THREE.Ray | null, hit: THREE.Vector3 | null): void {
    h.beam.visible = !!(ray && hit);
    if (!ray || !hit) return;
    const pos = h.beam.geometry.attributes.position as THREE.BufferAttribute;
    pos.setXYZ(0, ray.origin.x, ray.origin.y, ray.origin.z);
    pos.setXYZ(1, hit.x, hit.y, hit.z);
    pos.needsUpdate = true;
  }

  /** The pointer beams (add them to the scene once; they're in world coordinates). */
  get beams(): THREE.Line[] {
    return [this.hands.left.beam, this.hands.right.beam];
  }

  /** The control a VR hand is on (touching, pointing at, holding or pressing), or null. */
  onControl(hand: Handedness): Control | null {
    const h = this.hands[hand];
    return h.held ?? h.pressing ?? h.hover;
  }

  /** The hand is only pointing at a control with its beam (not touching, holding or pressing one). */
  pointing(hand: Handedness): boolean {
    const h = this.hands[hand];
    return h.byRay && !h.held && !h.pressing;
  }

  private releaseHand(hand: Handedness): void {
    const h = this.hands[hand];
    if (h.held) h.held.grabEnd(this.pointers[hand]);
    if (h.pressing) h.pressing.pressEnd();
    h.held = null;
    h.pressing = null;
    h.hover = null;
    h.byRay = false;
    h.beam.visible = false;
  }

  /** The control a VR hand is holding (grabbed and not let go), or null. */
  heldBy(hand: Handedness): Control | null {
    return this.hands[hand].held;
  }

  /** Let go of everything (leaving the seat). */
  releaseAll(): void {
    this.releaseHand('left');
    this.releaseHand('right');
    this.deskLetGoAll();
    for (const hand of ['left', 'right'] as const) {
      this.desk[hand].pressing?.pressEnd();
      this.desk[hand].pressing = null;
    }
    this.deskActive = null;
    this.deskHover = null;
    this.refreshHover();
  }

  /**
   * Desktop, with the screen-centre ray (docs/DESKTOP_PLAN.md, D1: sticky hands). Each mouse
   * button is a hand: click a lever, the gear lever or the wheel and that hand stays on it
   * (the mouse still looks round); click again to let go. W A S D (or the left stick) then work
   * the control the last hand went on (`keyWork`). A click on a switch or button presses it
   * while the button is held. Returns the control the keys work, if any.
   */
  updateDesktop(ray: THREE.Ray | null, buttons: Record<Handedness, { pressed: boolean; down: boolean }>, move: { x: number; y: number }, step: { x: number; y: number }, dt: number): Control | null {
    let hover: Control | null = null;
    if (ray) {
      this.raycaster.set(ray.origin, ray.direction);
      this.raycaster.far = CONFIG.interaction.desktopReach;
      const hit = this.raycaster.intersectObjects(this.hitObjects, false).find((x) => this.owner.get(x.object)?.enabled);
      hover = hit ? (this.owner.get(hit.object) ?? null) : null;
    }
    for (const hand of ['left', 'right'] as const) {
      const d = this.desk[hand];
      const b = buttons[hand];
      if (b.pressed) {
        // A click on what the hand holds lets go; on another lever or the wheel, the hand moves to it;
        // on a switch, it is pressed and the hand keeps hold (the other hand does it).
        const moveTo = d.held && hover && hover !== d.held && hover.kind === 'grab';
        // (A click on the very control the hand is on only lets go: without `was` the same click took hold of it again.)
        const was = d.held;
        if (d.held && (!hover || hover === d.held || moveTo)) this.deskLetGo(hand);
        if (d.held && hover?.kind === 'press' && !d.pressing) {
          hover.bind(this.context(null));
          hover.pressStart();
          d.pressing = hover;
        } else if (d.held) {
          /* holding still */
        } else if (hover?.kind === 'grab' && hover !== was && (!hover.held || hover.multiGrab)) {
          hover.bind(this.context(null));
          hover.held = true;
          hover.grabStart(this.deskPointers[hand]);
          d.held = hover;
          this.deskActive = hover;
        } else if (hover?.kind === 'press' && !d.pressing) {
          hover.bind(this.context(null));
          hover.pressStart();
          d.pressing = hover;
        }
      }
      if (d.pressing && !b.down) {
        d.pressing.pressEnd();
        d.pressing = null;
      }
    }
    if (this.deskActive && this.deskActive !== this.desk.left.held && this.deskActive !== this.desk.right.held) this.deskActive = this.desk.left.held ?? this.desk.right.held;
    this.deskActive?.keyWork(move, step, dt);
    this.deskHover = hover ?? this.deskActive;
    this.refreshHover();
    return this.deskActive;
  }

  /** Desktop: the mouse's movement (pixels) works the control the hand holds (the wheel, a lever). */
  deskNudge(dx: number, dy: number): void {
    const c = this.desk.left.held ?? this.desk.right.held;
    if (c && (dx || dy)) c.nudge(dx, dy);
  }

  /** Desktop: what each mouse hand holds. */
  deskHeld(hand: Handedness): Control | null {
    return this.desk[hand].held;
  }

  /** Desktop: let go of whatever the hands hold (Q, B). Returns whether they held anything. */
  deskLetGoAll(): boolean {
    const any = !!(this.desk.left.held || this.desk.right.held);
    this.deskLetGo('left');
    this.deskLetGo('right');
    return any;
  }

  private deskLetGo(hand: Handedness): void {
    const d = this.desk[hand];
    if (!d.held) return;
    const c = d.held;
    d.held = null;
    c.grabEnd(this.deskPointers[hand]);
    const other = this.desk[hand === 'left' ? 'right' : 'left'].held;
    c.held = other === c;
    if (this.deskActive === c && other !== c) this.deskActive = other;
  }

  /** The desktop reticle's control (lit), if any. */
  get desktopHover(): Control | null {
    return this.deskHover;
  }

  /** The label of what the desktop reticle is on, if anything. */
  get desktopHoverLabel(): string | null {
    return this.deskHover?.label ?? null;
  }

  private refreshHover(): void {
    const hovered = new Set<Control>();
    for (const h of Object.values(this.hands)) {
      if (h.hover) hovered.add(h.hover);
      if (h.held) hovered.add(h.held);
    }
    if (this.deskHover) hovered.add(this.deskHover);
    for (const d of Object.values(this.desk)) if (d.held) hovered.add(d.held);
    for (const c of this.controls) c.setHover(hovered.has(c));
  }
}

/** The pointer's beam: thin, pale blue, as Workboat World's (hidden until it's on something). */
function beamLine(): THREE.Line {
  const g = new THREE.BufferGeometry().setFromPoints([new THREE.Vector3(), new THREE.Vector3(0, 0, -1)]);
  const l = new THREE.Line(g, new THREE.LineBasicMaterial({ color: 0x9fe6ff, transparent: true, opacity: 0.8 }));
  l.frustumCulled = false;
  l.visible = false;
  l.name = 'pointerBeam';
  return l;
}
