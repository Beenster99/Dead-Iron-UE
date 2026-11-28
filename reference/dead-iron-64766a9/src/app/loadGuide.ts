import * as THREE from 'three';
import type { Handedness } from '../player/xrInput';
import type { WorldState } from '../sim/world';

/**
 * GUIDING A CRANE'S LOAD BY HAND (run 2, P7; sim/hoist.ts `guideLoad`, intent `guide`): the
 * second player's job in an engine swap. A load hung on a wrecker's hook swings; a hand on it
 * steadies it and walks it over to where it is to go down, as a mechanic steers an engine onto
 * its mounts while the crane's operator lets it down.
 *
 *   VR       an empty hand's grip on the load (within `reach` of it) takes hold: it is then
 *            pushed toward where your hand goes, for as long as the grip is held.
 *   desktop  look at the load and hold the left button: it is pushed toward where you look (at
 *            the distance it was when you took hold), so moving the mouse walks it about.
 *
 * The push is a person's (CONFIG.hoist.guideMost): it guides, it does not lift.
 */
const REACH = 0.45;
/** How far off a load is taken hold of on desktop (m), and how near the look must pass its middle. */
const DESK_REACH = 4.5;
const DESK_NEAR = 0.5;

interface Load {
  crane: string;
  /** Its eye (where the hook is) and its middle (half its height below the eye). */
  eye: THREE.Vector3;
  middle: THREE.Vector3;
}

export class LoadGuide {
  private desk: { crane: string; dist: number; off: THREE.Vector3 } | null = null;
  private vr: Partial<Record<Handedness, { crane: string; off: THREE.Vector3 }>> = {};
  /** What a click would do (desktop), for the line at the foot of the screen. */
  hint: string | null = null;

  constructor(private readonly send: (control: string, value: number, extra: { targetId?: string; args?: number[] }) => void) {}

  private loads(s: WorldState): Load[] {
    const out: Load[] = [];
    for (const t of Object.values(s.trucks)) {
      const L = t.winch.load;
      // (Only one hanging: one resting is the hook's, to be taken off it.)
      if (!L || L.rest) continue;
      const eye = new THREE.Vector3(...L.pos);
      out.push({ crane: t.id, eye, middle: eye.clone().add(new THREE.Vector3(0, -L.drop / 2, 0)) });
    }
    return out;
  }

  /** Whether a hand (VR) or the click (desktop) is on a load now. */
  busy(h?: Handedness): boolean {
    return h ? !!this.vr[h] : !!this.desk;
  }

  /**
   * Desktop, each frame: `eye` and `look` the camera's, `pressed` the left button went down this
   * frame, `down` it is held, `free` nothing else wants the click. Returns whether it used the click.
   */
  updateDesk(s: WorldState, eye: THREE.Vector3, look: THREE.Vector3, pressed: boolean, down: boolean, free: boolean): boolean {
    this.hint = null;
    if (this.desk) {
      const L = s.trucks[this.desk.crane]?.winch.load;
      if (!down || !L) {
        this.desk = null;
        return false;
      }
      const to = eye.clone().addScaledVector(look, this.desk.dist).add(this.desk.off);
      this.send('guide', 1, { targetId: this.desk.crane, args: [to.x, to.y, to.z] });
      this.hint = 'Guiding the load: move the mouse to walk it about  ·  let go of the button to leave it';
      return true;
    }
    if (!free) return false;
    // The load looked at: the look passes near its middle, within reach.
    let best: { load: Load; along: number } | null = null;
    for (const l of this.loads(s)) {
      const to = l.middle.clone().sub(eye);
      const along = to.dot(look);
      if (along < 0.3 || along > DESK_REACH) continue;
      const off = to.clone().addScaledVector(look, -along).length();
      if (off < DESK_NEAR && (!best || along < best.along)) best = { load: l, along };
    }
    if (!best) return false;
    this.hint = 'Hold left click: take hold of the load and guide it';
    if (!pressed) return false;
    const at = eye.clone().addScaledVector(look, best.along);
    this.desk = { crane: best.load.crane, dist: best.along, off: best.load.eye.clone().sub(at) };
    return true;
  }

  /**
   * VR, each frame: each hand's place, its grip held and pressed this frame, and whether it is
   * free (holding nothing else). Returns the hands it has (their grips are the load's).
   */
  updateXR(s: WorldState, hands: Record<Handedness, { tracked: boolean; pos: THREE.Vector3; gripDown: boolean; gripPressed: boolean; free: boolean }>): Handedness[] {
    const used: Handedness[] = [];
    const loads = this.loads(s);
    for (const h of ['left', 'right'] as Handedness[]) {
      const hand = hands[h];
      const held = this.vr[h];
      if (held) {
        const L = s.trucks[held.crane]?.winch.load;
        if (!hand.tracked || !hand.gripDown || !L) {
          delete this.vr[h];
          continue;
        }
        const to = hand.pos.clone().add(held.off);
        this.send('guide', 1, { targetId: held.crane, args: [to.x, to.y, to.z] });
        used.push(h);
        continue;
      }
      if (!hand.tracked || !hand.gripPressed || !hand.free) continue;
      const near = loads.find((l) => l.middle.distanceTo(hand.pos) < REACH + 0.25 || l.eye.distanceTo(hand.pos) < REACH);
      if (!near) continue;
      this.vr[h] = { crane: near.crane, off: near.eye.clone().sub(hand.pos) };
      used.push(h);
    }
    return used;
  }
}
