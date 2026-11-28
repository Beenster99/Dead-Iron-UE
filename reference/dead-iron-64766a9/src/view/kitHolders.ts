import { kitMount } from '../sim/parts';
import * as THREE from 'three';
import { CONFIG } from '../config';
import { SPECS } from '../sim/specs';
import type { KitKind } from '../sim/world';
import { mergeParts, part } from './geometry';
import { settle } from './settle';

/**
 * WHERE HER RECOVERY KIT GOES, AND ITS HOLDERS (change set 270; the owner: "the recovery gear is
 * primarily made to go on the outside of the vehicle ... I'd like there to be more of a visual
 * holder for them. So at the moment, they just are floating on the outside of the vehicle").
 *
 * `kitPlace` is where a kind carries a piece of kit (design frame): her own place for it
 * (`kitStow`), or, for one she has no place named for, by another's (a hand winch by her strap, a
 * lifting bag ahead of it, ramps on her load floor). Always on her OUTSIDE: on her open bed or deck,
 * on her sides, or on the Scout's and the Wayfarer's roof and sides (their lifting bag and ramps
 * rode inside them until now). `along`: a lifting bag carried on her side lies along her, else across.
 *
 * `holderGeometry` draws a holder at each of her places, one merged mesh in dark steel, whether
 * the piece is there or not, so it is plain where each goes: brackets with a lip for the planks on
 * edge, end stops for planks and ramps lying flat, two clips for the shovel, a peg for a hung coil (the rope, the
 * strap), a ledge for the hand winch, and a cradle for the rolled lifting bag.
 */
const P = CONFIG.kit.plank;
const RP = CONFIG.kit.ramp;
const S = CONFIG.kit.shovel;

export function kitPlace(spec: string, kind: KitKind): { at: [number, number, number]; along: boolean } | null {
  const T = SPECS[spec];
  if (!T) return null;
  const stow = T.kitStow as unknown as Record<string, [number, number, number] | undefined>;
  // (A kind's numbers are laid over a copy of the Ranger's, so a place she does not name herself
  // would be the Ranger's, on the Ranger's bed: for those, the fallbacks below.)
  const own = (spec === 'ranger' ? CONFIG.truck.kitStow : (CONFIG.vehicles as Record<string, { kitStow?: object }>)[spec]?.kitStow) as Record<string, unknown> | undefined;
  const floor = T.loadFloor;
  let s: [number, number, number] | undefined = own && kind in own ? stow[kind] : undefined;
  if (!s && kind === 'ramp') s = floor ? [-floor.x * 0.55, floor.y, (floor.z[0] + floor.z[1]) / 2] : stow.plank;
  if (!s && kind === 'puller' && stow.strap) s = [stow.strap[0], stow.strap[1], stow.strap[2] + 0.45];
  if (!s && kind === 'bag' && stow.strap) s = [stow.strap[0], stow.strap[1], stow.strap[2] - 0.6];
  if (!s) return null;
  // (On her side, beyond her floor's edge: the bag lies along her.)
  const half = (T.stores ?? T.loadFloor)?.x ?? 0.8;
  return { at: s, along: kind === 'bag' && Math.abs(s[0]) > half + 0.05 };
}

/** How many planks her brackets are made for: her own loadout's, two at the least. */
function planksOf(spec: string): number {
  return Math.max(2, (CONFIG.kit.loadout[spec]?.kit as Record<string, number> | undefined)?.plank ?? 0);
}

const STEEL = 0x2e3230;
const box = (w: number, h: number, d: number, x: number, y: number, z: number): THREE.BufferGeometry => part(new THREE.BoxGeometry(w, h, d).translate(x, y, z), STEEL);

