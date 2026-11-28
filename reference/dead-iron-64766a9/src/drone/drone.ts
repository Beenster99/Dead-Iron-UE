/**
 * The drone in the game (Workboat World's, from its `next` branch, as the owner asked: "the
 * handheld drone with the same functionality as in the boat game"; its flight is flight.ts; an
 * original design, no maker's): launched from your hand,
 * flown from its camera, home to your hand; and the other players' drones, from their poses.
 *
 *   launched   the toolbar's 4 (or the backpack in VR) puts it in your hand; the left button
 *              (VR: the trigger) throws it up off your hand, and you're looking through its
 *              camera: desktop, the screen is its view; VR, the goggles (your view is at the
 *              drone, your own head doing the looking; your body stays where it stood)
 *   flown      desktop: W A S D ahead, back and sideways, Space / C up and down, the mouse turns
 *              it and tilts its camera, Shift sport (fast), the right button cine (slow, smooth);
 *              VR (mode 2, as drone pilots fly): the left stick up and down and turning, the
 *              right stick ahead, back and sideways; A held sport, the left trigger cine
 *   photos     desktop: the left button or N; VR: the right trigger: in the game only, never a
 *              file (owner, 23 Nov 2026): the photo wall at home and, looking down, the plan board
 *              (sim/photos.ts, App.dronePhoto)
 *   your eyes  desktop: 4 ; VR: X: back to your own eyes, the drone hovering where it is; again,
 *              back in it
 *   home       desktop: R or 0; VR: B: it flies itself back to your hand (and does, its battery
 *              empty); there, it's back in your backpack
 *
 * Drawn: one mesh for its body and one for its props' discs (two draw calls a drone), and
 * nothing while you're looking through it (you're inside it). Its buzz: a hum that rises as it
 * works harder, heard from where you are.
 *
 * Its HUD (owner, 7 Nov 2026: "a kind of HUD overlay, like a real drone that shows the home
 * point ... where the person with the controller is"), while you look through it, desktop and
 * VR alike (drawn in the scene, not on the screen, so the goggles have it too; two draw calls):
 *   home point  an H in a ring where you stand, drawn over everything (seen through trees and
 *               hills), the same size on the screen however far off
 *   the strip   low in the view (as a drone's screen has it): an arrow pointing home (turned as
 *               home lies from where the camera looks, so it points even when home is behind),
 *               how far home is, its height, its speed, its battery, CINE when it's on
 */
import * as THREE from 'three';
import { CONFIG } from '../config';
import type { WorldState } from '../sim/world';
import { flatMaterial, mergeParts, part } from '../view/geometry';
import { launchDrone, stepDrone, type DroneEnv, type DroneInput, type DroneState, type Vec3 } from './flight';
import { len2, len3 } from '../core/math';

/** A drone as the other players are told of it (their pose): where (world), its heading and its camera's tilt. */
export type DronePose = [number, number, number, number, number];

export interface DroneCtx {
  world: WorldState;
  me: string;
  /** Your hand (world): where it comes home to. */
  home: Vec3;
  /** The lowest it may fly at (x, z): the sea's surface or the ground, whichever is higher. */
  floor(x: number, z: number): number;
  /** The sticks and buttons this frame (the app reads them: desktop keys and mouse, or the VR controllers). */
  input: DroneInput & { yawDelta?: number };
  /** Where you are listening from (world), for its buzz. */
  ear: THREE.Vector3;
  notify(text: string, seconds: number): void;
  /** The sound's context and where its hum goes (the effects' level), once sound is on. */
  audio(): { ctx: AudioContext; out: AudioNode } | null;
}

export class Drone {
  /** In the scene: your drone and the other players'. */
  readonly root = new THREE.Group();
  /** Flying (null: in your backpack, or your hand). */
  state: DroneState | null = null;
  /** You're looking through it (its camera is your view). */
  view = false;
  private readonly mine: THREE.Object3D;
  private readonly peers = new Map<string, THREE.Object3D>();
  private hum: { osc: OscillatorNode; gain: GainNode; filter: BiquadFilterNode } | null = null;
  /** The HUD: the home point's marker, and the strip low in the view (its canvas redrawn a few times a second). */
  private readonly homeMark: THREE.Sprite;
  private readonly strip: THREE.Mesh;
  private stripCanvas: HTMLCanvasElement | null = null;
  private stripTex: THREE.CanvasTexture | null = null;
  private stripT = 0;
  private stripText = '';

