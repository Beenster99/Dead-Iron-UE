import * as THREE from 'three';
import { CONFIG } from '../config';
import type { Intent } from '../core/intents';
import { deskAim, newJet, stepJet, toggleLit, type JetEnv, type JetEvent, type JetInput, type JetState, type Vec3 } from '../jetsuit/flight';
import type { Handedness } from '../player/xrInput';
import { wornSuit } from '../sim/jetSuit';
import type { ItemState, WorldState } from '../sim/world';
import { POD_SWITCH } from '../view/jetSuitModel';
import type { SuitPose } from '../view/jetSuitView';
import { keyName } from '../core/keybindings';
import { len2 } from '../core/math';
import { sight } from './sight';
import type { ToolHand } from './toolkit';

/**
 * THE JET SUIT IN YOUR HANDS (docs/JET_SUIT_PLAN.md): putting it on and off, lighting it up, the
 * throttles and the arms, and its fuel. The flight itself is src/jetsuit/flight.ts, stepped here
 * for your own body; the host keeps what is in its tank (sim/jetSuit.ts).
 *
 * Bought off the barn's shelves and carried in any vehicle's stores (change set 292). Put on and
 * taken off as the owner asked (28 Nov 2026: "pick up and set on floor then click again to wear
 * it, and something similar to take off and stow"): set it down on the ground, then work it there.
 * VR: a hand on the suit lying on the ground, the trigger: it is on (grip it to pick it up). The
 * start switch is the red button on top of the left pod: touch it with your right hand and pull the
 * trigger to light up or shut down; shut down on the ground, held a second, the suit comes off and
 * is set down at your feet. Lit, the triggers are the arms' throttles and each pod's exhaust points
 * where its hand points.
 * Desktop: looking at the suit lying on the ground, the left click puts it on (X picks it up
 * instead); worn, X lights it up or shuts it down; Q, shut down on the ground, takes it off and sets
 * it down in front of you. Lit: Space and C hold the throttle up and down (it stays where it is
 * left), W A S D swing both arms, the mouse turns you. A controller: its triggers and left stick.
 * Fuel: a jerry can in your hand, the suit lying (or in your other hand): look at its filler on top
 * of the tank and hold the click (VR: the can tipped over it).
 */
const J = CONFIG.jetSuit;
const HANDS: Handedness[] = ['left', 'right'];
const D2R = Math.PI / 180;
const SUIT_MID = new THREE.Vector3();
const HEAD = new THREE.Vector3();
const AIM = new THREE.Vector3();
const TILT = new THREE.Quaternion();
const X_AXIS = new THREE.Vector3(1, 0, 0);

export interface JetHandsFrame {
  state: WorldState;
  playerId: string;
  inXR: boolean;
  camera: THREE.Camera;
  hands: Record<Handedness, ToolHand>;
  /** VR: each trigger's travel, 0..1. */
  triggers: Record<Handedness, number>;
  /** Desktop keys this frame: X pressed, Q pressed, throttle up / down held, the arms (forward and right, -1..1). */
  keys: { suit: boolean; off: boolean; up: boolean; down: boolean; fwd: number; right: number };
  /** A controller (desktop): its triggers, 0..1, and how far its left stick is pushed, 0..1; null without one. */
  pad: { lt: number; rt: number; stick: number } | null;
  /** Desktop: the left button pressed this frame, and held. */
  click: boolean;
  held: boolean;
  /** Your heading (rad; 0 looks north). */
  yaw: number;
  /** Your feet and head (world). */
  feet: THREE.Vector3;
  dt: number;
  /** A suit's tank filler (world), as drawn; null if it is not drawn. */
  fillerOf: (it: ItemState) => THREE.Vector3 | null;
}