/** Her holders as one shape (design frame), or null for a kind that carries no kit. */
export function holderGeometry(spec: string, mount?: string | null): THREE.BufferGeometry | null {
  const T = SPECS[spec];
  if (!T || T.crane?.hand || T.trailer) return null;
  const g: THREE.BufferGeometry[] = [];
  const flat = !!T.kitFlat;
  const kinds: KitKind[] = ['plank', 'shovel', 'strap', 'rope', 'puller', 'bag', 'ramp'];
  for (const kind of kinds) {
    // (Only those on one part of hers, where asked: they go with it. Change set 300.)
    if (mount !== undefined && kitMount(spec, kind) !== mount) continue;
    const p = kitPlace(spec, kind);
    if (!p) continue;
    const [x, y, z] = p.at;
    const out = Math.sign(x) || -1;
    if (kind === 'plank' && flat) {
      // Planks flat on a roof rack: a stop across each end of the stack.
      const n = planksOf(spec);
      const x0 = x - P.width / 2 - 0.02;
      const x1 = x + (n - 1) * (P.width + 0.012) + P.width / 2 + 0.02;
      for (const e of [-1, 1]) g.push(box(x1 - x0, 0.05, 0.015, (x0 + x1) / 2, y + 0.005, z + e * (P.length / 2 + 0.012)));
    } else if (kind === 'plank') {
      // Planks on edge two deep: a bracket near each end, a ledge under them and a lip.
      // (No back plates on her side: they could only lie on her panels' plane and flicker.)
        const depth = 2 * P.thick + 0.006;
      const bottom = y - P.width / 2 - 0.008;
        for (const e of [-1, 1]) {
        const zz = z + e * (P.length / 2 - 0.35);
        g.push(box(depth + 0.03, 0.014, 0.05, x + out * (depth / 2 - P.thick / 2), bottom, zz));
        g.push(box(0.014, 0.09, 0.05, x + out * (depth - P.thick / 2 + 0.012), bottom + 0.045, zz));
      }
    } else if (kind === 'ramp') {
      // Ramps lying flat side by side (in pairs): a rail under each end, a stop at each end.
      // (The second of a pair lies inward of the first, kitHands.stowAt.)
      const lo = Math.min(x, x - out * (RP.width + 0.02)) - RP.width / 2 - 0.02;
      const hi = Math.max(x, x - out * (RP.width + 0.02)) + RP.width / 2 + 0.02;
      for (const e of [-1, 1]) {
        g.push(box(hi - lo, 0.03, 0.06, (lo + hi) / 2, y - 0.006, z + e * (RP.length / 2 - 0.15)));
        g.push(box(hi - lo, 0.09, 0.015, (lo + hi) / 2, y + 0.043, z + e * (RP.length / 2 + 0.03)));
      }
    } else if (kind === 'shovel') {
      // Two spring clips along the shaft, each a jaw above and below it reaching to her side.
      for (const zz of [z - 0.15, z - S.blade + 0.3]) {
        for (const e of [-1, 1]) g.push(box(0.05, 0.01, 0.04, x - out * 0.012, y + e * 0.026, zz));
      }
    } else if (kind === 'bag') {
      // The rolled bag in a cradle: two straps under it with chocks either side.
      for (const e of [-1, 1]) {
        if (p.along) {
          const zz = z + e * 0.17;
          g.push(box(0.34, 0.012, 0.05, x, y - 0.136, zz));
          g.push(box(0.012, 0.08, 0.05, x + out * 0.15, y - 0.1, zz));
        } else {
          const xx = x + e * 0.17;
          g.push(box(0.05, 0.012, 0.34, xx, y - 0.136, z));
          for (const f of [-1, 1]) g.push(box(0.05, 0.07, 0.03, xx, y - 0.095, z + f * 0.15));
        }
      }
    } else {
      // The rope and the strap hang from a peg out from her side through the coil's top, its tip
      // turned up; the hand winch sits on a ledge from her side, with a lip.
      const r = kind === 'rope' ? 0.235 : kind === 'strap' ? 0.11 : 0.16;
      const t = kind === 'rope' ? 0.05 : kind === 'strap' ? 0.06 : 0.14;
      if (kind === 'puller') {
        g.push(box(2 * t + 0.03, 0.012, 0.32, x, y - r - 0.006, z));
        g.push(box(0.014, 0.06, 0.32, x + out * (t + 0.02), y - r + 0.024, z));
      } else {
        const py = y + r - 0.045;
        g.push(box(2 * t + 0.04, 0.022, 0.035, x - out * 0.005, py, z));
        g.push(box(0.016, 0.06, 0.035, x + out * (t + 0.022), py + 0.02, z));
      }
    }
  }
  // (Their own flush faces settled, view/settle.ts; each stands a few millimetres off her panels,
  // never on their plane, so nothing flickers: tests/geometry.test.ts.)
  return g.length ? mergeParts(settle(g)) : null;
}
