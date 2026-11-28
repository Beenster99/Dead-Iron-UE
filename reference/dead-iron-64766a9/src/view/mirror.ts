import * as THREE from 'three';
import { CONFIG } from '../config';
import { mirrorGlass } from './truck/cab';

/**
 * A WORKING DOOR MIRROR (CONFIG.mirrors; the owner's ask, 21 Nov 2026: there is a lot of backing
 * up, and on most of the trucks the bed, the crane or the canvas hides the view out of the back).
 *
 * How it works: the world is drawn a second time, into a small picture, by a camera standing
 * where your eye would be seen in the glass (your eye reflected through the glass's plane),
 * looking through the glass's rectangle and no further forward than it: that is exactly what a
 * flat mirror shows (a ray from your eye off the glass goes on as the ray from the reflected eye
 * through the same point). The glass then wears the picture, its corners on the picture's
 * corners. Its lens is cut to the glass (an off-centre frustum), so only what can be seen in it
 * is drawn: the narrow view culls most of the world before it costs anything.
 *
 * To keep it cheap on the Quest:
 * - ONE picture for both eyes in the headset, from the middle of your head (each eye is a few
 *   centimetres off it; at the glass's distance the difference is hard to see);
 * - a small picture (`pixels`), drawn only every `every` frames, with no smoothing of edges
 *   unless the tier asks (`samples`);
 * - the small things are left out of it: the grass and stones round your eye, rain, clouds,
 *   birds and deer, mud and water thrown up, smoke, and the cel look's ink lines (`leave`);
 *   and anything that would be less than `minPixels` across in its picture (a bolt head, a
 *   tool on the bench, a far truck's levers), judged by the thing's bounding sphere.
 * It is drawn only while you sit in a truck of a kind that has one (`kinds`) and that mirror is
 * still on her (a wreck may have lost it: `TruckState.gone`). Otherwise the plain grey glass
 * under it shows, as before.
 *
 * In the headset the picture is drawn before the eyes are, into its own picture, with the
 * headset's drawing switched off for it and put back after (as the drone's photos are), so the
 * eyes' own drawing is untouched. The glass wears no `DAY`: the picture is already as dark as
 * the night it shows.
 *
 * Drawn as the screen is drawn (the turning judder, change set 254). three.js draws into a
 * picture of its own differently from the screen: no tone mapping, and the colours left linear
 * for the picture to turn into the screen's. So every material in the world would need its
 * shader looked up again for the mirror, and once more for the eyes after it: on the Quest that
 * made every other frame a third heavier and threw away a good deal of memory, and it showed as
 * a judder when turning a truck. So where the screen's own picture is drawn straight (always on
 * the light tier and in the headset), the mirror's picture is drawn exactly as the screen is
 * (three.js is told it is a headset's picture, which it draws the screen's way), kept as plain
 * bytes, and the glass shows those bytes as they are (`RAW`). Where the PC's chain of passes
 * draws the screen into pictures of its own, the mirror's picture is drawn that way too, as before.
 */
const SPHERE = new THREE.Sphere();
const _turn = new THREE.Matrix3();
const _basis = new THREE.Matrix4();
const _v = [new THREE.Vector3(), new THREE.Vector3(), new THREE.Vector3(), new THREE.Vector3(), new THREE.Vector3(), new THREE.Vector3(), new THREE.Vector3(), new THREE.Vector3(), new THREE.Vector3()];

/** The glass for a picture drawn the screen's way: its bytes already are the screen's colours. */
const RAW_VERT = 'varying vec2 vUv;\nvoid main() { vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }';
const RAW_FRAG = 'uniform sampler2D map;\nvarying vec2 vUv;\nvoid main() { gl_FragColor = vec4(texture2D(map, vUv).rgb, 1.0); }';

export class CabMirror {
  /** The picture-carrying glass: hang it on the truck's design frame. */
  readonly glass: THREE.Mesh;
  /** The picture drawn as the screen's chain of passes draws (`plain`), or as the screen itself is (`screen`); each made when first wanted. */
  private plain: THREE.WebGLRenderTarget | null = null;
  private screen: THREE.WebGLRenderTarget | null = null;
  private readonly size: { W: number; H: number };
  private readonly plainGlass: THREE.MeshBasicMaterial;
  private rawGlass: THREE.ShaderMaterial | null = null;
  private readonly cam = new THREE.PerspectiveCamera();
  /** The glass in the design frame: its middle, the way it faces (to the driver), its up and across, its size. */
  private readonly at: { centre: THREE.Vector3; normal: THREE.Vector3; up: THREE.Vector3; w: number; h: number };
  private frame = 0;
  /** What was too small for the picture this time (put back after). */
  private readonly small: THREE.Object3D[] = [];
  /** Whether it was drawn this frame, and what its last picture cost (draw calls, triangles: the readout's). */
  drawn = false;
  calls = 0;
  triangles = 0;

