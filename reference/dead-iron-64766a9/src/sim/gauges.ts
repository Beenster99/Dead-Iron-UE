import { specOf } from './specs';
import type { TruckState } from './world';

/**
 * What the cab's four gauges read, from the truck's state (sim/systems.ts). Oil pressure is a
 * mechanical gauge on a pipe from the engine: it reads whatever the switch does. The other
 * three are electric: dead with the battery master off.
 */
export interface Gauges {
  /** Oil pressure, bar (0..6). */
  oil: number;
  /** Coolant temperature, deg C (40..120). */
  coolant: number;
  /** System volts (a 24 V system: 16..32). */
  volts: number;
  /** Fuel in the tank, 0..1. */
  fuel: number;
  /** Engine speed, rpm (the rev counter is driven by a cable from the engine: it reads with the master off). */
  rpm: number;
  /**
   * The warning lamps (electric: dark with the master off). `temp`: the water is past
   * `dash.tempWarn`, back off. `oil`: no oil pressure to speak of. `charge`: the dynamo is
   * not charging (she is not running).
   */
  lamps: { oil: boolean; temp: boolean; charge: boolean };
}

export function gaugeReadings(t: TruckState): Gauges {
  const s = t.systems;
  const rpm = Math.abs(t.engine.rpm);
  if (!t.master) return { oil: s.oilPressure, coolant: 40, volts: 0, fuel: 0, rpm, lamps: { oil: false, temp: false, charge: false } };
  const T = specOf(t);
  const D = T.dash;
  return {
    oil: s.oilPressure,
    coolant: s.temp,
    volts: s.volts,
    fuel: s.fuelSender ?? s.tank / T.fuelSystem.capacity,
    rpm,
    lamps: { oil: s.oilPressure < D.oilWarn, temp: s.temp >= D.tempWarn, charge: !t.engine.running },
  };
}

/**
 * THE INCLINOMETER (owner, 22 Nov 2026): how far she leans, in degrees. `roll`: her right side
 * down is +; `pitch`: her nose up is +. Read from her attitude (her right and forward axes
 * against the vertical), as a liquid-damped instrument settles to; the damping is the drawing's
 * (view/truckView.ts), and it reads true attitude, not the swing a pendulum would take braking.
 * A purely mechanical instrument: it reads with the master switch off.
 */
export function incline(t: Pick<TruckState, 'quat'>): { roll: number; pitch: number } {
  const [x, y, z, w] = t.quat;
  // The world-up part of her right axis (1, 0, 0) and of her forward axis (0, 0, -1), rotated by her quaternion.
  const rightY = 2 * (x * y + w * z);
  const fwdY = -2 * (y * z - w * x);
  const deg = 180 / Math.PI;
  return { roll: -Math.asin(Math.max(-1, Math.min(1, rightY))) * deg, pitch: Math.asin(Math.max(-1, Math.min(1, fwdY))) * deg };
}