  constructor() {
    this.root.name = 'drones';
    this.mine = droneObject();
    this.mine.visible = false;
    this.root.add(this.mine);
    const c = CONFIG.drone.hud;
    this.homeMark = new THREE.Sprite(new THREE.SpriteMaterial({ map: homeTexture(), depthTest: false, depthWrite: false, transparent: true }));
    this.homeMark.renderOrder = 1000;
    this.homeMark.visible = false;
    this.strip = new THREE.Mesh(new THREE.PlaneGeometry(c.stripW, c.stripW / 4), new THREE.MeshBasicMaterial({ transparent: true, depthTest: false, depthWrite: false }));
    this.strip.renderOrder = 1001;
    this.strip.visible = false;
    this.root.add(this.homeMark, this.strip);
  }

  /**
   * The HUD this frame (after the view's placed: `eye`, `look` the camera's world place and
   * turn), toward `home` (world: where you stand); hidden unless you're looking through it.
   */
  updateHud(dt: number, eye: THREE.Vector3, look: THREE.Quaternion, home: THREE.Vector3, cine: boolean): void {
    const s = this.state;
    const on = this.view && !!s;
    this.homeMark.visible = this.strip.visible = on;
    if (!on || !s) return;
    const c = CONFIG.drone.hud;
    // The home point: where you stand, the same size on the screen whatever its distance.
    const dist = eye.distanceTo(home);
    this.homeMark.position.copy(home);
    this.homeMark.scale.setScalar(Math.max(0.05, dist * c.markSize));
    // The strip: low and ahead in the view, facing you.
    this.strip.position.set(0, c.stripDown, -c.stripOut).applyQuaternion(look).add(eye);
    this.strip.quaternion.copy(look);
    this.stripT -= dt;
    if (this.stripT > 0) return;
    this.stripT = 1 / c.redrawHz;
    // Which way home lies from where the camera looks (in the level: + to the right).
    const fwd = new THREE.Vector3(0, 0, -1).applyQuaternion(look);
    const toHome = Math.atan2(home.x - s.pos[0], -(home.z - s.pos[2]));
    const facing = Math.atan2(fwd.x, -fwd.z);
    const rel = Math.atan2(Math.sin(toHome - facing), Math.cos(toHome - facing));
    const flat = len2(home.x - s.pos[0], home.z - s.pos[2]);
    const kn = len2(s.vel[0], s.vel[2]) * 3.6;
    const text = `${Math.round(rel * 20)}|${Math.round(flat)}|${Math.round(s.pos[1])}|${Math.round(kn)}|${Math.round(s.battery * 100)}|${cine ? 1 : 0}`;
    if (text === this.stripText) return;
    this.stripText = text;
    this.drawStrip(rel, flat, s.pos[1], kn, s.battery, cine);
  }

