import * as THREE from 'three';
import { sight } from './sight';
import { CONFIG } from '../config';
import type { Intent } from '../core/intents';
import type { Handedness } from '../player/xrInput';
import { liveOffset, allOut, boltsOut, boltTime, inTheWay, isGone, placesOf, toolFor, type PartPlace } from '../sim/parts';
import { specOf } from '../sim/specs';
import type { TruckState, WorldEvent, WorldState } from '../sim/world';
import { GLOW, type BoltsView } from '../view/boltsView';
import { partShape } from '../view/partsView';
import { easeInOut } from '../view/toolMotion';
import { len2 } from '../core/math';

/**
 * BOLTS AND SCREWS (renovation step R3; sim/parts.ts has the rules, view/boltsView.ts the
 * heads). With the spanner in hand, the bolts of the parts on the trucks near you show; with the
 * screwdriver, the screws. Hold the tool to one (VR: its tip at the bolt and the trigger held;
 * desktop: look at it and hold the click; a controller's A, a touchscreen's press and hold):
 * a ring fills over `boltTime` seconds (longer on a rusty old truck) while the tool works in
 * pulls (CONFIG.tools.motion: the jaws seat with a clink, each pull turns the head, an old
 * truck's bolts squeal), the head rises out of its hole, and when it is out it drops free.
 * A bolt that is out of a part still on her goes back
 * in the same way. When a part's last bolt is out it is loose, and lifts off by hand
 * (app/partHands.ts).
 */
const C = CONFIG.parts;
const M = CONFIG.tools.motion;

export interface BoltFrame {
  state: WorldState;
  playerId: string;
  /** The tool in hand. */
  tool: 'spanner' | 'screwdriver';
  /** A truck's design frame as drawn (null: she is not drawn). */
  designOf: (id: string) => THREE.Object3D | null;
  /** VR: where the tool's working end is (world); desktop: null, and `aim` instead. */
  tip: THREE.Vector3 | null;
  /** Desktop: where the eye is and which way it looks. */
  eye: THREE.Vector3;
  look: THREE.Vector3;
  /** The trigger (VR) or the click (desktop) held. */
  holding: boolean;
  hand: Handedness | null;
  dt: number;
  /** Something else this tool works (the spanner's bleed screw, world): pointed at that, no part is picked out. */
  other?: THREE.Vector3 | null;
  /**
   * Nuts that hold no part that comes off (a diesel's injector pipe nuts: owner, 21 Nov 2026), shown,
   * ringed and turned as bolts are: where (world), whether undone, what it is, and what turning it
   * right round does (`undo`: true to undo it, false to do it up).
   */
  nuts?: { at: THREE.Vector3; out: boolean; label: string; turn: (undo: boolean) => void }[];
}

/** A part on a truck that this tool is for: where it sits, its shape, which bolts are out, and what is in its way. */
interface On {
  /** Whether its fixings are for the tool in hand (the others are only named: change set 283). */
  own: boolean;
  truck: TruckState;
  place: PartPlace;
  design: THREE.Object3D;
  quat: THREE.Quaternion;
  shape: THREE.BufferGeometry;
  /** Where its grip is (world): the origin of its shape. */
  at: THREE.Vector3;
  mask: number;
  way: { parts: PartPlace[]; shut: boolean };
}

/** A bolt you could turn: of which part, which one, where (world), and whether it is out now. */
interface Bolt {
  on: On;
  i: number;
  at: THREE.Vector3;
  out: boolean;
}

const bitCount = (n: number): number => {
  let c = 0;
  for (let m = n; m; m >>= 1) c += m & 1;
  return c;
};

/** The way out of a part, in her design frame: along its thinnest dimension (a panel's face), away from her middle. */
const faces = new Map<PartPlace, THREE.Vector3>();
function faceOf(kind: string, p: PartPlace): THREE.Vector3 {
  let f = faces.get(p);
  if (!f) {
    const g = partShape(kind, p.id);
    const size = g?.boundingBox?.getSize(new THREE.Vector3()) ?? new THREE.Vector3(1, 1, 0.01);
    const axis = size.x <= size.y && size.x <= size.z ? 0 : size.y <= size.z ? 1 : 2;
    f = new THREE.Vector3();
    f.setComponent(axis, axis === 1 ? 1 : Math.sign(p.grip[axis]) || 1);
    faces.set(p, f);
  }
  return f;
}

