import { DAY, LIGHT } from './skyView';
import * as THREE from 'three';
import { CONFIG } from '../config';
import { CEL } from './celStyle';
import { len2 } from '../core/math';

/**
 * Smoke at the exhaust stack (and steam at the radiator's cap). How much and what colour comes
 * from the engine model each frame (sim/systems.ts exhaustSmoke): white while she cranks with
 * fuel arriving and in the first seconds from cold, black when the rack is wide open and the
 * revs are pulled down, nothing when no fuel is injected.
 *
 * A puff leaves the stack going up with the exhaust's own speed (and the truck's), then is
 * slowed by the air, drifts with the wind, swells and thins away.
 *
 * Two ways of drawing it, a tier setting (`CONFIG.smoke.look`):
 *   dots     the light tier's (the Quest's): soft round points, one draw call, very cheap.
 *   billows  the PC's: each puff a turning sprite of lumpy cloud (a picture made in code), lit
 *            by the sun and the sky as the solid world is: bright on the sun's side, shaded on
 *            the far side, glowing at its thin edges with the sun behind it. Puffs sorted far to
 *            near each frame so dark and white smoke lie over each other rightly; the plume
 *            stirred by a slow swirl of the air (puffs near each other pushed alike, so the
 *            column wanders as one rather than fizzing); as a puff ages its thin parts go first,
 *            so it frays into wisps instead of fading evenly. Still one draw call.
 */
const C = CONFIG.smoke;

export class ExhaustSmoke {
  /** What is put in the scene. */
  readonly object: THREE.Object3D;
  private readonly billows: boolean;
  private readonly n: number;
  private readonly pos: Float32Array;
  private readonly vel: Float32Array;
  /** Per puff: age (s), life (s), shade (0 black .. 1 white), strength, a random number, its turn and turning speed. */
  private readonly age: Float32Array;
  private readonly life: Float32Array;
  private readonly shade: Float32Array;
  private readonly strength: Float32Array;
  private readonly seed: Float32Array;
  private readonly spin: Float32Array;
  private readonly spinRate: Float32Array;
  /** Dots: the points' own buffers. Billows: the instances', written packed and sorted each frame. */
  private readonly drawPos: Float32Array;
  private readonly drawLook: Float32Array;
  private readonly drawTurn: Float32Array | null = null;
  private readonly order: number[] = [];
  private readonly dist: Float32Array;
  private readonly uniforms: Record<string, THREE.IUniform>;
  private next = 0;
  private owed = 0;
  private clock = 0;
  /** How big her exhaust is beside the Ranger's (sim/systems.ts exhaustSize): the puffs' width. */
  private scale = 1;

