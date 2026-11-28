import { clamp } from '../core/math';
import type { VehicleSpec } from './specs';
import type { EngineState } from './world';

/**
 * THE TURBOCHARGER (CONFIG.truck.engine.turbo; a kind with `gain` 0 has none).
 *
 * What is modelled: a turbine in the exhaust spins a compressor that packs more air into the
 * cylinders, and more air burns more fuel: more torque. The exhaust is what drives it, so it
 * gives nothing until she is both turning fast and burning fuel, and the turbine takes time
 * to spin up (and coasts down after). Three numbers carry it:
 *   - the turbine's speed, `EngineState.turbo` (0 still .. 1 at full boost), in the state;
 *   - the boost it gives, its speed squared (a compressor's pressure goes as its speed squared);
 *   - the steady boost the exhaust would hold it at, from how fast fuel is being burnt.
 *
 * Her published torque curve is what she gives once the turbocharger has caught up at full
 * fuel (`steadyBoost(rpm, 1)`). With less boost than that she has less air: she can burn only
 * `airLimit` of her full fuel (turbo lag), and whatever more the governor gives her goes out of
 * the stack unburnt, as black smoke (sim/systems.ts exhaustSmoke).
 *
 * Not modelled: the wastegate or the boost pressure itself in bar, the charge air's heat, a
 * boost-compensating injection pump (old engines like these had none: hence the smoke).
 */

/** The boost (0..1 of full) the exhaust holds the turbine at, steady, at `rpm` with `burnt` of full fuel burning. */
export function steadyBoost(T: VehicleSpec, rpm: number, burnt: number): number {
  const B = T.engine.turbo;
  if (!(B.gain > 0)) return 0;
  // (The exhaust's energy goes as fuel burnt per stroke times strokes a second: so half fuel at
  // 2000 rpm drives it as full fuel at 1000 would.)
  const x = clamp((Math.max(0, rpm) * clamp(burnt, 0, 1) - B.spoolRpm) / (B.fullRpm - B.spoolRpm), 0, 1);
  return x * x * (3 - 2 * x);
}

/** The boost now (0..1 of full), from the turbine's speed. */
export function boostOf(e: EngineState): number {
  const s = e.turbo ?? 0;
  return s * s;
}

/**
 * How much of her full fuel the air in her cylinders can burn now (0..1): 1 for an engine
 * without a turbocharger, and for one whose turbocharger has caught up; less while it lags.
 */
export function airLimit(T: VehicleSpec, rpm: number, boost: number): number {
  const g = T.engine.turbo.gain;
  if (!(g > 0)) return 1;
  return Math.min(1, (1 + g * boost) / (1 + g * steadyBoost(T, rpm, 1)));
}

/** One step of the turbine: toward the speed the exhaust drives it at, quickly up (`rise`), slowly down (`fall`). */
export function stepTurbo(T: VehicleSpec, e: EngineState, rpm: number, burnt: number, dt: number): void {
  const B = T.engine.turbo;
  if (!(B.gain > 0)) {
    e.turbo = 0;
    return;
  }
  const target = Math.sqrt(steadyBoost(T, rpm, burnt));
  const s = e.turbo ?? 0;
  e.turbo = s + (target - s) * Math.min(1, dt / (target > s ? B.rise : B.fall));
}
