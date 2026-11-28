import * as THREE from 'three';
import { CONFIG } from '../config';
import type { Intent } from '../core/intents';
import type { Handedness } from '../player/xrInput';
import { designToWorld } from '../sim/vehicle';
import { isWorkCrane } from '../sim/workCrane';
import type { WorldState } from '../sim/world';
import { KELSO_HANDLE } from '../view/truck/kelso';
import type { ToolHand } from './toolkit';
import { len2 } from '../core/math';

/**
 * YOUR HANDS ON A WORKSHOP CRANE'S HANDLE (change set 222; sim/workCrane.ts, CONFIG.workCrane).
 * Desktop: look at her handle and hold the left click: you have hold of it, and as you walk and
 * turn she comes with you (her handle kept where it was in front of you); let go of the click to
 * let go. VR: grip her handle's bar with either hand and walk; let go of the grip to let go. Her
 * boom and chain are the four buttons on her mast (ordinary held buttons: the outside controls).
 */
export interface CraneFrame {
  state: WorldState;
  playerId: string;
  inXR: boolean;
  /** Your eyes and where you look (desktop). */
  eye: THREE.Vector3;
  look: THREE.Vector3;
  /** Where you stand. */
  feet: THREE.Vector3;
  hands: Record<Handedness, ToolHand>;
  /** VR: a hand already holding something else. */
  taken: Record<Handedness, boolean>;
  /** Desktop: the left button pressed this frame, and held. */
  click: boolean;
  held: boolean;
  /** Not behind what your look meets (app/sight.ts). */
  seen: (p: THREE.Vector3) => boolean;
}

const A = new THREE.Vector3();
const B = new THREE.Vector3();
const Q = new THREE.Vector3();

export class CraneHands {
  /** What a click would do (desktop), or what you are doing. */
  hint: string | null = null;
  /** The crane you have hold of, and by what. */
  private holding: { id: string; by: Handedness | 'desk'; dist: number } | null = null;

  constructor(private readonly send: (control: string, value: number, extra?: Partial<Intent>) => void) {}

  /** This hand (VR) holds a crane's handle. */
  busy(h: Handedness): boolean {
    return this.holding?.by === h;
  }

  /** Desktop: you are pushing one (the click is the crane's, and you walk at her pace). */
  get pushing(): boolean {
    return !!this.holding;
  }

  /** Her handle bar's two ends (world). */
  private bar(t: WorldState['trucks'][string]): [THREE.Vector3, THREE.Vector3] {
    const H = KELSO_HANDLE;
    A.set(...designToWorld(t, [-H.half, H.at[1], H.at[2]]));
    B.set(...designToWorld(t, [H.half, H.at[1], H.at[2]]));
    return [A.clone(), B.clone()];
  }

  /** Each frame on foot. Returns whether it used the desktop's click. */
  update(f: CraneFrame): boolean {
    this.hint = null;
    const W = CONFIG.workCrane;
    const cranes = Object.values(f.state.trucks).filter((t) => isWorkCrane(t) && len2(t.pos[0] - f.feet.x, t.pos[2] - f.feet.z) < 4);
    // ---- holding one: say where her handle is wanted, or let go ----
    if (this.holding) {
      const t = f.state.trucks[this.holding.id];
      const by = this.holding.by;
      const still = !!t && (by === 'desk' ? !f.inXR && f.held : f.inXR && f.hands[by].gripDown);
      if (!still) {
        if (t) this.send('cranePush', -1, { targetId: t.id });
        this.holding = null;
        return false;
      }
      let x: number;
      let z: number;
      if (by === 'desk') {
        // (Her handle kept in front of you as you walk and turn.)
        const fx = f.look.x;
        const fz = f.look.z;
        const n = len2(fx, fz) || 1;
        x = f.feet.x + (fx / n) * this.holding.dist;
        z = f.feet.z + (fz / n) * this.holding.dist;
      } else {
        x = f.hands[by].pos.x;
        z = f.hands[by].pos.z;
      }
      this.send('cranePush', 1, { targetId: t.id, args: [x, z] });
      this.hint = f.inXR ? null : 'Pushing the engine crane: walk and turn, she comes with you     let go of the click: let her stand';
      return true;
    }
    // ---- VR: a grip on her handle's bar takes it ----
    if (f.inXR) {
      for (const h of ['left', 'right'] as Handedness[]) {
        const hand = f.hands[h];
        if (!hand.tracked || !hand.gripPressed || f.taken[h]) continue;
        for (const t of cranes) {
          const [a, b] = this.bar(t);
          const line = new THREE.Line3(a, b);
          line.closestPointToPoint(hand.pos, true, Q);
          if (Q.distanceTo(hand.pos) > 0.14) continue;
          this.holding = { id: t.id, by: h, dist: 0 };
          hand.gripPressed = false;
          this.send('cranePush', 1, { targetId: t.id, args: [hand.pos.x, hand.pos.z] });
          return false;
        }
      }
      return false;
    }
    // ---- desktop: her handle looked at ----
    let best: { id: string; d: number } | null = null;
    const ray = new THREE.Ray(f.eye, f.look);
    for (const t of cranes) {
      const [a, b] = this.bar(t);
      const onRay = new THREE.Vector3();
      const onBar = new THREE.Vector3();
      const gap = Math.sqrt(ray.distanceSqToSegment(a, b, onRay, onBar));
      const far = onRay.distanceTo(f.eye);
      if (gap > 0.12 || far > 2.2 || !f.seen(onBar)) continue;
      if (!best || far < best.d) best = { id: t.id, d: far };
    }
    if (!best) return false;
    this.hint = 'Hold left click: take her handle and push her (walk and turn)';
    if (!f.click) return false;
    const t = f.state.trucks[best.id];
    const h = designToWorld(t, W.handle);
    this.holding = { id: t.id, by: 'desk', dist: Math.max(0.45, Math.min(1.1, len2(h[0] - f.feet.x, h[2] - f.feet.z))) };
    this.send('cranePush', 1, { targetId: t.id, args: [h[0], h[2]] });
    return true;
  }
}
