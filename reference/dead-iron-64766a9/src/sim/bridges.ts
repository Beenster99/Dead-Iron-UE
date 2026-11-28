import { CONFIG } from '../config';
import { REGION } from '../world/region';
import type { WorldState } from './world';

/**
 * BRIDGES (W3; CONFIG.made.bridges; the estate's `Region.bridges`).
 *
 * What is modelled: a deck from bank to bank over the river, straight between its two ends,
 * that the wheels stand on as on the ground (sim/vehicle.ts `underWheel`). Each tick the load
 * of every wheel on it is added up (`bridgeLoad`, from the trucks' steps: the wheel loads
 * themselves, so a truck half on it puts half her weight on it, and a lorry's load counts).
 * Against its WEIGHT LIMIT it holds; over it, it STRAINS (damage that stays: `strain`, 0..1,
 * a share of its life for each tenth over, each second), and it FAILS when the strain reaches
 * 1, or at once past `snap` times the limit. A failed bridge's deck is gone: what was on it
 * drops into the river. The plate at each end says the limit; nothing stops anyone driving on.
 *
 * Its state (strain, down) is the world's: `WorldState.bridges`, by id, only for bridges that
 * have been strained (the rest are as built), sent with each snapshot.
 */
export interface BridgeState {
  strain: number;
  down: boolean;
}

export type Bridge = NonNullable<typeof REGION.bridges>[number];
export const BRIDGES: readonly Bridge[] = REGION.bridges ?? [];

/** Which bridges are down now (set from the world each tick and each frame, as the weather is). */
const DOWN = new Set<string>();
export function useBridges(s: WorldState): void {
  DOWN.clear();
  for (const [id, b] of Object.entries(s.bridges ?? {}) as [string, BridgeState][]) if (b.down) DOWN.add(id);
}

/** What `deckTop` found: the bridge under the point. */
export const deckHit: { bridge: Bridge | null } = { bridge: null };

/** The height of a standing bridge's deck top at (x, z), or -Infinity where there is none. Sets `deckHit`. */
export function deckTop(x: number, z: number): number {
  deckHit.bridge = null;
  for (const b of BRIDGES) {
    const dx = b.x1 - b.x0;
    const dz = b.z1 - b.z0;
    const l2 = dx * dx + dz * dz;
    const u = ((x - b.x0) * dx + (z - b.z0) * dz) / l2;
    if (u < 0 || u > 1) continue;
    const across = Math.abs((x - b.x0) * dz - (z - b.z0) * dx) / Math.sqrt(l2);
    // (A bridge that fell long ago, W5, carries nothing.)
    if (across > b.width / 2 || b.ruined || DOWN.has(b.id)) continue;
    deckHit.bridge = b;
    return b.y0 + (b.y1 - b.y0) * u;
  }
  return -Infinity;
}

/** The load on each bridge this tick (N s: the wheels' loads times the time they bore it), added by the trucks' steps. */
export const bridgeLoad = new Map<string, number>();
/** Each bridge's load smoothed over `settle` s (a wheel's bounce onto a deck is not what breaks it: the weight that stays on it is). */
const steady = new Map<string, number>();

/** After the trucks' steps each tick: each bridge's load against its limit: strain, and failure. */
export function stepBridges(s: WorldState, dt: number, emit: () => void): void {
  const BR = CONFIG.made.bridges;
  for (const b of BRIDGES) {
    if (b.ruined) continue;
    const now = (bridgeLoad.get(b.id) ?? 0) / dt;
    const load = (steady.get(b.id) ?? 0) + (now - (steady.get(b.id) ?? 0)) * Math.min(1, dt / BR.settle);
    steady.set(b.id, load);
    const over = load / (b.limit * 1000 * 9.81);
    let st = s.bridges?.[b.id];
    if (st?.down || over <= 1) continue;
    st = (s.bridges ??= {})[b.id] ??= { strain: 0, down: false };
    st.strain = Math.min(1, st.strain + BR.strain * (over - 1) * 10 * dt);
    if (st.strain >= 1 || over > BR.snap) {
      st.strain = 1;
      st.down = true;
      DOWN.add(b.id);
      emit();
    }
  }
  bridgeLoad.clear();
}