export class Bolting {
  /** What holding the click does now (desktop), for the prompt line. */
  hint: string | null = null;
  /** The hot bar key a tool is on (desktop; '' for none): set by the app from the inventory. */
  keyOf: (tool: string) => string = () => '';
  /**
   * The tool is turning this frame (the toolkit moves its model by these): `swing`, 0..1, how
   * far through its pull (the spanner's) or its twist (the screwdriver's) it is; `arc`, the
   * whole of that pull or twist (rad).
   */
  turning = false;
  swing = 0;
  arc = 0;
  /** Where in its pulls the tool is (s since it seated), the bolt head's turn (rad), and whether the tool is on it. */
  private phase = 0;
  private spin = 0;
  private seated = false;
  private key: string | null = null;
  /** The bolt just finished: not turned back until the hold is let go. */
  private latch: string | null = null;
  private done = 0;
  private shown = false;

  constructor(
    private readonly view: BoltsView,
    private readonly send: (control: string, value: number, extra?: Partial<Intent>) => void,
    private readonly pulse: (hand: Handedness, intensity: number, ms: number) => void,
    /** A sound at a truck (her own audio, as for her events). */
    private readonly sound: (truck: string, ev: WorldEvent) => void,
  ) {}

  /** Every part this tool is for on the trucks near `near`: where it sits (world), whether it can be got at, which bolts are out. */
  private parts(f: BoltFrame, near: THREE.Vector3): On[] {
    const out: On[] = [];
    for (const t of Object.values(f.state.trucks)) {
      if (len2(t.pos[0] - near.x, t.pos[2] - near.z) > C.boltNear) continue;
      const design = f.designOf(t.id);
      if (!design) continue;
      // (A cab tipped up has carried her doors' hinges with it: not while it is up.)
      const tipped = !!specOf(t).cabTilt && t.bonnet[0] && t.bonnet[1];
      const quat = design.getWorldQuaternion(new THREE.Quaternion());
      for (const p of placesOf(t.spec)) {
        // (The parts the other tool is for too: only so that looking at one says which tool it wants.
        // Owner, 28 Nov 2026: told to take the mirror off first, the spanner in hand, he found no
        // fixings on it: they are screws.)
        const tool = toolFor(p);
        if (!tool || isGone(t, p.id) || (tipped && p.drawn === 'door')) continue;
        const shape = partShape(t.spec, p.id);
        if (!shape) continue;
        out.push({ own: tool === f.tool, truck: t, place: p, design, quat, shape, at: design.localToWorld(new THREE.Vector3(p.grip[0], p.grip[1] + liveOffset(t, p), p.grip[2])), mask: boltsOut(t, p.id), way: inTheWay(t, p) });
      }
    }
    return out;
  }

