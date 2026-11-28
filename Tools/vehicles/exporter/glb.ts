/**
 * A small glTF 2.0 binary (.glb) writer for the vehicle exporter: meshes made of triangles, each
 * mesh one node, each surface one primitive with its own material. Positions, normals, a UV set (and the rust box as two more)
 * and vertex colours, 32-bit indices. Nothing else (no textures, no animation), so it needs no
 * browser APIs and runs in plain Node.
 */
import * as fs from 'node:fs';

export interface Prim {
  /** Material (surface tag). */
  material: string;
  pos: Float32Array;
  nrm: Float32Array;
  uv: Float32Array;
  /** Where rust starts (Tri.box in export.test.ts): lo A, hi A and lo B, hi B. Optional. */
  uv1?: Float32Array;
  uv2?: Float32Array;
  col: Float32Array;
  idx: Uint32Array;
}

export interface GlbNode {
  name: string;
  translation?: [number, number, number];
  prims: Prim[];
  extras?: Record<string, unknown>;
}

export interface GlbMaterial {
  name: string;
  color: [number, number, number];
  metallic: number;
  roughness: number;
  /** See-through (glass): drawn blended with this alpha. */
  alpha?: number;
}

export function writeGlb(file: string, nodes: GlbNode[], materials: GlbMaterial[], extras?: Record<string, unknown>): void {
  const chunks: Buffer[] = [];
  let offset = 0;
  const bufferViews: unknown[] = [];
  const accessors: unknown[] = [];
  const add = (data: Float32Array | Uint32Array, target: number, type: string, comps: number, minmax: boolean): number => {
    const bytes = Buffer.from(data.buffer, data.byteOffset, data.byteLength);
    const pad = (4 - (bytes.length % 4)) % 4;
    bufferViews.push({ buffer: 0, byteOffset: offset, byteLength: bytes.length, target });
    chunks.push(bytes, Buffer.alloc(pad));
    offset += bytes.length + pad;
    const count = data.length / comps;
    const acc: Record<string, unknown> = { bufferView: bufferViews.length - 1, componentType: data instanceof Float32Array ? 5126 : 5125, count, type };
    if (minmax) {
      const min = new Array(comps).fill(Infinity);
      const max = new Array(comps).fill(-Infinity);
      for (let i = 0; i < count; i++)
        for (let c = 0; c < comps; c++) {
          const v = data[i * comps + c];
          if (v < min[c]) min[c] = v;
          if (v > max[c]) max[c] = v;
        }
      acc.min = min;
      acc.max = max;
    }
    accessors.push(acc);
    return accessors.length - 1;
  };
  const matIndex = new Map(materials.map((m, i) => [m.name, i]));
  const meshes: unknown[] = [];
  const gltfNodes: unknown[] = [];
  for (const n of nodes) {
    const prims = n.prims
      .filter((p) => p.idx.length)
      .map((p) => ({
        attributes: {
          POSITION: add(p.pos, 34962, 'VEC3', 3, true),
          NORMAL: add(p.nrm, 34962, 'VEC3', 3, false),
          TEXCOORD_0: add(p.uv, 34962, 'VEC2', 2, false),
          ...(p.uv1 && p.uv2 ? { TEXCOORD_1: add(p.uv1, 34962, 'VEC2', 2, false), TEXCOORD_2: add(p.uv2, 34962, 'VEC2', 2, false) } : {}),
          COLOR_0: add(p.col, 34962, 'VEC3', 3, false),
        },
        indices: add(p.idx, 34963, 'SCALAR', 1, false),
        material: matIndex.get(p.material),
        mode: 4,
      }));
    if (!prims.length) continue;
    meshes.push({ name: n.name, primitives: prims });
    const node: Record<string, unknown> = { name: n.name, mesh: meshes.length - 1 };
    if (n.translation && n.translation.some((v) => v !== 0)) node.translation = n.translation;
    if (n.extras) node.extras = n.extras;
    gltfNodes.push(node);
  }
  const json: Record<string, unknown> = {
    asset: { version: '2.0', generator: 'Dead Iron UE vehicle exporter (Tools/vehicles)' },
    scene: 0,
    scenes: [{ nodes: gltfNodes.map((_, i) => i) }],
    nodes: gltfNodes,
    meshes,
    materials: materials.map((m) => {
      const out: Record<string, unknown> = {
        name: m.name,
        pbrMetallicRoughness: { baseColorFactor: [...m.color, m.alpha ?? 1], metallicFactor: m.metallic, roughnessFactor: m.roughness },
      };
      if (m.alpha !== undefined && m.alpha < 1) {
        out.alphaMode = 'BLEND';
        out.doubleSided = false;
      }
      return out;
    }),
    accessors,
    bufferViews,
    buffers: [{ byteLength: offset }],
  };
  if (extras) json.extras = extras;
  const bin = Buffer.concat(chunks);
  let text = Buffer.from(JSON.stringify(json), 'utf8');
  text = Buffer.concat([text, Buffer.alloc((4 - (text.length % 4)) % 4, 0x20)]);
  const header = Buffer.alloc(12);
  header.writeUInt32LE(0x46546c67, 0);
  header.writeUInt32LE(2, 4);
  header.writeUInt32LE(12 + 8 + text.length + 8 + bin.length, 8);
  const jh = Buffer.alloc(8);
  jh.writeUInt32LE(text.length, 0);
  jh.writeUInt32LE(0x4e4f534a, 4);
  const bh = Buffer.alloc(8);
  bh.writeUInt32LE(bin.length, 0);
  bh.writeUInt32LE(0x004e4942, 4);
  fs.writeFileSync(file, Buffer.concat([header, jh, text, bh, bin]));
}
