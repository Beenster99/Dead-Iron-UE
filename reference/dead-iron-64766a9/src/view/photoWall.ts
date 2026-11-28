import * as THREE from 'three';
import { CONFIG } from '../config';
import type { Photo } from '../sim/photos';
import type { WorldState } from '../sim/world';

/**
 * THE PHOTO WALL AT HOME (sim/photos.ts has the rules; owner, 23 Nov 2026: the drone's pictures
 * "only appear on this drawing board and ... the barn ... so you can see the pictures that were
 * taken back at home by other people"; CONFIG.photos).
 *
 * A pinboard high on the barn's back wall with a frame for each of the newest photos (newest top
 * left), each with a card under it: who took it and the hour. A photo is a pose, not a picture:
 * this player's own game draws it once, from that pose, into the frame's own picture
 * (`develop`, after the mirrors, at most one a frame) the moment it first hears of it. So the
 * picture is the world as this game showed it then: a joiner's may differ a little from the
 * flier's (things a moment apart). Nothing is saved to the device.
 */
const C = CONFIG.photos;
const W = C.wall;

interface Frame {
  pic: THREE.Mesh;
  card: THREE.Mesh;
  cardTex: THREE.CanvasTexture;
  shows: string | null;
}

export class PhotoWall {
  readonly group = new THREE.Group();
  private readonly frames: Frame[] = [];
  private readonly cam = new THREE.PerspectiveCamera();
  /** Photos drawn already, by id: their pictures (kept while the photo is kept). */
  private readonly developed = new Map<string, THREE.WebGLRenderTarget>();

  /** On a wall facing out at (x, floor, z), turned `yaw` (as the map is hung: yaw + PI faces into the barn). */
  constructor(at: { x: number; y: number; z: number; yaw: number }) {
    this.group.name = 'photoWall';
    this.group.position.set(at.x, at.y, at.z);
    this.group.rotation.y = at.yaw;
    const aspect = C.pixels[0] / C.pixels[1];
    const h = W.w / aspect;
    const cardH = 0.09;
    const cellH = h + cardH + W.gap;
    const wide = W.cols * W.w + (W.cols + 1) * W.gap;
    const high = W.rows * cellH + W.gap;
    // The board: cork on a timber frame, with a heading strip.
    const board = new THREE.Mesh(new THREE.BoxGeometry(wide, high + 0.16, 0.03), new THREE.MeshLambertMaterial({ color: 0x9a7a52 }));
    board.position.set(0, -0.08 + 0.08, -0.015);
    const head = labelPlane('PHOTOS FROM THE DRONE', 1024, 64, wide * 0.6, 0.06, '#2a2f3a', '#e9e2cd');
    head.position.set(0, high / 2 + 0.03, 0.004);
    this.group.add(board, head);
    for (let r = 0; r < W.rows; r++)
      for (let c = 0; c < W.cols; c++) {
        const x = -wide / 2 + W.gap + W.w / 2 + c * (W.w + W.gap);
        const y = high / 2 - W.gap - h / 2 - r * cellH;
        const pic = new THREE.Mesh(new THREE.PlaneGeometry(W.w, h), new THREE.MeshBasicMaterial({ color: 0x2b2a26, fog: false }));
        pic.position.set(x, y, 0.004);
        const canvas = document.createElement('canvas');
        canvas.width = 512;
        canvas.height = 44;
        const cardTex = new THREE.CanvasTexture(canvas);
        cardTex.colorSpace = THREE.SRGBColorSpace;
        const card = new THREE.Mesh(new THREE.PlaneGeometry(W.w, cardH), new THREE.MeshBasicMaterial({ map: cardTex, fog: false, toneMapped: false }));
        card.position.set(x, y - h / 2 - cardH / 2 - 0.01, 0.004);
        for (const m of [pic, card]) {
          m.userData.noInk = true;
          m.userData.noShadow = true;
        }
        this.group.add(pic, card);
        this.frames.push({ pic, card, cardTex, shows: null });
        drawCard(cardTex, '', '');
      }
  }