  constructor() {
    this.billows = C.look === 'billows';
    const B = C.billows;
    this.n = this.billows ? B.count : C.count;
    const n = this.n;
    this.pos = new Float32Array(n * 3).fill(-9999);
    this.vel = new Float32Array(n * 3);
    this.age = new Float32Array(n);
    this.life = new Float32Array(n);
    this.shade = new Float32Array(n);
    this.strength = new Float32Array(n);
    this.seed = new Float32Array(n);
    this.spin = new Float32Array(n);
    this.spinRate = new Float32Array(n);
    this.dist = new Float32Array(n);
    this.drawPos = this.billows ? new Float32Array(n * 3) : this.pos;
    // look: shade, how far through its life (0..1), strength, (billows) a random number.
    this.drawLook = new Float32Array(n * 4);
    if (this.billows) {
      this.drawTurn = new Float32Array(n * 2);
      const quad = new THREE.PlaneGeometry(1, 1);
      const geo = new THREE.InstancedBufferGeometry();
      geo.index = quad.index;
      geo.setAttribute('position', quad.attributes.position);
      geo.setAttribute('uv', quad.attributes.uv);
      geo.setAttribute('iPos', new THREE.InstancedBufferAttribute(this.drawPos, 3).setUsage(THREE.DynamicDrawUsage));
      geo.setAttribute('iLook', new THREE.InstancedBufferAttribute(this.drawLook, 4).setUsage(THREE.DynamicDrawUsage));
      geo.setAttribute('iTurn', new THREE.InstancedBufferAttribute(this.drawTurn, 2).setUsage(THREE.DynamicDrawUsage));
      geo.instanceCount = 0;
      this.uniforms = {
        ...THREE.UniformsUtils.clone(THREE.UniformsLib.fog),
        uDay: DAY,
        uSunDir: LIGHT.dir,
        uSun: LIGHT.sun,
        uSky: LIGHT.sky,
        uGround: LIGHT.ground,
        uMap: { value: puffTexture(B.texture) },
        uTime: { value: 0 },
        uOpacity: { value: B.opacity },
        uErode: { value: B.erode },
        uBands: { value: CEL ? CONFIG.cel.bands + 1 : 0 },
      };
      const mat = new THREE.ShaderMaterial({ transparent: true, depthWrite: false, fog: true, uniforms: this.uniforms, vertexShader: BILLOW_VERT, fragmentShader: BILLOW_FRAG });
      const mesh = new THREE.Mesh(geo, mat);
      mesh.frustumCulled = false;
      this.object = mesh;
    } else {
      const geo = new THREE.BufferGeometry();
      geo.setAttribute('position', new THREE.BufferAttribute(this.pos, 3));
      geo.setAttribute('look', new THREE.BufferAttribute(this.drawLook, 4));
      this.uniforms = { uDay: DAY, uScale: { value: 600 }, uSize: { value: new THREE.Vector2(C.size[0], C.size[1]) } };
      const mat = new THREE.ShaderMaterial({ transparent: true, depthWrite: false, uniforms: this.uniforms, vertexShader: DOT_VERT, fragmentShader: DOT_FRAG });
      const points = new THREE.Points(geo, mat);
      points.frustumCulled = false;
      this.object = points;
    }
    this.object.name = 'exhaustSmoke';
    this.object.renderOrder = 5;
  }