  constructor(readonly id: string) {
    const M = CONFIG.mirrors;
    const g = mirrorGlass();
    // (The cab draws her right one; her left is its mirror image, x the other way.)
    const s = id.endsWith('L') ? -1 : 1;
    const centre = new THREE.Vector3(g.centre[0] * s, g.centre[1], g.centre[2]);
    const normal = new THREE.Vector3(g.normal[0] * s, g.normal[1], g.normal[2]).normalize();
    const up = new THREE.Vector3(0, 1, 0);
    this.at = { centre, normal, up, w: g.w, h: g.h };
    // The picture: its long side `pixels`, the glass's shape.
    const tall = g.h >= g.w;
    const W = Math.max(16, Math.round(tall ? (M.pixels * g.w) / g.h : M.pixels));
    const H = Math.max(16, Math.round(tall ? M.pixels : (M.pixels * g.h) / g.w));
    this.size = { W, H };
    // The glass: a flat sheet just in front of the grey glass, its corners on the picture's.
    // (Seen from in front, the mirror's left is the picture's right: the picture is taken from
    // behind the glass. So the picture's left edge goes on the glass's edge that is to the
    // reflected camera's left, which is `across` below.)
    const { across } = this.basis();
    const half = (v: THREE.Vector3, k: number) => v.clone().multiplyScalar(k);
    const c = centre.clone().addScaledVector(normal, 0.002);
    const pa = c.clone().sub(half(across, g.w / 2)).sub(half(up, g.h / 2));
    const pb = c.clone().add(half(across, g.w / 2)).sub(half(up, g.h / 2));
    const pc = c.clone().sub(half(across, g.w / 2)).add(half(up, g.h / 2));
    const pd = c.clone().add(half(across, g.w / 2)).add(half(up, g.h / 2));
    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.Float32BufferAttribute([...pa.toArray(), ...pb.toArray(), ...pc.toArray(), ...pd.toArray()], 3));
    geo.setAttribute('uv', new THREE.Float32BufferAttribute([0, 0, 1, 0, 0, 1, 1, 1], 2));
    geo.setIndex([0, 1, 2, 2, 1, 3]);
    this.plainGlass = new THREE.MeshBasicMaterial({ side: THREE.DoubleSide, fog: false });
    this.glass = new THREE.Mesh(geo, this.plainGlass);
    this.glass.name = `mirror-${id}`;
    this.glass.userData.noInk = true;
    this.glass.visible = false;
    this.glass.raycast = () => {};
  }

  /** The picture to draw into, and the glass to show it on: `asScreen`, drawn the screen's way (above). */
  private targetFor(asScreen: boolean): THREE.WebGLRenderTarget {
    const { W, H } = this.size;
    const M = CONFIG.mirrors;
    if (!asScreen) {
      if (!this.plain) {
        this.plain = new THREE.WebGLRenderTarget(W, H, { samples: M.samples, colorSpace: THREE.SRGBColorSpace });
        this.plainGlass.map = this.plain.texture;
        this.plainGlass.needsUpdate = true;
      }
      this.glass.material = this.plainGlass;
      return this.plain;
    }
    if (!this.screen) {
      const t = new THREE.WebGLRenderTarget(W, H, { samples: M.samples, colorSpace: THREE.SRGBColorSpace });
      // (Kept as plain bytes: what the shaders write is already the screen's colour.)
      t.texture.internalFormat = 'RGBA8';
      (t as THREE.WebGLRenderTarget & { isXRRenderTarget: boolean }).isXRRenderTarget = true;
      this.screen = t;
      this.rawGlass = new THREE.ShaderMaterial({ uniforms: { map: { value: t.texture } }, vertexShader: RAW_VERT, fragmentShader: RAW_FRAG, side: THREE.DoubleSide, toneMapped: false });
    }
    this.glass.material = this.rawGlass!;
    return this.screen;
  }

  /** The reflected camera's own axes: its right (`across`) and back (`back`: toward the camera, away from the driver) in the design frame. */
  private basis(): { across: THREE.Vector3; back: THREE.Vector3 } {
    const back = this.at.normal.clone().negate();
    const across = new THREE.Vector3().crossVectors(this.at.up, back).normalize();
    return { across, back };
  }

  /**
   * Draws the picture, if it is due: `eye` is your eye in the world (the middle of your head),
   * `frame` the design frame's object (for where the glass is now), `leave` what to leave out.
   * `show` false: not drawn and the plain glass shows.
   */
  update(renderer: THREE.WebGLRenderer, scene: THREE.Scene, eye: THREE.Vector3, frame: THREE.Object3D, show: boolean, leave: () => (THREE.Object3D | THREE.Material)[], asScreen = true): void {
    const M = CONFIG.mirrors;
    this.drawn = false;
    this.glass.visible = show && M.on;
    if (!this.glass.visible) return;
    if (this.frame++ % Math.max(1, M.every) !== 0) return;
    frame.updateWorldMatrix(true, false);
    const m = frame.matrixWorld;
    const turn = _turn.setFromMatrix4(m);
    // The glass in the world, and the camera's axes. (Kept vectors: nothing made each frame.)
    const [centre, normal, vr, vn, vu, pe, pa, va, tmp] = _v;
    centre.copy(this.at.centre).applyMatrix4(m);
    normal.copy(this.at.normal).applyMatrix3(turn).normalize();
    vn.copy(this.at.normal).negate();
    vr.crossVectors(this.at.up, vn).normalize().applyMatrix3(turn).normalize();
    vn.applyMatrix3(turn).normalize();
    vu.crossVectors(vn, vr).normalize();
    // Your eye seen in the glass: reflected through its plane. (Seen from behind, nothing to show.)
    const off = tmp.copy(eye).sub(centre).dot(normal);
    if (off <= 0.01) {
      this.glass.visible = false;
      return;
    }
    pe.copy(eye).addScaledVector(normal, -2 * off);
    // The lens cut to the glass (Kooima's off-centre frustum): its edges where the glass's are,
    // its near plane on the glass, so nothing ahead of the mirror (her own bonnet) gets in.
    const g = this.at;
    pa.copy(centre).addScaledVector(vr, -g.w / 2).addScaledVector(vu, -g.h / 2);
    va.copy(pa).sub(pe);
    const d = -va.dot(vn);
    const near = Math.max(0.01, d);
    const k = near / d;
    const l = va.dot(vr) * k;
    const b = va.dot(vu) * k;
    const cam = this.cam;
    cam.position.copy(pe);
    cam.quaternion.setFromRotationMatrix(_basis.makeBasis(vr, vu, vn));
    cam.updateMatrixWorld(true);
    cam.projectionMatrix.makePerspective(l, l + g.w * k, b + g.h * k, b, near, M.far);
    cam.projectionMatrixInverse.copy(cam.projectionMatrix).invert();
    // Drawn flat, into its own picture, with the small things left out: those named, and
    // anything too small to be seen in it. (Its size in the picture: the glass shows `g.h` m
    // at `d` m from the eye in `H` pixels; a thing of radius r at distance s is 2r/s of that.)
    const out = leave();
    const was = this.was;
    was.length = 0;
    for (const o of out) {
      was.push(o.visible);
      o.visible = false;
    }
    const target = this.targetFor(asScreen);
    const H = target.height;
    const least = (M.minPixels * g.h) / (2 * d * H);
    const small = this.small;
    small.length = 0;
    this.least = least;
    scene.traverseVisible(this.judge);
    for (const o of small) o.visible = false;
    this.glass.visible = false;
    const xr = renderer.xr.enabled;
    renderer.xr.enabled = false;
    const before = renderer.getRenderTarget();
    renderer.setRenderTarget(target);
    renderer.render(scene, cam);
    this.calls = renderer.info.render.calls;
    this.triangles = renderer.info.render.triangles;
    renderer.setRenderTarget(before);
    renderer.xr.enabled = xr;
    for (let i = 0; i < out.length; i++) out[i].visible = was[i];
    for (const o of small) o.visible = true;
    this.glass.visible = true;
    this.drawn = true;
  }

  private readonly was: boolean[] = [];
  private least = 0;
  /** Whether a thing is too small to be seen in the picture (one function kept, not one made each time). */
  private readonly judge = (o: THREE.Object3D): void => {
    const mesh = o as THREE.Mesh;
    if (!mesh.isMesh || !o.frustumCulled) return;
    const geo = mesh.geometry;
    if (!geo.boundingSphere) geo.computeBoundingSphere();
    const sphere = SPHERE.copy(geo.boundingSphere!).applyMatrix4(o.matrixWorld);
    const s = sphere.center.distanceTo(this.cam.position);
    if (sphere.radius < this.least * s) this.small.push(o);
  };

  dispose(): void {
    this.plain?.dispose();
    this.screen?.dispose();
    this.glass.geometry.dispose();
    this.plainGlass.dispose();
    this.rawGlass?.dispose();
  }
}
