import { keyName } from '../core/keybindings';
import * as THREE from 'three';
import { sight } from './sight';
import { heldPose } from './heldPose';
import { CONFIG } from '../config';
import type { Intent } from '../core/intents';
import type { Handedness } from '../player/xrInput';
import { specOf } from '../sim/specs';
import { blockAt, boardLength, carriesKit, isBoard } from '../sim/kit';
import { aimPick, candidates, named, type AimTarget } from '../sim/rigAim';
import { lashPoints } from '../sim/lash';
import { bagMouth, bagSection, tailpipe } from '../sim/liftBag';
import { anchorById, anchorPoint, anchorsNear } from '../sim/terrain';
import { designToWorld, towPoints, wheelMountsDesign } from '../sim/vehicle';
import type { Vec3 } from '../core/math';
import type { KitPiece, TruckState, WorldState } from '../sim/world';
import type { KitView } from '../view/kitView';
import { kitPlace } from '../view/kitHolders';
import type { ToolHand } from './toolkit';
import { len2 } from '../core/math';

/**
 * The recovery kit in your hands (sim/kit.ts has the rules; view/kitView.ts the shapes).
 *
 * VR
 *   - Take a plank or the shovel with a grip, off the truck or up off the ground. It stays
 *     in the hand while the grip is held. A plank points the way the hand does; a second
 *     hand's grip on it steers it (it then lies along the line between your hands).
 *   - Let go of a plank and it lies on the ground under it, along the way it pointed. Let go
 *     near a wheel, it is wedged against that tyre in line with the truck (the pale plank
 *     shows where it will lie). Let go at the truck's kit, it is stowed.
 *   - The shovel: blade to the ground and the trigger takes a spadeful; the trigger again
 *     throws it the way the shovel points (further the higher it points).
 *   - The strap and block: the trigger with it at a tree or a post puts it round it (letting
 *     go never attaches anything: it is stowed at the truck or lies on the ground). (The winch
 *     cable is passed through the block with the hook in your hand: the app's hook code.)
 *   - A wheel strap: the trigger with it at a wheel of a truck on a deck straps that wheel.
 *   - The rope: with it in your hand, the trigger at a truck's front or rear tow hook puts an
 *     end on; carry the other end to another truck's and the trigger again.
 *   - The hand winch (sim/handWinch.ts): with it in your hand, the trigger at a tree or post
 *     slings it round it; carry its hook to any of a truck's tow points (her roof rails too) and
 *     the trigger hooks it on. Grip a lever's end and swing it to and fro: the long lever draws
 *     the wire in, the short one lets it out. Grip the hook to take it off again.
 *   - A drive-up ramp (change set 229): held as a plank, it rises the way the hand points. Let go
 *     near a wheel, it lies in line with her on that side of the tyre: pointing away from the wheel,
 *     its toe at the tyre, to drive up; pointing at the wheel, its tall end against the tyre, a chock
 *     (the pale ramp shows which).
 * Desktop
 *   - A drive-up ramp: it rises the way you look; R turns it end for end; near a wheel the hint
 *     says which it will be (to drive up, or a chock) and the click lays it there.
 *   - Click a piece to take it. Holding a plank: click lays it where the pale plank shows
 *     (look near a wheel to wedge it there); look at the truck's kit and click to stow it.
 *   - Carrying any piece, its place on the nearest truck is ringed (and a plank's shown as a
 *     pale plank, CONFIG.kit.home): the ring turns green when letting go (VR) or a click
 *     (desktop) would put it back there.
 *   - The shovel: click the ground near you to dig, click again to throw the spadeful where
 *     you look. Q puts either down at your feet.
 *   - The strap: look at a tree or a post and click. The rope: look at a tow hook and click,
 *     then at another truck's.
 *   - The hand winch: let go looking at a tree or post to sling it; then click a tow point to
 *     hook on (Q takes it off the tree). Hold left click on a lever to work it.
 *
 * This decides only where a piece is and when it is used. Whether a truck comes free is
 * the truck's own model's business.
 */
const K = CONFIG.kit;
const P = K.plank;
const HANDS: Handedness[] = ['left', 'right'];
const NAMES = { plank: 'plank', shovel: 'shovel', strap: 'strap and block', rope: 'rope', lash: 'wheel strap', puller: 'hand winch', bag: 'lifting bag', ramp: 'ramp' } as const;
const RP = CONFIG.kit.ramp;
const W = CONFIG.kit.puller;
const BG = CONFIG.kit.bag;
/** How far out from its tree a slung hand winch's body is drawn (m, to its middle). */
const BODY_OUT = 0.7;

export interface KitFrame {
  state: WorldState;
  playerId: string;
  inXR: boolean;
  camera: THREE.Camera;
  hands: Record<Handedness, ToolHand>;
  /** VR: this hand is busy with something else (a tool, the hook, a control). */
  taken: Record<Handedness, boolean>;
  /** Desktop: the left button went down this frame; Q; and whether the hands are free for the kit (no tool or hook carried). */
  click: boolean;
  /**
   * Desktop and a controller on foot (owner, 21 Nov 2026: "hold down the mouse to grab things
   * and let go to drop"): `click` is the left button (a controller's RT) pressed, which grabs;
   * `drop` that button let go, which puts down what is carried, as the old second click did.
   */
  drop?: boolean;
  /** The right button (a controller's A) pressed: use what is carried (the shovel digs). */
  use?: boolean;
  /** Desktop: R, turn what is carried end for end (a drive-up ramp), as R turns a part you carry. */
  turn?: boolean;
  /** Desktop: the left button is down now (a hand winch's lever is worked while it is held). */
  held?: boolean;
  putDown: boolean;
  /** Desktop: Q (not the right click): put what you carry back on the truck beside you, if one is (CONFIG.kit.list). */
  putBack?: boolean;
  free: boolean;
  /** A truck's design frame as drawn (null: she is not drawn), and the ground's surface as it is now. */
  designOf: (id: string) => THREE.Object3D | null;
  surface: (x: number, z: number) => number;
}

const v = new THREE.Vector3();

/** A truck's heading (rad about the upright; 0 faces north, -z). */
function headingOf(t: TruckState): number {
  const [x, y, z, w] = t.quat;
  return Math.atan2(2 * (x * z + w * y), 1 - 2 * (x * x + y * y));
}

export class KitHands {
  /** What a click would do now (desktop), for the prompt line. */
  hint: string | null = null;
  private readonly claimed: Record<Handedness, boolean> = { left: false, right: false };
  /** Where the pieces in my own hands are this frame (world). */
  private readonly mine = new Map<string, { pos: THREE.Vector3; quat: THREE.Quaternion }>();
  /**
   * Slung hand winches as last drawn (world): each lever's pivot and handle, the way toward the
   * hook (`fwd`) and up from its body (`up`): for a hand to find a lever and swing it.
   */
  private readonly winches = new Map<string, { body: THREE.Vector3; fwd: THREE.Vector3; up: THREE.Vector3; pivot: Record<'in' | 'out', THREE.Vector3>; handle: Record<'in' | 'out', THREE.Vector3> }>();
  /** Each slung winch's levers' swing as this player sees them (rad; only drawn, each player's own). */
  private readonly swingOf = new Map<string, { in: number; out: number }>();
  /** VR: the lever each hand is swinging, and which side of upright it was last past (a swing to the other side is a stroke). */
  private readonly working: Record<Handedness, { id: string; lever: 'in' | 'out'; side: number } | null> = { left: null, right: null };
  /** Desktop: the lever held under the left button, and when its next swing is due (s). */
  private deskWork: { id: string; lever: 'in' | 'out'; next: number; way?: number } | null = null;
  /** Desktop: the drive-up ramp in hand turned end for end (the right button), so it rises toward you. */
  private rampTurned = false;

  /**
   * VR: her kit shown in a row under the backpack's ring (CONFIG.kit.list; app/toolkit.ts `ringRow`):
   * by piece, where it is drawn (small: `ringScale`) and grabbed from, and which way the ring faces.
   * Only this player's drawing: in the world the piece is still on her.
   */
  private ring = new Map<string, THREE.Vector3>();
  /** This frame's rig targets for the piece in hand: all of them, and which one the aim picks (K1). */
  private aimRings: { targets: AimTarget[]; chosen: string | null } | null = null;
  /** The target the aim picked last frame (so the VR buzz comes once, when it changes). */
  private aimed: string | null = null;
  private ringYaw = 0;
  /** A piece was taken from the ring this frame (the app shuts the ring). */
  tookFromRing = false;

  setRing(ring: Map<string, THREE.Vector3>, yaw: number): void {
    this.ring = ring;
    this.ringYaw = yaw;
  }

  constructor(
    private readonly view: KitView,
    private readonly send: (control: string, value: number, extra?: Partial<Intent>) => void,
    private readonly pulse: (hand: Handedness, intensity: number, ms: number) => void,
  ) {}

  private held(f: { state: WorldState; playerId: string }, hand?: number): KitPiece | null {
    for (const k of Object.values(f.state.kit ?? {})) if (k.place === 'held' && k.holder === f.playerId && (hand === undefined || k.hand === hand)) return k;
    return null;
  }

  /** You are carrying a piece of the kit (desktop: nothing else is worked meanwhile). */
  holding(f: { state: WorldState; playerId: string }): boolean {
    return !!this.held(f);
  }