  /**
   * Each frame: `white` and `black` 0..1 from the model, the stack's mouth and its velocity in
   * the world, how fast the engine is turning (the gas leaves faster), the drawing buffer's
   * height in pixels with the camera's vertical field of view (for the dots' size), and where
   * the eye is (the billows are sorted from it); `scale`, how big her exhaust is beside the
   * Ranger's, and `jet`, the way her pipe points (world; up without one).
   */
  update(dt: number, white: number, black: number, mouth: THREE.Vector3, stackVel: THREE.Vector3, rpm: number, viewHeight: number, fovDeg: number, eye?: THREE.Vector3, scale = 1, jet?: THREE.Vector3): void {
    this.scale = scale;
    if (!this.billows) {
      this.uniforms.uScale.value = viewHeight / (2 * Math.tan((fovDeg * Math.PI) / 360));
      (this.uniforms.uSize.value as THREE.Vector2).set(C.size[0] * scale, C.size[1] * scale);
    }
    const B = C.billows;
    this.clock += dt;
    const density = Math.max(white, black);
    const rate = this.billows ? B.rate : C.rate;
    if (density > 0.02) this.owed += rate * (0.35 + 0.65 * density) * dt;
    else this.owed = 0;
    const life = this.billows ? B.life : C.life;
    while (this.owed >= 1) {
      this.owed -= 1;
      const i = this.next;
      this.next = (this.next + 1) % this.n;
      const k = i * 3;
      const up = C.rise + Math.min(4, rpm / 700);
      // (Spread along the frame's step, so a fast truck's puffs don't come out in clumps.)
      const back = Math.random() * dt;
      this.pos.set([mouth.x - stackVel.x * back + (Math.random() - 0.5) * 0.04, mouth.y - stackVel.y * back, mouth.z - stackVel.z * back + (Math.random() - 0.5) * 0.04], k);
      // (Out of the pipe the way it points: `jet`, a unit vector; straight up without one.)
      const out = up * (0.7 + 0.6 * Math.random());
      this.vel.set([stackVel.x + (jet ? jet.x * out : 0) + (Math.random() - 0.5) * 0.5, stackVel.y + (jet ? jet.y : 1) * out, stackVel.z + (jet ? jet.z * out : 0) + (Math.random() - 0.5) * 0.5], k);
      this.age[i] = 0;
      this.life[i] = life * (0.7 + 0.6 * Math.random());
      // Mostly white or mostly black, by which the model says there is more of.
      this.shade[i] = white + black > 0 ? white / (white + black) : 1;
      // (Below `faint` it thins right away to nothing: an old engine's haze is a haze.)
      this.strength[i] = (this.billows ? 1 : C.opacity) * (density < C.faint ? (density / C.faint) * (0.4 + 0.6 * C.faint) : 0.4 + 0.6 * density);
      this.seed[i] = Math.random();
      this.spin[i] = Math.random() * Math.PI * 2;
      this.spinRate[i] = (Math.random() - 0.5) * 2 * B.spin;
    }
    const drag = Math.exp(-C.drag * dt);
    const t = this.clock;
    // (W6: with no puff in the air it is not drawn at all: a dead truck's smoke and steam cost nothing.)
    let live = 0;
    this.order.length = 0;
    for (let i = 0; i < this.n; i++) {
      if (this.life[i] <= 0) continue;
      const k = i * 3;
      this.age[i] += dt;
      if (this.age[i] >= this.life[i]) {
        this.life[i] = 0;
        this.pos[k + 1] = -9999;
        continue;
      }
      live++;
      // The air stops it; what is left is a gentle rise and the wind.
      let wx = C.wind[0];
      let wy = C.buoyancy;
      let wz = C.wind[1];
      if (this.billows) {
        // The air's slow swirl: a smooth field of the place and the time, so neighbours are pushed alike.
        const x = this.pos[k], y = this.pos[k + 1], z = this.pos[k + 2];
        const s = B.swirl * Math.min(1, this.age[i] * 2);
        wx += s * Math.sin(y * 1.7 + t * 0.9 + Math.sin(z * 1.1 + t * 0.4));
        wz += s * Math.sin(y * 1.3 - t * 0.7 + Math.cos(x * 1.2 - t * 0.5));
        wy += 0.5 * s * Math.sin(x * 1.5 + z * 1.4 + t * 1.1);
      }
      this.vel[k] = (this.vel[k] - wx) * drag + wx;
      this.vel[k + 1] = (this.vel[k + 1] - wy) * drag + wy;
      this.vel[k + 2] = (this.vel[k + 2] - wz) * drag + wz;
      this.pos[k] += this.vel[k] * dt;
      this.pos[k + 1] += this.vel[k + 1] * dt;
      this.pos[k + 2] += this.vel[k + 2] * dt;
      this.spin[i] += this.spinRate[i] * dt;
      if (this.billows) {
        this.order.push(i);
        this.dist[i] = eye ? (this.pos[k] - eye.x) ** 2 + (this.pos[k + 1] - eye.y) ** 2 + (this.pos[k + 2] - eye.z) ** 2 : 0;
      } else {
        const q = i * 4;
        this.drawLook[q] = this.shade[i];
        this.drawLook[q + 1] = this.age[i] / this.life[i];
        this.drawLook[q + 2] = this.strength[i];
      }
    }
    this.object.visible = live > 0;
    if (!live) return;
    const geo = (this.object as THREE.Mesh | THREE.Points).geometry;
    if (!this.billows) {
      (geo.attributes.position as THREE.BufferAttribute).needsUpdate = true;
      (geo.attributes.look as THREE.BufferAttribute).needsUpdate = true;
      return;
    }
    // Far to near, so each is laid over what is behind it.
    if (eye) this.order.sort((a, b) => this.dist[b] - this.dist[a]);
    const turn = this.drawTurn as Float32Array;
    for (let j = 0; j < this.order.length; j++) {
      const i = this.order[j];
      const u = this.age[i] / this.life[i];
      // A plume widens as it goes (fastest at first, as the jet takes in air), and wider still in the wind.
      const size = (B.size[0] + (B.size[1] - B.size[0]) * Math.sqrt(u) * (0.8 + 0.4 * this.seed[i])) * this.scale;
      // The same smoke spread over a wider puff is thinner (it has taken in that much more air).
      const thin = Math.min(1, Math.pow((B.size[0] * this.scale * B.dilute) / size, 0.9));
      this.drawPos.set(this.pos.subarray(i * 3, i * 3 + 3), j * 3);
      this.drawLook.set([this.shade[i], u, this.strength[i] * thin, this.seed[i]], j * 4);
      turn[j * 2] = this.spin[i];
      turn[j * 2 + 1] = size;
    }
    this.uniforms.uTime.value = t;
    (geo as THREE.InstancedBufferGeometry).instanceCount = this.order.length;
    for (const a of ['iPos', 'iLook', 'iTurn']) {
      const at = geo.attributes[a] as THREE.InstancedBufferAttribute;
      at.clearUpdateRanges();
      at.addUpdateRange(0, this.order.length * at.itemSize);
      at.needsUpdate = true;
    }
  }
}

