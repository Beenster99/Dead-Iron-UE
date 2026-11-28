import * as THREE from 'three';
import { CONFIG } from '../config';
import type { Intent } from '../core/intents';
import type { Handedness } from '../player/xrInput';
import { genSpec, isGen, isSmallGen, PLUGS } from '../sim/generator';
import type { GenState, WorldState } from '../sim/world';
import { GEN_WORKS, SMALL_WORKS } from '../view/generatorModel';
import { genFrame, handleAt } from '../view/generatorView';
import { sight } from './sight';
import type { ToolHand } from './toolkit';
import { len2 } from '../core/math';

/**
 * THE FIELD GENERATOR'S CONTROLS in your hands (docs/GENERATOR_PLAN.md GE1; sim/generator.ts has
 * the rules). Every one is worked on the machine itself; the readings are its dials and what you
 * see in its fillers.
 *
 * VR
 *   - THE PULL CORD: grip its handle and pull it away: the cord runs out as fast as your hand
 *     goes, and that is what turns the engine. Let go and it winds back.
 *   - THE DECOMPRESSION LEVER (red knob on the head) and THE STOP LEVER (red knob by the
 *     injection pump): the trigger or the grip with your hand at the knob moves it over.
 *   - A JERRY CAN tipped over its tank's filler, or a can of engine oil over its oil filler, pours.
 * Desktop
 *   - Look at the cord's handle, hold the left button and pull the mouse back toward you: the
 *     faster you pull, the faster the cord runs. Let go of the button and it winds back. (A game
 *     controller's A, or a press held on a touchscreen, pulls it at a brisk steady speed.)
 *   - Look at a lever's knob and click to move it over.
 *   - With a jerry can or engine oil in hand, look at the filler and hold the click to pour.
 *   - Looked at, its fillers show what is in it (the dipstick for its oil).
 * THE SMALL GENERATOR (change set 283) has one control to start it: its big green button on the
 * panel. VR: put a hand on it and pull the trigger or the grip. Desktop: look at it and click. Pressed
 * while it runs, the same button stops it. Its tank takes diesel as the big one's does.
 * This only moves its controls and pours; whether it starts is its engine's business.
 */
const G = CONFIG.generator;
const W = GEN_WORKS;
const HANDS: Handedness[] = ['left', 'right'];
/** How near a VR hand must be to a control (m), how far off and how squarely (degrees) desktop's eye takes one. */
const REACH = 0.1;
const LOOK = 2.4;
const ANGLE = 8;
/** Desktop: metres of cord a pixel of the mouse pulled back is, and the most it pulls at (m/s). */
const DESK_CORD = 0.0035;
const DESK_MOST = 5;
const STEADY = 3.2;

type Control = 'handle' | 'decomp' | 'stop' | 'fuel' | 'oil' | 'socket' | 'breaker' | 'start';
/** How near a VR hand must be to the small one's start button (m): it is big, and easy to find. */
const BUTTON_REACH = 0.13;

export interface GenFrame {
  state: WorldState;
  playerId: string;
  inXR: boolean;
  camera: THREE.Camera;
  hands: Record<Handedness, ToolHand>;
  /** VR: this hand is busy with something else. */
  taken: Record<Handedness, boolean>;
  /** Desktop: the left button pressed this frame, and held. */
  click: boolean;
  held: boolean;
  /** Desktop: the mouse's movement since last asked (pixels), while the cord is being pulled. */
  work: () => { dx: number; dy: number };
  /** Desktop with a game controller or a touchscreen (no mouse to pull back): holding the button pulls the cord at a brisk, steady `STEADY` m/s. */
  steady?: boolean;
  dt: number;
  /** A generator's part's pose (world), as drawn. */
  poseOf: (id: string) => { pos: THREE.Vector3; quat: THREE.Quaternion } | null;
}

