import * as THREE from 'three';
import { CONFIG } from '../config';

/**
 * THE PAY BANNER (sim/rewards.ts): when the estate pays for something, a painted board pops
 * up in front of your eyes, high in the view (VR and desktop alike: it hangs from the camera),
 * with what it is for, the money, and the game's total; it settles, holds, and fades. In the
 * game's own look: a cream board with a dark edge and a bolt in each corner, the sum in red.
 * Several at once queue. One draw call while it is up, none otherwise.
 */
export class RewardBanner {
  readonly mesh: THREE.Mesh;
  private readonly canvas = document.createElement('canvas');
  private readonly texture: THREE.CanvasTexture;
  private readonly queue: { label: string; amount: number; total: number }[] = [];
  /** How long the board now up has been up (s); negative: none up. */
  private age = -1;

  constructor() {
    this.canvas.width = 1024;
    this.canvas.height = 320;
    this.texture = new THREE.CanvasTexture(this.canvas);
    this.texture.colorSpace = THREE.SRGBColorSpace;
    this.mesh = new THREE.Mesh(new THREE.PlaneGeometry(0.64, 0.2), new THREE.MeshBasicMaterial({ map: this.texture, transparent: true, depthTest: false, depthWrite: false, fog: false, toneMapped: false }));
    this.mesh.renderOrder = 30;
    this.mesh.visible = false;
    this.mesh.userData.noInk = true;
    this.mesh.name = 'rewardBanner';
  }

  /** Something paid for: shown next, after any already waiting. */
  push(label: string, amount: number, total: number): void {
    this.queue.push({ label, amount, total });
  }

  /** Each frame: hung in front of `camera`; the board now up grows in, holds, and fades. Returns the sum on a board as it comes up (for its chime), else 0. */
  update(camera: THREE.Camera, dt: number): number {
    const life = CONFIG.rewards.banner;
    let fresh = 0;
    if (this.age < 0 || this.age > life) {
      const next = this.queue.shift();
      if (!next) {
        this.age = -1;
        this.mesh.visible = false;
        return 0;
      }
      this.draw(next.label, next.amount, next.total);
      this.age = 0;
      fresh = next.amount;
    } else this.age += dt;
    if (this.mesh.parent !== camera) camera.add(this.mesh);
    this.mesh.visible = true;
    // In front of the eyes, a little above the middle of the view.
    this.mesh.position.set(0, 0.17, -0.85);
    const grow = Math.min(1, this.age / 0.22);
    // (A pop: up past its size and back.)
    const pop = 1 + 0.18 * Math.sin(Math.PI * grow) * (1 - grow * 0.5);
    this.mesh.scale.setScalar(grow * pop + 0.001);
    (this.mesh.material as THREE.MeshBasicMaterial).opacity = Math.min(1, Math.max(0, (life - this.age) / 0.5));
    return fresh;
  }

  /** Nothing showing, nothing waiting (a new game). */
  clear(): void {
    this.queue.length = 0;
    this.age = -1;
    this.mesh.visible = false;
  }

  private draw(label: string, amount: number, total: number): void {
    const g = this.canvas.getContext('2d');
    if (!g) return;
    const W = this.canvas.width;
    const H = this.canvas.height;
    g.clearRect(0, 0, W, H);
    // The board: a dark edge, a cream face, a bolt in each corner.
    const r = 26;
    const board = (inset: number, colour: string): void => {
      g.fillStyle = colour;
      g.beginPath();
      g.roundRect(inset, inset, W - 2 * inset, H - 2 * inset, r - inset / 2);
      g.fill();
    };
    board(4, '#1d2a1c');
    board(16, '#ece4cb');
    g.fillStyle = '#8a8d8f';
    for (const [x, y] of [
      [40, 40],
      [W - 40, 40],
      [40, H - 40],
      [W - 40, H - 40],
    ]) {
      g.beginPath();
      g.arc(x, y, 9, 0, Math.PI * 2);
      g.fill();
    }
    // What it is for across the top; the money below it, big and red, and the game's total to its right.
    g.textBaseline = 'middle';
    g.fillStyle = '#1d2a1c';
    g.textAlign = 'center';
    let size = 58;
    g.font = `bold ${size}px system-ui, sans-serif`;
    while (size > 30 && g.measureText(label).width > W - 140) {
      size -= 2;
      g.font = `bold ${size}px system-ui, sans-serif`;
    }
    g.fillText(label, W / 2, 92);
    // The purse, on the right; the sum as big as fits the rest of the line.
    g.font = '600 40px system-ui, sans-serif';
    const purse = `Money: ${total < 0 ? '\u2212' : ''}£${Math.abs(total).toLocaleString('en-GB')}`;
    const purseW = g.measureText(purse).width;
    g.fillStyle = '#a3261a';
    g.textAlign = 'left';
    // (As big as fits its half of the board: fonts differ from machine to machine.)
    let big = 118;
    g.font = `900 ${big}px "Arial Black", Impact, system-ui, sans-serif`;
    // (A charge, the yard's for a truck sent out, is a sum the other way, in the board's dark ink.)
    const sum = amount >= 0 ? `+£${amount.toLocaleString('en-GB')}` : `\u2212£${(-amount).toLocaleString('en-GB')}`;
    if (amount < 0) g.fillStyle = '#1d2a1c';
    while (big > 50 && g.measureText(sum).width > W - 140 - purseW - 40) {
      big -= 4;
      g.font = `900 ${big}px "Arial Black", Impact, system-ui, sans-serif`;
    }
    g.fillText(sum, 70, 214);
    g.fillStyle = '#4d5a48';
    g.font = '600 40px system-ui, sans-serif';
    g.textAlign = 'right';
    g.fillText(purse, W - 70, 222);
    this.texture.needsUpdate = true;
  }
}
