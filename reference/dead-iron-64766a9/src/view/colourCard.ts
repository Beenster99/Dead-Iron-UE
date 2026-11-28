import * as THREE from 'three';
import { CONFIG } from '../config';

/**
 * THE COLOUR CARD (change set 271; owner, 27 Nov 2026: "I'd like to be able to choose the colour
 * of paint"): a paint maker's card on the barn's back wall, a swatch for each colour a can may be
 * tinted (CONFIG.restore.colours; the first, her own, a swatch of her olive marked so). Touched
 * with a paint can in VR, or clicked with one in hand on desktop, it tints the can (intent
 * `paintColour`, app/toolkit.ts). One mesh, its picture drawn once.
 */
export class ColourCard {
  readonly mesh: THREE.Mesh;
  /** The card's size (m) and where each swatch's middle is on it (its own frame: x right, y up, the face toward +z). */
  private readonly w: number;
  private readonly h: number;
  private readonly cells: { x: number; y: number }[] = [];
  private readonly inv = new THREE.Matrix4();
  private readonly p = new THREE.Vector3();
  private readonly d = new THREE.Vector3();

  constructor() {
    const C = CONFIG.restore.card;
    const list = CONFIG.restore.colours;
    const cols = C.columns;
    const rows = Math.ceil(list.length / cols);
    const pitch = C.swatch + C.gap;
    const title = 0.09;
    const label = 0.035;
    this.w = cols * pitch + C.gap;
    this.h = rows * (pitch + label) + C.gap + title;
    for (let k = 0; k < list.length; k++) {
      const c = k % cols;
      const r = Math.floor(k / cols);
      this.cells.push({ x: -this.w / 2 + C.gap + c * pitch + C.swatch / 2, y: this.h / 2 - title - r * (pitch + label) - C.swatch / 2 });
    }
    // Its picture: the card, the title, each swatch with its name under it.
    const px = 600;
    const canvas = document.createElement('canvas');
    canvas.width = Math.round(this.w * px);
    canvas.height = Math.round(this.h * px);
    const g = canvas.getContext('2d')!;
    g.fillStyle = '#ece6d6';
    g.fillRect(0, 0, canvas.width, canvas.height);
    g.fillStyle = '#2a2622';
    g.font = `bold ${Math.round(0.05 * px)}px sans-serif`;
    g.textAlign = 'center';
    g.fillText('PAINT COLOURS', canvas.width / 2, 0.065 * px);
    g.font = `${Math.round(0.018 * px)}px sans-serif`;
    g.fillText('touch the card with the can to tint it', canvas.width / 2, 0.086 * px);
    list.forEach((c, k) => {
      const at = this.cells[k];
      const x = (at.x + this.w / 2 - C.swatch / 2) * px;
      const y = (this.h / 2 - at.y - C.swatch / 2) * px;
      g.fillStyle = `#${new THREE.Color(c.colour ?? 0x56603d).getHexString()}`;
      g.fillRect(x, y, C.swatch * px, C.swatch * px);
      g.strokeStyle = '#2a2622';
      g.lineWidth = 2;
      g.strokeRect(x, y, C.swatch * px, C.swatch * px);
      if (c.colour === undefined) {
        // (Her own colour: whatever she was painted, so marked across.)
        g.strokeStyle = '#ece6d6';
        g.lineWidth = 3;
        g.beginPath();
        g.moveTo(x, y + C.swatch * px);
        g.lineTo(x + C.swatch * px, y);
        g.stroke();
      }
      g.fillStyle = '#2a2622';
      g.font = `${Math.round(0.019 * px)}px sans-serif`;
      g.fillText(c.name, x + (C.swatch * px) / 2, y + (C.swatch + 0.024) * px);
    });
    const tex = new THREE.CanvasTexture(canvas);
    tex.colorSpace = THREE.SRGBColorSpace;
    tex.anisotropy = 4;
    this.mesh = new THREE.Mesh(new THREE.PlaneGeometry(this.w, this.h), new THREE.MeshLambertMaterial({ map: tex }));
    this.mesh.name = 'colourCard';
  }

  /** Hangs the card at `at` (world: its middle), its face toward `yaw` (rad about +y, as the barn's). */
  place(x: number, y: number, z: number, yaw: number): void {
    this.mesh.position.set(x, y, z);
    this.mesh.rotation.set(0, yaw, 0);
    this.mesh.updateMatrixWorld(true);
    this.inv.copy(this.mesh.matrixWorld).invert();
  }

  /** The swatch at a point of the card's face (its own frame), if any. */
  private swatchAt(x: number, y: number): number {
    const half = CONFIG.restore.card.swatch / 2 + CONFIG.restore.card.gap / 2;
    for (let k = 0; k < this.cells.length; k++) if (Math.abs(x - this.cells[k].x) < half && Math.abs(y - this.cells[k].y) < half) return k;
    return -1;
  }

  /**
   * The swatch met along a ray from `from` (world) within `reach` m, or (`dir` null) the one within
   * `reach` m of the point `from` (a can touched to it).
   */
  pick(from: THREE.Vector3, dir: THREE.Vector3 | null, reach: number): { index: number; name: string } | null {
    this.p.copy(from).applyMatrix4(this.inv);
    let k = -1;
    if (!dir) {
      if (Math.abs(this.p.z) < reach) k = this.swatchAt(this.p.x, this.p.y);
    } else {
      this.d.copy(dir).transformDirection(this.inv);
      if (this.d.z >= -1e-4 || this.p.z <= 0) return null;
      const t = -this.p.z / this.d.z;
      if (t > reach) return null;
      k = this.swatchAt(this.p.x + this.d.x * t, this.p.y + this.d.y * t);
    }
    return k >= 0 ? { index: k, name: CONFIG.restore.colours[k].name } : null;
  }
}
