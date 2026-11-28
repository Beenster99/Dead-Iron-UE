import * as THREE from 'three';

/**
 * A board of words in the world, for the two things the game says in writing: the old
 * mechanic's opinion when you ask for it, and the end of the drive. It is drawn where you can
 * read it in VR and on desktop alike: stood in the air in front of you when it is shown, and
 * left there (it doesn't follow your head about).
 */
export class NoticeBoard {
  readonly mesh: THREE.Mesh;
  private readonly canvas = document.createElement('canvas');
  private readonly texture: THREE.CanvasTexture;
  private shown = '';

  constructor() {
    this.canvas.width = 1024;
    this.canvas.height = 512;
    this.texture = new THREE.CanvasTexture(this.canvas);
    this.texture.colorSpace = THREE.SRGBColorSpace;
    this.mesh = new THREE.Mesh(new THREE.PlaneGeometry(1.1, 0.55), new THREE.MeshBasicMaterial({ map: this.texture, transparent: true, depthTest: false, fog: false, toneMapped: false }));
    this.mesh.renderOrder = 20;
    this.mesh.visible = false;
    this.mesh.name = 'notice';
  }

  get visible(): boolean {
    return this.mesh.visible;
  }

  hide(): void {
    this.mesh.visible = false;
  }

  /** Shows `title` and paragraphs of `body`, with a last line in small print, in front of `camera`. */
  show(camera: THREE.Camera, title: string, body: string[], foot: string): void {
    const key = [title, ...body, foot].join('|');
    if (key !== this.shown) {
      this.shown = key;
      const g = this.canvas.getContext('2d');
      if (g) {
        const W = this.canvas.width;
        const H = this.canvas.height;
        g.clearRect(0, 0, W, H);
        g.fillStyle = 'rgba(18, 22, 16, 0.9)';
        g.beginPath();
        g.roundRect(4, 4, W - 8, H - 8, 22);
        g.fill();
        g.lineWidth = 4;
        g.strokeStyle = '#cfe6b0';
        g.stroke();
        g.textBaseline = 'top';
        g.fillStyle = '#f0c869';
        g.font = 'bold 40px system-ui, sans-serif';
        g.fillText(title, 36, 28);
        g.fillStyle = '#eef0e4';
        g.font = '31px system-ui, sans-serif';
        let y = 92;
        for (const para of body) {
          let line = '';
          for (const word of para.split(' ')) {
            if (g.measureText(`${line} ${word}`).width > W - 72 && line) {
              g.fillText(line, 36, y);
              y += 40;
              line = word;
            } else line = line ? `${line} ${word}` : word;
          }
          g.fillText(line, 36, y);
          y += 54;
        }
        g.fillStyle = '#9aa089';
        g.font = '25px system-ui, sans-serif';
        g.fillText(foot, 36, H - 52);
        this.texture.needsUpdate = true;
      }
    }
    // A little below eye level, 1.25 m ahead the way you face, turned to you.
    const eye = camera.getWorldPosition(new THREE.Vector3());
    const fwd = camera.getWorldDirection(new THREE.Vector3());
    fwd.y = 0;
    if (fwd.lengthSq() < 1e-6) fwd.set(0, 0, -1);
    fwd.normalize();
    this.mesh.position.copy(eye).addScaledVector(fwd, 1.25);
    this.mesh.position.y -= 0.12;
    this.mesh.rotation.set(0, Math.atan2(-fwd.x, -fwd.z), 0);
    this.mesh.visible = true;
  }
}
