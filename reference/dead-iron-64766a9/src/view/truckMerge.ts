import * as THREE from 'three';
import { mergeGeometries } from 'three/examples/jsm/utils/BufferGeometryUtils.js';
import { CONFIG } from '../config';
import { mergeParts } from './geometry';
import type { PaintControls } from './pixelPaint';

/**
 * HER MERGED SHAPE, NEAR (change set 274; owner, 27 Nov 2026: "when you're driving it around,
 * there's not much you're going to interact with ... it's only when you've got it in the workshop
 * and you're taking it apart that all the stuff needs to be interactable").
 *
 * A truck is drawn as a couple of hundred meshes: every cap, lever, locker, bracket and stowed
 * jerrycan is its own, so that a hand can work it and it can glow, move, come off. Each is a
 * draw call, twice with the cel look's ink, twice again for the headset's two eyes. While nobody
 * is working on her, almost none of them move. So everything of hers that is standing still is
 * drawn, instead, as a few meshes made by merging them where they stand:
 *   - her painted parts (body, panels, doors, the engine's parts) in ONE mesh with her body's
 *     paint, as her far shape is (`TruckView.setFar`), where their paint is hers;
 *   - every plain coloured part (fittings, controls' knobs and brackets) in ONE mesh, its colour
 *     put on its corners;
 *   - and anything else (lettering, the dials' faces, the kit stowed on her) merged with the
 *     others of the SAME material, which keeps that material and all that is done to it.
 * The parts themselves are kept as they are, just not drawn (they are moved onto a layer the
 * cameras do not draw, `HIDDEN`), so going back is only showing them again: nothing is made.
 *
 * What is never merged: what moves on its own while she is driven (the view names it: wheels,
 * springs, fan, needles, her cab's controls), anything see-through, instanced or with a look of
 * its own. And she is shown in her parts again AT ONCE when the app says she is being worked on
 * (you on foot beside her: `want` false), or when anything on her that is merged changes: a part
 * moved, shown, hidden, re-shaped or re-coloured (each frame every merged part's place and
 * looks are hashed; nothing is made to do it). Once she has stood still for `merge.settle` s the
 * merged shape is made again. A part that goes on changing (`merge.restless` times) is left out
 * of it for good, so it cannot make her be merged again and again. Making it is the one heavy
 * frame (a few milliseconds); it happens only after something has changed and settled.
 */

/** The layer a merged part is kept on: no camera draws it (0 is the world's; 1 and 2 are the headset's eyes). */
export const HIDDEN = 7;

type Painted = THREE.Material & { userData: { paint?: PaintControls } };
/** How a mesh may be merged: with her body's paint, as a plain colour, with its own material, or not at all. */
type How = 'body' | 'plain' | 'own' | null;

const DEFAULT_RENDER = THREE.Object3D.prototype.onBeforeRender;
const DEFAULT_COMPILE = THREE.Material.prototype.onBeforeCompile;
const INV = new THREE.Matrix4();
const REL = new THREE.Matrix4();
const COLOUR = new THREE.Color();
const BODY_ATTRS = ['position', 'normal', 'color', 'paint', 'paintUv', 'rustBox'];
const PLAIN_ATTRS = ['position', 'normal', 'color'];

/** A painted material's look, as numbers to hash and compare (not its mud, which goes on changing as she is driven). */
function paintSign(p: PaintControls): number {
  let h = 17;
  h = mix(h, p.weathering.value);
  h = mix(h, p.holes.value);
  h = mix(h, p.moss.value);
  h = mix(h, p.fade.value);
  h = mix(h, p.recolour.value);
  h = mix(h, p.baseLum.value);
  h = mix(h, p.camo.value);
  h = mix(h, p.camoSize.value);
  h = mix(h, p.workOn.value);
  h = mix(h, p.livery.value.getHex());
  h = mix(h, p.colour.value.getHex());
  h = mix(h, p.camoA.value.getHex());
  h = mix(h, p.camoB.value.getHex());
  return h;
}

/** One number into a hash (to a tenth of a millimetre, a hundred-thousandth of a turn). */
function mix(h: number, v: number): number {
  return Math.imul(h ^ (Math.round(v * 1e4) | 0), 16777619) >>> 0;
}