  /**
   * Each frame, after the mirrors: the newest photo not drawn yet is drawn (one a frame), and the
   * frames show the newest photos. `leave`: what a picture leaves out (the drone's own view's
   * strip, the plan boards, this wall).
   */
  update(renderer: THREE.WebGLRenderer, scene: THREE.Scene, s: WorldState, leave: THREE.Object3D[]): void {
    const photos = s.photos ?? [];
    const keep = new Set(photos.map((p) => p.id));
    for (const [id, t] of this.developed)
      if (!keep.has(id)) {
        t.dispose();
        this.developed.delete(id);
      }
    const fresh = [...photos].reverse().find((p) => !this.developed.has(p.id));
    if (fresh) this.develop(renderer, scene, fresh, leave);
    // Newest top left.
    const newest = [...photos].reverse();
    this.frames.forEach((f, k) => {
      const p = newest[k];
      const id = p && this.developed.has(p.id) ? p.id : null;
      if (f.shows === id) return;
      f.shows = id;
      const m = f.pic.material as THREE.MeshBasicMaterial;
      m.map = id ? this.developed.get(id)!.texture : null;
      m.color.set(id ? 0xffffff : 0x2b2a26);
      m.needsUpdate = true;
      drawCard(f.cardTex, p && id ? p.name : '', p && id ? clockText(p.hour) : '');
    });
  }

  /** A photo drawn from its pose into a picture of its own (flat, VR off for it, as the mirrors are). */
  private develop(renderer: THREE.WebGLRenderer, scene: THREE.Scene, p: Photo, leave: THREE.Object3D[]): void {
    const target = new THREE.WebGLRenderTarget(C.pixels[0], C.pixels[1], { samples: 4 });
    target.texture.colorSpace = THREE.SRGBColorSpace;
    const cam = this.cam;
    cam.position.set(...p.pos);
    cam.quaternion.set(...p.quat);
    cam.fov = p.fov;
    cam.aspect = C.pixels[0] / C.pixels[1];
    cam.near = 0.05;
    cam.far = 20000;
    cam.updateProjectionMatrix();
    cam.updateMatrixWorld(true);
    const was = leave.map((o) => o.visible);
    for (const o of leave) o.visible = false;
    const own = this.group.visible;
    this.group.visible = false;
    const xr = renderer.xr.enabled;
    renderer.xr.enabled = false;
    const before = renderer.getRenderTarget();
    renderer.setRenderTarget(target);
    renderer.clear();
    renderer.render(scene, cam);
    renderer.setRenderTarget(before);
    renderer.xr.enabled = xr;
    this.group.visible = own;
    leave.forEach((o, i) => (o.visible = was[i]));
    this.developed.set(p.id, target);
  }

  /** How many photos have a picture (the tests and the readout). */
  get pictures(): number {
    return this.developed.size;
  }
}

function clockText(hour: number): string {
  const h = Math.floor(((hour % 24) + 24) % 24);
  const m = Math.floor((hour - Math.floor(hour)) * 60);
  return `${String(h).padStart(2, '0')}:${String(m).padStart(2, '0')}`;
}

function drawCard(tex: THREE.CanvasTexture, name: string, when: string): void {
  const c = tex.image as HTMLCanvasElement;
  const g = c.getContext('2d')!;
  g.fillStyle = '#e9e2cd';
  g.fillRect(0, 0, c.width, c.height);
  g.fillStyle = '#2a2f3a';
  g.font = 'bold 26px sans-serif';
  g.textBaseline = 'middle';
  g.textAlign = 'left';
  g.fillText(name, 12, c.height / 2);
  g.textAlign = 'right';
  g.fillText(when, c.width - 12, c.height / 2);
  tex.needsUpdate = true;
}

function labelPlane(text: string, pw: number, ph: number, w: number, h: number, ink: string, paper: string): THREE.Mesh {
  const c = document.createElement('canvas');
  c.width = pw;
  c.height = ph;
  const g = c.getContext('2d')!;
  g.fillStyle = paper;
  g.fillRect(0, 0, pw, ph);
  g.fillStyle = ink;
  g.font = `bold ${Math.round(ph * 0.62)}px sans-serif`;
  g.textAlign = 'center';
  g.textBaseline = 'middle';
  g.fillText(text, pw / 2, ph / 2);
  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  const m = new THREE.Mesh(new THREE.PlaneGeometry(w, h), new THREE.MeshBasicMaterial({ map: tex, fog: false, toneMapped: false }));
  m.userData.noInk = true;
  return m;
}