export class GeneratorHands {
  /** What a click would do now (desktop), or what you see. */
  hint: string | null = null;
  /** Desktop: the generator whose cord you are pulling (the mouse works it, not your view). */
  pulling: string | null = null;
  /** Desktop: the mouse's pull speed, smoothed (m/s). */
  private deskSpeed = 0;
  /** VR: the cord in each hand, and how far the hand was from the housing last frame (m). */
  private readonly cord: Record<Handedness, { id: string; last: number; speed: number } | null> = { left: null, right: null };
  private readonly claimed: Record<Handedness, boolean> = { left: false, right: false };

  constructor(
    private readonly send: (control: string, value: number, extra?: Partial<Intent>) => void,
    private readonly pulse: (hand: Handedness, intensity: number, ms: number) => void,
  ) {}

  /** Each generator's controls (world), with its state. */
  private *controls(f: { state: WorldState; poseOf: GenFrame['poseOf'] }): Generator<{ id: string; g: GenState; what: Control; at: THREE.Vector3; frame: THREE.Matrix4 }> {
    for (const o of Object.values(f.state.parts)) {
      const g = f.state.gens?.[o.id];
      if (!isGen(o) || !g) continue;
      // (Not one in someone's hands, nor on a crane's hook: it is worked standing.)
      if (o.where === 'held' || o.where === 'hook') continue;
      const pose = f.poseOf(o.id);
      if (!pose) continue;
      const small = isSmallGen(o);
      const frame = genFrame(pose, undefined, small);
      const at = (p: THREE.Vector3): THREE.Vector3 => p.applyMatrix4(frame);
      if (small) {
        const S = SMALL_WORKS;
        yield { id: o.id, g, what: 'start', at: at(new THREE.Vector3(S.start[0] + 0.02, S.start[1], S.start[2])), frame };
        yield { id: o.id, g, what: 'fuel', at: at(new THREE.Vector3(...S.fuelFiller)), frame };
        for (const sk of S.sockets) yield { id: o.id, g, what: 'socket', at: at(new THREE.Vector3(...sk)), frame };
        yield { id: o.id, g, what: 'breaker', at: at(new THREE.Vector3(...S.breaker)), frame };
        continue;
      }
      yield { id: o.id, g, what: 'handle', at: at(handleAt(g)), frame };
      yield { id: o.id, g, what: 'decomp', at: at(new THREE.Vector3(W.decomp[0], W.decomp[1] + (g.decomp ? 0.07 : 0), W.decomp[2] + (g.decomp ? 0.05 : W.decompArm))), frame };
      yield { id: o.id, g, what: 'stop', at: at(new THREE.Vector3(W.stop[0], W.stop[1] + 0.04, W.stop[2] + (g.stop ? 0.06 : 0.07))), frame };
      yield { id: o.id, g, what: 'fuel', at: at(new THREE.Vector3(...W.fuelFiller)), frame };
      yield { id: o.id, g, what: 'oil', at: at(new THREE.Vector3(...W.oilFiller)), frame };
      // (GE2: its two sockets and the breaker's button, on the panel.)
      for (const sk of W.sockets) yield { id: o.id, g, what: 'socket', at: at(new THREE.Vector3(...sk)), frame };
      yield { id: o.id, g, what: 'breaker', at: at(new THREE.Vector3(...W.breaker)), frame };
    }
  }

  /** VR: this hand is on one of its controls (or pulling its cord). */
  busy(h: Handedness): boolean {
    return !!this.cord[h] || this.claimed[h];
  }

  /** VR: a grip pressed here would be a generator control's, not a tool's or the part's. */
  wants(f: { state: WorldState; poseOf: GenFrame['poseOf'] }, h: Handedness, pos: THREE.Vector3): boolean {
    if (this.busy(h)) return true;
    for (const c of this.controls(f)) if (((c.what === 'handle' || c.what === 'decomp' || c.what === 'stop') && c.at.distanceTo(pos) < REACH) || (c.what === 'start' && c.at.distanceTo(pos) < BUTTON_REACH)) return true;
    return false;
  }

