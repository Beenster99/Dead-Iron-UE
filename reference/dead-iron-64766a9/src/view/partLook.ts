import * as THREE from 'three';
import { CONFIG } from '../config';
import type { PartLook } from '../sim/world';
import type { PaintControls } from './pixelPaint';
import { bloomCut, holeCut, thickCut } from '../sim/rustField';

/**
 * How old a thing looks, set on its paint (renovation step R5's start): rust showing, the colour
 * she was painted and how faded, rusted through, moss. `age` 0 new from the factory .. 1 thirty
 * years in a hedge. The truck's own look (view/truckView.ts `showDecay`) and each part that has its
 * own (a new one from the yard, an old one off another truck: `TruckState.looks`) are both set here.
 */
export function applyLook(p: PaintControls, look: PartLook, wreck = true): void {
  const D = CONFIG.decay;
  const tint = D.liveries[look.livery % D.liveries.length];
  // (Its rust: as its age made it, unless restoration has changed it: run 3, `PartLook.rust`.)
  p.weathering.value = CONFIG.truckPaint.weathering * (D.rust[0] + (D.rust[1] - D.rust[0]) * (look.rust ?? look.age));
  p.livery.value.setRGB(tint[0], tint[1], tint[2]);
  // A colour she was bought in (CONFIG.shop.liveries): her main paint that colour, or camouflage.
  const [kind, n] = (look.paint ?? '').split(':');
  // (Or a colour it was restored in, `<kind>:#rrggbb`: CONFIG.restore.colours, change set 271.)
  const L = n?.startsWith('#') ? { colour: parseInt(n.slice(1), 16), camo: undefined } : look.paint ? CONFIG.shop.liveries[kind]?.[Number(n)] : undefined;
  p.recolour.value = L?.colour !== undefined ? 1 : 0;
  if (L?.colour !== undefined) {
    p.colour.value.set(L.colour);
    const base = new THREE.Color(CONFIG.shop.base[kind] ?? 0x6b7252);
    p.baseLum.value = Math.max(0.005, base.r * 0.3 + base.g * 0.55 + base.b * 0.15);
    p.camo.value = L.camo ? 1 : 0;
    if (L.camo) {
      p.camoA.value.set(L.camo[0]);
      p.camoB.value.set(L.camo[1]);
    }
    p.camoSize.value = CONFIG.shop.camoSize;
  }
  p.fade.value = D.fade * look.age;
  // (A truck that is nobody's wreck has never stood long enough to rust through, nor to grow moss.)
  p.holes.value = look.holes ?? (wreck ? Math.max(0, (look.age - D.holesFrom) / (1 - D.holesFrom)) : 0);
  // (Where it is rusted through and where its rust is thick scale: sim/rustField.ts, as the tools find it.)
  p.holeCut.value = holeCut(p.holes.value);
  p.thickCut.value = wreck ? thickCut(look.rust ?? look.age, p.holes.value) : -1;
  // (Its surface rust, out from where rust starts: change set 297.)
  p.bloomCut.value = bloomCut(look.rust ?? look.age);
  p.moss.value = wreck ? Math.max(0, (look.age - D.mossFrom) / (1 - D.mossFrom)) : 0;
}

/** A new part's look: the factory's paint, no age. */
export const NEW_LOOK: PartLook = { age: 0, livery: 0 };