export class TruckMerge {
  /** The merged meshes now (children of `root`). */
  private meshes: THREE.Mesh[] = [];
  /** The parts they were made of (hidden while they are shown). */
  private sources: THREE.Mesh[] = [];
  private shown = false;
  /** The hash of everything merged when the shape was made, and now. */
  private builtSign = -1;
  private sign = 0;
  private calmFrom = -Infinity;
  /** Each part's hash last frame, when it last changed, and how many times it has changed (separately). */
  private readonly prev = new WeakMap<THREE.Object3D, number>();
  private readonly lastChange = new WeakMap<THREE.Object3D, number>();
  private readonly changes = new WeakMap<THREE.Object3D, number>();
  /** When its present run of changes began. */
  private readonly since = new WeakMap<THREE.Object3D, number>();
  /** Left out for good: they would not keep still. */
  private readonly restless = new Set<THREE.Object3D>();
  private count = 0;
  private readonly stack: THREE.Object3D[] = [];
  private readonly plain = new THREE.MeshLambertMaterial({ vertexColors: true });
  private readonly plainBack = new THREE.MeshLambertMaterial({ vertexColors: true, side: THREE.DoubleSide, forceSinglePass: true });
  /** Each merged part's shape as placed in her frame, kept from one making to the next while it has not moved or changed. */
  private readonly cache = new Map<THREE.Mesh, { key: string; g: THREE.BufferGeometry; used: boolean }>();
  private kept(m: THREE.Mesh, how: string, make: () => THREE.BufferGeometry): THREE.BufferGeometry {
    const e = REL.elements;
    let h = mix(m.geometry.id, (m.material as unknown as { id: number }).id);
    for (let i = 0; i < 16; i++) h = mix(h, e[i]);
    const key = `${how}|${h}`;
    const k = this.cache.get(m);
    if (k && k.key === key) {
      k.used = true;
      return k.g;
    }
    if (k && !k.g.userData.shared) k.g.dispose();
    const g = make();
    this.cache.set(m, { key, g, used: true });
    return g;
  }
  /** How long the last making took (ms), for the readout and the checks. */
  lastBuildMs = 0;
  builds = 0;

  /**
   * `root`: her design frame (the merged meshes hang in it). `body`: her body's mesh (its paint is
   * the one merged painted parts take). `live`: what is never merged (each with all that is in it).
   */
  constructor(
    private readonly root: THREE.Object3D,
    private readonly body: THREE.Mesh,
    private readonly live: ReadonlySet<THREE.Object3D>,
    private readonly seat: ReadonlySet<THREE.Object3D>,
  ) {}
  /** Whether you sit in her: then `seat` (her cab's controls, under your hands) is never merged either. */
  seated = false;

  /**
   * Each frame, near (not her far shape). `want`: whether she may be merged now (nobody working
   * on her). Returns true when the merged shape was made again this frame (the ink is to be put on it).
   */
  step(want: boolean, now: number): boolean {
    const changed = this.scan(now);
    if (changed) this.calmFrom = now;
    if (!want || changed || now - this.calmFrom < CONFIG.merge.settle) {
      this.show(false);
      return false;
    }
    let made = false;
    if (this.sign !== this.builtSign) {
      const t0 = performance.now();
      this.build();
      this.lastBuildMs = performance.now() - t0;
      this.builds++;
      this.builtSign = this.sign;
      made = true;
    }
    this.show(true);
    return made;
  }

  /** Shown in her parts (as she was made), now: for anything that needs the parts themselves this frame. */
  split(): void {
    this.show(false);
  }

  get merged(): boolean {
    return this.shown;
  }