  /** What you carry that pours into it: a jerry can or engine oil, held by you (in `hand`, or either). */
  private can(f: GenFrame, hand?: number): { id: string; kind: 'jerry' | 'engineOil'; amount: number } | null {
    for (const it of Object.values(f.state.items)) {
      if (it.place !== 'held' || it.holder !== f.playerId || (hand !== undefined && it.hand !== hand)) continue;
      if (it.kind === 'jerry' || it.kind === 'engineOil') return { id: it.id, kind: it.kind, amount: it.amount };
    }
    return null;
  }

  /** A power tool in your hands (GE2: the welder), if any. */
  private tool(f: GenFrame): { id: string; plug: string | null; name: string } | null {
    for (const it of Object.values(f.state.items)) if (it.place === 'held' && it.holder === f.playerId && PLUGS.includes(it.kind)) return { id: it.id, plug: it.plug ?? null, name: it.kind === 'charger' ? 'charger' : it.kind === 'lamp' ? 'work lamp' : it.kind === 'grinder' ? "grinder's charger" : 'welder' };
    return null;
  }

  /** What a socket or the breaker says, and what a click there sends (or null: nothing to do). */
  private panel(f: GenFrame, c: { id: string; g: GenState; what: Control }): { hint: string; send: [string, number, string] | null } {
    if (c.what === 'breaker') {
      if (!c.g.tripped) return { hint: 'The breaker: in', send: null };
      if ((c.g.heat ?? 0) > genSpec(c.g).breaker.reset) return { hint: 'The breaker has popped out: let it cool a while', send: null };
      return { hint: 'Left click: push the breaker back in', send: ['genBreaker', 1, c.id] };
    }
    const tool = this.tool(f);
    const used = Object.values(f.state.items).filter((x) => x.plug === c.id).length;
    if (!tool) return { hint: used ? `A socket: ${used} of 2 in use` : 'A socket: the welder, the battery charger, the work lamp or the grinder\'s charger plugs in here', send: null };
    if (tool.plug === c.id) return { hint: `Left click: pull the ${tool.name}'s lead out`, send: ['genPlug', 0, `${c.id}|${tool.id}`] };
    if (used >= 2) return { hint: 'Both sockets are in use', send: null };
    return { hint: `Left click: plug the ${tool.name}'s lead in (it reaches ${G.lead} m)`, send: ['genPlug', 1, `${c.id}|${tool.id}`] };
  }

  private words(c: { g: GenState; what: Control }): string {
    if (c.what === 'fuel') return `Its tank: ${c.g.fuel < 0.05 ? 'dry' : `${c.g.fuel.toFixed(1)} of ${genSpec(c.g).tank} litres of diesel`}`;
    return `The dipstick: ${c.g.oil < 0.05 ? 'no oil on it' : c.g.oil >= G.sump * 0.9 ? 'oil to the full mark' : c.g.oil >= G.sump * G.oilLow ? 'oil between the marks' : 'oil below the low mark'}`;
  }

