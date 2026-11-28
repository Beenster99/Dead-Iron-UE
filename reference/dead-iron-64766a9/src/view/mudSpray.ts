import * as THREE from 'three';
import { CONFIG } from '../config';
import { DAY } from './skyView';

/**
 * Mud thrown by a spinning wheel: one pool of clods drawn as points (one draw call). A clod
 * is thrown up and back from where the tread leaves the ground, falls, and is used again.
 * The same, in white, is the water thrown up by a wheel going through a burn (`burst`).
 */
const C = CONFIG.spray;

export class MudSpray {
  readonly points: THREE.Points;
  private readonly pos: Float32Array;
  private readonly vel: Float32Array;
  private readonly life: Float32Array;
  private next = 0;
  private owed = 0;

  private readonly count: number;

  constructor(
    /** Its colour (null: the mud's, `terrain.colours.spray`, which the biome sets). */
    private readonly colour: number | null = null,
    size: number = 0.09,
    count: number = C.count,
    name = 'mudSpray',
  ) {
    this.count = count;
    this.pos = new Float32Array(count * 3).fill(-9999);
    this.vel = new Float32Array(count * 3);
    this.life = new Float32Array(count);
    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.BufferAttribute(this.pos, 3));
    this.points = new THREE.Points(geo, new THREE.PointsMaterial({ color: colour ?? CONFIG.terrain.colours.spray, size, sizeAttenuation: true, transparent: colour !== null, opacity: colour !== null ? 0.8 : 1 }));
    this.points.frustumCulled = false;
    this.points.name = name;
  }

  /**
   * Throws `n` drops (n may be fractional: the rest is owed to the next call) from about `at`
   * (scattered `scatter` m), each at about `vel` with `jitter` m/s of randomness, living about `life` s.
   */
  burst(at: THREE.Vector3, vel: THREE.Vector3, jitter: number, scatter: number, n: number, life: number): void {
    this.owed += n;
    while (this.owed >= 1) {
      this.owed -= 1;
      const i = this.next;
      this.next = (this.next + 1) % this.count;
      const r = () => Math.random() * 2 - 1;
      this.pos.set([at.x + r() * scatter, at.y + Math.random() * 0.1, at.z + r() * scatter], i * 3);
      this.vel.set([vel.x + r() * jitter, vel.y * (0.6 + 0.6 * Math.random()), vel.z + r() * jitter], i * 3);
      this.life[i] = life * (0.6 + 0.4 * Math.random());
    }
  }

  /**
   * A wheel slipping at `slip` m/s on ground of this softness, its contact at `at`, the tread
   * moving along `back` (unit, the way the mud goes), `side` across. Call once per wheel per frame.
   */
  emit(at: THREE.Vector3, back: THREE.Vector3, side: THREE.Vector3, slip: number, softness: number, dt: number): void {
    const strength = Math.min(6, Math.abs(slip)) * Math.max(0, softness - 0.1);
    this.owed += strength * C.rate * dt;
    while (this.owed >= 1) {
      this.owed -= 1;
      const i = this.next;
      this.next = (this.next + 1) % this.count;
      const speed = 1.2 + Math.min(5, Math.abs(slip)) * (0.5 + 0.5 * Math.random());
      const spread = (Math.random() - 0.5) * 1.6;
      this.pos.set([at.x + side.x * spread * 0.12, at.y + 0.05, at.z + side.z * spread * 0.12], i * 3);
      this.vel.set([back.x * speed + side.x * spread, 1.4 + Math.random() * speed * 0.8, back.z * speed + side.z * spread], i * 3);
      this.life[i] = C.life * (0.6 + 0.4 * Math.random());
    }
  }

  update(dt: number): void {
    (this.points.material as THREE.PointsMaterial).color.setHex(this.colour ?? CONFIG.terrain.colours.spray).multiplyScalar(DAY.value);
    for (let i = 0; i < this.count; i++) {
      if (this.life[i] <= 0) continue;
      this.life[i] -= dt;
      const k = i * 3;
      if (this.life[i] <= 0) {
        this.pos[k + 1] = -9999;
        continue;
      }
      this.vel[k + 1] -= 9.81 * dt;
      this.pos[k] += this.vel[k] * dt;
      this.pos[k + 1] += this.vel[k + 1] * dt;
      this.pos[k + 2] += this.vel[k + 2] * dt;
    }
    (this.points.geometry.attributes.position as THREE.BufferAttribute).needsUpdate = true;
  }
}