  /** The strip's picture: the arrow home and the distance on the left, the readings on the right. */
  private drawStrip(rel: number, flat: number, alt: number, kn: number /* km/h */, battery: number, cine: boolean): void {
    if (typeof document === 'undefined') return;
    if (!this.stripCanvas) {
      this.stripCanvas = document.createElement('canvas');
      this.stripCanvas.width = 512;
      this.stripCanvas.height = 128;
      this.stripTex = new THREE.CanvasTexture(this.stripCanvas);
      (this.strip.material as THREE.MeshBasicMaterial).map = this.stripTex;
      (this.strip.material as THREE.MeshBasicMaterial).needsUpdate = true;
    }
    const g = this.stripCanvas.getContext('2d');
    if (!g) return;
    g.clearRect(0, 0, 512, 128);
    g.fillStyle = 'rgba(10, 16, 20, 0.45)';
    g.beginPath();
    g.roundRect(4, 4, 504, 120, 18);
    g.fill();
    // The arrow home, in a ring, H at its tip.
    g.save();
    g.translate(64, 64);
    g.strokeStyle = 'rgba(255,255,255,0.7)';
    g.lineWidth = 3;
    g.beginPath();
    g.arc(0, 0, 50, 0, Math.PI * 2);
    g.stroke();
    g.rotate(rel);
    g.fillStyle = '#ffd34a';
    g.beginPath();
    g.moveTo(0, -42);
    g.lineTo(16, 6);
    g.lineTo(0, -4);
    g.lineTo(-16, 6);
    g.closePath();
    g.fill();
    g.restore();
    g.fillStyle = '#ffffff';
    g.font = 'bold 34px system-ui, sans-serif';
    g.textBaseline = 'middle';
    g.fillText(`H ${flat < 1000 ? `${Math.round(flat)} m` : `${(flat / 1000).toFixed(2)} km`}`, 128, 40);
    g.font = '26px system-ui, sans-serif';
    g.fillStyle = battery < CONFIG.drone.lowShare ? '#ff8a6a' : '#dfe8ee';
    g.fillText(`↑ ${Math.round(alt)} m   ${Math.round(kn)} km/h   ${Math.round(battery * 100)} %${cine ? '   CINE' : ''}`, 128, 90);
    this.stripTex!.needsUpdate = true;
  }

  /** The HUD's two things (left out of a photograph). */
  get hudParts(): THREE.Object3D[] {
    return [this.homeMark, this.strip];
  }

  /** Is it out (flying, or coming home)? */
  get active(): boolean {
    return !!this.state;
  }

  /** Off your hand at `at` (world), facing `yaw`: you're looking through it. */
  launch(at: THREE.Vector3, yaw: number): void {
    this.state = launchDrone([at.x, at.y, at.z], yaw);
    this.view = true;
  }

  /** Home to your hand, by itself (your view back to your own eyes). */
  recall(notify?: (t: string, s: number) => void): void {
    if (!this.state) return;
    this.state.mode = 'home';
    this.view = false;
    notify?.('Drone: coming back to you', 2);
  }

  /** Your own eyes, or back in the drone. */
  toggleView(): void {
    if (this.state && this.state.mode === 'flying') this.view = !this.view;
  }

  /** Each frame: flown (only while you're looking through it: let alone, it holds its place), drawn, heard. */
  update(dt: number, ctx: DroneCtx): void {
    const s = this.state;
    if (s) {
      const input: DroneInput = this.view ? ctx.input : { fwd: 0, right: 0, up: 0, turn: 0, tilt: s.camTilt, sport: false, cine: false };
      const env: DroneEnv = { floor: ctx.floor, home: ctx.home };
      // (Desktop: the mouse turns it straight away, as a look does; then its camera pans after.)
      if (this.view && ctx.input.yawDelta) s.yaw = Math.atan2(Math.sin(s.yaw + ctx.input.yawDelta), Math.cos(s.yaw + ctx.input.yawDelta));
      for (const e of stepDrone(s, input, env, dt)) {
        if (e.type === 'low') ctx.notify(`Drone battery low (${Math.round(s.battery * 100)} %): R (VR: B) brings it home`, 4);
        else if (e.type === 'empty') ctx.notify('Drone battery flat: it\'s flying itself home', 4);
        else if (e.type === 'range') ctx.notify('Drone at the edge of its radio\'s reach', 3);
        else if (e.type === 'home') {
          this.state = null;
          this.view = false;
          ctx.notify('Drone back in your hand (and your backpack)', 2.5);
        }
      }
    }
    // Drawn: yours (not while you're inside it), tipped into its moves.
    const st = this.state;
    this.mine.visible = !!st && !this.view;
    if (st) place(this.mine, st.pos, st.yaw, st.pitch, st.roll);
    this.updatePeers(ctx);
    this.sound(ctx);
  }

  /** Its camera's place and turn (world): level on its gimbal, panned and tilted as it is. */
  cameraPose(outPos: THREE.Vector3, outQuat: THREE.Quaternion): boolean {
    const s = this.state;
    if (!s) return false;
    outPos.set(s.pos[0], s.pos[1] - 0.035, s.pos[2]);
    outQuat.setFromEuler(new THREE.Euler(s.camTilt, s.camYaw, 0, 'YXZ'));
    return true;
  }