  /** With the spanner or the screwdriver in hand, each frame. Returns whether it is on a bolt (so the tool does nothing else). */
  work(f: BoltFrame): boolean {
    this.hint = null;
    this.turning = false;
    this.shown = true;
    const near = f.tip ?? f.eye;
    const parts = this.parts(f, near);
    const free = (o: On): boolean => !o.way.parts.length && !o.way.shut;
    // Every bolt that can be got at, with where it is.
    const all: Bolt[] = [];
    const v = new THREE.Vector3();
    // (A wheel's nuts ride its spring: `liveOffset`.)
    for (const o of parts) if (o.own && free(o)) o.place.bolts.forEach((b, i) => all.push({ on: o, i, at: o.design.localToWorld(v.set(b[0], b[1] + liveOffset(o.truck, o.place), b[2])).clone(), out: !!(o.mask & (1 << i)) }));
    // Which bolt: VR, the one at the tool's tip; desktop, the one looked at most squarely.
    let pick: Bolt | null = null;
    let best = Infinity;
    for (const b of all) {
      if (f.tip) {
        const d = b.at.distanceTo(f.tip);
        if (d < C.boltReach && d < best) [pick, best] = [b, d];
      } else {
        const to = b.at.clone().sub(f.eye);
        const angle = (f.look.angleTo(to) * 180) / Math.PI;
        if (to.length() < C.boltLook && angle < C.boltAngle && angle < best && sight.seen(b.at)) [pick, best] = [b, angle];
      }
    }
    // A nut of `nuts` looked at (or at the tool's tip) more squarely than any bolt: that one.
    let nut = -1;
    (f.nuts ?? []).forEach((n, k) => {
      if (f.tip) {
        const d = n.at.distanceTo(f.tip);
        if (d < C.boltReach && d < best) [nut, best, pick] = [k, d, null];
      } else {
        const to = n.at.clone().sub(f.eye);
        const angle = (f.look.angleTo(to) * 180) / Math.PI;
        if (to.length() < C.boltLook && angle < C.boltAngle && angle < best && sight.seen(n.at)) [nut, best, pick] = [k, angle, null];
      }
    });
    // Which part you are on: the picked bolt's; else the one the tool points at (VR: the nearest to its tip; desktop: the first the eye's line meets).
    let focus: On | null = pick?.on ?? null;
    const onOther = !!f.other && (f.tip ? f.tip.distanceTo(f.other) < 0.2 : f.other.distanceTo(f.eye) < C.boltLook && (f.look.angleTo(f.other.clone().sub(f.eye)) * 180) / Math.PI < 8);
    if (!focus && !onOther) {
      let bestD: number = f.tip ? C.focusReach : C.boltLook + 1;
      const ray = new THREE.Ray();
      for (const o of parts) {
        const inv = o.quat.clone().invert();
        let d: number;
        if (f.tip) d = o.shape.boundingBox!.distanceToPoint(v.copy(f.tip).sub(o.at).applyQuaternion(inv));
        else {
          ray.origin.copy(f.eye).sub(o.at).applyQuaternion(inv);
          ray.direction.copy(f.look).applyQuaternion(inv);
          const hit = ray.intersectBox(o.shape.boundingBox!, v);
          d = hit ? hit.distanceTo(ray.origin) : Infinity;
        }
        if (d < bestD) [focus, bestD] = [o, d];
      }
    }
    // The heads of every bolt that can be got at; and the guide for the part you are on: it glows,
    // each of its fixings is marked (seen through whatever is in front), or, if something is in its
    // way, that glows instead, in another colour.
    this.view.begin(f.tool === 'screwdriver');
    const face = new THREE.Vector3();
    // (The one being turned turns with the tool, and rises out of its hole as it is undone, or sinks back in.)
    const L = f.tool === 'screwdriver' ? M.bolt.screwLift : M.bolt.lift;
    const same = !!pick && this.seated && this.key === `${pick.on.truck.id}|${pick.on.place.id}|${pick.i}|${pick.out ? 1 : 0}`;
    for (const b of all) {
      const turned = same && b === pick;
      const lift = turned ? (b.out ? 1 - this.done : this.done) * L : 0;
      this.view.add(b.at, face.copy(faceOf(b.on.truck.spec, b.on.place)).applyQuaternion(b.on.quat), !b.out || turned, turned ? this.spin : 0, lift);
    }
    // The loose nuts: their heads, each ringed (they are few, and nothing else says where they are).
    for (const n of f.nuts ?? []) {
      this.view.add(n.at, face.set(0, 1, 0), !n.out);
      this.view.mark(n.at, f.eye, !n.out);
    }
    if (nut >= 0) return this.turnNut(f, f.nuts![nut], nut);
    const what = f.tool === 'spanner' ? 'bolt' : 'screw';
    if (focus) {
      const name = focus.place.label.toLowerCase();
      if (!free(focus)) {
        for (const w of focus.way.parts) {
          const shape = partShape(focus.truck.spec, w.id);
          if (shape) this.view.glow(shape, focus.design.localToWorld(new THREE.Vector3(...w.grip)), focus.quat, GLOW.inTheWay);
        }
        const p = focus.place;
        const up = !!p?.cab && focus.truck.bonnet[0] && focus.truck.bonnet[1];
        const many = focus.way.parts.length > 1;
        this.hint = focus.way.parts.length ? `The ${name}: take off the ${wayWords(focus.way.parts, f.tool, f.tip ? null : this.keyOf)} first (${many ? 'they glow' : 'it glows'} blue)` : up ? `The ${name}: lower her cab to get at it` : `The ${name}: ${specOf(focus.truck).cabTilt ? 'tip her cab forward' : 'open her bonnet'} to get at it`;
      } else if (!focus.own) {
        // (Held on by the other tool's fixings: say which tool, and show the part.)
        const want = toolFor(focus.place)!;
        const n = focus.place.bolts.length - bitCount(focus.mask);
        const key = !f.tip ? this.keyOf(want) : '';
        this.view.glow(focus.shape, focus.at, focus.quat, GLOW.inTheWay);
        this.hint = `The ${name} is held by ${n} ${want === 'spanner' ? 'bolt' : 'screw'}${n === 1 ? '' : 's'}, not ${f.tool === 'spanner' ? 'bolts' : 'screws'}: take the ${want}${key ? ` (${key})` : ''}`;
      } else {
        // (A bonnet side panel folded up is no longer where its drawing at rest is: no glow or rings
        // there, they showed the shut panel hovering over the engine. Change set 238.)
        const folded = focus.place.drawn === 'bonnet' && !!focus.truck.bonnet[focus.place.side ?? 0];
        if (!folded) {
          this.view.glow(focus.shape, focus.at, focus.quat, GLOW.part);
          for (const b of all) if (b.on === focus) this.view.mark(b.at, f.eye, !b.out);
        }
        const n = focus.place.bolts.length;
        const left = n - bitCount(focus.mask);
        if (!pick && folded) this.hint = `The ${name} is folded up out of your way. Lower it to see where it bolts`;
        else if (!pick) this.hint = left === 0 ? `The ${name}: every ${what} is out. Put the ${f.tool} away (Q) and lift it off` : `The ${name}: ${left} of its ${n} ${what}s still in (ringed). Look at one and hold left click`;
      }
    }
    const key = pick ? `${pick.on.truck.id}|${pick.on.place.id}|${pick.i}|${pick.out ? 1 : 0}` : null;
    if (!f.holding) this.latch = null;
    if (key !== this.key) {
      this.key = key;
      this.done = 0;
      this.spin = 0;
      this.seated = false;
    }
    if (pick) {
      const name = pick.on.place.label.toLowerCase();
      const n = pick.on.place.bolts.length;
      const left = n - bitCount(pick.on.mask);
      this.hint = pick.out ? `Hold left click: put this ${what} back in (the ${name})` : `Hold left click: undo this ${what} (the ${name}: ${left} of ${n} still in)`;
      if (pick.on.mask === allOut(pick.on.place)) this.hint += `     All out: put the ${f.tool} away (Q) and lift it off`;
    }
    const time = pick ? boltTime(pick.on.truck) : 1;
    if (pick && f.holding && key !== this.latch) {
      this.turning = true;
      const truck = pick.on.truck.id;
      const spanner = f.tool === 'spanner';
      const [work, back, deg] = spanner ? [M.spanner.pull, M.spanner.back, M.spanner.arcDeg] : [M.screwdriver.twist, M.screwdriver.regrip, M.screwdriver.twistDeg];
      this.arc = (deg * Math.PI) / 180;
      const cycle = work + back;
      // The tool goes on: the jaws (the blade) seat with a clink.
      const first = !this.seated;
      if (first) {
        this.seated = true;
        this.phase = 0;
        this.swing = 0;
        this.sound(truck, { seq: 0, kind: spanner ? 'clink' : 'ratchet', mag: spanner ? 1 : 0.7 });
        if (f.hand) this.pulse(f.hand, 0.4, 25);
      }
      const before = this.phase;
      this.phase += f.dt;
      // Each pull (twist) begins: a shove in the hand; on a rusty old truck the thread squeals.
      // Each swing back ends with the jaws seating again (the screwdriver: its re-grip).
      if (first || Math.floor(before / cycle) !== Math.floor(this.phase / cycle)) {
        if (!first) this.sound(truck, { seq: 0, kind: spanner ? 'clink' : 'ratchet', mag: spanner ? 0.55 : 0.45 });
        const age = pick.on.truck.decay?.age ?? 0;
        const rust = spanner ? (age - M.spanner.squealFrom) / (1 - M.spanner.squealFrom) : 0;
        if (rust > 0 && !pick.out) this.sound(truck, { seq: 0, kind: 'squeal', mag: 0.4 + 0.6 * Math.min(1, rust) });
        if (f.hand) this.pulse(f.hand, rust > 0 ? 0.55 : 0.3, rust > 0 ? 120 : 40);
      }
      const p = this.phase % cycle;
      const e = p < work ? easeInOut(p / work) : 1 - easeInOut((p - work) / back);
      // The bolt turns with the tool on the pull (the twist), not on the swing back: undone the way out, done up the way in.
      if (e > this.swing) this.spin += (e - this.swing) * this.arc * (pick.out ? -1 : 1);
      this.swing = e;
      this.done += f.dt / time;
      if (this.done >= 1) {
        this.send('bolt', pick.i, { targetId: truck, ref: pick.on.place.id, args: [pick.out ? 0 : 1] });
        if (f.hand) this.pulse(f.hand, 0.8, 60);
        // Out: it comes free and drops. In: done up tight, with a last firm clink.
        if (!pick.out) {
          this.view.drop(pick.at, face.copy(faceOf(pick.on.truck.spec, pick.on.place)).applyQuaternion(pick.on.quat), !spanner, M.bolt.fall);
          this.sound(truck, { seq: 0, kind: 'tink', mag: 1 });
        } else this.sound(truck, { seq: 0, kind: 'clink', mag: 1.3 });
        this.latch = key?.replace(/\|[01]$/, `|${pick.out ? 0 : 1}`) ?? null;
        this.done = 0;
        this.seated = false;
      }
    } else {
      this.done = 0;
      this.seated = false;
    }
    this.view.end(pick && this.turning ? { at: pick.at, eye: f.eye, done: this.done } : null);
    return !!pick;
  }

