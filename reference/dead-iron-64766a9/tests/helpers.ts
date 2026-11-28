import type { Intent } from '../src/core/intents';
import { Simulation, TRUCK_ID } from '../src/sim/simulation';
import { newTruck } from '../src/sim/vehicle';
import type { Condition, TruckState } from '../src/sim/world';

export const DT = 1 / 60;

/** Every part in at the makers today (CONFIG.shop.stock deals some out each morning, at random): for tests that order new parts. */
export function allInStock(state: { stock?: { out: string[] } }): void {
  if (state.stock) state.stock.out = [];
}

/** A world with the truck standing at (x, z) facing `yaw` (0 faces north, -z). */
export function worldAt(x: number, z: number, yaw = 0, condition: Condition = 'healthy'): { sim: Simulation; truck: () => TruckState; set: (control: string, value: number) => void; run: (seconds: number, each?: (t: TruckState) => void) => void } {
  const sim = new Simulation();
  sim.state.trucks[TRUCK_ID] = newTruck(TRUCK_ID, x, z, yaw, condition);
  sim.addPlayer('p1', 'Tester');
  const pending: Intent[] = [];
  const truck = () => sim.state.trucks[TRUCK_ID];
  const set = (control: string, value: number) => void pending.push({ playerId: 'p1', targetId: TRUCK_ID, control, value });
  const run = (seconds: number, each?: (t: TruckState) => void) => {
    const n = Math.round(seconds / DT);
    for (let i = 0; i < n; i++) {
      sim.step(pending.splice(0), DT);
      each?.(truck());
    }
  };
  return { sim, truck, set, run };
}

/** Starts the engine (master on, hold the starter until she fires), handbrake still on. */
export function startEngine(w: ReturnType<typeof worldAt>): void {
  w.set('master', 1);
  w.set('starter', 1);
  w.run(3);
  w.set('starter', 0);
  w.run(1.5);
}

export const kmh = (t: TruckState): number => t.speed * 3.6;

/** Her heading (rad about +y; 0 faces north, -z; positive turns left). */
export function heading(t: TruckState): number {
  const [x, y, z, w] = t.quat;
  // Her forward (0, 0, -1) turned by the quaternion.
  const fx = -2 * (x * z + w * y);
  const fz = -(1 - 2 * (x * x + y * y));
  return Math.atan2(-fx, -fz);
}

/** Her nose-down pitch (rad; positive is nose down). */
export function noseDown(t: TruckState): number {
  const [x, y, z, w] = t.quat;
  const fy = -2 * (y * z - w * x);
  return -Math.asin(Math.max(-1, Math.min(1, fy)));
}

/** A driver who steers to keep her going north along x = `line`. Use as `run`'s `each`. */
export function keepLine(w: ReturnType<typeof worldAt>, line: number): (t: TruckState) => void {
  return (t) => {
    // Aim back at the line: positive steer is to the right (east, +x).
    const steer = Math.max(-1, Math.min(1, (line - t.pos[0]) * 0.6 + heading(t) * 2.5));
    w.set('steer', steer);
  };
}

/** The player `p1` takes the hook, carries it to an anchor and hooks on. */
export function hookTo(w: ReturnType<typeof worldAt>, anchorId: string, at: [number, number, number]): void {
  const step = (control: string, extra: Partial<Intent> = {}) => w.sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control, value: 1, ...extra }], DT);
  step('hookTake');
  step('hookAt', { args: at });
  step('hookAttach', { ref: anchorId });
}

/**
 * Wheel straps (sim/lash.ts): take each of the lorry's straps in the player's hand and put one over each wheel of the
 * carried truck. `lorry` must have kit (a Simulation's own trucks do; add `newKit` for one made afterwards).
 */
export function lashAll(sim: Simulation, lorry: string, casualty: string, player = 'p1'): void {
  const t = sim.state.trucks[casualty];
  const n = t.spec === 'thane' ? 2 : t.wheels.length;
  for (let i = 0; i < n; i++) {
    const piece = `lash-${i + 1}@${lorry}`;
    sim.step([{ playerId: player, targetId: lorry, control: 'kitTake', value: 0, ref: piece }], 1 / 60);
    sim.step([{ playerId: player, targetId: lorry, control: 'kitLash', value: 1, ref: `${piece}|${casualty}/lash${i}` }], 1 / 60);
  }
}

/**
 * The petrol four (CONFIG.engines.petrolFour) put into her engine slot (change set 188: no kind is
 * petrol now that the Scout is a diesel; the petrol engine model runs on a truck with it in her,
 * the prep for engine swaps). Its own parts (carburettor, plugs, distributor, coil) are then hers,
 * sound, as the petrol four's own.
 */
export const PETROL_FOUR = { part: 'engine:petrol-light', wear: 0, faults: {}, make: 'petrolFour' };
export function fitPetrolFour(t: TruckState): TruckState {
  (t.fit ??= {}).engine = { ...PETROL_FOUR, wear: t.fit.engine?.wear ?? PETROL_FOUR.wear };
  return t;
}