  /** Desktop: the view put at its camera (after the app has placed the camera), its lens's width. */
  applyCamera(camera: THREE.PerspectiveCamera): boolean {
    if (!this.view || !camera.parent) return false;
    const p = new THREE.Vector3();
    const q = new THREE.Quaternion();
    if (!this.cameraPose(p, q)) return false;
    const parent = camera.parent;
    parent.updateWorldMatrix(true, false);
    camera.position.copy(parent.worldToLocal(p));
    camera.quaternion.copy(parent.getWorldQuaternion(new THREE.Quaternion()).invert().multiply(q));
    camera.updateMatrixWorld(true);
    return true;
  }

  /** For the other players (your pose): where it is, its heading and camera tilt; null if it isn't out. */
  pose(): DronePose | null {
    const s = this.state;
    if (!s) return null;
    const r = (x: number) => Math.round(x * 1000) / 1000;
    return [r(s.pos[0]), r(s.pos[1]), r(s.pos[2]), r(s.yaw), r(s.camTilt)];
  }

  /** The other players' drones, where their poses say. */
  private updatePeers(ctx: DroneCtx): void {
    const seen = new Set<string>();
    for (const p of Object.values(ctx.world.players)) {
      const d = p.id !== ctx.me ? p.pose?.drone : null;
      if (!d) continue;
      seen.add(p.id);
      let o = this.peers.get(p.id);
      if (!o) {
        o = droneObject();
        this.peers.set(p.id, o);
        this.root.add(o);
      }
      place(o, [d[0], d[1], d[2]], d[3], 0, 0);
    }
    for (const [id, o] of this.peers)
      if (!seen.has(id)) {
        o.removeFromParent();
        this.peers.delete(id);
      }
  }

  /** Its hum: higher and louder the harder it's working, quieter the further it is from you. */
  private sound(ctx: DroneCtx): void {
    const au = ctx.audio();
    const s = this.state;
    if (!au) return;
    const ac = au.ctx;
    if (s && !this.hum) {
      const osc = ac.createOscillator();
      osc.type = 'sawtooth';
      const filter = ac.createBiquadFilter();
      filter.type = 'lowpass';
      filter.frequency.value = 900;
      const gain = ac.createGain();
      gain.gain.value = 0;
      osc.connect(filter).connect(gain).connect(au.out);
      osc.start();
      this.hum = { osc, gain, filter };
    }
    if (!this.hum) return;
    if (!s) {
      this.hum.gain.gain.setTargetAtTime(0, ac.currentTime, 0.1);
      if (this.hum.gain.gain.value < 0.001) {
        this.hum.osc.stop();
        this.hum = null;
      }
      return;
    }
    const work = Math.min(1, (len3(s.vel[0], s.vel[1], s.vel[2]) / CONFIG.drone.sportMs) * 0.8 + Math.abs(s.pitch) + Math.abs(s.roll));
    const d = this.view ? 0.5 : ctx.ear.distanceTo(new THREE.Vector3(...s.pos));
    this.hum.osc.frequency.setTargetAtTime(170 + 90 * work, ac.currentTime, 0.1);
    this.hum.gain.gain.setTargetAtTime((0.05 + 0.04 * work) / (1 + (d / 8) ** 2), ac.currentTime, 0.1);
  }

  dispose(): void {
    this.hum?.osc.stop();
    this.hum = null;
  }
}

/** A drone's two meshes (its body, its props' discs) in one group. */
export function droneObject(): THREE.Object3D {
  const g = new THREE.Group();
  g.add(new THREE.Mesh(droneGeometry(), flatMaterial()));
  g.add(new THREE.Mesh(dronePropsGeometry(), new THREE.MeshLambertMaterial({ color: 0xd8dde0, transparent: true, opacity: 0.35, depthWrite: false })));
  g.name = 'drone';
  return g;
}

/** At `pos` (world), heading `yaw`, tipped nose down by `pitch`, right side down by `roll`. */
function place(o: THREE.Object3D, pos: readonly number[], yaw: number, pitch: number, roll: number): void {
  o.position.set(pos[0], pos[1], pos[2]);
  o.rotation.set(-pitch, yaw, -roll, 'YXZ');
}

