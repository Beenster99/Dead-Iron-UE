import * as THREE from 'three';
import { EffectComposer } from 'three/addons/postprocessing/EffectComposer.js';
import { RenderPass } from 'three/addons/postprocessing/RenderPass.js';
import { GTAOPass } from 'three/addons/postprocessing/GTAOPass.js';
import { UnrealBloomPass } from 'three/addons/postprocessing/UnrealBloomPass.js';
import { OutputPass } from 'three/addons/postprocessing/OutputPass.js';
import { CONFIG } from '../config';
import { CEL } from './celStyle';

/**
 * LIGHT AND COLOUR (docs/PC_SCENERY_PLAN.md stage PC2; CONFIG.post, the PC tier's).
 *
 * Two parts:
 * - **Tone mapping**, for the whole picture, in the headset too. The light worked out for a
 *   surface can be brighter than the screen can show (the cel look's strong sun, a bright sky);
 *   without it those parts are cut off flat at white. The "neutral" curve rolls the brightest
 *   off gently and keeps colours as they are (`tone`, `exposure`).
 * - **On a flat screen only, a chain of passes after the scene is drawn:**
 *   - **ambient occlusion** (`ao`): the soft darkening in corners, under a truck, in her wheel
 *     arches and between close things, where the sky's light reaches less. Worked out from the
 *     picture's own depths and facings; three.js's "ground-truth" kind.
 *   - **a gentle glow** (`bloom`) round only the brightest things: the sun, lamps, a bright
 *     sky's edge.
 *   - then the output pass, which applies the tone mapping and the screen's colour.
 *   Not in VR: drawing the scene into pictures and back breaks the headset's own handling of
 *   its picture, and would cost each eye the chain again.
 *
 * Drawing only. Off on the light tier: the Quest's picture is unchanged.
 */
export class PostChain {
  /** Whether this tier has the flat screen's chain at all. */
  readonly on: boolean;
  /** The player's own switch (the menu's Settings; remembered as `deadiron.post`). */
  enabled = true;
  private composer: EffectComposer | null = null;
  private size = new THREE.Vector2();

  constructor(
    private readonly renderer: THREE.WebGLRenderer,
    private readonly scene: THREE.Scene,
    private readonly camera: THREE.PerspectiveCamera,
  ) {
    const P = CONFIG.post;
    const off = typeof location !== 'undefined' && new URLSearchParams(location.search).get('post') === 'off';
    // Tone mapping: on the renderer itself, so it is in every picture (VR too).
    if (P.tone === 'neutral' && !off) {
      renderer.toneMapping = THREE.NeutralToneMapping;
      renderer.toneMappingExposure = P.exposure;
    }
    this.on = P.chain && !off;
    if (!this.on) return;
    try {
      this.enabled = localStorage.getItem('deadiron.post') !== 'off';
    } catch {
      /* (no storage: on) */
    }
  }

  /** Builds the chain at the screen's size the first time it is wanted (and again if the size changes). */
  private build(): EffectComposer {
    const P = CONFIG.post;
    const r = this.renderer;
    r.getDrawingBufferSize(this.size);
    const w = this.size.x;
    const h = this.size.y;
    if (this.composer && this.composer.renderTarget1.width === w && this.composer.renderTarget1.height === h) return this.composer;
    this.composer?.dispose();
    // (Drawn into a picture with its own smoothing of edges, `samples`, as the screen's own drawing has.)
    const target = new THREE.WebGLRenderTarget(w, h, { type: THREE.HalfFloatType, samples: P.samples });
    const composer = new EffectComposer(r, target);
    composer.setPixelRatio(1);
    composer.setSize(w, h);
    composer.addPass(new RenderPass(this.scene, this.camera));
    const A = CEL ? P.ao.cel : P.ao.plain;
    if (A.blend > 0) {
      const ao = solidAO(this.scene, this.camera, w, h);
      ao.output = GTAOPass.OUTPUT.Default;
      ao.blendIntensity = A.blend;
      ao.updateGtaoMaterial({ radius: P.ao.radius, distanceExponent: P.ao.exponent, thickness: P.ao.thickness, distanceFallOff: P.ao.falloff, scale: 1, samples: P.ao.samples, screenSpaceRadius: false });
      ao.updatePdMaterial({ lumaPhi: 10, depthPhi: 2, normalPhi: 3, radius: 6, rings: 2, samples: 16 });
      composer.addPass(ao);
    }
    const B = CEL ? P.bloom.cel : P.bloom.plain;
    if (B.strength > 0) composer.addPass(new UnrealBloomPass(new THREE.Vector2(w, h), B.strength, P.bloom.radius, B.threshold));
    composer.addPass(new OutputPass());
    this.composer = composer;
    return composer;
  }

  /** Whether the screen's picture is drawn straight to it this frame (not through the chain): the mirrors draw their pictures to match. */
  get straight(): boolean {
    return !this.on || !this.enabled || this.renderer.xr.isPresenting;
  }

  /** Draws the picture: through the chain on a flat screen when it is on, else straight to the screen. */
  render(): void {
    const r = this.renderer;
    if (this.straight) {
      r.render(this.scene, this.camera);
      return;
    }
    const composer = this.build();
    // (The readout counts the whole chain's drawing, not only its last pass.)
    const reset = r.info.autoReset;
    r.info.autoReset = false;
    r.info.reset();
    composer.render();
    r.info.autoReset = reset;
  }

  /** The menu's switch: on or off, remembered. */
  toggle(): void {
    this.enabled = !this.enabled;
    try {
      localStorage.setItem('deadiron.post', this.enabled ? 'on' : 'off');
    } catch {
      /* (no storage) */
    }
  }
}

/**
 * The ambient occlusion pass, seeing only what is solid (owner, 23 Nov 2026: with "soft shade" on,
 * the PC drew the dials' faces and the windows' glass black). It works out the shade from a picture
 * of every surface's depth and facing; three.js's own pass leaves out only lines and points, so a
 * see-through thing (glass, a dial's face cut out of a square by its picture) went into that
 * picture as a solid sheet, and the shade over it came out black on a real graphics card. Here
 * every see-through mesh is hidden while that picture is made too, so the shade is what lies
 * behind it, as the eye sees through it.
 */
function solidAO(scene: THREE.Scene, camera: THREE.Camera, w: number, h: number): GTAOPass {
  const ao = new GTAOPass(scene, camera, w, h);
  // (three.js's code calls these `_overrideVisibility` and `_restoreVisibility`, round its picture of depths and facings; its type notes name them otherwise.)
  const pass = ao as unknown as { _overrideVisibility: () => void; _restoreVisibility: () => void };
  const hide = pass._overrideVisibility.bind(ao);
  const show = pass._restoreVisibility.bind(ao);
  const hidden: THREE.Object3D[] = [];
  pass._overrideVisibility = () => {
    hide();
    scene.traverse((o) => {
      const m = (o as THREE.Mesh).material as THREE.Material | THREE.Material[] | undefined;
      // (A sprite too: the welder's glare, drawn as a black sheet from one side before it was hidden here.)
      if (!o.visible || !((o as THREE.Mesh).isMesh || (o as THREE.Sprite).isSprite) || !m) return;
      if ((Array.isArray(m) ? m : [m]).some((x) => x.transparent)) {
        o.visible = false;
        hidden.push(o);
      }
    });
  };
  pass._restoreVisibility = () => {
    for (const o of hidden) o.visible = true;
    hidden.length = 0;
    show();
  };
  return ao;
}
