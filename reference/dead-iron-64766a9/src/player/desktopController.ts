import * as THREE from 'three';
import { CONFIG } from '../config';
import type { Keyboard } from '../core/keyboard';

/**
 * First-person camera for desktop browsers (from Workboat World). Click the canvas to
 * capture the mouse (pointer lock), Esc to release. WASD walks (the displacement is applied
 * to the Locomotion, which keeps you out of solid things), Shift runs, C crouches; J toggles
 * a free-fly debug camera.
 */
export class DesktopController {
  private yaw = 0;
  private pitch = -0.1;
  private readonly position = new THREE.Vector3(0, CONFIG.desktop.eyeHeight, 0);
  private readonly euler = new THREE.Euler(0, 0, 0, 'YXZ');
  private readonly move = new THREE.Vector3();
  private eye = CONFIG.desktop.eyeHeight;
  mode: 'walk' | 'fly' = 'walk';
  /** Walking displacement this frame in world axes, set by update(). */
  readonly walk = { x: 0, z: 0 };
  /** Mouse look frozen (a menu is up). */
  lookFrozen = false;

  constructor(
    private readonly camera: THREE.PerspectiveCamera,
    private readonly canvas: HTMLCanvasElement,
    private readonly keyboard: Keyboard,
  ) {
    canvas.addEventListener('click', (e) => {
      // (A finger's tap is not a mouse to capture, and an iPad has no pointer lock at all.)
      if ((e as PointerEvent).pointerType === 'touch' || !canvas.requestPointerLock) return;
      if (document.pointerLockElement !== canvas) canvas.requestPointerLock();
    });
    // The right button held: look round, even with a hand on a control.
    document.addEventListener('mousedown', (e) => {
      if (e.button === 2) this.lookHeld = true;
    });
    document.addEventListener('mouseup', (e) => {
      if (e.button === 2) this.lookHeld = false;
    });
    document.addEventListener('mousemove', (e) => {
      if (document.pointerLockElement !== canvas || this.lookFrozen) return;
      // A hand on a control works it with the mouse (the app hands it on: takeWork), unless the right button is held.
      if (this.handOnMouse && !this.lookHeld) {
        this.workX += e.movementX || 0;
        this.workY += e.movementY || 0;
        return;
      }
      const s = CONFIG.desktop.lookSensitivity;
      if (e.movementX || e.movementY) this.lookedAt = performance.now() / 1000;
      // (A mouse event without its movement, as some browsers send, moves nothing: never NaN.)
      this.yaw -= (e.movementX || 0) * s;
      this.pitch = THREE.MathUtils.clamp(this.pitch - (e.movementY || 0) * s, -1.5, 1.5);
    });
  }

  /** A desktop hand holds a control: the mouse works it instead of looking (the app sets this each frame). */
  handOnMouse = false;
  /** The right mouse button is held: the mouse looks round whatever the hand holds. */
  lookHeld = false;
  private workX = 0;
  private workY = 0;
  /** The mouse's movement (pixels) since last asked, for the control in hand. */
  takeWork(): { dx: number; dy: number } {
    const out = { dx: this.workX, dy: this.workY };
    this.workX = this.workY = 0;
    return out;
  }

  get lookYaw(): number {
    return this.yaw;
  }
  get lookPitch(): number {
    return this.pitch;
  }
  /** When the mouse (or a finger) last looked round (s, the page's clock). */
  private lookedAt = -Infinity;

  /**
   * Eases the look back to (`yaw`, `pitch`), a cab's straight ahead, once nothing has looked
   * round for `CONFIG.desktop.lookReturn.after` s. The caller calls it only while she moves.
   */
  returnLook(dt: number, yaw: number, pitch: number): void {
    const R = CONFIG.desktop.lookReturn;
    if (!R.moving || this.lookFrozen || this.lookHeld || performance.now() / 1000 - this.lookedAt < R.after) return;
    const k = 1 - Math.exp(-dt / (R.time / 3));
    // (The shortest way round: the yaw may have been turned past a half turn.)
    const off = Math.atan2(Math.sin(this.yaw - yaw), Math.cos(this.yaw - yaw));
    this.yaw = yaw + off * (1 - k);
    this.pitch += (pitch - this.pitch) * k;
  }