  /** How a mesh would be merged (null: left as it is). */
  private how(m: THREE.Mesh): How {
    const mat = m.material as THREE.Material;
    if (!m.isMesh || Array.isArray(m.material) || (m as THREE.InstancedMesh).isInstancedMesh || (m as THREE.SkinnedMesh).isSkinnedMesh) return null;
    if (m.onBeforeRender !== DEFAULT_RENDER || m.renderOrder !== 0 || m.userData.noMerge || m.geometry.morphAttributes.position) return null;
    if (!mat.visible || mat.transparent || !mat.colorWrite || mat.alphaTest > 0 || !m.geometry.getAttribute('position')) return null;
    const p = (mat as Painted).userData?.paint;
    if (p) {
      const own = (this.body.material as Painted).userData.paint;
      return own && (mat === this.body.material || paintSign(p) === paintSign(own)) && p.workOn.value === 0 ? 'body' : null;
    }
    const l = mat as THREE.MeshLambertMaterial;
    if (l.isMeshLambertMaterial && !l.map && !l.emissiveMap && !l.alphaMap && l.emissive.getHex() === 0 && l.opacity === 1 && l.onBeforeCompile === DEFAULT_COMPILE) {
      const c = m.geometry.getAttribute('color');
      return !c || c.itemSize === 3 ? 'plain' : null;
    }
    return 'own';
  }

  /** Every part of hers that would be merged, in order, hashed: whether any changed since last frame. */
  private scan(now: number): boolean {
    let sign = 17;
    let n = 0;
    let changed = false;
    const stack = this.stack;
    stack.length = 0;
    for (let i = this.root.children.length - 1; i >= 0; i--) stack.push(this.root.children[i]);
    while (stack.length) {
      const o = stack.pop()!;
      if (o.userData.inkTwin || o.userData.merged || this.restless.has(o) || this.live.has(o) || (this.seated && this.seat.has(o))) continue;
      // (Where it is, whether it is shown; a mesh's shape and paint.)
      let h = mix(o.id, o.visible ? 1 : 0);
      h = mix(mix(mix(h, o.position.x), o.position.y), o.position.z);
      h = mix(mix(mix(mix(h, o.quaternion.x * 10), o.quaternion.y * 10), o.quaternion.z * 10), o.quaternion.w * 10);
      h = mix(mix(mix(h, o.scale.x), o.scale.y), o.scale.z);
      const m = o as THREE.Mesh;
      if (m.isMesh) {
        const mat = m.material as THREE.Material;
        h = mix(mix(h, m.geometry.id), Array.isArray(mat) ? -1 : (mat as unknown as { id: number }).id);
        if (!Array.isArray(mat)) {
          const p = (mat as Painted).userData?.paint;
          if (p) h = mix(h, paintSign(p));
          const l = mat as THREE.MeshLambertMaterial;
          if (l.isMeshLambertMaterial) h = mix(mix(h, l.color.getHex()), l.emissive.getHex());
          h = mix(h, mat.visible ? 1 : 0);
        }
      }
      n++;
      sign = mix(sign, h);
      const was = this.prev.get(o);
      if (was !== h) {
        this.prev.set(o, h);
        changed = true;
        // (Changes a second apart are counted separately; a part that keeps changing is left out of the merged shape.)
        if (was !== undefined) {
          // (Or one that goes on changing frame after frame for a second.)
          const last = this.lastChange.get(o) ?? -Infinity;
          if (now - last > 1) {
            const k = (this.changes.get(o) ?? 0) + 1;
            this.changes.set(o, k);
            this.since.set(o, now);
            if (k >= CONFIG.merge.restless) this.restless.add(o);
          } else if (now - (this.since.get(o) ?? now) > 1) this.restless.add(o);
          this.lastChange.set(o, now);
        }
      }
      if (!o.visible) continue;
      for (let i = o.children.length - 1; i >= 0; i--) stack.push(o.children[i]);
    }
    if (n !== this.count) changed = true;
    this.count = n;
    this.sign = sign;
    return changed;
  }

