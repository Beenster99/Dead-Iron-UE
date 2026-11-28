import { CONFIG } from '../config';
import type { Vec3 } from '../core/math';
import { len2, len3 } from '../core/math';

/**
 * ONE WAY TO RIG, the aiming (docs/RESCUE_KIT_EASE_PLAN.md K1). Every end you carry (a strap's
 * loop, a rope's end, a wheel strap, a hand winch's hook) goes on the place it is aimed at: the
 * place within a cone round the way you look (or the reticle), the one at the smallest angle,
 * never a ball round the hand. Pure, so the choice is tested in Node (tests/rigAim.test.ts).
 */
export interface AimTarget {
  id: string;
  at: Vec3;
  /** What it is, as the hint says it: "the tree, 6 m". */
  name: string;
}

export interface Aim {
  target: AimTarget;
  /** Degrees off the way you look. */
  deg: number;
  /** Metres from the eye. */
  d: number;
}

const dist = (a: Vec3, b: Vec3): number => len3(a[0] - b[0], a[1] - b[1], a[2] - b[2]);

/**
 * The target a carried end goes on now: within `reach` m of the eye and `cone` degrees of the
 * look, the one closest to the middle of the look; null if none. `seen` says whether a point is
 * in sight (not behind a wall or a truck's body), so nothing behind what you look at is chosen.
 */
export function aimPick(
  targets: readonly AimTarget[],
  eye: Vec3,
  look: Vec3,
  reach: number = CONFIG.kit.aim.reach,
  cone: number = CONFIG.kit.aim.cone,
  seen: (p: Vec3) => boolean = () => true,
): Aim | null {
  const L = len3(look[0], look[1], look[2]) || 1;
  let best: Aim | null = null;
  for (const t of targets) {
    const d = dist(t.at, eye);
    if (d > reach || d < 1e-6 || !seen(t.at)) continue;
    const v = [(t.at[0] - eye[0]) / d, (t.at[1] - eye[1]) / d, (t.at[2] - eye[2]) / d];
    const cos = Math.max(-1, Math.min(1, (v[0] * look[0] + v[1] * look[1] + v[2] * look[2]) / L));
    const deg = (Math.acos(cos) * 180) / Math.PI;
    if (deg > cone) continue;
    if (!best || deg < best.deg) best = { target: t, deg, d };
  }
  return best;
}

/**
 * The places a carried end could go, nearest first, within `reach` m of the eye, whatever the
 * look (so each can be ringed faintly, and the one picked bright). At most `CONFIG.kit.aim.rings`.
 */
export function candidates(targets: readonly AimTarget[], eye: Vec3, reach: number = CONFIG.kit.aim.reach): AimTarget[] {
  return targets
    .map((t) => ({ t, d: dist(t.at, eye) }))
    .filter((o) => o.d <= reach)
    .sort((a, b) => a.d - b.d)
    .slice(0, CONFIG.kit.aim.rings)
    .map((o) => o.t);
}

/** "the tree, 6 m": how a place reads in the hint, with its distance from you. */
export function named(what: string, eye: Vec3, at: Vec3): string {
  return `${what}, ${Math.round(dist(at, eye))} m`;
}

/** A vector in a truck's design frame turned into the world by her quaternion [x, y, z, w]. */
function turn(q: readonly number[], v: Vec3): Vec3 {
  const [x, y, z, w] = q;
  // (v + 2w(u x v) + 2u x (u x v), u = (x, y, z).)
  const cx = y * v[2] - z * v[1];
  const cy = z * v[0] - x * v[2];
  const cz = x * v[1] - y * v[0];
  return [v[0] + 2 * (w * cx + y * cz - z * cy), v[1] + 2 * (w * cy + z * cx - x * cz), v[2] + 2 * (w * cz + x * cy - y * cx)];
}

/**
 * WHICH TREE (docs/RESCUE_KIT_EASE_PLAN.md K3): the way she must come out, flat on the ground.
 * On her side (her right axis more than `rolled` degrees off level): the way her underside faces,
 * the side to pull from to right her. Otherwise: ahead of her nose, to winch her out forward.
 */
export function wayOut(quat: readonly number[], rolled = 45): [number, number] {
  const right = turn(quat, [1, 0, 0]);
  if (Math.abs((Math.asin(Math.max(-1, Math.min(1, right[1]))) * 180) / Math.PI) > rolled) {
    const down = turn(quat, [0, -1, 0]);
    const l = len2(down[0], down[2]) || 1;
    return [down[0] / l, down[2] / l];
  }
  const fwd = turn(quat, [0, 0, -1]);
  const l = len2(fwd[0], fwd[2]) || 1;
  return [fwd[0] / l, fwd[2] / l];
}

/**
 * The tree (or post) most in line with the way she must come out (`wayOut`), from her middle:
 * within `reach` m of her and `cone` degrees of that way; the one most in line, then the nearer.
 * Null if none is. (Before, the guide ringed the tree nearest you, wherever it stood.)
 */
export function inLine(trees: readonly { id: string; at: Vec3 }[], from: [number, number], way: [number, number], reach: number, cone = 60): { id: string; at: Vec3 } | null {
  let best: { t: { id: string; at: Vec3 }; deg: number; d: number } | null = null;
  for (const t of trees) {
    const dx = t.at[0] - from[0];
    const dz = t.at[2] - from[1];
    const d = len2(dx, dz);
    if (d > reach || d < 0.5) continue;
    const deg = (Math.acos(Math.max(-1, Math.min(1, (dx * way[0] + dz * way[1]) / d))) * 180) / Math.PI;
    if (deg > cone) continue;
    // (Within 5 degrees of each other counts as as much in line: then the nearer.)
    if (!best || deg < best.deg - 5 || (Math.abs(deg - best.deg) <= 5 && d < best.d)) best = { t, deg, d };
  }
  return best?.t ?? null;
}
