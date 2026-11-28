import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { setFault } from '../src/sim/catalogue';
import { fullTorque } from '../src/sim/engine';
import { POWERED, SPECS } from '../src/sim/specs';
import { coolingOf, stepSystems } from '../src/sim/systems';
import { newTruck } from '../src/sim/vehicle';
import type { TruckState } from '../src/sim/world';

/**
 * HEAT FROM REAL CAUSES (change set 260; owner, 25 Nov 2026: a new Drover boiled on a long fast
 * climb unladen). Every kind's radiator is sized for her own engine: sound, she carries her
 * full power all day at her rated revs. What makes her hot is low water, a worn engine or
 * radiator, low oil, and labouring at low revs under full throttle (a heavy tow).
 */

interface Work {
  /** Her revs as a share of her rated revs; at full fuel there. */
  revs: number;
  /** Road speed, m/s. */
  speed: number;
  seconds: number;
}

/** A truck of `kind`, sound and full (bought restored), or as found otherwise (old parts). */
function truck(kind: string, sound = true): TruckState {
  const t = newTruck('t', 0, 0, 0, 'healthy', 0, undefined, kind);
  if (sound) t.bought = 'restored';
  t.systems.coolant = 1;
  t.systems.oilLevel = 1;
  t.systems.temp = 80;
  return t;
}

/** Work her at full fuel at `revs` of her rated revs for a while; only her systems are stepped. Her hottest. */
function work(t: TruckState, w: Work): number {
  const T = SPECS[t.spec];
  const rpm = coolingOf(T).ratedRpm * w.revs;
  t.engine.running = true;
  t.engine.rpm = rpm;
  t.speed = w.speed;
  const power = fullTorque(T, rpm) * rpm * (Math.PI / 30);
  let hottest = 0;
  for (let i = 0; i < w.seconds * 60; i++) {
    stepSystems(t, 1 / 60, power, 0, null);
    hottest = Math.max(hottest, t.systems.temp);
  }
  return hottest;
}

const K = CONFIG.truck.cooling;
const warn = CONFIG.truck.dash.tempWarn;
const climb: Work = { revs: 1, speed: 10, seconds: 900 };
const crawl: Work = { revs: 1, speed: 1, seconds: 900 };
const lug: Work = { revs: 0.55, speed: 1.5, seconds: 600 };

describe('every kind\'s radiator is sized for her own engine', () => {
  for (const kind of POWERED) {
    describe(kind, () => {
      it('sound and full, she climbs flat out for a quarter of an hour at her thermostat, fast or at a crawl', () => {
        expect(work(truck(kind), climb)).toBeLessThan(K.thermostat[1] + 3);
        expect(work(truck(kind), crawl)).toBeLessThan(K.thermostat[1] + 3);
      });

      it('labouring at low revs runs her hotter than the same hill in a lower gear, and an old one boils', () => {
        const flat = work(truck(kind), crawl);
        expect(work(truck(kind), lug)).toBeGreaterThan(flat);
        expect(work(truck(kind), lug)).toBeLessThan(K.boilAt);
        // An old truck (her radiator scaled, her engine worn), labouring: past the warning lamp.
        expect(work(truck(kind, false), lug)).toBeGreaterThan(warn);
        // The same truck changed down, her revs up: she holds it.
        expect(work(truck(kind, false), climb)).toBeLessThan(warn);
      });

      it('low on water she boils on the climb', () => {
        const t = truck(kind, false);
        t.systems.coolant = 0.5;
        expect(work(t, climb)).toBeGreaterThan(K.boilAt);
      });

      it('a worn engine (compression gone) runs hotter than a sound one, and boils labouring', () => {
        const t = truck(kind, false);
        setFault(t, 'engine', 'compression', 1);
        expect(work(t, lug)).toBeGreaterThan(K.boilAt);
      });

      it('short of oil she runs hotter than full', () => {
        const full = work(truck(kind, false), climb);
        const t = truck(kind, false);
        t.systems.oilLevel = 0.4;
        expect(work(t, climb)).toBeGreaterThan(full + 1);
      });
    });
  }
});