export class JetSuitHands {
  /** Your own suit's flight while you wear it. */
  jet: JetState | null = null;
  private suitId: string | null = null;
  /** What the hands ask of it, read each frame and flown with next frame. */
  readonly input: JetInput = { throttle: [0, 0], aim: [[0, -1, 0], [0, -1, 0]] };
  /** VR: where each pod is from your head (world, m), for the arms' twisting moment (flight.ts). */
  private readonly arm: [Vec3, Vec3] = [[0, 0, 0], [0, 0, 0]];
  /** Desktop: the throttle where you left it, and the arms' swing (each -1..1, eased). */
  deskThrottle = 0;
  /** Desktop: whether the controller's triggers have the throttle (the last one used), and the throttle shown. */
  private padUsed = false;
  private shownThrottle = 0;
  private readonly arms: [number, number] = [0, 0];
  /** What a click would do now, or what you see (desktop's line). */
  hint: string | null = null;
  /** Something to say once (a hard landing, a flame-out). */
  said: string | null = null;
  private sinceBurn = 0;
  private holdSwitch = 0;
  private readonly claimed: Record<Handedness, boolean> = { left: false, right: false };
  private readonly events: JetEvent[] = [];
  /** Your pods' and back's places, for the drawing. */
  readonly pose: SuitPose = { back: null, pods: [null, null], spool: [0, 0, 0], lit: false };

  constructor(
    private readonly send: (control: string, value: number, extra?: Partial<Intent>) => void,
    private readonly pulse: (hand: Handedness, intensity: number, ms: number) => void,
  ) {}

  /** Lit (lighting up or running): your hands are on its throttles. */
  get lit(): boolean {
    return !!this.jet && this.jet.lit !== 'off';
  }
  /** Shut down, its turbines still running down. */
  get spinning(): boolean {
    const j = this.jet;
    return !!j && j.lit === 'off' && j.spool[0] + j.spool[1] + j.spool[2] > 0;
  }
  get airborne(): boolean {
    return !!this.jet?.airborne;
  }
  /** Worn: the suit's id. */
  get worn(): string | null {
    return this.suitId;
  }

  /**
   * Each frame, after the hands are read: on, off, lit, the throttles and the arms, pouring. Returns
   * whether the desktop's click was used.
   */
  update(f: JetHandsFrame): boolean {
    this.hint = null;
    const suit = wornSuit(f.state, f.playerId);
    if (!suit) {
      if (this.jet && !this.jet.airborne) this.jet = null;
      // (Taken off you in the air (someone else's game): you come down without it.)
      if (this.jet) this.jet.lit = 'off';
      this.suitId = null;
      return this.offHands(f);
    }
    if (!this.jet || this.suitId !== suit.id) {
      this.jet = newJet([f.feet.x, f.feet.y, f.feet.z], suit.amount);
      this.suitId = suit.id;
      this.deskThrottle = 0;
      this.shownThrottle = 0;
    }
    const jet = this.jet;
    // The fuel burnt goes to the host about once a second.
    this.sinceBurn += f.dt;
    if (this.sinceBurn >= J.burnEvery && jet.burnt > 0) {
      this.send('suitBurn', jet.burnt, { ref: suit.id });
      jet.burnt = 0;
      this.sinceBurn = 0;
    }
    const still = jet.lit === 'off' && !jet.airborne;
    if (f.inXR) this.vr(f, suit.id, still);
    else this.desk(f, suit.id, still);
    return false;
  }

