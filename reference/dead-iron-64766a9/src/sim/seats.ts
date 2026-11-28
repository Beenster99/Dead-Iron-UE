import * as THREE from 'three';
import { specOf } from './specs';
import { designToWorld } from './vehicle';
import type { TruckState, WorldState } from './world';
import type { Vec3 } from '../core/math';

/**
 * The seats a player can be put into (owner, 21 Nov 2026: teleport to any free seat on the map,
 * from a controller's D-pad). A seat is a truck's driver's place or her passenger's.
 *
 * The rules here are the ones the board intents keep (sim/simulation.ts): a seat is free when
 * nobody has it, and it can be sat in unless the truck is a trailer (nobody rides in one), is
 * still under her tarpaulin, or has her cab tipped up. Whoever asks must not be seated somewhere
 * already (the simulation checks that, since it knows everyone).
 */
export type SeatName = 'driver' | 'passenger';

export interface Seat {
  /** `<truck id>/<seat>`: stable, so the teleport can remember where it last was. */
  key: string;
  truck: string;
  seat: SeatName;
  /** Nobody has it, and it can be sat in. */
  free: boolean;
}

/** Her cab tipped up for her engine (the Drover's): nobody climbs in. */
export function cabTipped(t: TruckState): boolean {
  return !!specOf(t).cabTilt && t.bonnet[0];
}

/** Whether a seat can be taken now, by someone (not whether the player is already seated). */
export function seatBoardable(t: TruckState, seat: SeatName): boolean {
  if (specOf(t).trailer) return false;
  if (t.parts.tarp || cabTipped(t)) return false;
  return seat === 'driver' ? !t.driver : !t.passenger;
}

/**
 * Every seat on the map, in a fixed ring: the trucks by id, each one's driver's place then her
 * passenger's. Taken seats are in the ring too (so the ring keeps its order as people come and
 * go); `free` says which can be taken.
 */
export function seatRing(state: WorldState): Seat[] {
  const out: Seat[] = [];
  const ids = Object.keys(state.trucks).sort();
  for (const id of ids) {
    const t = state.trucks[id];
    if (specOf(t).trailer) continue;
    for (const seat of ['driver', 'passenger'] as const) out.push({ key: `${id}/${seat}`, truck: id, seat, free: seatBoardable(t, seat) });
  }
  return out;
}

/**
 * Where a player stands to climb into a seat: the place they step down to when they get out of
 * it (the spec's `exit` or `exitPassenger`, by the door), in the world, and the yaw that faces
 * the truck's front (0 faces north), as sim/app code does when someone gets out.
 */
export function seatLanding(t: TruckState, seat: SeatName): { at: Vec3; yaw: number } {
  const s = specOf(t);
  const at = designToWorld(t, seat === 'driver' ? s.exit : s.exitPassenger);
  const q = new THREE.Quaternion(t.quat[0], t.quat[1], t.quat[2], t.quat[3]);
  const fwd = new THREE.Vector3(0, 0, -1).applyQuaternion(q);
  return { at, yaw: Math.atan2(-fwd.x, -fwd.z) };
}