// ---- the dots (light tier) -------------------------------------------------------------------

const DOT_VERT = /* glsl */ `
  attribute vec4 look;
  uniform float uScale;
  uniform vec2 uSize;
  varying vec4 vLook;
  void main() {
    vLook = look;
    vec4 mv = modelViewMatrix * vec4(position, 1.0);
    gl_Position = projectionMatrix * mv;
    // A puff swells as it ages. (uScale: pixels per metre at one metre away.)
    gl_PointSize = mix(uSize.x, uSize.y, look.y) * uScale / max(0.1, -mv.z);
  }`;

const DOT_FRAG = /* glsl */ `
  varying vec4 vLook;
  uniform float uDay;
  void main() {
    float r = length(gl_PointCoord - 0.5) * 2.0;
    if (r > 1.0) discard;
    // Soft-edged, thick when new, thinning to nothing.
    float a = (1.0 - r * r) * vLook.z * (1.0 - vLook.y) * (1.0 - vLook.y);
    vec3 c = mix(vec3(0.06, 0.06, 0.055), vec3(0.86, 0.87, 0.88), vLook.x);
    gl_FragColor = vec4(c * uDay, a);
  }`;

// ---- the billows (PC tier) -------------------------------------------------------------------

export const BILLOW_VERT = /* glsl */ `
  attribute vec3 iPos;
  attribute vec4 iLook;   // shade, age share, strength, seed
  attribute vec2 iTurn;   // turn (rad), size (m)
  uniform vec3 uSunDir;
  varying vec2 vUv;
  varying vec4 vLook;
  varying vec2 vSun;      // the way to the sun across the sprite, in its picture's own frame
  varying float vFacing;  // how far the sun is behind the puff as seen (1: straight behind)
  varying float vUpness;  // 0 at the sprite's bottom as seen .. 1 at its top
  #include <fog_pars_vertex>
  void main() {
    vLook = iLook;
    float c = cos(iTurn.x), s = sin(iTurn.x);
    // Each puff takes one of the picture's four quarters, by its seed.
    float q = floor(iLook.w * 4.0);
    vec2 corner = vec2(mod(q, 2.0), floor(q / 2.0)) * 0.5;
    vUv = corner + uv * 0.5;
    vec4 mvPosition = modelViewMatrix * vec4(iPos, 1.0);
    vec2 p = position.xy * iTurn.y;
    mvPosition.xy += vec2(c * p.x - s * p.y, s * p.x + c * p.y);
    vUpness = 0.5 + s * position.x + c * position.y;
    gl_Position = projectionMatrix * mvPosition;
    // The sun in the view, turned back into the picture's frame (it turns with the puff).
    vec3 sv = (viewMatrix * vec4(uSunDir, 0.0)).xyz;
    vec2 sd = sv.xy;
    vSun = vec2(c * sd.x + s * sd.y, -s * sd.x + c * sd.y);
    vFacing = max(0.0, -sv.z);
    #include <fog_vertex>
  }`;

