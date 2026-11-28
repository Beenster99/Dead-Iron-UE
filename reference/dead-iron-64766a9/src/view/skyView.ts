import * as THREE from 'three';
import { CONFIG } from '../config';
import { CEL } from './celStyle';
import { len2 } from '../core/math';

/**
 * How bright the things that make their own colour are drawn (water, smoke, spray, birds): 1
 * by day, `day.unlit` at night. One number shared as a shader uniform; SkyView sets it.
 */
export const DAY = { value: 1 };

/**
 * The light, for the few self-drawn things that are lit as the solid world is (the PC tier's
 * smoke, view/exhaustSmoke.ts): the way to the sun or moon (world, unit), what it gives, and the
 * sky's and the ground's glow, each already its colour times its strength over pi (as Three.js
 * lights a plain surface). SkyView sets them each frame.
 */
export const LIGHT = {
  dir: { value: new THREE.Vector3(0, 1, 0) },
  sun: { value: new THREE.Color(0.4, 0.4, 0.4) },
  sky: { value: new THREE.Color(0.6, 0.6, 0.6) },
  ground: { value: new THREE.Color(0.3, 0.3, 0.3) },
  /** The sky's own colours as drawn, at the horizon (the haze's) and overhead: what the PC's water reflects (view/waterShade.ts). */
  horizon: { value: new THREE.Color(0.7, 0.72, 0.75) },
  zenith: { value: new THREE.Color(0.5, 0.6, 0.72) },
};

/** Where the sun is at an hour of the day: its height (rad, negative below the horizon) and the way to it (a unit vector: x east, y up, z south). */
export function sunAt(hour: number): { elev: number; dir: THREE.Vector3 } {
  const D = CONFIG.day;
  const noon = (D.noonDeg * Math.PI) / 180;
  const span = D.sunset - D.sunrise;
  // By day it climbs to its noon height and comes down; by night it goes as far under.
  const a = (hour - D.sunrise) / span;
  const day = a >= 0 && a <= 1;
  const n = day ? a : ((hour - D.sunset + 24) % 24) / (24 - span);
  const elev = day ? noon * Math.sin(Math.PI * a) : -noon * 0.8 * Math.sin(Math.PI * n);
  // Round the sky: east at sunrise, south at midday, west at sunset, north in the night.
  const round = day ? Math.PI * a : Math.PI * (1 + n);
  const c = Math.cos(elev);
  return { elev, dir: new THREE.Vector3(Math.cos(round) * c, Math.sin(elev), Math.sin(round) * c * 0.75).normalize() };
}

/** The daylight at an hour, 0 night .. 1 full day (the twilight between, CONFIG.day.fullDeg and goneDeg). */
export function daylightAt(hour: number): number {
  const D = CONFIG.day;
  const deg = (sunAt(hour).elev * 180) / Math.PI;
  const u = Math.min(1, Math.max(0, (deg + D.goneDeg) / (D.fullDeg + D.goneDeg)));
  return u * u * (3 - 2 * u);
}

/**
 * Sky and light, by the hour (the world's clock): a gradient dome drawn from inside, a pale sun
 * through cloud and a strong grey fill by day; at dusk the sun goes low and orange and the
 * horizon glows on its side; by night a moon, stars, and a little blue light, enough to see
 * the shape of the ground by. No shadows (the Quest budget). One directional light does for
 * the sun and then the moon (each is nearly out when the other takes over, so nothing jumps).
 * A haze over distance closes the view in, in the horizon's colour.
 *
 * Beyond the estate: two skylines (the nearer hills, the far mountains; CONFIG.sky.hills),
 * drawn at the sky's distance and before everything else, so the estate's own ground always
 * stands in front of them. They take the haze's colour by the hour, and sink a little as you
 * climb (the nearer more), as far country does.
 */
export class SkyView {
  readonly group = new THREE.Group();
  readonly sun: THREE.DirectionalLight;
  /** The daylight now, 0 night .. 1 day. */
  level = 1;
  private readonly dome: THREE.Mesh;
  private readonly hemi: THREE.HemisphereLight;
  private readonly stars: THREE.Points;
  private readonly sunDisc: THREE.Mesh;
  private readonly moonDisc: THREE.Mesh;
  private readonly fog: THREE.Fog;
  private greyAt = 0;
  private fogAt = 0;
  private readonly skylines: { mesh: THREE.Mesh; share: Float32Array; cap: Float32Array; distance: number; haze: number; colour: THREE.Color }[] = [];
  private drawnAt = -1;
  private readonly day = { horizon: new THREE.Color(CONFIG.terrain.colours.sky.horizon), zenith: new THREE.Color(CONFIG.terrain.colours.sky.zenith) };

