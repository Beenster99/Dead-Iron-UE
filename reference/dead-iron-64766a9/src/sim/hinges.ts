import { CONFIG } from '../config';
import type { TruckState } from './world';

/**
 * SQUEAKY HINGES (owner, 17 Nov 2026): the doors, the bonnet's side panels (or a car's lid)
 * and her steering's kingpins. What is modelled is only how dry each is (`TruckState.hinges`,
 * 0 freshly oiled .. 1 bone dry), dealt from a wreck's age as she is found; the squeal is
 * worked out from that and how fast the hinge is moving, as it moves (App, audio/truckAudio.ts).
 * Penetrating oil on a hinge (intent `oilHinge`) wets it. A truck that is nobody's wreck
 * (your own when new, the tests') has no dry hinges.
 */
export const HINGES = ['doorL', 'doorR', 'bonnetL', 'bonnetR', 'lid', 'steering'] as const;
export type HingeId = (typeof HINGES)[number];

/** Each hinge's dryness as she is found: by her age, with each hinge's own luck from her decay's seed. */
export function hingesAtStart(t: TruckState): Record<string, number> {
  const C = CONFIG.decay.hinges;
  const out: Record<string, number> = {};
  const d = t.decay;
  HINGES.forEach((id, i) => {
    if (!d) {
      out[id] = 0;
      return;
    }
    // (Its luck: a fixed number from the seed and which hinge it is, -1..1.)
    const luck = Math.sin((d.seed + 1) * 12.9898 + (i + 1) * 78.233) * 43758.5453;
    const own = (luck - Math.floor(luck)) * 2 - 1;
    const base = (d.age - C.from) / (1 - C.from);
    out[id] = Math.round(Math.min(1, Math.max(0, base + own * C.spread)) * 100) / 100;
  });
  return out;
}

/** How dry a hinge of hers is now (0..1). */
export const dryness = (t: TruckState, id: string): number => t.hinges?.[id] ?? 0;

/** A squirt of penetrating oil on one of her hinges. Returns whether it is one of hers. */
export function oilHinge(t: TruckState, id: string): boolean {
  if (!(HINGES as readonly string[]).includes(id)) return false;
  t.hinges ??= hingesAtStart(t);
  t.hinges[id] = Math.max(0, (t.hinges[id] ?? 0) - CONFIG.decay.hinges.perSquirt);
  return true;
}