export const BILLOW_FRAG = /* glsl */ `
  uniform sampler2D uMap;
  uniform vec3 uSun;
  uniform vec3 uSky;
  uniform vec3 uGround;
  uniform float uDay;
  uniform float uTime;
  uniform float uOpacity;
  uniform float uErode;
  uniform float uBands;
  varying vec2 vUv;
  varying vec4 vLook;
  varying vec2 vSun;
  varying float vFacing;
  varying float vUpness;
  #include <fog_pars_fragment>
  void main() {
    vec4 m = texture2D(uMap, vUv);
    float d = m.r;
    if (d < 0.004) discard;
    float age = vLook.y;
    // Fraying: the fine noise (b), drifting through the puff, eats its thin parts first as it ages.
    float fine = texture2D(uMap, fract(vUv * 2.0 + vec2(uTime * 0.03, -uTime * 0.05) + vLook.w)).b;
    // (Thin smoke is wisps too, not a faint whole disc.)
    float edge = uErode * age * (0.6 + 0.8 * fine) + (1.0 - vLook.z) * 0.32 * (0.4 + fine);
    float body = smoothstep(edge, edge + 0.6, d);
    body *= body * (3.0 - 2.0 * body);
    float a = min(1.0, body * 1.2) * vLook.z * uOpacity * (1.0 - age * age) * smoothstep(0.0, 0.06, age + 0.02);
    if (a < 0.003) discard;
    // Self-shadow: the cloud between this point and the sun (one step of the picture toward it).
    // (Clamped inside the puff's own quarter of the picture.)
    vec2 lo = floor(vUv * 2.0) * 0.5;
    vec2 toward = clamp(vUv + vSun * 0.07, lo + 0.002, lo + 0.498);
    // (Both read a little blurred, so the shading follows the lumps, not every speck.)
    float db = texture2D(uMap, vUv, 1.5).r;
    float d2 = texture2D(uMap, toward, 1.5).r;
    float lit = clamp(0.6 + (db - d2) * 2.6, 0.0, 1.0);
    // The puff's top takes the sky, its underside the ground's glow (green-brown).
    vec3 ambient = mix(uGround, uSky, 0.35 + 0.65 * clamp(vUpness, 0.0, 1.0));
    if (uBands > 0.0) lit = floor(lit * uBands + 0.5) / uBands;
    // Black smoke is soot: dark, a little brown, absorbs; white is mist: bright, scatters.
    // (Thin edges glow when the sun is behind the smoke, more for white.)
    float shade = vLook.x;
    vec3 albedo = mix(vec3(0.07, 0.062, 0.055), vec3(0.92, 0.93, 0.95), shade);
    // A fresh puff of black is densest; fresh white mist bluish.
    albedo = mix(albedo, albedo * vec3(0.93, 0.97, 1.05), shade * (1.0 - age));
    float rim = pow(vFacing, 6.0) * (1.0 - d) * (0.3 + 0.9 * shade);
    vec3 col = albedo * (uSun * (lit + rim * 2.0) + ambient * (0.75 + 0.25 * lit));
    // (Soot hangs denser than mist looks.)
    a *= mix(1.0, 0.82, shade);
    gl_FragColor = vec4(col, clamp(a, 0.0, 1.0));
    #include <fog_fragment>
  }`;

/**
 * The picture a puff is drawn with, made once: four different lumps of cloud in its quarters.
 *   r  the cloud's thickness through it (soft at the rim, lumpy: a few round blobs heaped
 *      together and a fractal noise on top);
 *   b  a fine noise that wraps, which the shader drifts through the puff to fray it.
 */
