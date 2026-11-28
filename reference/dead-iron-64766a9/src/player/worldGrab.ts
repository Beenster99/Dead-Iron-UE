import * as THREE from 'three';
import type { Handedness } from './xrInput';

/**
 * Grab-the-world (VR), from Workboat World's locomotion: squeeze a grip on a free hand and
 * pull, and you move with the hand, as if you had hold of the world: in all three directions,
 * so pulling down crouches you (to look under the truck) and up stands you tall again. With both hands,
 * pulling and twisting turns you about the point between them.
 *
 * This works out the move from the gripping hands, in whatever frame the player is moved in
 * (the world on foot; the truck's own frame in the seat, so the cab holds still under your
 * hand however she moves). Each hand is anchored where it took hold; every frame you are moved
 * by the anchor minus where the hand is now, which puts the hand back on its anchor (your
 * hands move with you). Whenever the set of gripping hands changes, every gripping hand is
 * anchored again, so letting go of one hand never jerks you.
 */
export interface GrabMove {
  /** Move the player by this (m, in the frame). */
  dx: number;
  dy: number;
  dz: number;
  /** Turn the player about the vertical through (pivotX, pivotZ) by this (rad, three.js's +Y). */
  turn: number;
  pivotX: number;
  pivotZ: number;
}

/** A plan-view heading for a vector, in three.js's sense of turning about +Y. */
const heading = (v: THREE.Vector3) => Math.atan2(v.x, v.z);
const wrapPi = (a: number) => Math.atan2(Math.sin(a), Math.cos(a));

export class WorldGrab {
  private anchors: Record<Handedness, THREE.Vector3 | null> = { left: null, right: null };
  private twoHandHeading = 0;
  /** True on the frame a hand takes hold (for a tick in the hand). */
  readonly started: Record<Handedness, boolean> = { left: false, right: false };

  /** Let go of everything (put somewhere else: boarding, getting off). */
  reset(): void {
    this.anchors = { left: null, right: null };
  }

  /** The gripping hands' positions in the frame (null: not gripping), and the move they make. */
  update(hands: Record<Handedness, THREE.Vector3 | null>): GrabMove {
    const out: GrabMove = { dx: 0, dy: 0, dz: 0, turn: 0, pivotX: 0, pivotZ: 0 };
    this.started.left = this.started.right = false;
    const changed = (['left', 'right'] as const).some((h) => !!hands[h] !== !!this.anchors[h]);
    if (changed) {
      for (const h of ['left', 'right'] as const) {
        if (hands[h] && !this.anchors[h]) this.started[h] = true;
        this.anchors[h] = hands[h] ? hands[h]!.clone() : null;
      }
      if (hands.left && hands.right) this.twoHandHeading = heading(hands.right.clone().sub(hands.left));
      return out;
    }
    const l = hands.left;
    const r = hands.right;
    if (l && r && this.anchors.left && this.anchors.right) {
      // Two hands: turn so the line between them keeps its heading, about their midpoint,
      // then move so the midpoint stays where it took hold.
      const now = heading(r.clone().sub(l));
      const mid = l.clone().add(r).multiplyScalar(0.5);
      out.turn = wrapPi(this.twoHandHeading - now);
      out.pivotX = mid.x;
      out.pivotZ = mid.z;
      const anchorMid = this.anchors.left.clone().add(this.anchors.right).multiplyScalar(0.5);
      out.dx = anchorMid.x - mid.x;
      out.dy = anchorMid.y - mid.y;
      out.dz = anchorMid.z - mid.z;
      return out;
    }
    for (const h of ['left', 'right'] as const) {
      const a = this.anchors[h];
      const c = hands[h];
      if (a && c) {
        out.dx += a.x - c.x;
        out.dy += a.y - c.y;
        out.dz += a.z - c.z;
      }
    }
    return out;
  }
}