  /** Desktop: where the thing carried is (world), for the elastic hand to hold it (App); null if nothing. */
  handPoint(f: { state: WorldState; playerId: string }, out: THREE.Vector3): THREE.Vector3 | null {
    // (Working a hand winch's lever: the hand on its end.)
    const lever = this.deskWork ? this.winches.get(this.deskWork.id)?.handle[this.deskWork.lever] : null;
    if (lever) return out.copy(lever);
    const k = this.held(f);
    const at = k ? this.mine.get(k.id) : null;
    return at ? out.copy(at.pos) : null;
  }

  /** A VR hand holds a piece, or its grip was the kit's this press. */
  busy(f: { state: WorldState; playerId: string }, h: Handedness): boolean {
    return this.claimed[h] || !!this.working[h] || !!this.held(f, h === 'left' ? 0 : 1);
  }

  /** Let go of a piece, not at a truck or an anchor: on the ground where it is (owner, 21 Nov 2026: "put things down anywhere"; the shelves take one back only when it is put on them: app/shelves.ts). */
  private layDown(k: KitPiece, x: number, z: number, yaw: number, wedged = false): void {
    void wedged;
    this.send('kitLay', 1, { ref: k.id, args: [x, z, yaw] });
  }

  /** Whether a grip pressed with the hand here would be the kit's (so it must not pull you along). */
  wants(f: { state: WorldState; playerId: string; designOf: KitFrame['designOf']; surface: KitFrame['surface'] }, h: Handedness, pos: THREE.Vector3): boolean {
    return this.busy(f, h) || !!this.nearest(f, pos, K.reach) || !!this.leverNear(f.state, pos);
  }

  /** The slung, rigged hand winch's lever handle within a VR hand's reach of `p`, if any. */
  private leverNear(state: WorldState, p: THREE.Vector3): { id: string; lever: 'in' | 'out' } | null {
    let best: { id: string; lever: 'in' | 'out' } | null = null;
    let bestD: number = W.grab;
    for (const [id, w] of this.winches) {
      if (state.kit[id]?.place !== 'rigged') continue;
      for (const lever of ['in', 'out'] as const) {
        const d = w.handle[lever].distanceTo(p);
        if (d < bestD) [best, bestD] = [{ id, lever }, d];
      }
    }
    return best;
  }

  /** A lever's swing from upright (rad, positive toward the hook) for a hand at `p`, within its travel. */
  private swingAt(id: string, lever: 'in' | 'out', p: THREE.Vector3): number {
    const w = this.winches.get(id);
    if (!w) return 0;
    const r = v.subVectors(p, w.pivot[lever]);
    return Math.max(-W.swing, Math.min(W.swing, Math.atan2(r.dot(w.fwd), Math.max(0.02, r.dot(w.up)))));
  }

  /** The lever's swing has gone to `angle`: a stroke each time it passes `strokeAt` on the side it was not last past. Returns whether one was made. */
  private swungTo(id: string, lever: 'in' | 'out', angle: number, last: { side: number }): boolean {
    const sw = this.swingOf.get(id) ?? { in: 0, out: 0 };
    sw[lever] = angle;
    this.swingOf.set(id, sw);
    const side = angle > W.strokeAt ? 1 : angle < -W.strokeAt ? -1 : 0;
    if (!side || side === last.side) return false;
    const stroke = last.side !== 0;
    last.side = side;
    if (stroke) this.send('haul', lever === 'in' ? 1 : -1, { ref: id });
    return stroke;
  }

  /** Every truck's tailpipe within a lifting bag's hose of its mouth (a bag lying with its hose in hand). */
  private tailpipes(state: WorldState, k: KitPiece): { truck: string; at: THREE.Vector3 }[] {
    const m = new THREE.Vector3(...bagMouth(k));
    const out: { truck: string; at: THREE.Vector3 }[] = [];
    for (const t of Object.values(state.trucks)) {
      if (t.carried || len2(t.pos[0] - m.x, t.pos[2] - m.z) > BG.hose + 8) continue;
      const at = new THREE.Vector3(...tailpipe(t));
      if (at.distanceTo(m) <= BG.hose) out.push({ truck: t.id, at });
    }
    return out;
  }

  /** Every truck's tow points a hand winch's hook may go on (her own, not a part's lifting eye), near `p`. */
  private pullerPoints(state: WorldState, p: THREE.Vector3): { id: string; at: THREE.Vector3 }[] {
    const out: { id: string; at: THREE.Vector3 }[] = [];
    for (const t of Object.values(state.trucks)) {
      if (t.carried || len2(t.pos[0] - p.x, t.pos[2] - p.z) > 14) continue;
      const own = specOf(t).towPoints as unknown as Record<string, unknown>;
      for (const h of towPoints(t)) if (h.id.split('/')[1] in own) out.push({ id: h.id, at: new THREE.Vector3(...h.at) });
    }
    return out;
  }

  /** Whether a tow point is within a slung hand winch's wire of its tree (sim/handWinch.ts `hookPuller`'s own test). */
  private inWireReach(k: KitPiece, at: THREE.Vector3): boolean {
    const anchor = k.anchor ? anchorById(k.anchor) : null;
    return !!anchor && at.distanceTo(new THREE.Vector3(...anchorPoint(anchor))) <= W.cable + 0.3;
  }

  /** A slung hand winch's anchor (world), its body's middle, and the way along it toward the hook at `hook`. */
  private winchLine(k: KitPiece, hook: THREE.Vector3): { a: THREE.Vector3; body: THREE.Vector3; u: THREE.Vector3 } | null {
    const anchor = k.anchor ? anchorById(k.anchor) : null;
    if (!anchor) return null;
    const a = new THREE.Vector3(...anchorPoint(anchor));
    const u = hook.clone().sub(a);
    if (u.lengthSq() < 1e-4) u.set(0, 0, -1);
    u.normalize();
    return { a, body: a.clone().addScaledVector(u, BODY_OUT), u };
  }

  // ---- where a piece is ----

  /** Where a plank with its middle at (x, z) along `yaw` lies: on the ground at its two ends. */
  private lie(f: { surface: KitFrame['surface'] }, x: number, z: number, yaw: number, sink: number, kind: KitPiece['kind'] = 'plank'): { pos: THREE.Vector3; pitch: number } {
    const ux = -Math.sin(yaw);
    const uz = -Math.cos(yaw);
    const len = boardLength(kind);
    const h = len / 2;
    const e0 = f.surface(x - ux * h, z - uz * h);
    const e1 = f.surface(x + ux * h, z + uz * h);
    // (A ramp's drawing stands on its feet: its origin is at the middle of its underside. A plank's is its middle.)
    const lift = kind === 'ramp' ? 0 : P.thick / 2;
    return { pos: new THREE.Vector3(x, Math.max((e0 + e1) / 2, f.surface(x, z) - 0.02) + lift - sink, z), pitch: Math.atan2(e1 - e0, len) };
  }