export function puffTexture(size: number): THREE.DataTexture {
  const S = size * 2;
  const data = new Uint8Array(S * S * 4);
  let r = 12345;
  const rnd = () => ((r = (r * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff);
  // Wrapping value noise on a grid of `g`.
  const lattice = (g: number) => Array.from({ length: g * g }, rnd);
  const smooth = (t: number) => t * t * (3 - 2 * t);
  const noise = (lat: number[], g: number, x: number, y: number) => {
    const fx = x * g, fy = y * g;
    const x0 = Math.floor(fx), y0 = Math.floor(fy);
    const tx = smooth(fx - x0), ty = smooth(fy - y0);
    const at = (i: number, j: number) => lat[(((j % g) + g) % g) * g + (((i % g) + g) % g)];
    const a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx;
    const b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx;
    return a + (b - a) * ty;
  };
  const octaves = [4, 8, 16, 32].map((g) => ({ g, lat: lattice(g) }));
  const fbm = (x: number, y: number) => {
    let v = 0, w = 0.5, tot = 0;
    for (const o of octaves) {
      v += noise(o.lat, o.g, x, y) * w;
      tot += w;
      w *= 0.5;
    }
    return v / tot;
  };
  for (let q = 0; q < 4; q++) {
    const ox = (q % 2) * size, oy = Math.floor(q / 2) * size;
    // A heap of round blobs, the biggest in the middle.
    const blobs = Array.from({ length: 7 }, (_, b) => {
      const ang = rnd() * Math.PI * 2;
      const off = b === 0 ? 0 : 0.12 + 0.14 * rnd();
      return { x: 0.5 + Math.cos(ang) * off, y: 0.5 + Math.sin(ang) * off, r: b === 0 ? 0.3 : 0.12 + 0.1 * rnd() };
    });
    const shift = rnd() * 10;
    for (let j = 0; j < size; j++)
      for (let i = 0; i < size; i++) {
        const u = (i + 0.5) / size, v = (j + 0.5) / size;
        // (A smooth sum, not the biggest: so the lumps run into each other without creases.)
        let heap = 0;
        for (const b of blobs) heap += Math.exp((-2.2 * ((u - b.x) ** 2 + (v - b.y) ** 2)) / (b.r * b.r)) * (b.r / 0.3) ** 0.5;
        heap = 1 - Math.exp(-1.6 * heap);
        const n = fbm(u * 0.5 + shift, v * 0.5 + shift);
        let d = heap * (0.5 + 1.0 * n) - 0.2;
        // Nothing at the square's edge.
        const rr = len2(u - 0.5, v - 0.5) * 2;
        d *= Math.max(0, Math.min(1, (1 - rr) * 4));
        d = Math.max(0, Math.min(1, d * 1.35));
        const at = ((oy + j) * S + ox + i) * 4;
        data[at] = Math.round(d * 255);
        data[at + 3] = 255;
      }
  }
  // The fine fraying noise over the whole picture (wraps, as the shader moves through it).
  const fine = [8, 16, 32].map((g) => ({ g, lat: lattice(g) }));
  for (let j = 0; j < S; j++)
    for (let i = 0; i < S; i++) {
      let v = 0, w = 0.5, tot = 0;
      for (const o of fine) {
        v += noise(o.lat, o.g, i / S, j / S) * w;
        tot += w;
        w *= 0.5;
      }
      data[(j * S + i) * 4 + 2] = Math.round((v / tot) * 255);
    }
  const tex = new THREE.DataTexture(data, S, S, THREE.RGBAFormat);
  tex.wrapS = tex.wrapT = THREE.RepeatWrapping;
  tex.magFilter = THREE.LinearFilter;
  tex.minFilter = THREE.LinearMipmapLinearFilter;
  tex.generateMipmaps = true;
  tex.needsUpdate = true;
  return tex;
}