  /** One of the frame's loose `nuts`, held to: turned over a spanner's time (as a sound truck's bolt), then `turn`. */
  private turnNut(f: BoltFrame, n: NonNullable<BoltFrame['nuts']>[number], k: number): boolean {
    const key = `nut|${k}|${n.out ? 1 : 0}`;
    this.hint = n.out ? `Hold left click: do up the ${n.label}'s nut` : `Hold left click: crack the ${n.label}'s nut (to let water out of her cylinders)`;
    if (!f.holding) this.latch = null;
    if (key !== this.key) {
      this.key = key;
      this.done = 0;
      this.seated = false;
    }
    if (f.holding && key !== this.latch) {
      this.turning = true;
      if (!this.seated) {
        this.seated = true;
        if (f.hand) this.pulse(f.hand, 0.4, 25);
      }
      this.done += f.dt / C.boltTime[0];
      if (this.done >= 1) {
        n.turn(!n.out);
        if (f.hand) this.pulse(f.hand, 0.8, 60);
        this.latch = `nut|${k}|${n.out ? 0 : 1}`;
        this.done = 0;
        this.seated = false;
      }
    } else {
      this.done = 0;
      this.seated = false;
    }
    this.view.end(this.turning ? { at: n.at, eye: f.eye, done: this.done } : null);
    return true;
  }

  /** After the toolkit's turn each frame: no tool for bolts in hand, nothing shown. */
  endFrame(): void {
    if (!this.shown) {
      this.view.hide();
      this.hint = null;
      this.turning = false;
      this.key = null;
    }
    this.shown = false;
  }
}

/**
 * What is in a part's way, in words: each by name, and, for one held by the other tool's fixings
 * than the one in hand, which tool that is (and its hot bar key on desktop), so nobody looks for
 * bolts on a mirror that is screwed on. `held` null: empty-handed (every one's tool named).
 */
export function wayWords(parts: readonly PartPlace[], held: 'spanner' | 'screwdriver' | null, keyOf: ((tool: string) => string) | null): string {
  const each = parts.map((w) => {
    const want = toolFor(w);
    const key = want && keyOf ? keyOf(want) : '';
    return want && want !== held ? `${w.label.toLowerCase()} (${want === 'spanner' ? 'bolted' : 'screwed'} on: the ${want}${key ? `, ${key}` : ''})` : w.label.toLowerCase();
  });
  return each.length > 1 ? `${each.slice(0, -1).join(', the ')} and the ${each[each.length - 1]}` : each[0];
}