  /** Not wearing it: put it on, or pour diesel into one. */
  private offHands(f: JetHandsFrame): boolean {
    const mine = (kind: string, hand?: number) => Object.values(f.state.items).find((o) => o.kind === kind && o.place === 'held' && o.holder === f.playerId && (hand === undefined || o.hand === hand));
    const can = mine('jerry');
    // Pouring: a jerry can in hand, at a suit's filler (lying, or in your other hand).
    if (can) {
      for (const it of Object.values(f.state.items)) {
        if (it.kind !== 'jetsuit' || it.place === 'worn' || it.place === 'packed' || (it.place === 'held' && it.holder !== f.playerId)) continue;
        const at = f.fillerOf(it);
        if (!at) continue;
        const words = `The jet suit's tank: ${it.amount < 0.05 ? 'dry' : `${it.amount.toFixed(1)} of ${J.tank} litres`}`;
        if (f.inXR) {
          const h = can.hand ? 'right' : 'left';
          const hand = f.hands[h];
          const tilt = (new THREE.Vector3(0, 1, 0).applyQuaternion(hand.quat).angleTo(new THREE.Vector3(0, 1, 0)) * 180) / Math.PI;
          const over = len2(hand.pos.x - at.x, hand.pos.z - at.z) < 0.18 && hand.pos.y > at.y - 0.05 && hand.pos.y < at.y + 0.5;
          if (over && tilt > CONFIG.tools.pourTilt && can.amount > 0) this.send('suitPour', CONFIG.tools.cans.pour.jerry * f.dt, { ref: `${it.id}|${can.id}` });
          continue;
        }
        const eye = f.camera.getWorldPosition(new THREE.Vector3());
        const look = f.camera.getWorldDirection(new THREE.Vector3());
        if (at.distanceTo(eye) > 2.4 || look.angleTo(at.clone().sub(eye)) > 10 * D2R || !sight.seen(at)) continue;
        this.hint = `${words}.     Hold left click: pour diesel in`;
        if (f.held && can.amount > 0) this.send('suitPour', CONFIG.tools.cans.pour.jerry * f.dt, { ref: `${it.id}|${can.id}` });
        return f.held || f.click;
      }
    }
    // Putting it on: one lying on the ground, worked with an empty hand (what is in hand is set down or stowed first).
    const heldIn = (n?: number) => Object.values(f.state.items).some((o) => o.place === 'held' && o.holder === f.playerId && (n === undefined || o.hand === n));
    const busy = heldIn();
    let lying: ItemState | null = null;
    let best = Infinity;
    if (f.inXR) {
      for (const it of Object.values(f.state.items)) {
        if (it.kind !== 'jetsuit' || it.place !== 'ground' || !it.at) continue;
        const mid = SUIT_MID.set(it.at[0], it.at[1] + 0.3, it.at[2]);
        for (const h of HANDS) {
          const hand = f.hands[h];
          if (!hand.tracked || heldIn(h === 'left' ? 0 : 1)) continue;
          const d = hand.pos.distanceTo(mid);
          if (d < J.wearReach && d < best && hand.triggerPressed) [lying, best] = [it, d];
        }
      }
      if (lying) {
        this.send('suitWear', 1, { ref: lying.id });
        for (const h of HANDS) this.pulse(h, 0.6, 80);
      }
      return false;
    }
    if (busy) return false;
    const eye = f.camera.getWorldPosition(new THREE.Vector3());
    const look = f.camera.getWorldDirection(new THREE.Vector3());
    for (const it of Object.values(f.state.items)) {
      if (it.kind !== 'jetsuit' || it.place !== 'ground' || !it.at) continue;
      const mid = new THREE.Vector3(it.at[0], it.at[1] + 0.3, it.at[2]);
      const off = look.angleTo(mid.clone().sub(eye));
      if (mid.distanceTo(eye) > CONFIG.interaction.pickReach || off > 14 * D2R || off >= best || !sight.near(mid, CONFIG.interaction.stowedTol)) continue;
      [lying, best] = [it, off];
    }
    if (!lying) return false;
    this.hint = `Left click: put the jet suit on (${lying.amount.toFixed(1)} of ${J.tank} litres of diesel in it)     ${keyName('jetSuit')}: pick it up`;
    if (f.click) {
      this.send('suitWear', 1, { ref: lying.id });
      return true;
    }
    if (f.keys.suit) this.send('itemTake', 1, { ref: lying.id });
    return false;
  }