/** The home point's mark: an H in a ring, white with a dark edge (drawn once). */
let homeTex: THREE.Texture | null = null;
function homeTexture(): THREE.Texture | null {
  if (homeTex || typeof document === 'undefined') return homeTex;
  const cv = document.createElement('canvas');
  cv.width = cv.height = 128;
  const g = cv.getContext('2d');
  if (!g) return null;
  g.lineWidth = 10;
  g.strokeStyle = 'rgba(10,16,20,0.8)';
  g.beginPath();
  g.arc(64, 64, 52, 0, Math.PI * 2);
  g.stroke();
  g.lineWidth = 6;
  g.strokeStyle = '#ffd34a';
  g.stroke();
  g.font = 'bold 64px system-ui, sans-serif';
  g.textAlign = 'center';
  g.textBaseline = 'middle';
  g.lineWidth = 8;
  g.strokeStyle = 'rgba(10,16,20,0.8)';
  g.strokeText('H', 64, 68);
  g.fillStyle = '#ffffff';
  g.fillText('H', 64, 68);
  homeTex = new THREE.CanvasTexture(cv);
  return homeTex;
}

const DARK = 0x1c1f22;

/** A thin round bar from `a` to `b`. */
function rod(a: readonly number[], b: readonly number[], r: number, colour: number): THREE.BufferGeometry {
  const from = new THREE.Vector3(a[0], a[1], a[2]);
  const to = new THREE.Vector3(b[0], b[1], b[2]);
  const g = new THREE.CylinderGeometry(r, r, from.distanceTo(to), 6);
  g.applyQuaternion(new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0, 1, 0), to.clone().sub(from).normalize()));
  g.translate((from.x + to.x) / 2, (from.y + to.y) / 2, (from.z + to.z) / 2);
  return part(g, colour);
}

/**
 * The drone's shape (Workboat World's; an original design): a small camera quadcopter about
 * 0.35 m across, its body a dark shell with an orange stripe, four arms out to its motors, the
 * camera on its gimbal under the nose, two little skids. In its own axes: the nose toward -z,
 * y up, its middle at the origin.
 */
function droneGeometry(): THREE.BufferGeometry {
  const arms: THREE.BufferGeometry[] = [];
  for (const [x, z] of MOTORS) {
    arms.push(rod([0, 0, 0], [x, 0.008, z], 0.009, DARK));
    arms.push(part(new THREE.CylinderGeometry(0.017, 0.019, 0.03, 10).translate(x, 0.018, z), 0x3a3e42)); // its motor
  }
  return mergeParts([
    part(new THREE.BoxGeometry(0.11, 0.045, 0.17), 0x2c3034), // the body
    part(new THREE.BoxGeometry(0.112, 0.012, 0.172).translate(0, 0.012, 0), 0xe8741a), // its stripe
    part(new THREE.BoxGeometry(0.08, 0.02, 0.06).translate(0, 0.03, 0.03), 0x3a3e42), // the battery on its back
    ...arms,
    part(new THREE.SphereGeometry(0.022, 10, 8).translate(0, -0.035, -0.07), DARK), // the camera on its gimbal
    part(new THREE.CylinderGeometry(0.011, 0.011, 0.01, 10).rotateX(Math.PI / 2).translate(0, -0.035, -0.092), 0x0d1b2a), // its lens
    ...[-0.04, 0.04].map((x) => part(new THREE.BoxGeometry(0.008, 0.035, 0.11).translate(x, -0.04, 0.01), DARK)), // the skids
  ]);
}
const MOTORS = [
  [0.13, -0.11],
  [-0.13, -0.11],
  [0.13, 0.11],
  [-0.13, 0.11],
];

/** The drone's props: a pale disc on each motor (spinning props seen as a blur), one geometry. */
function dronePropsGeometry(): THREE.BufferGeometry {
  return mergeParts(MOTORS.map(([x, z]) => part(new THREE.CylinderGeometry(0.075, 0.075, 0.003, 18).translate(x, 0.036, z), 0xd8dde0)));
}
