import * as THREE from 'three';
import { mixer, type Bus } from './mixer';

/**
 * One AudioContext for the game, its listener at the camera, and panners for sounds in the
 * world. Created on the first user gesture (browsers won't play before one).
 */
export class AudioWorld {
  readonly ctx: AudioContext;
  private readonly noise: AudioBuffer;

  constructor() {
    this.ctx = new AudioContext();
    // Two seconds of white noise, shared by everything hissing, snapping or crashing.
    this.noise = this.ctx.createBuffer(1, this.ctx.sampleRate * 2, this.ctx.sampleRate);
    const d = this.noise.getChannelData(0);
    for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1;
  }

  get now(): number {
    return this.ctx.currentTime;
  }

  bus(b: Bus): AudioNode {
    return mixer.bus(this.ctx, b);
  }

  resume(): void {
    if (this.ctx.state !== 'running') void this.ctx.resume();
  }

  /** A panner at a world position, into a bus. `ref`: distance (m) at which it is full volume. */
  panner(pos: THREE.Vector3 | [number, number, number], bus: Bus, ref = 3, maxDistance = 400): PannerNode {
    const p = this.ctx.createPanner();
    p.panningModel = 'equalpower';
    p.distanceModel = 'inverse';
    p.refDistance = ref;
    p.maxDistance = maxDistance;
    p.rolloffFactor = 1;
    this.place(p, pos);
    p.connect(this.bus(bus));
    return p;
  }

  place(p: PannerNode, pos: THREE.Vector3 | [number, number, number]): void {
    const [x, y, z] = pos instanceof THREE.Vector3 ? [pos.x, pos.y, pos.z] : pos;
    // (A place that is not a number is not set: the browser throws, and that stopped the frame.)
    if (!Number.isFinite(x) || !Number.isFinite(y) || !Number.isFinite(z)) return;
    const t = this.ctx.currentTime;
    if (p.positionX) {
      p.positionX.setTargetAtTime(x, t, 0.02);
      p.positionY.setTargetAtTime(y, t, 0.02);
      p.positionZ.setTargetAtTime(z, t, 0.02);
    } else p.setPosition(x, y, z);
  }

  /** The listener follows the camera every frame. */
  listen(camera: THREE.Camera): void {
    const l = this.ctx.listener;
    const p = camera.getWorldPosition(new THREE.Vector3());
    const f = camera.getWorldDirection(new THREE.Vector3());
    const u = new THREE.Vector3(0, 1, 0).applyQuaternion(camera.getWorldQuaternion(new THREE.Quaternion()));
    const t = this.ctx.currentTime;
    if (l.positionX) {
      l.positionX.setTargetAtTime(p.x, t, 0.02);
      l.positionY.setTargetAtTime(p.y, t, 0.02);
      l.positionZ.setTargetAtTime(p.z, t, 0.02);
      l.forwardX.setTargetAtTime(f.x, t, 0.02);
      l.forwardY.setTargetAtTime(f.y, t, 0.02);
      l.forwardZ.setTargetAtTime(f.z, t, 0.02);
      l.upX.setTargetAtTime(u.x, t, 0.02);
      l.upY.setTargetAtTime(u.y, t, 0.02);
      l.upZ.setTargetAtTime(u.z, t, 0.02);
    } else {
      l.setPosition(p.x, p.y, p.z);
      l.setOrientation(f.x, f.y, f.z, u.x, u.y, u.z);
    }
  }

  /** A noise source, started now, stopping after `dur` s. */
  noiseSource(dur: number): AudioBufferSourceNode {
    const s = this.ctx.createBufferSource();
    s.buffer = this.noise;
    s.loop = true;
    s.loopStart = Math.random();
    s.start();
    s.stop(this.ctx.currentTime + dur + 0.05);
    return s;
  }
}
