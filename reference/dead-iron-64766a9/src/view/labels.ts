import * as THREE from 'three';

/**
 * Painted lettering: many small labels drawn into ONE canvas texture and laid out as quads
 * in ONE mesh, so a cab full of control names (or a field of signboards) costs a single draw
 * call. Each label is a flat panel, `w` x `h` metres, centred at `pos` and turned by `rot`
 * (Euler angles, radians): with no rotation it stands upright facing +z.
 */
export interface LabelSpec {
  text: string;
  pos: [number, number, number];
  rot?: [number, number, number];
  w: number;
  h: number;
  /** Ink and board colours (CSS). */
  ink?: string;
  board?: string;
}

export function makeLabels(specs: LabelSpec[], opts: { cellW?: number; cellH?: number; font?: string } = {}): THREE.Mesh {
  const cellW = opts.cellW ?? 256;
  const cellH = opts.cellH ?? 64;
  const cols = Math.max(1, Math.min(specs.length, Math.floor(2048 / cellW)));
  const rows = Math.max(1, Math.ceil(specs.length / cols));
  const canvas = document.createElement('canvas');
  canvas.width = cols * cellW;
  canvas.height = rows * cellH;
  const g = canvas.getContext('2d')!;
  const positions: number[] = [];
  const uvs: number[] = [];
  const index: number[] = [];
  const q = new THREE.Quaternion();
  const e = new THREE.Euler();
  const v = new THREE.Vector3();
  specs.forEach((s, i) => {
    const cx = (i % cols) * cellW;
    const cy = Math.floor(i / cols) * cellH;
    g.fillStyle = s.board ?? '#d9d4c2';
    g.fillRect(cx, cy, cellW, cellH);
    g.fillStyle = s.ink ?? '#1c1c1a';
    g.textAlign = 'center';
    g.textBaseline = 'middle';
    const lines = s.text.split('\n');
    // The biggest lettering that fits the cell, by its longest line and its number of lines.
    let size = Math.floor((cellH * 0.78) / lines.length);
    g.font = `bold ${size}px ${opts.font ?? 'system-ui, sans-serif'}`;
    const widest = Math.max(...lines.map((l) => g.measureText(l).width));
    if (widest > cellW * 0.92) size = Math.floor((size * cellW * 0.92) / widest);
    g.font = `bold ${size}px ${opts.font ?? 'system-ui, sans-serif'}`;
    lines.forEach((l, k) => g.fillText(l, cx + cellW / 2, cy + (cellH * (k + 0.5)) / lines.length + 1));
    // The quad.
    e.set(s.rot?.[0] ?? 0, s.rot?.[1] ?? 0, s.rot?.[2] ?? 0, 'YXZ');
    q.setFromEuler(e);
    const base = positions.length / 3;
    const corners: [number, number][] = [
      [-0.5, -0.5],
      [0.5, -0.5],
      [0.5, 0.5],
      [-0.5, 0.5],
    ];
    for (const [u, w] of corners) {
      v.set(u * s.w, w * s.h, 0).applyQuaternion(q);
      positions.push(s.pos[0] + v.x, s.pos[1] + v.y, s.pos[2] + v.z);
      uvs.push((cx + (u + 0.5) * cellW) / canvas.width, 1 - (cy + (0.5 - w) * cellH) / canvas.height);
    }
    index.push(base, base + 1, base + 2, base, base + 2, base + 3);
  });
  const geo = new THREE.BufferGeometry();
  geo.setAttribute('position', new THREE.Float32BufferAttribute(positions, 3));
  geo.setAttribute('uv', new THREE.Float32BufferAttribute(uvs, 2));
  geo.setIndex(index);
  geo.computeVertexNormals();
  const tex = new THREE.CanvasTexture(canvas);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = 4;
  const mesh = new THREE.Mesh(geo, new THREE.MeshLambertMaterial({ map: tex, side: THREE.DoubleSide }));
  mesh.name = 'labels';
  return mesh;
}