  /** The merged shape, made again from her parts as they stand. */
  private build(): void {
    this.show(false);
    for (const m of this.meshes) {
      m.removeFromParent();
      m.geometry.dispose();
    }
    this.meshes = [];
    this.sources = [];
    this.root.updateWorldMatrix(true, true);
    INV.copy(this.root.matrixWorld).invert();
    const body: THREE.BufferGeometry[] = [];
    const plain = new Map<number, THREE.BufferGeometry[]>();
    const own = new Map<string, { mat: THREE.Material; parts: THREE.BufferGeometry[] }>();
    let shadow = false;
    const walk = (o: THREE.Object3D): void => {
      if (o.userData.inkTwin || o.userData.merged || this.restless.has(o) || this.live.has(o) || (this.seated && this.seat.has(o)) || !o.visible) return;
      const m = o as THREE.Mesh;
      const how = m.isMesh ? this.how(m) : null;
      if (how) {
        REL.multiplyMatrices(INV, m.matrixWorld);
        if (how === 'body') body.push(this.kept(m, 'body', () => only(placed(m.geometry, REL, BODY_ATTRS, false), BODY_ATTRS)));
        else if (how === 'plain') {
          const l = m.material as THREE.MeshLambertMaterial;
          const side = l.side === THREE.FrontSide ? 0 : 1;
          if (!plain.has(side)) plain.set(side, []);
          plain.get(side)!.push(this.kept(m, `plain${l.color.getHex()}`, () => coloured(placed(m.geometry, REL, PLAIN_ATTRS, true), l)));
        } else {
          const mat = m.material as THREE.Material;
          const names = Object.keys(m.geometry.attributes).filter((a) => a !== 'inkN').sort();
          const key = `${(mat as unknown as { id: number }).id}|${names.map((a) => `${a}${m.geometry.getAttribute(a).itemSize}`).join()}`;
          if (!own.has(key)) own.set(key, { mat, parts: [] });
          own.get(key)!.parts.push(this.kept(m, key, () => placed(m.geometry, REL, names, false)));
        }
        this.sources.push(m);
        shadow ||= m.castShadow;
      }
      for (const c of o.children) walk(c);
    };
    for (const c of [...this.root.children]) walk(c);
    const add = (geo: THREE.BufferGeometry | null, mat: THREE.Material): void => {
      if (!geo) return;
      geo.computeBoundingSphere();
      const mesh = new THREE.Mesh(geo, mat);
      mesh.name = 'truckMerged';
      mesh.userData.merged = true;
      mesh.castShadow = shadow;
      mesh.receiveShadow = true;
      mesh.visible = false;
      this.root.add(mesh);
      this.meshes.push(mesh);
    };
    // (Her painted parts all carry their paint already, from mergeParts; one that does not is given it.)
    if (body.length) add(mergeGeometries(body.map((g) => (g.getAttribute('paint') && g.getAttribute('paintUv') && g.getAttribute('rustBox') ? g : only(mergeParts([g]), BODY_ATTRS)))), this.body.material as THREE.Material);
    for (const [side, parts] of plain) add(mergeGeometries(parts), side ? this.plainBack : this.plain);
    for (const { mat, parts } of own.values()) add(mergeGeometries(parts), mat);
    // (The pieces made for this, not the parts' own shapes shared into it.)
    // (Each part's placed shape is kept for the next making, while it stays where it is; those of parts gone are let go.)
    for (const [m, k] of this.cache) {
      if (k.used) k.used = false;
      else {
        if (!k.g.userData.shared) k.g.dispose();
        this.cache.delete(m);
      }
    }
  }

  private show(on: boolean): void {
    if (on === this.shown) return;
    this.shown = on;
    for (const m of this.meshes) m.visible = on;
    for (const s of this.sources) {
      s.layers.set(on ? HIDDEN : 0);
      for (const c of s.children) if (c.userData.inkTwin) c.layers.set(on ? HIDDEN : 0);
    }
  }

  /** Shown in her parts and the merged shape let go (her drawing is being done away with). */
  dispose(): void {
    this.show(false);
    for (const m of this.meshes) {
      m.removeFromParent();
      m.geometry.dispose();
    }
    this.meshes = [];
    for (const k of this.cache.values()) if (!k.g.userData.shared) k.g.dispose();
    this.cache.clear();
    this.plain.dispose();
    this.plainBack.dispose();
  }
}

/**
 * A mesh's shape, not indexed, with only the attributes `names` it has, put where it is in her
 * design frame (turned the right way out if the place mirrors it). Where it is already there
 * (her body: no turn, not indexed) its attributes are SHARED, not copied (`userData.shared`: never
 * dispose of it, which would free the part's own); the merge copies them anyway.
 */