  /** Take it off: set down on the ground a little in front of your feet, facing you. */
  private takeOff(f: JetHandsFrame, id: string): void {
    const ahead = 0.7;
    const x = f.feet.x - Math.sin(f.yaw) * ahead;
    const z = f.feet.z - Math.cos(f.yaw) * ahead;
    this.send('suitWear', 0, { ref: id, args: [x, z, f.yaw + Math.PI] });
  }

  private desk(f: JetHandsFrame, id: string, still: boolean): void {
    const jet = this.jet!;
    if (f.keys.suit) this.light(jet);
    if (f.keys.off && still && jet.spool[2] < 0.02) {
      this.takeOff(f, id);
      return;
    }
    // The throttle: held where it is left. A controller's trigger IS the throttle, of both arms at
    // once (owner, 28 Nov 2026: one trigger each had one arm pushing alone): either trigger, the
    // further pulled, and let go it idles.
    this.deskThrottle = Math.max(0, Math.min(1, this.deskThrottle + ((f.keys.up ? 1 : 0) - (f.keys.down ? 1 : 0)) * J.desk.rate * f.dt));
    const lit = jet.lit !== 'off';
    if (!lit) this.deskThrottle = 0;
    const pull = f.pad ? Math.max(f.pad.lt, f.pad.rt) : 0;
    if (pull > 0.02) this.padUsed = true;
    else if (f.keys.up || f.keys.down) this.padUsed = false;
    const throttle = this.padUsed ? (pull > 0.02 ? pull : 0) : this.deskThrottle;
    this.shownThrottle = throttle;
    this.input.throttle[0] = throttle;
    this.input.throttle[1] = throttle;
    // The arms swing toward where the keys (or the left stick) ask, at `armRate` (`padArmRate` for a stick).
    const stick = f.pad ? f.pad.stick > 0.1 : false;
    const step = ((stick ? J.desk.padArmRate : J.desk.armRate) / J.desk.armDeg) * f.dt;
    const want = lit ? [f.keys.fwd, f.keys.right] : [0, 0];
    for (let k = 0; k < 2; k++) this.arms[k] += Math.max(-step, Math.min(step, want[k] - this.arms[k]));
    deskAim(f.yaw, this.arms[0], this.arms[1], J.desk.armDeg, this.input.aim[0]);
    this.input.arm = undefined;
    this.input.aim[1][0] = this.input.aim[0][0];
    this.input.aim[1][1] = this.input.aim[0][1];
    this.input.aim[1][2] = this.input.aim[0][2];
    this.hint = this.line(still);
    // Your pods, drawn low at your sides in front of you, along their exhausts.
    const cam = f.camera;
    for (const [i, side] of [[0, -1], [1, 1]] as const) {
      const pod = (this.pose.pods[i] ??= { pos: new THREE.Vector3(), quat: new THREE.Quaternion() });
      pod.pos.set(side * 0.3, -0.5, -0.5).applyMatrix4(cam.matrixWorld);
      const dir = new THREE.Vector3(...this.input.aim[i]);
      pod.quat.setFromUnitVectors(new THREE.Vector3(0, 0, -1), dir);
    }
    this.backPose(f);
  }