  /** Where a truck's kit is stowed (world): the planks' stack, the shovel. Null if she is not drawn. */
  private stowAt(f: { designOf: KitFrame['designOf']; state: WorldState }, truck: string, kind: KitPiece['kind'], slot = 0): { pos: THREE.Vector3; quat: THREE.Quaternion } | null {
    const design = f.designOf(truck);
    const t = f.state.trucks[truck];
    if (!design || !t) return null;
    // (Where she carries it, and its holder: view/kitHolders.ts `kitPlace`. A hand winch with no place of
    // her own by her strap's; a lifting bag ahead of it; drive-up ramps on her load floor.)
    const place = kitPlace(t.spec, kind);
    if (!place) return null;
    const s = place.at;
    const out = Math.sign(s[0]) || -1;
    const quat = design.getWorldQuaternion(new THREE.Quaternion());
    // (A lifting bag on her side lies along her, in its cradle: change set 270.)
    if (kind === 'bag' && place.along) quat.multiply(new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 1, 0), Math.PI / 2));
    // (Planks are carried on edge, two deep outward and then a second row above; or flat side by side on a roof rack.)
    const flat = specOf(t).kitFlat;
    // (The wheel straps hang in a row along the deck's side.)
    if (kind === 'lash') return { pos: design.localToWorld(new THREE.Vector3(s[0], s[1], s[2] + slot * 0.13)), quat };
    // (Drive-up ramps lie flat side by side on the floor, nested toe to toe in pairs: each turned to rise the other way.)
    if (kind === 'ramp') {
      if (slot % 2) quat.multiply(new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 1, 0), Math.PI));
      return { pos: design.localToWorld(new THREE.Vector3(s[0] - out * (slot % 2) * (RP.width + 0.02), s[1] + 0.005 + Math.floor(slot / 2) * (RP.height + RP.stop + 0.01), s[2])), quat };
    }
    if (kind === 'plank' && flat) return { pos: design.localToWorld(new THREE.Vector3(s[0] + slot * (P.width + 0.012), s[1], s[2])), quat };
    if (kind === 'plank') quat.multiply(new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 0, 1), Math.PI / 2));
    return { pos: design.localToWorld(new THREE.Vector3(s[0] + out * (slot % 2) * (P.thick + 0.006), s[1] + Math.floor(slot / 2) * (P.width + 0.012), s[2])), quat };
  }

  /** Where a piece that could be taken is (world): its middle, and for a plank its direction (to reach along it). */
  private where(f: { state: WorldState; designOf: KitFrame['designOf']; surface: KitFrame['surface'] }, k: KitPiece): { pos: THREE.Vector3; dir: THREE.Vector3; other?: THREE.Vector3 } | null {
    // A lifting bag lying on the ground: the bag itself, and its hose's end (at its mouth, or on the tailpipe it is on).
    if (k.kind === 'bag' && (k.place === 'laid' || k.place === 'rigged')) {
      const mid = new THREE.Vector3(k.at[0], f.surface(k.at[0], k.at[1]) + Math.max(0.08, (k.lift ?? 0) / 2), k.at[1]);
      const pipe = k.place === 'rigged' ? f.state.trucks[(k.ends[0] ?? '').split('/')[0]] : null;
      return { pos: mid, dir: new THREE.Vector3(Math.sin(k.yaw), 0, Math.cos(k.yaw)), other: new THREE.Vector3(...(pipe ? tailpipe(pipe) : bagMouth(k))) };
    }
    if (k.place === 'rigged' && k.kind === 'lash') {
      const p = this.lashAt(f.state, k.anchor);
      return p ? { pos: p, dir: new THREE.Vector3(0, 0, 1) } : null;
    }
    if (k.place === 'rigged') {
      // The strap: at its block. The rope: at either end (`other`: its second).
      if (k.kind === 'strap') {
        const b = blockAt(k);
        return b ? { pos: new THREE.Vector3(...b), dir: new THREE.Vector3(0, 0, 1) } : null;
      }
      // The hand winch: at its hook (taken, it comes off the truck), and at its body.
      if (k.kind === 'puller') {
        const hook = this.ropeEnds(f.state, k)[0];
        const line = hook ? this.winchLine(k, hook) : null;
        return hook && line ? { pos: hook, dir: new THREE.Vector3(0, 0, 1), other: line.body } : null;
      }
      const [a, b] = this.ropeEnds(f.state, k);
      return a && b ? { pos: a, dir: new THREE.Vector3(0, 0, 1), other: b } : null;
    }
    if (k.place === 'laid') return { pos: this.lie(f, k.at[0], k.at[1], k.yaw, k.sink, k.kind).pos, dir: new THREE.Vector3(-Math.sin(k.yaw), 0, -Math.cos(k.yaw)) };
    if (k.place === 'stowed') {
      const r = this.ring.get(k.id);
      if (r) return { pos: r.clone(), dir: new THREE.Vector3(Math.cos(this.ringYaw), 0, -Math.sin(this.ringYaw)) };
      const s = this.stowAt(f, k.on, k.kind, this.slot(f.state, k));
      return s ? { pos: s.pos, dir: new THREE.Vector3(0, 0, 1).applyQuaternion(s.quat) } : null;
    }
    return null;
  }

  /** Where a wheel strap's point (`truck-2/lash3`) is now (world), or null. */
  private lashAt(state: WorldState, ref: string | null): THREE.Vector3 | null {
    const t = ref ? state.trucks[ref.split('/')[0]] : null;
    const p = t ? lashPoints(t).find((o) => o.id === ref) : null;
    return p ? new THREE.Vector3(...p.at) : null;
  }

  /** The strapping points of every truck on a deck with no strap on them yet (where a held wheel strap can go). */
  private freeLashes(state: WorldState, near: THREE.Vector3): { id: string; at: THREE.Vector3 }[] {
    const used = new Set(Object.values(state.kit).filter((k) => k.kind === 'lash' && k.place === 'rigged').map((k) => k.anchor));
    const out: { id: string; at: THREE.Vector3 }[] = [];
    for (const t of Object.values(state.trucks)) {
      if (!t.carried || len2(t.pos[0] - near.x, t.pos[2] - near.z) > 14) continue;
      for (const p of lashPoints(t)) if (!used.has(p.id)) out.push({ id: p.id, at: new THREE.Vector3(...p.at) });
    }
    return out;
  }

  /** Where a rope's ends are hooked on (world): each a tow hook's place, or null. */
  private ropeEnds(state: WorldState, k: KitPiece): [THREE.Vector3 | null, THREE.Vector3 | null] {
    const at = (ref: string | null): THREE.Vector3 | null => {
      const t = ref ? state.trucks[ref.split('/')[0]] : null;
      const p = t ? towPoints(t).find((h) => h.id === ref) : null;
      return p ? new THREE.Vector3(...p.at) : null;
    };
    return [at(k.ends[0]), at(k.ends[1])];
  }

  /**
   * The places a carried end can go on now, each named for the hint (K1): trees and posts for a
   * strap or a hand winch not yet slung, tow hooks for a rope or a slung winch, a wheel on a deck
   * for a wheel strap. Nearest first is not needed here: the aim picks the one looked at.
   */
  private rigTargets(state: WorldState, k: KitPiece, eye: THREE.Vector3): AimTarget[] {
    const E: Vec3 = [eye.x, eye.y, eye.z];
    const hookName = (id: string): string => {
      const t = state.trucks[id.split('/')[0]];
      const who = t ? specOf(t).name : 'truck';
      return id.endsWith('/front') ? `the ${who}'s front tow hook` : `the ${who}'s rear tow hook`;
    };
    const tree = (a: { kind: string; at: THREE.Vector3; id: string }): AimTarget => ({ id: a.id, at: [a.at.x, a.at.y, a.at.z], name: named(a.kind === 'tree' ? 'the tree' : 'the post', E, [a.at.x, a.at.y, a.at.z]) });
    const hook = (o: { id: string; at: THREE.Vector3 }): AimTarget => ({ id: o.id, at: [o.at.x, o.at.y, o.at.z], name: named(hookName(o.id), E, [o.at.x, o.at.y, o.at.z]) });
    if (k.kind === 'strap') return k.health > 0 ? this.freeAnchors(state, eye).map(tree) : [];
    if (k.kind === 'lash') return this.freeLashes(state, eye).map((o) => ({ id: o.id, at: [o.at.x, o.at.y, o.at.z], name: named("the wheel on the deck", E, [o.at.x, o.at.y, o.at.z]) }));
    if (k.kind === 'rope') return this.towHooks(state).filter((o) => o.id.split('/')[0] !== k.ends[0]?.split('/')[0]).map(hook);
    if (k.kind === 'puller') {
      if (!k.anchor) return k.health > 0 ? this.freeAnchors(state, eye).map(tree) : [];
      return this.pullerPoints(state, eye).map((o) => ({ id: o.id, at: [o.at.x, o.at.y, o.at.z], name: named(hookName(o.id), E, [o.at.x, o.at.y, o.at.z]) }));
    }
    return [];
  }

  /** The ring each candidate place gets (faint) and the one the aim picks (bright), this frame: see `markNext`. */
  private aimFor(f: KitFrame, k: KitPiece | null, targets: AimTarget[], aim: { target: AimTarget } | null): void {
    if (!k) return;
    const eye = f.camera.getWorldPosition(new THREE.Vector3());
    this.aimRings = { targets: candidates(targets, [eye.x, eye.y, eye.z]), chosen: aim?.target.id ?? null };
    this.buzz(f, k, aim?.target.id ?? null);
  }

  /** Where the aim has picked for the piece in hand this frame (K1), or null: the rigging guide draws the line to it (K3). */
  aimedAt(): { id: string; at: Vec3 } | null {
    const r = this.aimRings as { targets: AimTarget[]; chosen: string | null } | null;
    const t = r?.chosen ? r.targets.find((o) => o.id === r.chosen) : null;
    return t ? { id: t.id, at: t.at } : null;
  }

  /** VR: a short buzz in the hand holding the piece, once, when the aim moves onto a place (K1). */
  private buzz(f: KitFrame, k: KitPiece, id: string | null): void {
    if (id === this.aimed) return;
    this.aimed = id;
    if (!id || !f.inXR) return;
    const h = HANDS.find((hh) => this.held(f, hh === 'left' ? 0 : 1) === k);
    if (h) this.pulse(h, 0.3, 20);
  }

  /** Every truck's front and rear tow hooks (where a rope's end goes). */
  private towHooks(state: WorldState): { id: string; at: THREE.Vector3 }[] {
    const out: { id: string; at: THREE.Vector3 }[] = [];
    for (const t of Object.values(state.trucks)) for (const h of towPoints(t)) if (h.id.endsWith('/front') || h.id.endsWith('/rear')) out.push({ id: h.id, at: new THREE.Vector3(...h.at) });
    return out;
  }

  /** The trees and posts with no strap on them yet (where the strap can go). */
  private freeAnchors(state: WorldState, near: THREE.Vector3): { id: string; kind: string; at: THREE.Vector3 }[] {
    const used = new Set(Object.values(state.kit).filter((k) => k.place === 'rigged' && k.anchor).map((k) => k.anchor));
    // (Every post and tree near you, the plantation's too.)
    return anchorsNear(near.x, near.z, CONFIG.kit.anchorNear).filter((a) => !used.has(a.id)).map((a) => ({ id: a.id, kind: a.kind, at: new THREE.Vector3(...anchorPoint(a)) }));
  }

  /** A stowed plank's place in its truck's stack. */
  private slot(state: WorldState, k: KitPiece): number {
    if (k.kind !== 'plank' && k.kind !== 'lash' && k.kind !== 'ramp') return 0;
    let n = 0;
    for (const o of Object.values(state.kit)) if (o !== k && o.kind === k.kind && o.place === 'stowed' && o.on === k.on && o.id < k.id) n++;
    return n;
  }

  /** How far `p` is from a piece: from anywhere along a plank, from a shovel's shaft. */
  private distance(at: { pos: THREE.Vector3; dir: THREE.Vector3; other?: THREE.Vector3 }, k: KitPiece, p: THREE.Vector3): number {
    // (One in the backpack's ring is small: by its middle.)
    if (this.ring.has(k.id)) return at.pos.distanceTo(p);
    if (k.kind === 'strap' || k.kind === 'rope' || k.kind === 'lash' || k.kind === 'puller' || k.kind === 'bag') return Math.min(at.pos.distanceTo(p), at.other ? at.other.distanceTo(p) : Infinity);
    const half = isBoard(k.kind) ? boardLength(k.kind) / 2 : K.shovel.blade / 2;
    const a = Math.max(-half, Math.min(half, v.subVectors(p, at.pos).dot(at.dir)));
    return v.copy(at.pos).addScaledVector(at.dir, a).distanceTo(p);
  }

  private nearest(f: { state: WorldState; designOf: KitFrame['designOf']; surface: KitFrame['surface'] }, p: THREE.Vector3, reach: number): KitPiece | null {
    let best: KitPiece | null = null;
    let bestD = reach;
    for (const k of Object.values(f.state.kit ?? {})) {
      const at = this.where(f, k);
      if (!at) continue;
      const d = this.distance(at, k, p);
      if (d < bestD) [best, bestD] = [k, d];
    }
    return best;
  }

  /**
   * Where a plank let go with its middle at (x, z) along `yaw` will lie: there; or, within
   * `snap` of a wheel, wedged against that tyre in line with the truck, on the side of the
   * wheel the plank is on.
   */
  private placement(f: { state: WorldState }, x: number, z: number, yaw: number, kind: KitPiece['kind'] = 'plank'): { x: number; z: number; yaw: number; wedged: boolean; chock?: boolean } {
    if (kind === 'ramp') return this.rampPlacement(f, x, z, yaw);
    let best: number = P.snap;
    let out = { x, z, yaw, wedged: false };
    for (const t of Object.values(f.state.trucks)) {
      if (t.carried || len2(t.pos[0] - x, t.pos[2] - z) > 12) continue;
      const head = headingOf(t);
      const fx = -Math.sin(head);
      const fz = -Math.cos(head);
      for (const m of wheelMountsDesign(specOf(t))) {
        const w = designToWorld(t, [m[0], 0, m[2]]);
        const d = len2(w[0] - x, w[2] - z);
        if (d >= best) continue;
        best = d;
        const side = (x - w[0]) * fx + (z - w[2]) * fz >= 0 ? 1 : -1;
        const off = side * (P.length / 2 - P.tuck);
        out = { x: w[0] + fx * off, z: w[2] + fz * off, yaw: head, wedged: true };
      }
    }
    return out;
  }

  /**
   * Where a drive-up ramp let go with its middle at (x, z), rising along `yaw`, will lie (change set
   * NEXT): there; or, within `snap` of a wheel, in line with her on the side of the wheel it is on,
   * turned to rise along her or against her, whichever is nearer the way it was pointed. Rising
   * away from the wheel, its toe is `toe` m off the tyre (to drive up); rising toward it, its tall
   * end just touches the tyre (`chock`).
   */
  private rampPlacement(f: { state: WorldState }, x: number, z: number, yaw: number): { x: number; z: number; yaw: number; wedged: boolean; chock: boolean } {
    let best: number = RP.snap;
    let out = { x, z, yaw, wedged: false, chock: false };
    for (const t of Object.values(f.state.trucks)) {
      if (t.carried || len2(t.pos[0] - x, t.pos[2] - z) > 12) continue;
      const head = headingOf(t);
      const fx = -Math.sin(head);
      const fz = -Math.cos(head);
      const R = specOf(t).wheel.radius;
      for (const m of wheelMountsDesign(specOf(t))) {
        const w = designToWorld(t, [m[0], 0, m[2]]);
        const d = len2(w[0] - x, w[2] - z);
        if (d >= best) continue;
        best = d;
        const side = (x - w[0]) * fx + (z - w[2]) * fz >= 0 ? 1 : -1;
        // (Pointed along her heading, or against it: whichever the hand, or the look, is nearer.)
        const along = Math.cos(yaw - head) >= 0 ? 1 : -1;
        const ry = along > 0 ? head : head + Math.PI;
        // Rising away from the wheel (the way it lies from the wheel): to drive up. Toward it: a chock.
        const chock = along !== side;
        const touch = Math.sqrt(Math.max(0, R * R - (R - RP.height - RP.stop) ** 2)) + 0.01;
        const off = side * ((chock ? touch : RP.toe) + RP.length / 2);
        out = { x: w[0] + fx * off, z: w[2] + fz * off, yaw: ry, wedged: true, chock };
      }
    }
    return out;
  }

  private showGhost(f: KitFrame, at: { x: number; z: number; yaw: number } | null, kind: KitPiece['kind'] = 'plank'): void {
    const g = this.view.ghost;
    g.visible = !!at;
    if (!at) return;
    this.view.ghostOf(kind);
    const l = this.lie(f, at.x, at.z, at.yaw, 0, kind);
    g.position.copy(l.pos);
    g.rotation.set(l.pitch, at.yaw, 0);
  }

  /** The trucks a piece can be stowed on, nearest first, with how far its stow place is from `p`. */
  private stowNear(f: KitFrame, kind: KitPiece['kind'], p: THREE.Vector3): { truck: string; pos: THREE.Vector3; quat: THREE.Quaternion; d: number } | null {
    let best: { truck: string; pos: THREE.Vector3; quat: THREE.Quaternion; d: number } | null = null;
    for (const t of Object.values(f.state.trucks)) {
      // (Only the players' own trucks carry kit. Until 18 Nov 2026 this skipped any truck with a
      // decay record, and the start trucks have had one since change set 62: nothing could be
      // put back on any truck, the owner's "not really clear where the click spot is".)
      if (!carriesKit(t.id)) continue;
      if (kind === 'lash' && !specOf(t).kitStow.lash) continue;
      const s = this.stowAt(f, t.id, kind);
      if (!s) continue;
      const d = s.pos.distanceTo(p);
      if (!best || d < best.d) best = { truck: t.id, pos: s.pos, quat: s.quat, d };
    }
    return best;
  }

  // ---- each frame on foot ----

  /** Works the kit from your hands. Returns whether the desktop's click was used. */
  update(f: KitFrame): boolean {
    this.aimRings = null;
    const used = this.work(f);
    this.markNext(f);
    // (Read through a local: TypeScript cannot see that `work` filled the field.)
    const rings = this.aimRings as { targets: AimTarget[]; chosen: string | null } | null;
    this.view.showCandidates(rings?.targets.map((t) => new THREE.Vector3(...t.at)) ?? [], rings ? rings.targets.findIndex((t) => t.id === rings.chosen) : -1, f.camera.getWorldPosition(new THREE.Vector3()));
    return used;
  }

  /**
   * THE NEXT STEP, MARKED (owner, 23 Nov 2026: the hand winch and the lifting bag "are not
   * intuitive to use": he could not find where to pick up the bag's hose, nor tell where the
   * winch would go). A small amber ring, seen through anything, on where the piece in your hand
   * goes next: a slung hand winch's hook, the nearest tow point within its wire; one not yet
   * slung, the nearest free tree or post; the bag's hose in hand, the nearest exhaust its hose
   * reaches. Empty-handed, near a bag lying with nothing on its hose: its hose's end, to take.
   * `CONFIG.kit.next`.
   */
  private markNext(f: KitFrame): void {
    const N = K.next;
    const me = f.inXR ? (f.hands.right.tracked ? f.hands.right.pos : f.hands.left.pos) : f.camera.getWorldPosition(new THREE.Vector3());
    let at: THREE.Vector3 | null = null;
    const nearest = (pts: THREE.Vector3[]): THREE.Vector3 | null => {
      let best: THREE.Vector3 | null = null;
      for (const p of pts) if (p.distanceTo(me) < N.near && (!best || p.distanceTo(me) < best.distanceTo(me))) best = p;
      return best;
    };
    const k = this.held(f);
    if (k?.kind === 'puller' && k.health > 0) {
      at = k.anchor
        ? nearest(this.pullerPoints(f.state, me).filter((o) => this.inWireReach(k, o.at)).map((o) => o.at))
        : nearest(this.freeAnchors(f.state, me).map((o) => o.at));
    } else if (k?.kind === 'bag' && k.down) {
      at = nearest(this.tailpipes(f.state, k).map((o) => o.at));
    } else if (!k) {
      at = nearest(Object.values(f.state.kit).filter((o) => o.kind === 'bag' && o.place === 'laid').map((o) => new THREE.Vector3(...bagMouth(o))));
    }
    this.view.showNext(at, me, performance.now() / 1000);
  }

  private work(f: KitFrame): boolean {
    this.hint = null;
    this.mine.clear();
    let used = false;
    let ghost: { x: number; z: number; yaw: number } | null = null;
    let ghostKind: KitPiece['kind'] = 'plank';
    // Where the piece in your hand goes back on her (ringed), and whether letting go or a click now would put it there.
    let home: { pos: THREE.Vector3; quat: THREE.Quaternion; plank: boolean; ready: boolean } | null = null;
    const H = K.home;
    const ring = (k: KitPiece, stow: ReturnType<KitHands['stowNear']>, ready: boolean): void => {
      // (Not a rope with an end on a truck: that comes off the hook first.)
      if (stow && stow.d < H.near && !(k.kind === 'rope' && k.ends[0]) && !(k.kind === 'puller' && k.anchor) && !(k.kind === 'bag' && k.down)) home = { pos: stow.pos, quat: stow.quat, plank: k.kind === 'plank', ready };
    };
    if (!f.state.kit) return false;
    const camPos = f.camera.getWorldPosition(new THREE.Vector3());
    const look = f.camera.getWorldDirection(new THREE.Vector3());
    const viewYaw = Math.atan2(-look.x, -look.z);

    if (f.inXR) {
      const turn = new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(1, 0, 0), (-CONFIG.avatar.handTurn.pitchDeg * Math.PI) / 180);
      for (const h of HANDS) {
        const hand = f.hands[h];
        const idx = h === 'left' ? 0 : 1;
        if (!hand.gripDown) {
          this.claimed[h] = false;
          this.working[h] = null;
        }
        if (!hand.tracked) continue;
        // Swinging a hand winch's lever: it follows the hand about its pivot.
        const work = this.working[h];
        if (work) {
          if (f.state.kit[work.id]?.place !== 'rigged') this.working[h] = null;
          else {
            if (this.swungTo(work.id, work.lever, this.swingAt(work.id, work.lever, hand.pos), work)) this.pulse(h, 0.45, 25);
            continue;
          }
        }
        const k = this.held(f, idx);
        if (!k) {
          if (hand.gripPressed && !f.taken[h]) {
            // (A hand winch's lever's end, before the piece it is on.)
            const lever = this.leverNear(f.state, hand.pos);
            if (lever) {
              this.working[h] = { ...lever, side: 0 };
              this.claimed[h] = true;
              this.pulse(h, 0.4, 30);
              continue;
            }
            const near = this.nearest(f, hand.pos, K.reach);
            if (near) {
              const at = this.where(f, near);
              // (A rigged rope is taken by the end you grip.)
              this.send('kitTake', idx, { ref: near.id, args: [at?.other && at.other.distanceTo(hand.pos) < at.pos.distanceTo(hand.pos) ? 1 : 0] });
              if (this.ring.has(near.id)) this.tookFromRing = true;
              this.claimed[h] = true;
              this.pulse(h, 0.5, 40);
            }
          }
          continue;
        }
        // In the hand: it points the way the hand does; a plank with the other hand's grip on it lies between the two hands.
        const quat = hand.quat.clone().multiply(turn);
        const axis = new THREE.Vector3(0, 0, -1).applyQuaternion(quat);
        const other = f.hands[h === 'left' ? 'right' : 'left'];
        if (k.kind === 'plank' && other.tracked && other.gripDown && !f.taken[h === 'left' ? 'right' : 'left'] && !this.held(f, 1 - idx)) {
          const to = v.subVectors(other.pos, hand.pos);
          const along = to.dot(axis);
          if (to.length() > 0.25 && to.length() < P.length / 2 + 0.2 && to.clone().addScaledVector(axis, -along).length() < 0.45) {
            axis.copy(to).normalize();
            quat.setFromUnitVectors(new THREE.Vector3(0, 0, -1), axis);
          }
        }
        this.mine.set(k.id, { pos: hand.pos.clone(), quat });
        const flat = len2(axis.x, axis.z);
        const yaw = flat > 0.3 ? Math.atan2(-axis.x, -axis.z) : viewYaw;
        if (!isBoard(k.kind)) {
          const stow = this.stowNear(f, k.kind, hand.pos);
          // (The strap let go by a tree goes round it, not back on her.)
          const byTree = k.kind === 'strap' && k.health > 0 && this.freeAnchors(f.state, hand.pos).some((a) => a.at.distanceTo(hand.pos) < K.strap.rigReach);
          ring(k, stow, !!stow && stow.d < K.stowReach && !byTree);
        }
        if (isBoard(k.kind)) {
          // (Held low it is for the ground, and a wheel near it; held up by the truck's rack it is stowed.)
          // (A ramp rises the way the hand points; near a wheel it is turned in line with her: app `rampPlacement`.)
          const low = hand.pos.y - f.surface(hand.pos.x, hand.pos.z) < 1.0;
          const at = low ? this.placement(f, hand.pos.x, hand.pos.z, yaw, k.kind) : { x: hand.pos.x, z: hand.pos.z, yaw, wedged: false };
          const stow = this.stowNear(f, k.kind, hand.pos);
          const stowing = !!stow && stow.d < K.stowReach && (!low || stow.d < H.close);
          ring(k, stow, stowing);
          if (!stowing) {
            ghost = at;
            ghostKind = k.kind;
          }
          if (!hand.gripDown) {
            if (stowing) this.send('kitStow', 1, { ref: k.id, targetId: stow!.truck });
            else this.layDown(k, at.x, at.z, at.yaw, at.wedged);
            this.pulse(h, 0.6, 50);
          }
        } else if (k.kind === 'strap') {
          // (Letting go never attaches anything: docs/RESCUE_KIT_EASE_PLAN.md 6.4. The trigger at a tree or post puts it round it.)
          if (!hand.gripDown) {
            // Let go: at the truck, stowed; else on the ground.
            const stow = this.stowNear(f, 'strap', hand.pos);
            if (stow && stow.d < K.stowReach) this.send('kitStow', 1, { ref: k.id, targetId: stow.truck });
            else this.layDown(k, hand.pos.x, hand.pos.z, yaw);
            this.pulse(h, 0.3, 30);
          } else if (hand.triggerPressed) {
            const anchor = this.freeAnchors(f.state, hand.pos).find((a) => a.at.distanceTo(hand.pos) < K.strap.rigReach);
            if (anchor && k.health > 0) {
              this.send('kitRig', 1, { ref: `${k.id}|${anchor.id}` });
              this.claimed[h] = true;
              this.pulse(h, 0.8, 60);
            }
          }
        } else if (k.kind === 'puller') {
          if (!hand.gripDown) {
            // Let go: at her kit, stowed (not while slung); anywhere else on the ground (slung, it comes off its tree).
            const stow = this.stowNear(f, 'puller', hand.pos);
            if (!k.anchor && stow && stow.d < K.stowReach) this.send('kitStow', 1, { ref: k.id, targetId: stow.truck });
            else this.layDown(k, hand.pos.x, hand.pos.z, yaw);
            this.pulse(h, 0.3, 30);
          } else if (hand.triggerPressed) {
            if (!k.anchor) {
              // The trigger at a tree or post: slung round it, its hook still in your hand.
              const anchor = this.freeAnchors(f.state, hand.pos).find((a) => a.at.distanceTo(hand.pos) < W.slingReach);
              if (anchor && k.health > 0) {
                this.send('pullerSling', 1, { ref: `${k.id}|${anchor.id}` });
                this.pulse(h, 0.8, 60);
              }
            } else {
              // The trigger at a truck's tow point: the hook goes on.
              const hook = this.pullerPoints(f.state, hand.pos).find((o) => o.at.distanceTo(hand.pos) < W.hookReach);
              if (hook && !this.inWireReach(k, hook.at)) this.pulse(h, 0.2, 20);
              else if (hook) {
                this.send('pullerHook', 1, { ref: `${k.id}|${hook.id}` });
                this.claimed[h] = true;
                this.pulse(h, 0.8, 60);
              }
            }
          }
        } else if (k.kind === 'bag') {
          if (!hand.gripDown) {
            // Let go: its hose in hand, the hose is dropped (the bag lies where it is); the bag, at her kit stowed, else laid flat under the hand, along it.
            const stow = this.stowNear(f, 'bag', hand.pos);
            if (k.down) this.send('kitLay', 1, { ref: k.id, args: [k.at[0], k.at[1], k.yaw] });
            else if (stow && stow.d < K.stowReach) this.send('kitStow', 1, { ref: k.id, targetId: stow.truck });
            else this.send('kitLay', 1, { ref: k.id, args: [hand.pos.x, hand.pos.z, yaw] });
            this.pulse(h, 0.3, 30);
          } else if (k.down && hand.triggerPressed) {
            // The trigger at a tailpipe: the hose goes on.
            const pipe = this.tailpipes(f.state, k).find((o) => o.at.distanceTo(hand.pos) < BG.reach);
            if (pipe) {
              this.send('bagHose', 1, { ref: `${k.id}|${pipe.truck}` });
              this.claimed[h] = true;
              this.pulse(h, 0.8, 60);
            }
          }
        } else if (k.kind === 'lash') {
          if (!hand.gripDown) {
            // Let go: at the lorry, stowed; else on the ground. (The trigger at a wheel straps it down: letting go never attaches.)
            const stow = this.stowNear(f, 'lash', hand.pos);
            if (stow && stow.d < K.stowReach) this.send('kitStow', 1, { ref: k.id, targetId: stow.truck });
            else this.layDown(k, hand.pos.x, hand.pos.z, yaw);
            this.pulse(h, 0.3, 30);
          } else if (hand.triggerPressed) {
            const point = this.freeLashes(f.state, hand.pos).find((o) => o.at.distanceTo(hand.pos) < CONFIG.lash.reach);
            if (point) {
              this.send('kitLash', 1, { ref: `${k.id}|${point.id}` });
              this.claimed[h] = true;
              this.pulse(h, 0.8, 60);
            }
          }
        } else if (k.kind === 'rope') {
          if (!hand.gripDown) {
            const stow = this.stowNear(f, 'rope', hand.pos);
            if (!k.ends[0] && stow && stow.d < K.stowReach) this.send('kitStow', 1, { ref: k.id, targetId: stow.truck });
            else this.layDown(k, hand.pos.x, hand.pos.z, yaw);
            this.pulse(h, 0.3, 30);
          } else if (hand.triggerPressed) {
            // The trigger at a tow hook: an end goes on.
            const hook = this.towHooks(f.state).find((o) => o.at.distanceTo(hand.pos) < K.rope.hookReach && o.id.split('/')[0] !== k.ends[0]?.split('/')[0]);
            if (hook) {
              this.send('ropeEnd', 1, { ref: `${k.id}|${hook.id}` });
              this.pulse(h, 0.8, 60);
            }
          }
        } else {
          const tip = hand.pos.clone().addScaledVector(axis, K.shovel.blade);
          if (!hand.gripDown) {
            const stow = this.stowNear(f, 'shovel', hand.pos);
            if (stow && stow.d < K.stowReach) this.send('kitStow', 1, { ref: k.id, targetId: stow.truck });
            else this.layDown(k, hand.pos.x, hand.pos.z, yaw);
            this.pulse(h, 0.3, 30);
          } else if (hand.triggerPressed) {
            if (!k.full) {
              // Blade to the ground: a spadeful out.
              if (tip.y - f.surface(tip.x, tip.z) < 0.3) {
                this.send('shovel', 1, { ref: k.id, args: [tip.x, tip.z] });
                this.pulse(h, 0.8, 70);
              }
            } else {
              // Thrown the way the shovel points: further the higher it points.
              const far = Math.min(K.shovel.throwReach, Math.max(0.2, 1 + 3.5 * Math.max(0, axis.y + 0.25)));
              const n = flat > 0.05 ? 1 / flat : 0;
              this.send('shovel', 1, { ref: k.id, args: [tip.x + axis.x * n * far, tip.z + axis.z * n * far] });
              this.pulse(h, 0.5, 40);
            }
          }
        }
      }
    } else {
      const k = this.held(f);
      // (Nothing behind what your look meets counts as looked at: app/sight.ts.)
      const off = (p: THREE.Vector3): number => (sight.seen(p) ? (look.angleTo(v.subVectors(p, camPos)) * 180) / Math.PI : Infinity);
      // (A tow eye or a tailpipe is on her, often tucked behind her bumper or under her: looking at her there is enough.)
      const offOn = (p: THREE.Vector3): number => (sight.near(p, CONFIG.interaction.onTruck) ? (look.angleTo(v.subVectors(p, camPos)) * 180) / Math.PI : Infinity);
      // A hand winch's lever held under the left button: a swing every `deskStroke` s, to and fro.
      const dw = this.deskWork;
      if (dw && (!f.held || k || f.state.kit[dw.id]?.place !== 'rigged')) this.deskWork = null;
      else if (dw) {
        const now = performance.now() / 1000;
        if (now >= dw.next) {
          this.send('haul', dw.lever === 'in' ? 1 : -1, { ref: dw.id });
          dw.next = now + W.deskStroke;
          dw.way = -(dw.way ?? 1);
        }
        const p = 1 - (dw.next - now) / W.deskStroke;
        const sw = this.swingOf.get(dw.id) ?? { in: 0, out: 0 };
        sw[dw.lever] = (dw.way ?? 1) * W.swing * 0.85 * -Math.cos(Math.PI * Math.min(1, p));
        this.swingOf.set(dw.id, sw);
        this.hint = dw.lever === 'in' ? 'Working the lever: drawing the wire in     Let go to stop' : 'Working the lever: letting the wire out     Let go to stop';
      }
      // Where you are looking on the ground (within a few metres), else a step ahead of your feet.
      const aimAt = (reach: number): THREE.Vector3 | null => {
        for (let d = 0.4; d <= reach; d += 0.08) {
          const p = camPos.clone().addScaledVector(look, d);
          const g = f.surface(p.x, p.z);
          if (p.y <= g) return p.setY(g);
        }
        return null;
      };
      if (this.deskWork) {
        // (Nothing else is worked meanwhile.)
      } else if (k) {
        // Carried: under your right arm, along the way you look.
        const quat = f.camera.getWorldQuaternion(new THREE.Quaternion());
        this.mine.set(k.id, { pos: camPos.clone().add((k.kind === 'ramp' ? new THREE.Vector3(0.42, -0.78, -0.95) : new THREE.Vector3(0.36, -0.42, k.kind === 'plank' ? -0.9 : -0.55)).applyQuaternion(quat)), quat });
        const stow = this.stowNear(f, k.kind, camPos);
        // (A hand winch slung round its tree with its hook in hand, or a lifting bag laid with its hose in hand: not to be put back on her.)
        const slung = (k.kind === 'puller' && !!k.anchor) || (k.kind === 'bag' && !!k.down);
        // (A lifting bag is laid under her, by her kit's place: it goes back on her only looked at squarely from close by.)
        const bagTight = k.kind !== 'bag' || (!!stow && stow.d < 2.5 && off(stow.pos) < 8);
        const stowing = !!stow && stow.d < H.look && off(stow.pos) < H.angle && !(k.kind === 'rope' && k.ends[0]) && !slung && bagTight;
        ring(k, stow, stowing);
        // (Looking at its ring from too far off: say so, rather than lay it where you look.)
        const farHome = !stowing && !!stow && stow.d < H.near && off(stow.pos) < H.angle && !(k.kind === 'rope' && k.ends[0]) && !slung;
        const feet = camPos.clone().addScaledVector(v.set(look.x, 0, look.z).normalize(), 1.3);
        // Q: back on her from anywhere near her (CONFIG.kit.list), not only at its ring. (Not one with
        // an end on something: a rope on a hook, a slung winch, a bag laid with its hose in hand.)
        const backOn = !!stow && stow.d < K.list.near + 1.5 && !(k.kind === 'rope' && k.ends[0]) && !slung;
        if (f.putBack && backOn) {
          this.send('kitStow', 1, { ref: k.id, targetId: stow!.truck });
          used = true;
        } else if (stowing) {
          this.hint = `Left click: put the ${NAMES[k.kind]} on the truck`;
          if (f.drop) {
            this.send('kitStow', 1, { ref: k.id, targetId: stow!.truck });
            used = true;
          }
        } else if (k.kind === 'bag') {
          if (!k.down) {
            // Laid flat where you look, across your view (along her side, as you face it).
            const aim = aimAt(4.5) ?? feet;
            this.hint = 'Left click: lay the lifting bag here';
            if (f.drop) {
              this.send('bagLay', 1, { ref: k.id, args: [aim.x, aim.z, viewYaw + Math.PI / 2] });
              used = true;
            } else if (f.putDown) {
              this.layDown(k, feet.x, feet.z, viewYaw + Math.PI / 2);
              used = true;
            }
          } else {
            // Its hose in hand: a tailpipe within its reach.
            let pick: { truck: string; at: THREE.Vector3 } | null = null;
            let best = 14;
            for (const o of this.tailpipes(f.state, k)) if (o.at.distanceTo(camPos) < BG.look && offOn(o.at) < best) [pick, best] = [o, offOn(o.at)];
            this.hint = pick ? 'Left click: put the hose on this exhaust' : "Take the bag's hose to an engine's exhaust";
            this.hint += `     ${keyName('putDown')}: drop the hose`;
            if (pick && f.click) {
              this.send('bagHose', 1, { ref: `${k.id}|${pick.truck}` });
              used = true;
            } else if (f.putDown) {
              this.send('kitLay', 1, { ref: k.id, args: [k.at[0], k.at[1], k.yaw] });
              used = true;
            }
          }
        } else if (k.kind === 'puller') {
          // Not slung: the tree or post you look at, to sling it round. Slung: a tow point you look at, for its hook.
          const targets = this.rigTargets(f.state, k, camPos);
          const aim = aimPick(targets, [camPos.x, camPos.y, camPos.z], [look.x, look.y, look.z], CONFIG.kit.aim.reach, undefined, (p) => (k.anchor ? sight.near(new THREE.Vector3(...p), CONFIG.interaction.onTruck) : sight.seen(new THREE.Vector3(...p))));
          const pick = aim ? { id: aim.target.id, at: new THREE.Vector3(...aim.target.at) } : null;
          this.aimFor(f, k, targets, aim);
          // (Slung: a tow point beyond the wire's reach of its tree can be looked at, but not hooked: said so.)
          const beyond = !!k.anchor && !!pick && !this.inWireReach(k, pick.at);
          if (!k.anchor) {
            if (pick) {
              this.hint = `Left click: sling the hand winch round ${aim!.target.name}`;
              if (f.drop) {
                this.send('pullerSling', 1, { ref: `${k.id}|${pick.id}` });
                used = true;
              }
            } else {
              // (Looking at the ground: put it down there.)
              const ground = aimAt(4.5);
              if (ground) {
                this.hint = `Left click: put the ${NAMES[k.kind]} down here`;
                if (f.drop) {
                  this.layDown(k, ground.x, ground.z, viewYaw);
                  used = true;
                }
              } else if (home) this.hint = 'To put it back: look at the ring on the truck';
            }
            if (f.putDown && !used) {
              this.layDown(k, feet.x, feet.z, viewYaw);
              used = true;
            }
          } else {
            this.hint = beyond ? `Too far from its tree: the wire is ${W.cable} m` : pick ? `Left click: hook the hand winch on ${aim!.target.name}` : "Slung: carry its hook to a truck's tow point";
            this.hint += `     ${keyName('putDown')}: take it off the tree`;
            if (pick && !beyond && f.click) {
              this.send('pullerHook', 1, { ref: `${k.id}|${pick.id}` });
              used = true;
            } else if (f.putDown) {
              this.layDown(k, feet.x, feet.z, viewYaw);
              used = true;
            }
          }
        } else if (k.kind === 'strap' || k.kind === 'rope' || k.kind === 'lash') {
          // The strap: the tree or post you look at. The rope: the tow hook you look at. A wheel strap: a wheel of a truck on a deck.
          const targets = this.rigTargets(f.state, k, camPos);
          // The aim (K1): the place within the cone of the look, in sight (a rope's hook: on her, as before).
          const aim = aimPick(targets, [camPos.x, camPos.y, camPos.z], [look.x, look.y, look.z], CONFIG.kit.aim.reach, undefined, (p) => (k.kind === 'rope' ? sight.near(new THREE.Vector3(...p), CONFIG.interaction.onTruck) : sight.seen(new THREE.Vector3(...p))));
          const pick = aim ? { id: aim.target.id, at: new THREE.Vector3(...aim.target.at) } : null;
          this.aimFor(f, k, targets, aim);
          if (pick) {
            this.hint = k.kind === 'lash' ? `Left click: strap this wheel down, on ${aim!.target.name}` : k.kind === 'strap' ? `Left click: put the strap round ${aim!.target.name}` : k.ends[0] ? `Left click: hook the rope's other end on ${aim!.target.name}` : `Left click: hook the rope's end on ${aim!.target.name}`;
            if (f.drop) {
              this.send(k.kind === 'lash' ? 'kitLash' : k.kind === 'strap' ? 'kitRig' : 'ropeEnd', 1, { ref: `${k.id}|${pick.id}` });
              used = true;
            }
          } else {
            // (Nothing to go on in the cone: say what would work, not just that nothing does.)
            if (!targets.length) this.hint = k.kind === 'lash' ? 'No wheel to strap on the deck near you' : k.kind === 'strap' ? 'No tree or post near you to put the strap round: walk nearer one' : k.kind === 'rope' ? 'No tow hook near you: walk nearer a truck' : '';
            else this.hint = `Aim at a place in sight, within ${CONFIG.kit.aim.reach} m: ${targets.length} to choose from`;
            // Looking at the ground (and nothing it goes on): put it down there. (Not a rope with its other end on a hook: that end comes off first.)
            const ground = k.kind === 'rope' && k.ends[0] ? null : aimAt(4.5);
            if (ground) {
              this.hint = `Left click: put the ${NAMES[k.kind]} down here`;
              if (f.drop) {
                this.layDown(k, ground.x, ground.z, viewYaw);
                used = true;
              }
            } else if (k.kind === 'lash') this.hint = 'Look at a wheel of the truck on the deck';
            else if (k.kind === 'rope' && k.ends[0]) this.hint = "Carry the rope's other end to another truck's tow hook";
            else if (home) this.hint = 'To put it back: look at the ring on the truck';
          }
          if (f.putDown && !used) {
            this.layDown(k, feet.x, feet.z, viewYaw);
            used = true;
          }
        } else if (k.kind === 'ramp') {
          // A drive-up ramp: it rises the way you look; R turns it end for end.
          if (f.turn) this.rampTurned = !this.rampTurned;
          const aim = aimAt(4.5) ?? feet;
          const at = this.rampPlacement(f, aim.x, aim.z, viewYaw + (this.rampTurned ? Math.PI : 0));
          ghost = at;
          ghostKind = 'ramp';
          this.hint = at.wedged ? (at.chock ? 'Left click: chock this wheel with the ramp' : 'Left click: lay the ramp to drive this wheel up') : 'Left click: lay the ramp here';
          this.hint += '     R: turn it round';
          if (home && !farHome) this.hint += '     Back on the truck: look at the ring';
          if (f.drop || f.putDown) {
            this.layDown(k, at.x, at.z, at.yaw, at.wedged);
            this.rampTurned = false;
            used = true;
          }
        } else if (k.kind === 'plank') {
          const aim = aimAt(4.5) ?? feet;
          const at = this.placement(f, aim.x, aim.z, viewYaw);
          ghost = at;
          this.hint = at.wedged ? 'Left click: wedge the plank against this wheel' : 'Left click: lay the plank here';
          if (home && !farHome) this.hint += '     Back on the truck: look at the ring';
          if (f.drop || f.putDown) {
            this.layDown(k, at.x, at.z, at.yaw, at.wedged);
            used = true;
          }
        } else {
          const aim = aimAt(k.full ? K.shovel.throwReach : K.shovel.digReach);
          if (aim) {
            this.hint = k.full ? 'Left click: throw the spadeful here' : 'Left click: dig here';
            if (f.use) {
              this.send('shovel', 1, { ref: k.id, args: [aim.x, aim.z] });
              used = true;
            }
          }
          if (f.putDown) {
            this.layDown(k, feet.x, feet.z, viewYaw);
            used = true;
          }
        }
        // (Near her ring, a rig with its place aimed at keeps its own hint: the place's name, not the way back.)
        if (farHome && !(this.aimRings?.chosen && !isBoard(k.kind) && k.kind !== 'shovel')) this.hint = `${isBoard(k.kind) && this.hint ? `${this.hint}     ` : ''}Walk up to the ring to put it back`;
        // (Q, a controller's B: put it away, back on the truck beside you, else at your feet. The right button only looks round.)
        if (this.hint && !this.hint.includes(`${keyName('putDown')}:`)) this.hint += `     ${keyName('putDown')}: put it away`;
      } else if (f.free) {
        // Empty-handed: the piece you look at most squarely; a click takes it.
        const { pick, end: pickEnd, lever: pickLever } = this.deskPick(f, camPos, look);
        if (pick && pickLever) {
          this.hint = pickLever === 'in' ? 'Hold left click: work the lever (draws the wire in)' : 'Hold left click: work the short lever (lets the wire out)';
          if (f.click) {
            this.deskWork = { id: pick.id, lever: pickLever, next: performance.now() / 1000 };
            used = true;
          }
        } else if (pick) {
          this.hint = `Left click: take the ${pick.kind === 'plank' && pick.health <= 0 ? 'broken plank' : NAMES[pick.kind]}`;
          if (pick.kind === 'rope' && pick.place === 'rigged') this.hint = 'Left click: take this end of the rope off';
          if (pick.kind === 'puller' && pick.place === 'rigged') this.hint = "Left click: take the hand winch's hook off";
          if (pick.kind === 'bag' && pickEnd === 1) this.hint = pick.place === 'rigged' ? 'Left click: take the hose off the exhaust' : "Left click: take the bag's hose";
          if (pick.kind === 'lash' && pick.place === 'rigged') this.hint = 'Left click: take the strap off this wheel';
          if (f.click) {
            this.send('kitTake', 1, { ref: pick.id, args: [pickEnd] });
            used = true;
          }
        }
      }
    }
    this.showGhost(f, ghost, ghostKind);
    const shown = home as { pos: THREE.Vector3; quat: THREE.Quaternion; plank: boolean; ready: boolean } | null;
    this.view.showHome(shown?.pos ?? null, !!shown?.ready, camPos, performance.now() / 1000, shown?.plank ? shown.quat : null);
    return used;
  }

  /**
   * Desktop, empty-handed: the piece of kit (or a slung hand winch's lever) looked at most squarely,
   * within `look` m and 9 degrees, and how squarely (`best`, degrees; 9 with none).
   */
  private deskPick(f: { state: WorldState; designOf: KitFrame['designOf']; surface: KitFrame['surface'] }, camPos: THREE.Vector3, look: THREE.Vector3): { pick: KitPiece | null; best: number; end: number; lever: 'in' | 'out' | null } {
    // (Nothing behind what your look meets counts as looked at: app/sight.ts.)
    // (A bag's hose end lies under the truck it lifts, and a winch's hook is on her: looking at her there is enough.)
    const off = (p: THREE.Vector3): number => (sight.near(p, CONFIG.interaction.onTruck) ? (look.angleTo(v.subVectors(p, camPos)) * 180) / Math.PI : Infinity);
    let pick: KitPiece | null = null;
    let pickEnd = 0;
    let pickLever: 'in' | 'out' | null = null;
    let best = 9;
    for (const o of Object.values(f.state.kit)) {
      const at = this.where(f, o);
      if (!at) continue;
      // A rigged hand winch: its hook, and its two levers' ends.
      if (o.kind === 'puller' && o.place === 'rigged') {
        const w = this.winches.get(o.id);
        for (const [p, lever] of [[at.pos, null], [w?.handle.in, 'in'], [w?.handle.out, 'out']] as [THREE.Vector3 | undefined, 'in' | 'out' | null][]) {
          if (p && p.distanceTo(camPos) < K.look && off(p) < best) [pick, best, pickEnd, pickLever] = [o, off(p), 0, lever];
        }
        continue;
      }
      for (const p of isBoard(o.kind) ? (o.kind === 'ramp' ? [-0.4, 0, 0.4] : [-0.8, 0, 0.8]).map((a) => at.pos.clone().addScaledVector(at.dir, a)) : at.other ? [at.pos, at.other] : [at.pos]) {
        if (p.distanceTo(camPos) < K.look && off(p) < best) {
          [pick, best] = [o, off(p)];
          pickEnd = p === at.other ? 1 : 0;
          pickLever = null;
        }
      }
    }
    return { pick, best, end: pickEnd, lever: pickLever };
  }

  /** Desktop: how squarely (degrees off the look) the piece of kit a click would take is looked at; Infinity with none (app/toolkit.ts `kitAim`). */
  aimedOff(f: { state: WorldState; playerId: string; camera: THREE.Camera; designOf: KitFrame['designOf']; surface: KitFrame['surface'] }): number {
    if (!f.state.kit || this.held(f)) return Infinity;
    const r = this.deskPick(f, f.camera.getWorldPosition(new THREE.Vector3()), f.camera.getWorldDirection(new THREE.Vector3()));
    return r.pick ? r.best : Infinity;
  }

  /** In the seat: nothing of the kit is worked; what you were carrying is put down where you got in. */
  idle(f: { state: WorldState; playerId: string; camera: THREE.Camera }): void {
    this.hint = null;
    this.deskWork = null;
    this.working.left = this.working.right = null;
    this.mine.clear();
    this.view.ghost.visible = false;
    this.view.showHome(null, false, new THREE.Vector3(), 0, null);
    this.view.showNext(null, new THREE.Vector3(), 0);
    const k = this.held(f);
    if (!k) return;
    const p = f.camera.getWorldPosition(new THREE.Vector3());
    this.layDown(k, p.x - 1.6, p.z, 0);
  }

  /** A hand winch slung round its tree: its body along the wire, its levers as swung, the wire to its hook (on a truck, or in a hand). */
  private drawSlung(f: { state: WorldState; playerId: string; surface: KitFrame['surface'] }, k: KitPiece, m: THREE.Object3D): void {
    let hook: THREE.Vector3 | null = null;
    if (k.place === 'rigged') hook = this.ropeEnds(f.state, k)[0];
    else {
      const own = k.holder === f.playerId ? this.mine.get(k.id) : null;
      if (own) hook = own.pos.clone();
      else {
        const at = { pos: new THREE.Vector3(), quat: new THREE.Quaternion() };
        if (heldPose(f.state.players[k.holder ?? '']?.pose, k.hand, at, 0.55)) hook = at.pos;
      }
    }
    const line = hook ? this.winchLine(k, hook) : null;
    if (!hook || !line) {
      m.visible = false;
      this.view.wire(k, null, null, 0, f.surface);
      this.winches.delete(k.id);
      return;
    }
    m.position.copy(line.body);
    m.up.set(0, 1, 0);
    // (Its +z to the tree, its -z along the wire.)
    m.lookAt(line.a);
    const band = m.getObjectByName('band');
    if (band) band.scale.setScalar(anchorById(k.anchor)?.kind === 'tree' ? 1.7 : 0.8);
    // Its levers: as this player's hand swings them, else easing back upright.
    const sw = this.swingOf.get(k.id) ?? { in: 0, out: 0 };
    const worked = (lever: 'in' | 'out'): boolean => (this.deskWork?.id === k.id && this.deskWork.lever === lever) || HANDS.some((h) => this.working[h]?.id === k.id && this.working[h]?.lever === lever);
    for (const lever of ['in', 'out'] as const) if (!worked(lever)) sw[lever] *= 0.85;
    this.swingOf.set(k.id, sw);
    this.view.levers(k, sw.in, sw.out);
    const up = new THREE.Vector3(0, 1, 0).applyQuaternion(m.quaternion);
    const fwd = line.u.clone();
    const pivotOf = (z: number): THREE.Vector3 => new THREE.Vector3(0, 0.08, z).applyQuaternion(m.quaternion).add(line.body);
    const pivot = { in: pivotOf(0.1), out: pivotOf(-0.1) };
    const handleOf = (lever: 'in' | 'out', len: number): THREE.Vector3 => pivot[lever].clone().addScaledVector(up, len * Math.cos(sw[lever])).addScaledVector(fwd, len * Math.sin(sw[lever]));
    this.winches.set(k.id, { body: line.body, fwd, up, pivot, handle: { in: handleOf('in', W.lever), out: handleOf('out', 0.36) } });
    const front = line.body.clone().addScaledVector(line.u, 0.28);
    const slack = k.place === 'rigged' ? Math.max(0, (k.cable ?? 0) - line.a.distanceTo(hook)) : 0.4;
    this.view.wire(k, front, hook, slack, f.surface);
  }

  /** A lifting bag lying on the ground: the tube at its height now, its hose from its mouth to the tailpipe, the hand, or the ground. */
  private drawBag(f: { state: WorldState; playerId: string; surface: KitFrame['surface'] }, k: KitPiece, m: THREE.Object3D): void {
    const y = Math.max(BG.flat, k.lift ?? BG.flat);
    this.view.bagShape(k, bagSection(y).flat + y, y, BG.length);
    m.position.set(k.at[0], f.surface(k.at[0], k.at[1]), k.at[1]);
    m.rotation.set(0, k.yaw, 0);
    const mouth = new THREE.Vector3(...bagMouth(k));
    let end: THREE.Vector3 | null = null;
    if (k.place === 'rigged') {
      const t = f.state.trucks[(k.ends[0] ?? '').split('/')[0]];
      if (t) end = new THREE.Vector3(...tailpipe(t));
    } else if (k.place === 'held') {
      const own = k.holder === f.playerId ? this.mine.get(k.id) : null;
      if (own) end = own.pos.clone();
      else {
        const at = { pos: new THREE.Vector3(), quat: new THREE.Quaternion() };
        if (heldPose(f.state.players[k.holder ?? '']?.pose, k.hand, at, 0.55)) end = at.pos;
      }
    }
    // (Not on anything: its end lies on the ground a little beyond the bag.)
    if (!end) end = new THREE.Vector3(mouth.x + Math.sin(k.yaw) * 1.2, 0, mouth.z + Math.cos(k.yaw) * 1.2).setY(f.surface(mouth.x + Math.sin(k.yaw) * 1.2, mouth.z + Math.cos(k.yaw) * 1.2) + 0.03);
    this.view.wire(k, mouth, end, Math.max(0, BG.hose - mouth.distanceTo(end)) * 0.4, f.surface);
  }

  /** Every frame, after `update` or `idle`: each piece's mesh put where the piece is. */
  draw(f: { state: WorldState; playerId: string; designOf: KitFrame['designOf']; surface: KitFrame['surface'] }): void {
    if (!f.state.kit) return;
    this.view.prune(f.state.kit);
    for (const k of Object.values(f.state.kit)) {
      const m = this.view.mesh(k);
      m.visible = true;
      m.scale.setScalar(1);
      if (k.kind === 'bag' && (k.place === 'laid' || k.place === 'rigged' || (k.place === 'held' && k.down))) {
        this.drawBag(f, k, m);
        continue;
      }
      if (k.kind === 'puller' && k.anchor && (k.place === 'rigged' || k.place === 'held')) {
        this.drawSlung(f, k, m);
        continue;
      }
      if (k.kind === 'puller') this.winches.delete(k.id);
      if (k.place === 'rigged') {
        if (k.kind === 'lash') {
          const p = this.lashAt(f.state, k.anchor);
          m.visible = !!p;
          const d = f.designOf((k.anchor ?? '').split('/')[0]);
          if (p) m.position.copy(p).setY(p.y - 0.02);
          if (d) m.quaternion.copy(d.getWorldQuaternion(new THREE.Quaternion()));
          continue;
        }
        if (k.kind === 'rope') {
          const [a, b] = this.ropeEnds(f.state, k);
          this.view.rope(k, a, b, f.surface);
          m.visible = !!a && !!b;
        } else {
          const b = blockAt(k);
          m.visible = !!b;
          if (b) m.position.set(b[0], b[1], b[2]);
          m.rotation.set(0, 0, 0);
          // (The band stands clear of what it is round: a tree's trunk is stouter than a post.)
          const band = m.getObjectByName('rigged');
          if (band) band.scale.setScalar(anchorById(k.anchor)?.kind === 'tree' ? 1.7 : 0.8);
        }
        continue;
      }
      if (k.kind === 'rope') this.view.rope(k, null, null, f.surface);
      if (k.place === 'held') {
        const own = k.holder === f.playerId ? this.mine.get(k.id) : null;
        if (own) {
          m.position.copy(own.pos);
          m.quaternion.copy(own.quat);
          // (A rope with one end on a truck: from that hook to your hand.)
          if (k.kind === 'rope' && k.ends[0]) this.view.rope(k, this.ropeEnds(f.state, k)[0], own.pos, f.surface);
          continue;
        }
        // Someone else has it (or it is ours and this frame has not placed it): at their hand, as their pose says.
        // (A desktop player's: out in front of them, a plank further, as their own view carries it: app/heldPose.ts.)
        const at = heldPose(f.state.players[k.holder ?? '']?.pose, k.hand, { pos: m.position, quat: m.quaternion }, k.kind === 'plank' ? 0.9 : k.kind === 'ramp' ? 0.75 : 0.55);
        m.visible = at;
        if (k.kind === 'rope' && k.ends[0] && at) this.view.rope(k, this.ropeEnds(f.state, k)[0], m.position.clone(), f.surface);
      } else if (k.place === 'laid') {
        const l = this.lie(f, k.at[0], k.at[1], k.yaw, k.sink, k.kind);
        m.position.copy(l.pos);
        if (!isBoard(k.kind)) m.position.y += k.kind === 'shovel' ? 0.02 : 0.1;
        m.rotation.set(l.pitch, k.yaw, 0);
      } else if (this.ring.has(k.id)) {
        // In the backpack's ring (VR): small, pointing away from you (a plank or the shovel takes only its width in the row).
        m.position.copy(this.ring.get(k.id)!);
        m.rotation.set(0, this.ringYaw + (k.kind === 'rope' || k.kind === 'puller' ? Math.PI / 2 : 0), 0);
        m.scale.setScalar(K.list.ringScale[k.kind] ?? 1);
      } else {
        const s = this.stowAt(f, k.on, k.kind, this.slot(f.state, k));
        m.visible = !!s;
        if (s) {
          m.position.copy(s.pos);
          m.quaternion.copy(s.quat);
        }
      }
    }
  }
}