  /** Each frame on foot. Returns whether the desktop's click was used. */
  update(f: GenFrame): boolean {
    this.hint = null;
    let used = false;
    if (!f.state.gens) {
      this.letGo(f);
      return false;
    }
    if (f.inXR) {
      this.pulling = null;
      for (const h of HANDS) this.vrHand(f, h);
      return false;
    }
    // ---- desktop ----
    if (this.pulling) {
      if (!f.held || !f.state.gens[this.pulling]) {
        this.send('genPull', -1, { ref: this.pulling });
        this.pulling = null;
        this.deskSpeed = 0;
      } else {
        // (Pulling the mouse back, toward you, is down the screen.)
        const back = Math.max(0, f.work().dy) * DESK_CORD;
        const want = f.steady ? STEADY : Math.min(DESK_MOST, back / Math.max(f.dt, 1 / 120));
        this.deskSpeed += (want - this.deskSpeed) * Math.min(1, f.dt * 18);
        this.send('genPull', this.deskSpeed, { ref: this.pulling });
        const g = f.state.gens[this.pulling];
        this.hint = g.cord >= G.cord.length - 0.01 ? 'The cord is out to its end: let go of the button' : 'Pull the mouse back, briskly: the cord';
        return true;
      }
    }
    const eye = f.camera.getWorldPosition(new THREE.Vector3());
    const look = f.camera.getWorldDirection(new THREE.Vector3());
    const can = this.can(f);
    let best: { id: string; g: GenState; what: Control; at: THREE.Vector3 } | null = null;
    let bestOff = ANGLE;
    for (const c of this.controls({ state: f.state, poseOf: f.poseOf })) {
      if (c.at.distanceTo(eye) > LOOK || !sight.seen(c.at)) continue;
      // (With a can in hand only its filler counts; with a power tool, only the panel; empty-handed, everything.)
      if (can && c.what !== (can.kind === 'jerry' ? 'fuel' : 'oil')) continue;
      if (!can && this.tool(f) && c.what !== 'socket' && c.what !== 'breaker') continue;
      const off = (look.angleTo(c.at.clone().sub(eye)) * 180) / Math.PI;
      if (off < bestOff) [best, bestOff] = [c, off];
    }
    if (!best) return false;
    const c = best;
    if (can) {
      this.hint = `${this.words(c)}.     Hold left click: pour ${can.kind === 'jerry' ? 'diesel' : 'oil'} in`;
      if (f.held && can.amount > 0) {
        this.send('genPour', CONFIG.tools.cans.pour[can.kind] * f.dt, { ref: `${c.id}|${can.id}` });
        used = true;
      }
      return used || f.click;
    }
    if (c.what === 'fuel' || c.what === 'oil') {
      this.hint = this.words(c);
      return false;
    }
    if (c.what === 'socket' || c.what === 'breaker') {
      const p = this.panel(f, c);
      this.hint = p.hint;
      if (p.send && f.click) {
        this.send(p.send[0], p.send[1], { ref: p.send[2] });
        used = true;
      }
      return used;
    }
    if (c.what === 'start') {
      const turning = c.g.running || (c.g.crank ?? 0) > 0 || c.g.rpm > 50;
      this.hint = turning ? 'Left click: the button, to stop it' : 'Left click: press the start button';
      if (f.click) {
        this.send('genStart', 1, { ref: c.id });
        used = true;
      }
      return used;
    }
    if (c.what === 'handle') {
      this.hint = f.steady ? 'Hold the button: pull the starting cord' : 'Hold left click and pull the mouse back: pull the starting cord';
      if (f.click) {
        this.pulling = c.id;
        this.deskSpeed = 0;
        f.work();
        used = true;
      }
    } else if (c.what === 'decomp') {
      this.hint = c.g.decomp ? 'The decompression lever is set: it drops as the cord is pulled' : 'Left click: set the decompression lever';
      if (f.click) {
        this.send('genDecomp', c.g.decomp ? 0 : 1, { ref: c.id });
        used = true;
      }
    } else {
      this.hint = c.g.stop ? 'Left click: the stop lever back to run' : 'Left click: the stop lever to stop';
      if (f.click) {
        this.send('genStop', c.g.stop ? 0 : 1, { ref: c.id });
        used = true;
      }
    }
    return used;
  }