  private vr(f: JetHandsFrame, id: string, still: boolean): void {
    const jet = this.jet!;
    for (const h of HANDS) if (!f.hands[h].triggerDown && !f.hands[h].triggerPressed) this.claimed[h] = false;
    // Each pod on its hand, its exhaust out of the front of your fist (turned by `aimTilt` from the
    // controller's pointing: owner, 28 Nov 2026). Each pod's place from your head goes with it, so
    // the two arms' sideways pushes twist you round (one forward, one back: flight.ts).
    TILT.setFromAxisAngle(X_AXIS, -J.aimTilt * D2R);
    f.camera.getWorldPosition(HEAD);
    let both = true;
    for (const [i, h] of [[0, 'left'], [1, 'right']] as const) {
      const hand = f.hands[h];
      const pod = (this.pose.pods[i] ??= { pos: new THREE.Vector3(), quat: new THREE.Quaternion() });
      if (!hand.tracked) {
        both = false;
        continue;
      }
      pod.pos.copy(hand.pos);
      pod.quat.copy(hand.quat).multiply(TILT);
      const d = AIM.set(0, 0, -1).applyQuaternion(pod.quat);
      this.input.aim[i][0] = d.x;
      this.input.aim[i][1] = d.y;
      this.input.aim[i][2] = d.z;
      this.arm[i][0] = hand.pos.x - HEAD.x;
      this.arm[i][1] = hand.pos.y - HEAD.y;
      this.arm[i][2] = hand.pos.z - HEAD.z;
    }
    // (A hand not seen: no twist, rather than one from where it was last.)
    this.input.arm = both ? this.arm : undefined;
    // The start switch on the left pod, worked by the right hand's trigger.
    const sw = this.pose.pods[0] ? new THREE.Vector3(...POD_SWITCH).applyQuaternion(this.pose.pods[0].quat).add(this.pose.pods[0].pos) : null;
    const right = f.hands.right;
    const onSwitch = !!sw && right.tracked && right.pos.distanceTo(sw) < J.switchReach;
    if (onSwitch && right.triggerPressed && !this.claimed.right) {
      this.claimed.right = true;
      this.light(jet);
      this.pulse('right', 0.5, 50);
      this.holdSwitch = 0;
    }
    // (Shut down on the ground, the switch held: the suit comes off into your hand.)
    if (onSwitch && right.triggerDown && still && jet.spool[2] < 0.02) {
      this.holdSwitch += f.dt;
      if (this.holdSwitch > 1) {
        this.takeOff(f, id);
        this.pulse('right', 0.8, 120);
        this.holdSwitch = 0;
      }
    } else if (!onSwitch || !right.triggerDown) this.holdSwitch = 0;
    // The triggers are the throttles (not the right one while it is on the switch).
    this.input.throttle[0] = f.triggers.left;
    this.input.throttle[1] = this.claimed.right ? 0 : f.triggers.right;
    // A buzz in each hand as its turbines spool.
    if (jet.lit !== 'off' && Math.random() < 0.3) for (const [i, h] of [[0, 'left'], [1, 'right']] as const) if (jet.spool[i] > J.idle + 0.05) this.pulse(h, 0.1 + 0.4 * jet.spool[i], 16);
    this.backPose(f);
  }

  private light(jet: JetState): void {
    if (jet.lit === 'off' && jet.fuel <= 0) {
      this.said = 'The jet suit\'s tank is dry: fill it from a jerry can (take it off first).';
      return;
    }
    toggleLit(jet);
    if (jet.lit === 'starting') this.said = 'Lighting up...';
  }

