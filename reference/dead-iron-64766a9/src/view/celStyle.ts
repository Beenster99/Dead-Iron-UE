import * as THREE from 'three';
import { SWAY, SWAY_PARS } from './treeSway';
import { airUniforms } from './airValues';
import { CONFIG } from '../config';
import { len3 } from '../core/math';

/**
 * The cel-shaded trial (CONFIG.cel). Every surface in the game is lit by the same small
 * piece of three.js's shader code; this rewrites that piece, once, before anything is drawn,
 * so the light on a surface comes in a few flat bands. The sun's and the sky's strengths are
 * changed to suit by view/skyView.ts. Call before any material is first used.
 */
export let CEL = false;

export function useCelStyle(): void {
  CEL = true;
  // Flat colour: no pixel paint on the truck (her mud still builds up), no speckle on the ground (view/terrainView.ts).
  (CONFIG.truckPaint as { strength: number }).strength = 0;
  const bands = CONFIG.cel.bands.toFixed(1);
  const lampLeast = CONFIG.cel.lampLeast.toFixed(3);
  const C = THREE.ShaderChunk as unknown as Record<string, string>;
  // The sun: its light on a surface in steps.
  //
  // A lamp's light (the headlamps, the head torch: three.js's spot and point lights, which it
  // lights before the sun and moon) is stepped too, but any surface it reaches gets at least
  // `lampLeast` of a step. Without that, a beam that meets the road at a shallow angle (a
  // headlamp 1.5 m up, dipped, lighting the track ten or more metres ahead) rounds down to
  // nothing: only a hard-edged pool just in front of the bonnet was lit, while upright things
  // (trees, bushes) far off were (owner, 23 Nov 2026). The lamp's own fall-off with distance
  // still dims the road ahead smoothly. `celLamp` says which kind of light is being added: 1
  // through the spot and point lights, set to 0 just before the sun's and the moon's.
  C.lights_pars_begin = 'float celLamp = 1.0;\n' + C.lights_pars_begin;
  C.lights_lambert_pars_fragment = C.lights_lambert_pars_fragment.replace(
    'float dotNL = saturate( dot( geometryNormal, directLight.direction ) );',
    `float dotNL = saturate( dot( geometryNormal, directLight.direction ) );\n\tfloat dotStep = floor( dotNL * ${bands} + 0.55 ) / ${bands};\n\tdotNL = celLamp > 0.5 ? max( dotStep, step( 0.005, dotNL ) * ${lampLeast} / ${bands} ) : dotStep;`,
  );
  C.lights_fragment_begin = C.lights_fragment_begin.replace('#if ( NUM_SUN_LIGHTS > 0 ) && defined( RE_Direct )', 'celLamp = 0.0;\n#if ( NUM_SUN_LIGHTS > 0 ) && defined( RE_Direct )');
  // The sky's glow from above and the ground's from below: in steps too.
  C.lights_pars_begin = C.lights_pars_begin.replace('float hemiDiffuseWeight = 0.5 * dotNL + 0.5;', `float hemiDiffuseWeight = floor( ( 0.5 * dotNL + 0.5 ) * ${bands} + 0.5 ) / ${bands};`);
}

/**
 * The ink line: the material everything on the ink layer is drawn with the second time. Each
 * point is pushed out along its surface's normal by a little (more when further off), and only
 * the far sides are drawn, in the ink's colour: so the copy hides behind the thing itself
 * except round its edge. Far off, the line fades into the haze as everything does.
 */
export function inkMaterial(): THREE.ShaderMaterial {
  const I = CONFIG.cel.ink;
  return new THREE.ShaderMaterial({
    side: THREE.BackSide,
    // (The ink takes the scene's haze by three.js's own fog rule, and on the PC the low haze and
    // the sun's light in it too, view/airHaze.ts: so inside a valley's haze the lines fade with
    // what they outline instead of staying black. Owner, 23 Nov 2026: "get the haze to affect the
    // cel shading so at least it doesn't look weird with black lines everywhere".)
    fog: true,
    uniforms: { ink: { value: new THREE.Color(I.colour) }, ...THREE.UniformsUtils.clone(THREE.UniformsLib.fog), ...airUniforms(), ...SWAY },
    // (A shape with no sway weight, everything but the PC's near trees, reads it as 0: view/treeSway.ts.)
    defaultAttributeValues: { color: [1, 1, 1], uv: [0, 0], uv1: [0, 0], sway: [0] } as unknown as THREE.ShaderMaterial['defaultAttributeValues'],
    vertexShader: /* glsl */ `
      attribute vec3 inkN;
      ${SWAY_PARS}
      #include <fog_pars_vertex>
      void main() {
        vec3 at = position;
        vec3 n = inkN;
        #ifdef USE_INSTANCING
          at += treeSway(sway, instanceMatrix);
          at = (instanceMatrix * vec4(at, 1.0)).xyz;
          n = mat3(instanceMatrix) * n;
        #endif
        vec4 mvPosition = modelViewMatrix * vec4(at, 1.0);
        mvPosition.xyz += normalize(normalMatrix * n) * clamp(-mvPosition.z * ${I.width.toFixed(5)}, ${I.min.toFixed(4)}, ${I.max.toFixed(3)});
        gl_Position = projectionMatrix * mvPosition;
        #include <fog_vertex>
      }`,
    fragmentShader: /* glsl */ `
      uniform vec3 ink;
      #include <fog_pars_fragment>
      void main() {
        gl_FragColor = vec4(ink, 1.0);
        #include <colorspace_fragment>
        #include <fog_fragment>
      }`,
  });
}

/**
 * The way each point of a shape is pushed out for its ink line (`inkN`): the average of the
 * normals of every face that meets at that point. The shapes here are faceted, each face with
 * its own normals, and pushed out along those the fattened copy comes apart at every corner
 * (gaps in the line, and slivers of light). Pushed along the average, the faces stay joined.
 * Worked out once for a shape, the first time it is given a line.
 */
export function addInkNormals(geo: THREE.BufferGeometry): void {
  if (geo.attributes.inkN) return;
  const pos = geo.attributes.position;
  if (!pos) return;
  if (!geo.attributes.normal) geo.computeVertexNormals();
  const nor = geo.attributes.normal;
  // Points at the same place (to a millimetre) share one sum.
  const sums = new Map<string, [number, number, number]>();
  const keys: string[] = new Array(pos.count);
  for (let i = 0; i < pos.count; i++) {
    const k = `${Math.round(pos.getX(i) * 1000)},${Math.round(pos.getY(i) * 1000)},${Math.round(pos.getZ(i) * 1000)}`;
    keys[i] = k;
    const s = sums.get(k);
    if (s) {
      s[0] += nor.getX(i);
      s[1] += nor.getY(i);
      s[2] += nor.getZ(i);
    } else sums.set(k, [nor.getX(i), nor.getY(i), nor.getZ(i)]);
  }
  const out = new Float32Array(pos.count * 3);
  for (let i = 0; i < pos.count; i++) {
    const s = sums.get(keys[i])!;
    const l = len3(s[0], s[1], s[2]);
    // (Two faces back to back cancel: such a point keeps its own face's normal.)
    if (l > 0.05) out.set([s[0] / l, s[1] / l, s[2] / l], i * 3);
    else out.set([nor.getX(i), nor.getY(i), nor.getZ(i)], i * 3);
  }
  geo.setAttribute('inkN', new THREE.BufferAttribute(out, 3));
}