  constructor(scene: THREE.Scene, seed = 1) {
    const N = CONFIG.day;
    const geo = new THREE.SphereGeometry(900, 24, 12);
    geo.setAttribute('color', new THREE.BufferAttribute(new Float32Array(geo.attributes.position.count * 3), 3));
    this.dome = new THREE.Mesh(geo, new THREE.MeshBasicMaterial({ vertexColors: true, side: THREE.BackSide, fog: false, depthWrite: false }));
    this.dome.renderOrder = -10;
    this.dome.frustumCulled = false;
    // Stars: points on the upper sky, seen only when it is dark.
    const sp = new Float32Array(N.stars * 3);
    let ss = 12345;
    const rnd = () => ((ss = (ss * 16807) % 2147483647) / 2147483647);
    for (let i = 0; i < N.stars; i++) {
      const y = 0.06 + 0.94 * rnd();
      const a = rnd() * Math.PI * 2;
      const r = Math.sqrt(1 - y * y);
      sp.set([Math.cos(a) * r * 880, y * 880, Math.sin(a) * r * 880], i * 3);
    }
    const sg = new THREE.BufferGeometry();
    sg.setAttribute('position', new THREE.BufferAttribute(sp, 3));
    // (Stars, sun and moon are drawn as solid things before the ground, like the dome: drawn see-through they would come after it, and show through far hills. They fade by taking the sky's colour.)
    this.stars = new THREE.Points(sg, new THREE.PointsMaterial({ color: 0xdfe6f4, size: 1.6, sizeAttenuation: false, fog: false, depthWrite: false, depthTest: false }));
    this.stars.renderOrder = -9;
    this.stars.frustumCulled = false;
    const disc = (r: number, colour: number) => {
      const m = new THREE.Mesh(new THREE.CircleGeometry(r, 20), new THREE.MeshBasicMaterial({ color: colour, fog: false, depthWrite: false, depthTest: false }));
      m.renderOrder = -8;
      m.frustumCulled = false;
      return m;
    };
    this.sunDisc = disc(26, 0xfff6e6);
    this.moonDisc = disc(17, 0xe6ecf5);
    this.group.add(this.dome, this.stars, this.sunDisc, this.moonDisc);
    // The skylines: the far mountains first, then the nearer hills over them.
    const K = CONFIG.sky.hills;
    const B = CONFIG.terrain.colours.backdrop;
    let hs = (seed * 7919 + 13) % 2147483647 || 1;
    const hr = () => ((hs = (hs * 16807) % 2147483647) / 2147483647);
    for (const [layer, colour, order] of [[K.far, B.far, -7], [K.near, B.near, -6]] as [typeof K.far, number, number][]) {
      // A skyline: a few waves of different lengths round the horizon, so it rises to tops and falls to gaps.
      const waves = [2, 3, 5, 8, 13, 21].map((n) => ({ n, a: hr() * Math.PI * 2, w: (0.5 + hr()) / Math.sqrt(n) }));
      const sum = waves.reduce((t, w) => t + w.w, 0);
      const n = K.points;
      const pos = new Float32Array((n + 1) * 3 * 3);
      const share = new Float32Array((n + 1) * 3);
      const cap = new Float32Array((n + 1) * 3);
      const idx: number[] = [];
      for (let i = 0; i <= n; i++) {
        const a = (i / n) * Math.PI * 2;
        let h = 0;
        for (const w of waves) h += w.w * Math.sin(a * w.n + w.a);
        const u = Math.pow(0.5 + 0.5 * (h / sum), 1.4); // (tops stand out of long low ground)
        const top = Math.tan(((layer.deg[0] + (layer.deg[1] - layer.deg[0]) * u) * Math.PI) / 180) * RING;
        // Three points up each: under the horizon, the hill's shoulder, its top.
        [-90, top * 0.55, top].forEach((y, r) => {
          const k = (i * 3 + r) * 3;
          pos.set([Math.cos(a) * RING, y, Math.sin(a) * RING], k);
          share[i * 3 + r] = r === 0 ? 0 : r === 1 ? 0.55 : 1;
          cap[i * 3 + r] = r === 2 && layer === K.far && B.cap !== null && u > K.capFrom ? 1 : 0;
        });
        if (i < n) for (let r = 0; r < 2; r++) idx.push(i * 3 + r, i * 3 + r + 1, (i + 1) * 3 + r, (i + 1) * 3 + r, i * 3 + r + 1, (i + 1) * 3 + r + 1);
      }
      const g = new THREE.BufferGeometry();
      g.setAttribute('position', new THREE.BufferAttribute(pos, 3));
      g.setAttribute('color', new THREE.BufferAttribute(new Float32Array((n + 1) * 9), 3));
      g.setIndex(idx);
      const mesh = new THREE.Mesh(g, new THREE.MeshBasicMaterial({ vertexColors: true, side: THREE.DoubleSide, fog: false, depthWrite: false, depthTest: false }));
      mesh.renderOrder = order;
      mesh.frustumCulled = false;
      this.skylines.push({ mesh, share, cap, distance: layer.distance, haze: layer.haze, colour: new THREE.Color(colour) });
      this.group.add(mesh);
    }
    const L = CONFIG.terrain.colours.light;
    this.sun = new THREE.DirectionalLight(L.sun, L.sunPower);
    this.hemi = new THREE.HemisphereLight(L.sky, L.ground, L.glow);
    this.group.add(this.sun, this.sun.target, this.hemi);
    this.fog = new THREE.Fog(this.day.horizon.getHex(), 30, CONFIG.terrain.haze);
    scene.fog = this.fog;
    scene.add(this.group);
    this.update(new THREE.Vector3(), N.start);
  }