  /** Turn the look by this much (rad): a finger dragged over a touchscreen. */
  lookBy(yaw: number, pitch: number): void {
    if (this.lookFrozen) return;
    this.lookedAt = performance.now() / 1000;
    this.yaw += yaw;
    this.pitch = THREE.MathUtils.clamp(this.pitch + pitch, -1.5, 1.5);
  }
  setLook(yaw: number, pitch: number): void {
    this.yaw = yaw;
    this.pitch = pitch;
  }
  get pointerLocked(): boolean {
    return document.pointerLockElement === this.canvas;
  }
  /** Lying on your back (CONFIG.desktop.lie): your eyes nearly down at `lie.eye`. */
  get lying(): boolean {
    return this.eye < (CONFIG.desktop.crouchHeight + CONFIG.desktop.lie.eye) / 2;
  }
  get crouching(): boolean {
    return this.eye < (CONFIG.desktop.eyeHeight + CONFIG.desktop.crouchHeight) / 2;
  }

  /** Puts the free-fly camera somewhere (for the headless checks' pictures). */
  flyTo(x: number, y: number, z: number): void {
    this.mode = 'fly';
    this.position.set(x, y, z);
  }

  toggleFly(): void {
    this.mode = this.mode === 'walk' ? 'fly' : 'walk';
    if (this.mode === 'walk') this.position.set(0, this.eye, 0);
  }

  /**
   * `input`: the frame's walking (x right, y forward, -1..1), run, crouch, and the controller's
   * look (rad); without it, the keys.
   */
  update(dt: number, input?: { moveX: number; moveY: number; run: boolean; crouch: boolean; lie?: boolean; lookYaw: number; lookPitch: number }): void {
    const k = this.keyboard;
    const inp = input ?? { moveX: (k.action('right') ? 1 : 0) - (k.action('left') ? 1 : 0), moveY: (k.action('forward') ? 1 : 0) - (k.action('back') ? 1 : 0), run: k.action('fast'), crouch: k.action('crouch'), lookYaw: 0, lookPitch: 0 };
    this.yaw += inp.lookYaw;
    this.pitch = THREE.MathUtils.clamp(this.pitch + inp.lookPitch, -1.5, 1.5);
    this.move.set(inp.moveX, 0, -inp.moveY);
    this.walk.x = 0;
    this.walk.z = 0;
    if (this.mode === 'walk') {
      const target = inp.lie ? CONFIG.desktop.lie.eye : inp.crouch ? CONFIG.desktop.crouchHeight : CONFIG.desktop.eyeHeight;
      this.eye += THREE.MathUtils.clamp(target - this.eye, -CONFIG.desktop.crouchSpeed * dt, CONFIG.desktop.crouchSpeed * dt);
      if (this.move.lengthSq() > 0) {
        const speed = CONFIG.desktop.walkSpeed * (inp.run ? CONFIG.desktop.runMultiplier : 1);
        // A stick pushed part way walks slower; the keys (and a full push) walk at full speed.
        const local = this.move.clone().normalize().multiplyScalar(Math.min(1, this.move.length()) * speed * dt);
        const world = local.clone().applyAxisAngle(THREE.Object3D.DEFAULT_UP, this.yaw);
        this.walk.x = world.x;
        this.walk.z = world.z;
      }
      this.position.set(0, this.eye, 0);
    } else {
      this.move.y = (k.action('up') ? 1 : 0) - (k.action('down') ? 1 : 0);
      if (this.move.lengthSq() > 0) {
        const speed = CONFIG.desktop.flySpeed * (k.action('fast') ? CONFIG.desktop.flyFast : 1);
        const vertical = this.move.y;
        this.move.y = 0;
        if (this.move.lengthSq() > 0) this.move.normalize().applyAxisAngle(THREE.Object3D.DEFAULT_UP, this.yaw);
        this.move.y = vertical;
        this.position.addScaledVector(this.move, speed * dt);
      }
    }
    this.euler.set(this.pitch, this.yaw, 0);
    this.camera.quaternion.setFromEuler(this.euler);
    this.camera.position.copy(this.position);
  }
}
