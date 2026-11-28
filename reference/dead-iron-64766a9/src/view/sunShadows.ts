import * as THREE from 'three';
import { CONFIG } from '../config';
import { CEL } from './celStyle';

/**
 * SUN SHADOWS (docs/PC_SCENERY_PLAN.md stage PC1; CONFIG.shadows, the PC tier's). The sun (or,
 * by night, the moon: SkyView's one light) casts shadows from everything solid: trucks, people,
 * trees, buildings, rocks, tools. One shadow map, a square `radius` m either side of you seen
 * from the sun, `size` points a side; it moves with you in whole steps of one of its points, so
 * the shadows' edges do not crawl as you walk. Over the last of it (from `fadeFrom` of the way
 * out) the shadows fade away, so there is no line where they stop. The ground takes shadows but
 * casts none (it is already darker where it faces away from the sun, and its own shadow would
 * speckle at a low sun); the grass tufts round you take them too. In the cel look a shadow is a
 * flat band with a clean edge, like the light's own bands.
 *
 * Drawing only, and off on the light tier: nothing the simulation reads.
 */
export class SunShadows {
  /** Whether this tier draws shadows at all. */
  readonly on: boolean;
  /** The player's own switch (the menu's Settings; remembered as `deadiron.shadows`). */
  enabled = true;
  private readonly light: THREE.DirectionalLight;
  private check = 0;
  private readonly right = new THREE.Vector3();
  private readonly up = new THREE.Vector3();
  private readonly at = new THREE.Vector3();

  /**
   * `light`: the sun. `noCast`: groups whose meshes take shadows but cast none (the ground);
   * `leave`: what neither casts nor takes them (the sky, the clouds, water, the air's things).
   */
  constructor(
    renderer: THREE.WebGLRenderer,
    light: THREE.DirectionalLight,
    private readonly scene: THREE.Scene,
    private readonly noCast: () => THREE.Object3D[],
    private readonly leave: () => THREE.Object3D[],
  ) {
    const S = CONFIG.shadows;
    this.light = light;
    this.on = S.on && !(typeof location !== 'undefined' && new URLSearchParams(location.search).get('shadows') === 'off');
    if (!this.on) return;
    try {
      this.enabled = localStorage.getItem('deadiron.shadows') !== 'off';
    } catch {
      /* (no storage: on) */
    }
    renderer.shadowMap.enabled = true;
    renderer.shadowMap.type = THREE.PCFSoftShadowMap;
    light.castShadow = true;
    const sh = light.shadow;
    sh.mapSize.set(S.size, S.size);
    const cam = sh.camera;
    cam.left = -S.radius;
    cam.right = S.radius;
    cam.top = S.radius;
    cam.bottom = -S.radius;
    cam.near = 1;
    cam.far = S.depth * 2;
    cam.updateProjectionMatrix();
    sh.bias = S.bias;
    sh.normalBias = S.normalBias;
    sh.intensity = S.darkness;
    // The fade at the map's edge (and, in the cel look, the clean edge): one small function
    // round three.js's own reading of a directional light's shadow.
    const C = THREE.ShaderChunk as unknown as Record<string, string>;
    const from = 'directLight.color *= ( directLight.visible && receiveShadow ) ? getShadow( directionalShadowMap[ i ], directionalLightShadow.shadowMapSize, directionalLightShadow.shadowIntensity, directionalLightShadow.shadowBias, directionalLightShadow.shadowRadius, vDirectionalShadowCoord[ i ] ) : 1.0;';
    if (C.lights_fragment_begin.includes(from)) {
      C.lights_fragment_begin = C.lights_fragment_begin.replace(
        from,
        from.replace('? getShadow(', '? sunShadowFade( vDirectionalShadowCoord[ i ], directionalLightShadow.shadowIntensity, getShadow(').replace(' : 1.0;', ' ) : 1.0;'),
      );
      const f = (v: number): string => v.toFixed(4);
      C.shadowmap_pars_fragment += `
#ifdef USE_SHADOWMAP
// (view/sunShadows.ts) Shadows fade out over the edge of the sun's map${CEL ? '; in the cel look a shadow is a flat band with a clean edge' : ''}.
float sunShadowFade( vec4 coord, float intensity, float s ) {
${CEL ? `  float lit = 1.0 - intensity;
  s = lit + ( 1.0 - lit ) * smoothstep( lit + ( 1.0 - lit ) * 0.4, lit + ( 1.0 - lit ) * 0.6, s );` : ''}
  vec2 p = coord.xy / coord.w;
  float edge = max( abs( p.x - 0.5 ), abs( p.y - 0.5 ) ) * 2.0;
  return mix( s, 1.0, smoothstep( ${f(S.fadeFrom)}, 1.0, edge ) );
}
#endif`;
    }
  }

  /** Each frame, after the sky has put the sun in its place: the map centred on you, in whole steps of one of its points; and every so often, which things cast and take shadows. */
  update(viewer: THREE.Vector3): void {
    if (!this.on) return;
    const S = CONFIG.shadows;
    const light = this.light;
    // (Off when the light is too weak to cast anything worth the drawing: deep dusk, a moonless hour.)
    light.castShadow = this.enabled && light.intensity > S.least;
    const dir = this.at.copy(light.position).sub(light.target.position).normalize();
    // The map's own two directions across, and you in them, rounded to its points.
    this.right.set(0, 1, 0).cross(dir);
    if (this.right.lengthSq() < 1e-6) this.right.set(1, 0, 0);
    this.right.normalize();
    this.up.copy(dir).cross(this.right).normalize();
    const step = (2 * S.radius) / S.size;
    const a = Math.round(viewer.dot(this.right) / step) * step;
    const b = Math.round(viewer.dot(this.up) / step) * step;
    const c = viewer.dot(dir);
    const centre = new THREE.Vector3().addScaledVector(this.right, a).addScaledVector(this.up, b).addScaledVector(dir, c);
    light.target.position.copy(centre);
    light.position.copy(centre).addScaledVector(dir, S.depth);
    light.target.updateMatrixWorld();
    if (--this.check <= 0) {
      this.check = S.recheck;
      this.mark();
    }
  }

  /** The menu's switch: on or off, remembered. */
  toggle(): void {
    this.enabled = !this.enabled;
    try {
      localStorage.setItem('deadiron.shadows', this.enabled ? 'on' : 'off');
    } catch {
      /* (no storage) */
    }
  }

  /** Which things cast shadows and take them: anything solid and lit; looked over again every so often, as trucks, people and tools come and go. */
  private mark(): void {
    const noCast = new Set(this.noCast());
    const leave = new Set(this.leave());
    const walk = (o: THREE.Object3D, cast: boolean): void => {
      if (leave.has(o) || o.userData.inkTwin) return;
      if (noCast.has(o)) cast = false;
      const mesh = o as THREE.Mesh;
      if (mesh.isMesh) {
        const m = (Array.isArray(mesh.material) ? mesh.material[0] : mesh.material) as THREE.Material & { isMeshLambertMaterial?: boolean; isMeshStandardMaterial?: boolean; isMeshPhongMaterial?: boolean };
        const lit = !!m && !!(m.isMeshLambertMaterial || m.isMeshStandardMaterial || m.isMeshPhongMaterial) && !m.transparent;
        mesh.receiveShadow = lit;
        mesh.castShadow = lit && cast && !o.userData.noShadow;
      }
      for (const k of o.children) walk(k, cast);
    };
    walk(this.scene, true);
  }
}
