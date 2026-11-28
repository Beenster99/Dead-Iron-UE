import * as THREE from 'three';
import { CONFIG } from '../config';

/**
 * THE FRAME RATE ON YOUR WRIST (owner, 23 Nov 2026: "at the moment I can only see the quest frame
 * rate when I'm in the truck ... I would like some option in the menu to see that when I'm out and
 * about"). With the engineer's readout on (the menu, Debug), in VR on foot, a small card like a
 * watch's face over the back of your left hand shows the readout's first line: the frame rate, the
 * slowest frame, draws and triangles. Facing your eyes; written a few times a second. In the seat
 * the cab's own readout board shows it all (App.frame). `CONFIG.xr.wrist`.
 *
 * Made with more `rows`, the card is taller and writes the lines after the first, small, one to a
 * row, `scale` times as wide: the jet suit's card over your fist (App, `suitCard`).
 */
export class WristCard {
  readonly mesh: THREE.Mesh;
  private readonly canvas = document.createElement('canvas');
  private readonly texture: THREE.CanvasTexture;
  private drawn = '';
  private since = 1;

  /** The card's width and height (m). */
  readonly width: number;
  readonly height: number;

  constructor(private readonly rows = 1, scale = 1) {
    const W = CONFIG.xr.wrist;
    this.canvas.width = 512;
    this.canvas.height = 128 + (rows - 1) * 44;
    this.width = W.width * scale;
    this.height = (this.width * this.canvas.height) / 512;
    this.texture = new THREE.CanvasTexture(this.canvas);
    this.texture.colorSpace = THREE.SRGBColorSpace;
    this.mesh = new THREE.Mesh(
      new THREE.PlaneGeometry(this.width, this.height),
      new THREE.MeshBasicMaterial({ map: this.texture, transparent: true, depthTest: false, depthWrite: false, fog: false, toneMapped: false }),
    );
    this.mesh.renderOrder = 30;
    this.mesh.visible = false;
    this.mesh.frustumCulled = false;
    Object.assign(this.mesh.userData, { noInk: true, noShadow: true, noSight: true });
    this.mesh.name = 'wristCard';
  }

  /** Each frame: shown over `hand` (world; null hides it), facing `eye`, with `lines` (the first two are written). */
  update(hand: THREE.Vector3 | null, eye: THREE.Vector3, lines: string[], dt: number): void {
    this.mesh.visible = !!hand;
    if (!hand) return;
    const W = CONFIG.xr.wrist;
    this.mesh.position.copy(hand).y += W.above;
    this.mesh.lookAt(eye);
    this.since += dt;
    if (this.since < W.every) return;
    this.since = 0;
    const key = lines.slice(0, Math.max(2, this.rows)).join('|');
    if (key === this.drawn) return;
    this.drawn = key;
    const g = this.canvas.getContext('2d');
    if (!g) return;
    const { width: w, height: h } = this.canvas;
    g.clearRect(0, 0, w, h);
    g.fillStyle = 'rgba(16, 22, 16, 0.82)';
    g.beginPath();
    g.roundRect(2, 2, w - 4, h - 4, 14);
    g.fill();
    g.fillStyle = '#e8e2cc';
    g.textBaseline = 'middle';
    // The first line split at its spaces: the frame rate big, the rest small under it.
    const parts = (lines[0] ?? '').split(/\s{2,}/);
    g.font = 'bold 44px system-ui, sans-serif';
    g.fillText(parts.slice(0, 2).join('  '), 16, 40);
    g.font = '24px system-ui, sans-serif';
    g.fillStyle = '#b9b39c';
    g.fillText(parts.slice(2).join('   '), 16, 96);
    // (More rows: the lines after the first, small, fitted to the card's width.)
    for (let r = 1; r < this.rows; r++) {
      const text = lines[r];
      if (!text) continue;
      g.font = '24px system-ui, sans-serif';
      const wide = g.measureText(text).width;
      if (wide > w - 32) g.font = `${Math.floor((24 * (w - 32)) / wide)}px system-ui, sans-serif`;
      g.fillText(text, 16, 96 + r * 44);
    }
    this.texture.needsUpdate = true;
  }
}