function placed(geo: THREE.BufferGeometry, rel: THREE.Matrix4, names: readonly string[], copy: boolean): THREE.BufferGeometry {
  const g = new THREE.BufferGeometry();
  for (const name of names) {
    const a = geo.getAttribute(name);
    if (a) g.setAttribute(name, a as THREE.BufferAttribute);
  }
  const e = rel.elements;
  const same = e[0] === 1 && e[5] === 1 && e[10] === 1 && e[15] === 1 && !e[1] && !e[2] && !e[3] && !e[4] && !e[6] && !e[7] && !e[8] && !e[9] && !e[11] && !e[12] && !e[13] && !e[14];
  if (same && !geo.index && !copy) {
    g.userData.shared = true;
    return g;
  }
  let out: THREE.BufferGeometry;
  if (geo.index) {
    g.setIndex(geo.index);
    out = g.toNonIndexed();
  } else {
    out = new THREE.BufferGeometry();
    for (const name of Object.keys(g.attributes)) out.setAttribute(name, g.getAttribute(name).clone());
  }
  if (!same) out.applyMatrix4(rel);
  if (rel.determinant() < 0) {
    // (A mirrored place turns each triangle inside out: swap two of its corners back.)
    for (const name of Object.keys(out.attributes)) {
      const a = out.getAttribute(name) as THREE.BufferAttribute;
      const s = a.itemSize;
      const arr = a.array as unknown as number[];
      for (let v = 0; v + 2 < a.count; v += 3) {
        for (let k = 0; k < s; k++) {
          const i = (v + 1) * s + k;
          const j = (v + 2) * s + k;
          const t = arr[i];
          arr[i] = arr[j];
          arr[j] = t;
        }
      }
    }
  }
  return out;
}

/** The geometry with only these attributes (made where it has none: normals worked out, colours white). */
function only(g: THREE.BufferGeometry, names: string[]): THREE.BufferGeometry {
  // (A shared shape that lacks one is copied first: nothing is added to a part's own.)
  if (g.userData.shared && names.some((n) => (n === 'normal' || n === 'color' || n === 'rustBox') && !g.getAttribute(n))) {
    const c = new THREE.BufferGeometry();
    for (const name of Object.keys(g.attributes)) c.setAttribute(name, g.getAttribute(name).clone());
    g = c;
  }
  if (names.includes('normal') && !g.getAttribute('normal')) g.computeVertexNormals();
  if (names.includes('color') && !g.getAttribute('color')) g.setAttribute('color', new THREE.BufferAttribute(new Float32Array(g.getAttribute('position').count * 3).fill(1), 3));
  // (Where on its piece a point is, for where rust starts: none known reads all 0.)
  if (names.includes('rustBox') && !g.getAttribute('rustBox')) g.setAttribute('rustBox', new THREE.BufferAttribute(new Float32Array(g.getAttribute('position').count * 4), 4));
  for (const name of Object.keys(g.attributes)) if (!names.includes(name)) g.deleteAttribute(name);
  return g;
}

/** A plain coloured part's shape with its material's colour on each corner (times its own corners' colours, if it has them). */
function coloured(g: THREE.BufferGeometry, mat: THREE.MeshLambertMaterial): THREE.BufferGeometry {
  if (mat.flatShading || !g.getAttribute('normal')) g.computeVertexNormals();
  const n = g.getAttribute('position').count;
  const had = mat.vertexColors ? g.getAttribute('color') : null;
  const out = new Float32Array(n * 3);
  COLOUR.copy(mat.color);
  for (let i = 0; i < n; i++) {
    out[i * 3] = COLOUR.r * (had ? had.getX(i) : 1);
    out[i * 3 + 1] = COLOUR.g * (had ? had.getY(i) : 1);
    out[i * 3 + 2] = COLOUR.b * (had ? had.getZ(i) : 1);
  }
  g.setAttribute('color', new THREE.BufferAttribute(out, 3));
  return only(g, ['position', 'normal', 'color']);
}