  private vrHand(f: GenFrame, h: Handedness): void {
    const hand = f.hands[h];
    if (!hand.gripDown && !hand.triggerPressed) this.claimed[h] = false;
    const pull = this.cord[h];
    if (pull) {
      const g = f.state.gens?.[pull.id];
      const pose = f.poseOf(pull.id);
      if (!hand.gripDown || !hand.tracked || !g || !pose) {
        this.send('genPull', -1, { ref: pull.id });
        this.cord[h] = null;
        return;
      }
      // How fast the hand draws away from the housing is how fast the cord runs out.
      const out = new THREE.Vector3(...W.cordOut).applyMatrix4(genFrame(pose));
      const along = hand.pos.distanceTo(out);
      const speed = Math.max(0, (along - pull.last) / Math.max(f.dt, 1 / 120));
      pull.speed += (speed - pull.speed) * Math.min(1, f.dt * 25);
      pull.last = along;
      this.send('genPull', pull.speed, { ref: pull.id });
      if (pull.speed > 0.5) this.pulse(h, Math.min(1, pull.speed / 4), 20);
      return;
    }
    if (!hand.tracked || f.taken[h]) return;
    // A can in this hand, tipped over its filler: it pours.
    const can = this.can(f, h === 'left' ? 0 : 1);
    if (can) {
      const tilt = (new THREE.Vector3(0, 1, 0).applyQuaternion(hand.quat).angleTo(new THREE.Vector3(0, 1, 0)) * 180) / Math.PI;
      for (const c of this.controls({ state: f.state, poseOf: f.poseOf })) {
        if (c.what !== (can.kind === 'jerry' ? 'fuel' : 'oil')) continue;
        const over = len2(hand.pos.x - c.at.x, hand.pos.z - c.at.z) < 0.18 && hand.pos.y > c.at.y - 0.05 && hand.pos.y < c.at.y + 0.5;
        if (over && tilt > CONFIG.tools.pourTilt && can.amount > 0) {
          this.send('genPour', CONFIG.tools.cans.pour[can.kind] * f.dt, { ref: `${c.id}|${can.id}` });
          if (Math.random() < 0.2) this.pulse(h, 0.15, 20);
        }
      }
      return;
    }
    if (!hand.gripPressed && !hand.triggerPressed) return;
    let best: { id: string; g: GenState; what: Control; at: THREE.Vector3; frame: THREE.Matrix4 } | null = null;
    let bestD = REACH;
    for (const c of this.controls({ state: f.state, poseOf: f.poseOf })) {
      if (c.what === 'fuel' || c.what === 'oil') continue;
      // (The cord's handle is taken with the grip; a lever with the grip or the trigger; a socket or the breaker with the trigger.)
      if (c.what === 'handle' && !hand.gripPressed) continue;
      if ((c.what === 'socket' || c.what === 'breaker') && !hand.triggerPressed) continue;
      // (The start button: either the trigger or the grip, and a little further off: it is big.)
      const d = c.at.distanceTo(hand.pos) - (c.what === 'start' ? BUTTON_REACH - REACH : 0);
      if (d < bestD) [best, bestD] = [c, d];
    }
    if (!best) return;
    this.claimed[h] = true;
    if (best.what === 'start') {
      this.send('genStart', 1, { ref: best.id });
      this.pulse(h, 0.6, 60);
      return;
    }
    if (best.what === 'socket' || best.what === 'breaker') {
      const p = this.panel(f, best);
      if (p.send) {
        this.send(p.send[0], p.send[1], { ref: p.send[2] });
        this.pulse(h, 0.5, 40);
      }
      return;
    }
    if (best.what === 'handle') {
      const out = new THREE.Vector3(...W.cordOut).applyMatrix4(best.frame);
      this.cord[h] = { id: best.id, last: hand.pos.distanceTo(out), speed: 0 };
      this.pulse(h, 0.4, 30);
    } else {
      this.send(best.what === 'decomp' ? 'genDecomp' : 'genStop', (best.what === 'decomp' ? best.g.decomp : best.g.stop) ? 0 : 1, { ref: best.id });
      this.pulse(h, 0.5, 40);
    }
  }

  /** In a seat, or nothing to work: whatever cord you held is let go. */
  letGo(f: { state: WorldState }): void {
    for (const h of HANDS) {
      const pull = this.cord[h];
      if (pull && f.state.gens?.[pull.id]) this.send('genPull', -1, { ref: pull.id });
      this.cord[h] = null;
    }
    if (this.pulling) this.send('genPull', -1, { ref: this.pulling });
    this.pulling = null;
    this.hint = null;
  }
}