  private backPose(f: JetHandsFrame): void {
    const head = f.camera.getWorldPosition(new THREE.Vector3());
    const e = new THREE.Euler().setFromQuaternion(f.camera.getWorldQuaternion(new THREE.Quaternion()), 'YXZ');
    const body = new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 1, 0), e.y);
    const back = (this.pose.back ??= { pos: new THREE.Vector3(), quat: new THREE.Quaternion() });
    back.pos.set(0, -0.42, 0.13).applyQuaternion(body).add(head);
    back.quat.copy(body);
    const jet = this.jet;
    this.pose.lit = !!jet && jet.lit !== 'off';
    this.pose.spool = jet ? jet.spool : [0, 0, 0];
  }

  /**
   * VR: the card over your left fist while you wear it (owner, 28 Nov 2026: "I couldn't figure out
   * how to get the jetpack off in VR"): the first line big (split at double spaces), then what the
   * hands do now. Kept arrays: the card redraws only when the words change.
   */
  vrCard(): string[] {
    const jet = this.jet;
    const c = this.card;
    c.length = 0;
    if (!jet || !this.suitId) return c;
    const fuel = `${jet.fuel.toFixed(1)} l`;
    if (jet.lit === 'off' && (jet.airborne || jet.spool[2] >= 0.02)) c.push(`JET SUIT  ${fuel}  running down`, 'Red switch, right trigger: light it up again');
    else if (jet.lit === 'off') c.push(`JET SUIT  ${fuel}  of diesel: shut down`, 'Right hand on the red switch, trigger: light up', 'Hold the trigger there 1 s: take the suit off');
    else if (jet.lit === 'starting') c.push(`JET SUIT  ${fuel}  lighting up...`, 'Red switch, right trigger: shut down');
    else c.push(`JET SUIT  ${fuel}  ${Math.round(jet.thrust[0] + jet.thrust[1] + jet.thrust[2])} N`, 'Triggers: throttle. Fists point the jets', 'One fist forward, one back: turn');
    return c;
  }
  private readonly card: string[] = [];

  /** The desktop's line: what it holds and what the keys do. */
  private line(still: boolean): string {
    const jet = this.jet!;
    const fuel = `${jet.fuel.toFixed(1)} l`;
    if (jet.lit === 'off') return `JET SUIT · ${fuel} of diesel · ${keyName('jetSuit')}: light it up${still ? `   ${keyName('putDown')}: take it off (set down in front of you)` : ''}`;
    if (jet.lit === 'starting') return `JET SUIT · lighting up... · ${fuel} · ${keyName('jetSuit')}: shut it down`;
    const thrust = jet.thrust[0] + jet.thrust[1] + jet.thrust[2];
    const head = `JET SUIT · throttle ${Math.round(this.shownThrottle * 100)}% · thrust ${Math.round(thrust)} N · ${fuel}`;
    // (With a controller in use: its own words, as the prompt bar does not name triggers or sticks.)
    if (this.padUsed) return `${head} · triggers: throttle · left stick: arms · right stick: look · ${keyName('jetSuit')}: shut down`;
    return `${head} · ${keyName('jump')} / ${keyName('crouch')}: throttle up, down   ${keyName('forward')} ${keyName('left')} ${keyName('back')} ${keyName('right')}: arms   ${keyName('jetSuit')}: shut down`;
  }

  /**
   * Called in place of walking while it flies you (and each frame you wear it lit): one frame of
   * flight from where your feet are. Returns whether you are off the ground (the flight places you).
   */
  fly(dt: number, feet: THREE.Vector3, env: JetEnv): boolean {
    const jet = this.jet;
    if (!jet) return false;
    if (!jet.airborne) {
      jet.pos[0] = feet.x;
      jet.pos[1] = feet.y;
      jet.pos[2] = feet.z;
      if (jet.lit === 'off' && jet.spool[2] <= 0) return false;
    }
    this.events.length = 0;
    stepJet(jet, this.input, env, dt, this.events);
    for (const e of this.events) {
      if (e.type === 'flameout') this.said = 'The turbines have flamed out: the tank is dry.';
      if (e.type === 'lit') this.said = 'Lit: the triggers are the throttles.';
      if (e.type === 'landed' && e.speed > J.hardLanding) this.said = `A hard landing (${e.speed.toFixed(1)} m/s).`;
    }
    return jet.airborne;
  }

  /** For the headless checks: fly `seconds` at once from where the suit is, at a steady throttle and arm swing. */
  simulate(seconds: number, throttle: number, fwd: number, right: number, yaw: number, env: JetEnv): { pos: Vec3; vel: Vec3; fuel: number; airborne: boolean } | null {
    const jet = this.jet;
    if (!jet) return null;
    const aim = deskAim(yaw, fwd, right, J.desk.armDeg, [0, 0, 0]);
    const input: JetInput = { throttle: [throttle, throttle], aim: [aim, aim] };
    for (let t = 0; t < seconds; t += 1 / 60) stepJet(jet, input, env, 1 / 60);
    return { pos: [...jet.pos], vel: [...jet.vel], fuel: jet.fuel, airborne: jet.airborne };
  }
}