  /**
   * Keeps the dome centred on the viewer, and everything at the hour `clock`; `look`, the
   * weather (sim/weather.ts): `cloud` greys the sky and takes the sun's light, `fog` brings the haze in.
   */
  update(viewer: THREE.Vector3, clock: number, look: { cloud: number; fog: number } = { cloud: 0, fog: 0 }): void {
    // (Only cloud beyond the fair-weather sky's own changes anything.)
    const grey = Math.max(0, (look.cloud - 0.15) / 0.85);
    this.dome.position.copy(viewer);
    this.stars.position.copy(viewer);
    // (Far country sinks as you climb: the nearer skyline more.)
    for (const s of this.skylines) s.mesh.position.set(viewer.x, viewer.y - Math.max(0, viewer.y) * (RING / s.distance), viewer.z);
    const N = CONFIG.day;
    const L = CONFIG.terrain.colours.light;
    const { elev, dir } = sunAt(clock);
    const deg = (elev * 180) / Math.PI;
    const d = daylightAt(clock);
    this.level = d;
    DAY.value = N.unlit + (1 - N.unlit) * d;
    // The moon goes round opposite the sun.
    const moon = dir.clone().multiplyScalar(-1);
    moon.y = Math.max(0.25, moon.y);
    moon.normalize();
    // The one light: the sun while it is up (weak and orange low down), then the moon.
    const low = Math.min(1, Math.max(0, deg / 22)); // 0 on the horizon .. 1 well up
    const sunPower = L.sunPower * (CEL ? CONFIG.cel.sun : 1) * Math.min(1, Math.max(0, (deg + 1) / 9)) * (0.45 + 0.55 * low);
    const moonPower = N.night.moon * Math.min(1, Math.max(0, (-deg - 2) / 5));
    const bySun = sunPower >= moonPower;
    const from = bySun ? dir : moon;
    this.sun.position.copy(viewer).addScaledVector(from, 300);
    this.sun.target.position.copy(viewer);
    this.sun.intensity = Math.max(sunPower, moonPower) * (1 - 0.7 * grey);
    if (bySun) this.sun.color.set(N.dusk.sun).lerp(tmp.set(L.sun), low);
    else this.sun.color.set(N.night.moonColour);
    this.hemi.intensity = L.glow * (CEL ? CONFIG.cel.glow : 1) * (N.night.glow + (1 - N.night.glow) * d) * (1 - 0.12 * grey);
    this.hemi.color.set(N.night.colour).lerp(tmp.set(L.sky), d);
    this.hemi.groundColor.set(N.night.ground).lerp(tmp.set(L.ground), d);
    LIGHT.dir.value.copy(from);
    LIGHT.sun.value.copy(this.sun.color).multiplyScalar(this.sun.intensity / Math.PI);
    LIGHT.sky.value.copy(this.hemi.color).multiplyScalar(this.hemi.intensity / Math.PI);
    LIGHT.ground.value.copy(this.hemi.groundColor).multiplyScalar(this.hemi.intensity / Math.PI);
    this.sunDisc.position.copy(viewer).addScaledVector(dir, 860);
    this.sunDisc.lookAt(viewer);
    this.sunDisc.visible = deg > -3 && grey < 0.55;
    this.moonDisc.visible = grey < 0.55;
    (this.sunDisc.material as THREE.MeshBasicMaterial).color.set(N.dusk.sun).lerp(tmp.set(0xfff6e6), low);
    this.moonDisc.position.copy(viewer).addScaledVector(moon, 860);
    this.moonDisc.lookAt(viewer);
    const skyHere = tmp2.set(N.night.zenith).lerp(this.day.zenith, d);
    LIGHT.zenith.value.copy(skyHere).lerp(LIGHT.horizon.value.copy(this.fog.color), 0.6 * grey);
    (this.moonDisc.material as THREE.MeshBasicMaterial).color.set(0xe6ecf5).lerp(skyHere, d);
    this.moonDisc.visible &&= d < 0.9;
    (this.stars.material as THREE.PointsMaterial).color.set(0xdfe6f4).lerp(skyHere, 1 - (1 - d) * (1 - d));
    this.stars.visible = d < 0.8 && grey < 0.5;
    // The sky's colours and the haze: redone when the hour has moved on a little (a minute of the day).
    // (And when the weather has changed a little.)
    if (Math.abs(clock - this.drawnAt) < 1 / 60 && this.drawnAt >= 0 && Math.abs(grey - this.greyAt) < 0.02 && Math.abs(look.fog - this.fogAt) < 0.02) return;
    this.drawnAt = clock;
    this.greyAt = grey;
    this.fogAt = look.fog;
    const horizon = tmp2.set(N.night.horizon).lerp(this.day.horizon, d);
    const zenith = tmp3.set(N.night.zenith).lerp(this.day.zenith, d);
    // Overcast: the whole sky toward a flat grey, a little lighter at the horizon, as dark as the hour.
    const overcast = tmp4.set(0x9aa2a8).multiplyScalar(0.25 + 0.75 * d);
    horizon.lerp(overcast, 0.8 * grey);
    zenith.lerp(overcast.multiplyScalar(0.82), 0.85 * grey);
    this.fog.color.copy(horizon);
    // Fog: the haze comes in to `fogFar` m at its thickest.
    const W = CONFIG.weather.view;
    this.fog.far = CONFIG.terrain.haze + (Math.min(W.fogFar, CONFIG.terrain.haze) - CONFIG.terrain.haze) * Math.pow(look.fog, 0.6);
    this.fog.near = 30 * (1 - look.fog) + 2 * look.fog;
    // The glow at sunrise and sunset: strongest with the sun on the horizon, on its side of the sky, low down.
    const glow = Math.exp(-((deg / 9) ** 2)) * (1 - grey);
    const pos = this.dome.geometry.attributes.position;
    const col = this.dome.geometry.attributes.color as THREE.BufferAttribute;
    const hx = dir.x / (len2(dir.x, dir.z) || 1);
    const hz = dir.z / (len2(dir.x, dir.z) || 1);
    for (let i = 0; i < pos.count; i++) {
      const x = pos.getX(i) / 900;
      const y = pos.getY(i) / 900;
      const z = pos.getZ(i) / 900;
      const up = Math.max(0, Math.min(1, Math.pow(Math.max(0, y), 0.6)));
      tmp.copy(horizon).lerp(zenith, up);
      const side = Math.max(0, (x * hx + z * hz) / (len2(x, z) || 1));
      tmp.lerp(tmp4.set(N.dusk.horizon), glow * side * side * (1 - up) * (1 - up) * 0.85);
      col.setXYZ(i, tmp.r, tmp.g, tmp.b);
    }
    col.needsUpdate = true;
    // The skylines: their own colour as the hour lights it, then the haze's share of the horizon's colour; snow on the far tops.
    const cap = CONFIG.terrain.colours.backdrop.cap;
    for (const s of this.skylines) {
      const c = s.mesh.geometry.attributes.color as THREE.BufferAttribute;
      for (let i = 0; i < c.count; i++) {
        tmp.copy(s.cap[i] && cap !== null ? tmp4.set(cap) : s.colour).multiplyScalar(DAY.value);
        // (Hazier lower down: its foot is lost in the horizon.)
        tmp.lerp(horizon, 1 - (1 - s.haze) * s.share[i]);
        c.setXYZ(i, tmp.r, tmp.g, tmp.b);
      }
      c.needsUpdate = true;
    }
  }
}

/** The sky's own distance (m): the dome is a little beyond it. */
const RING = 850;
const tmp = new THREE.Color();
const tmp2 = new THREE.Color();
const tmp3 = new THREE.Color();
const tmp4 = new THREE.Color();
