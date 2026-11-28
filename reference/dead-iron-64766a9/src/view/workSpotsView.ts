import * as THREE from 'three';
import { CONFIG } from '../config';

/**
 * Where the thing in your hand goes, drawn (app/workSpots.ts says where): a ring round each place,
 * seen through whatever is in front of it, gently breathing; bright where it can be got at now,
 * pale where something is shut over it. Beside the first of each name, a small tag: its name and
 * what to do there (or what to open first). Two instanced rings and a few sprites, all drawn only
 * while there is something to show.
 */
const S = CONFIG.tools.spots;
const RING = new THREE.RingGeometry(S.ring * 0.72, S.ring, 24);
const MAX = 24;

export class WorkSpotsView {
  readonly group = new THREE.Group();
  private readonly open: THREE.InstancedMesh;
  private readonly shut: THREE.InstancedMesh;
  private nOpen = 0;
  private nShut = 0;
  private readonly tags: THREE.Sprite[] = [];
  private nTags = 0;
  /** Each tag's picture, by its words (made once). */
  private readonly pictures = new Map<string, { map: THREE.CanvasTexture; aspect: number }>();
  private readonly m = new THREE.Matrix4();
  private readonly q = new THREE.Quaternion();
  private readonly s = new THREE.Vector3();
  private t = 0;

  constructor() {
    this.group.name = 'workSpots';
    const through = (color: number, opacity: number) => new THREE.MeshBasicMaterial({ color, transparent: true, opacity, depthTest: false, depthWrite: false, side: THREE.DoubleSide, forceSinglePass: true });
    this.open = new THREE.InstancedMesh(RING, through(S.colour, 0.9), MAX);
    this.shut = new THREE.InstancedMesh(RING, through(S.colour, S.faint), MAX);
    for (const i of [this.open, this.shut]) {
      i.count = 0;
      i.frustumCulled = false;
      i.renderOrder = 5;
      i.userData.noInk = true;
      i.userData.noShadow = true;
      // (Never hit by a pick's ray: they are drawn over the truck, not on her.)
      i.raycast = () => {};
      this.group.add(i);
    }
  }

  /** Starts a frame. */
  begin(dt: number): void {
    this.nOpen = this.nShut = this.nTags = 0;
    this.t += dt;
  }

  /** A ring at `at` (world), turned to face the eye. `open`: it can be got at now. */
  ring(at: THREE.Vector3, eye: THREE.Vector3, open: boolean): void {
    const mesh = open ? this.open : this.shut;
    const n = open ? this.nOpen : this.nShut;
    if (n >= MAX) return;
    // (It breathes, so it catches the eye; and grows with distance a little, so it stays seen.)
    const k = (1 + S.pulse * 0.5 * (1 + Math.sin(this.t * Math.PI * 2 * S.beat))) * Math.max(1, at.distanceTo(eye) / 1.5);
    this.m.lookAt(eye, at, new THREE.Vector3(0, 1, 0));
    this.q.setFromRotationMatrix(this.m);
    mesh.setMatrixAt(n, this.m.compose(at, this.q, this.s.set(k, k, k)));
    if (open) this.nOpen++;
    else this.nShut++;
  }

  /** A tag beside a ring at `at` (world): two lines, the name and what to do. */
  tag(at: THREE.Vector3, eye: THREE.Vector3, name: string, how: string, open: boolean): void {
    const text = `${name}\n${how}`;
    let pic = this.pictures.get(text);
    if (!pic) {
      pic = picture(name, how);
      this.pictures.set(text, pic);
    }
    let sp = this.tags[this.nTags];
    if (!sp) {
      sp = new THREE.Sprite(new THREE.SpriteMaterial({ transparent: true, depthTest: false, depthWrite: false }));
      sp.renderOrder = 6;
      sp.userData.noInk = true;
      sp.userData.noShadow = true;
      // (A sprite's own hit test wants the ray's camera, which the picks' rays have not got.)
      sp.raycast = () => {};
      this.tags.push(sp);
      this.group.add(sp);
    }
    this.nTags++;
    const mat = sp.material as THREE.SpriteMaterial;
    if (mat.map !== pic.map) {
      mat.map = pic.map;
      mat.needsUpdate = true;
    }
    mat.opacity = open ? 1 : 0.75;
    // (Above the ring, a fixed share of the view's height: as big near as far, up to a point.)
    const grow = Math.max(1, at.distanceTo(eye) / 1.5);
    const h = S.tag * grow;
    sp.scale.set(h * pic.aspect, h, 1);
    sp.position.copy(at);
    sp.position.y += S.ring * 1.6 * grow + h * 0.55;
  }

  /** Ends the frame: shows what was added. */
  end(): void {
    this.open.count = this.nOpen;
    this.shut.count = this.nShut;
    this.open.instanceMatrix.needsUpdate = this.shut.instanceMatrix.needsUpdate = true;
    this.tags.forEach((sp, k) => (sp.visible = k < this.nTags));
  }

  /** Nothing to show. */
  hide(): void {
    this.nOpen = this.nShut = this.nTags = 0;
    this.end();
  }
}

/** A tag's picture: the name in bold, what to do under it, on a dark rounded card. */
function picture(name: string, how: string): { map: THREE.CanvasTexture; aspect: number } {
  const c = document.createElement('canvas');
  const g = c.getContext('2d')!;
  const H = 96;
  const big = 'bold 38px system-ui, sans-serif';
  const small = '30px system-ui, sans-serif';
  g.font = big;
  const w1 = g.measureText(name).width;
  g.font = small;
  const w2 = g.measureText(how).width;
  const W = Math.ceil(Math.max(w1, w2) + 36);
  c.width = W;
  c.height = H;
  g.fillStyle = 'rgba(16,20,18,0.82)';
  g.beginPath();
  g.roundRect(2, 2, W - 4, H - 4, 14);
  g.fill();
  g.strokeStyle = `#${S.colour.toString(16).padStart(6, '0')}`;
  g.lineWidth = 3;
  g.stroke();
  g.textBaseline = 'middle';
  g.fillStyle = '#e9f5ee';
  g.font = big;
  g.fillText(name, 18, H * 0.32);
  g.fillStyle = '#b9d6c9';
  g.font = small;
  g.fillText(how, 18, H * 0.72);
  const map = new THREE.CanvasTexture(c);
  map.colorSpace = THREE.SRGBColorSpace;
  return { map, aspect: W / H };
}
