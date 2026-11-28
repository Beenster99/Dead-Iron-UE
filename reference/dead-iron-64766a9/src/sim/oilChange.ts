import { CONFIG } from '../config';
import { faultIn, setFault } from './catalogue';
import { placeOf } from './parts';
import { specOf } from './specs';
import { designToWorld } from './vehicle';
import type { EntityId } from '../core/ids';
import type { Vec3 } from '../core/math';
import type { ItemState, TruckState, WorldState } from './world';
import { len2 } from '../core/math';

/**
 * THE OIL CHANGE (change set 233; owner, 23 Nov 2026: "a drip pan underneath it and you undo a sump
 * plug, and then you fill it up with fresh oil and you put an oil filter in").
 *
 * Her oil wears as she runs (`systems.oilAge`, 0 fresh .. 1 sludge) and so does her filter
 * (`filterAge`); worn, they thin her oil pressure (sim/systems.ts: the OIL dial is the readout, and
 * the dipstick shows the oil's colour). The change, by hand: a DRAIN PAN put under her sump; the
 * SUMP PLUG out with the spanner (`sumpOpen`): the oil runs out of her, into the pan if it is under
 * the plug, else onto the ground; the OLD FILTER unscrewed (`filterOff`: what is in it runs out
 * too) and a NEW ONE screwed on (an `oilFilter` from the shelves, used up); the plug back in; fresh
 * oil poured in at the filler (sim/items.ts `pourItem` mixes it with what is left, so the change is
 * only as good as the draining). Nothing here is scripted: run her with the plug out and she pumps
 * her oil onto the ground.
 */
const O = CONFIG.oilChange;

/** Where her sump plug and her oil filter are (her design frame), from her engine's place in the parts register; null for a kind with none. */
export function oilPlaces(kind: string): { plug: Vec3; filter: Vec3 } | null {
  const e = placeOf(kind, 'engine');
  if (!e || e.foot === undefined) return null;
  const xs = e.bolts.map((b) => b[0]);
  const zs = e.bolts.map((b) => b[2]);
  const side = Math.max(...xs.map(Math.abs));
  const y = e.bolts[0][1];
  const z0 = Math.min(...zs);
  const z1 = Math.max(...zs);
  // The plug low in the back of the sump, a little to her right of the middle; the filter on the
  // block's left (fuel) side, below the mounting bolts, between the front and back pairs.
  return {
    plug: [e.grip[0] + 0.06, e.foot + 0.03, z1 - 0.08],
    filter: [-side - 0.07, Math.max(e.foot + 0.12, y - 0.16), (z0 + z1) / 2],
  };
}

/** The drain pan under truck `t`, if one is put there. */
export function panUnder(s: WorldState, t: TruckState): ItemState | undefined {
  return Object.values(s.items).find((it) => it.kind === 'drainPan' && it.place === 'fitted' && it.on === t.id);
}

/** Whether the pan under her stands under her sump plug (it catches what falls), where she is now. */
function catches(t: TruckState, pan: ItemState): boolean {
  const P = oilPlaces(t.spec);
  if (!P || !pan.at) return false;
  const w = designToWorld(t, P.plug);
  return len2(w[0] - pan.at[0], w[2] - pan.at[2]) < O.pan.under;
}

/** The sump plug out (`out`) or in. True if it changed. */
export function sumpPlug(t: TruckState, out: boolean): boolean {
  if (!oilPlaces(t.spec) || t.gone?.includes('engine') || !!t.systems.sumpOpen === out) return false;
  t.systems.sumpOpen = out;
  // (The plug back in with its washer: a weeping sump is put right. sim/faults.ts `oilLeak`.)
  if (!out && faultIn(t, 'engine', 'leak') > 0) setFault(t, 'engine', 'leak', 0);
  return true;
}

/**
 * Her oil filter: the old one unscrewed and thrown away (`off`), or a new one (`filter`, an
 * `oilFilter` held by `player`, used up) screwed on. True if anything changed.
 */
export function oilFilter(s: WorldState, t: TruckState, off: boolean, player: EntityId, filter?: string): boolean {
  if (!oilPlaces(t.spec) || t.gone?.includes('engine')) return false;
  const sy = t.systems;
  if (off) {
    if (sy.filterOff) return false;
    sy.filterOff = true;
    return true;
  }
  const it = filter ? s.items[filter] : undefined;
  if (!sy.filterOff || !it || it.kind !== 'oilFilter' || it.place !== 'held' || it.holder !== player || it.amount < 1) return false;
  sy.filterOff = false;
  sy.filterAge = 0;
  it.amount -= 1;
  // (Its box is empty: gone from the world, as a used-up supply is.)
  if (it.amount <= 0) delete s.items[filter!];
  return true;
}

/** A drain pan (`id`, held by `player`) set down under truck `t`'s sump plug. True if it was. */
export function putPanUnder(s: WorldState, t: TruckState, id: string, player: EntityId): boolean {
  const it = s.items[id];
  const P = oilPlaces(t.spec);
  if (!P || !it || it.kind !== 'drainPan' || it.place !== 'held' || it.holder !== player || panUnder(s, t)) return false;
  const w = designToWorld(t, P.plug);
  it.place = 'fitted';
  it.on = t.id;
  it.holder = null;
  it.at = [w[0], 0, w[2]];
  return true;
}

/**
 * Each tick (the host's): what runs out of each truck with her plug out or her filter off, into
 * the pan under her or onto the ground (the audio hears it from the same state); and her oil worn by running.
 */
export function stepOilChange(s: WorldState, dt: number): void {
  for (const t of Object.values(s.trucks)) {
    const sy = t.systems;
    // Her oil (and filter) worn by running: more as she revs.
    const rpm = Math.abs(t.engine.rpm);
    if (t.engine.running && rpm > 40) {
      const wear = ((O.age.perHour * (rpm / specOf(t).engine.idleRpm)) / 3600) * dt;
      sy.oilAge = Math.min(1, (sy.oilAge ?? 0) + wear);
      sy.filterAge = Math.min(1, (sy.filterAge ?? 0) + wear);
    }
    if ((!sy.sumpOpen && !sy.filterOff) || sy.oilLevel <= 0) continue;
    const turning = Math.abs(t.engine.rpm) > 40 ? O.drain.running : 1;
    const share = ((sy.sumpOpen ? O.drain.sump * (sy.oilLevel + 0.2) : 0) + (sy.filterOff ? O.drain.filter : 0)) * turning * dt;
    const out = Math.min(sy.oilLevel, share);
    sy.oilLevel -= out;
    const litres = out * CONFIG.tools.cans.sump;
    // (Into the pan, if one stands under the plug; what will not go in runs over onto the ground.)
    const pan = panUnder(s, t);
    if (pan && catches(t, pan)) pan.amount = Math.min(O.pan.litres, pan.amount + litres);
  }
}
