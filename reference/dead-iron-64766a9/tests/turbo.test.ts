import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { fullTorque, gearTopSpeed, stepEngine } from '../src/sim/engine';
import { Simulation, TRUCK_ID } from '../src/sim/simulation';
import { SPECS, POWERED } from '../src/sim/specs';
import { exhaustSmoke } from '../src/sim/systems';
import { airLimit, boostOf, steadyBoost } from '../src/sim/turbo';
import { newTruck } from '../src/sim/vehicle';

/**
 * Each kind's own engine (CONFIG.truck.engine, CONFIG.vehicles) and the turbocharger
 * (sim/turbo.ts): the curve is what she gives at the flywheel, her friction slows her when
 * she is lifted off, and a turbocharged engine lags, smokes, and spools down.
 */
const DT = 1 / 60;
const TURBO = POWERED.filter((k) => SPECS[k].engine.turbo.gain > 0);
const PLAIN = POWERED.filter((k) => !(SPECS[k].engine.turbo.gain > 0));

/** A gear she is on full fuel in for several seconds pulling away: the lowest whose top is 25 km/h or more. */
function middleGear(kind: string): number {
  const T = SPECS[kind];
  for (let g = 1; g < T.gearbox.gears.length - 2; g++) if (gearTopSpeed(T, g, 1) * 3.6 >= 25) return g;
  return T.gearbox.gears.length - 2;
}

/** A running truck of this kind on the flat test field, handbrake on, in neutral. */
function running(kind: string) {
  const sim = new Simulation();
  sim.state.trucks[TRUCK_ID] = newTruck(TRUCK_ID, 90, 150, 0, 'healthy', 0, undefined, kind);
  sim.addPlayer('p1', 'Tester');
  const pending: Intent[] = [];
  const t = () => sim.state.trucks[TRUCK_ID];
  const set = (control: string, value: number) => void pending.push({ playerId: 'p1', targetId: TRUCK_ID, control, value });
  const run = (seconds: number, each?: (time: number) => void) => {
    for (let i = 0; i < Math.round(seconds / DT); i++) {
      sim.step(pending.splice(0), DT);
      each?.((i + 1) * DT);
    }
  };
  set('master', 1);
  set('starter', 1);
  run(3);
  set('starter', 0);
  run(2);
  return { t, set, run };
}

describe("each kind's engine", () => {
  it('the turbocharged kinds are the later ones; the old trucks breathe without', () => {
    expect(TURBO.sort()).toEqual(['carrier', 'drover', 'wayfarer']);
    expect(PLAIN.sort()).toEqual(['colossus', 'ranger', 'scout', 'surveyor', 'thane']);
  });

  it('at full fuel, what is left at the flywheel is her curve (the fuel makes up her friction first)', () => {
    for (const kind of POWERED) {
      const T = SPECS[kind];
      for (const rpm of [900, 1400, 2000]) {
        const truck = newTruck(TRUCK_ID, 0, 0, 0, 'healthy', 0, undefined, kind);
        const e = truck.engine;
        Object.assign(e, { running: true, rpm, fuel: 1, warm: 1, turbo: Math.sqrt(steadyBoost(T, rpm, 1)) });
        truck.master = true;
        truck.throttle = 1;
        const { drive, drag } = stepEngine(truck, 1e-4, 0, () => {});
        expect(drive - drag).toBeCloseTo(fullTorque(T, rpm), 0);
      }
    }
  });

  it('lifted off in neutral, every kind falls back to idle in seconds, not as a spinning top', () => {
    for (const kind of POWERED) {
      const w = running(kind);
      w.set('throttle', 1);
      w.run(4);
      w.set('throttle', 0);
      let back = -1;
      const idle = SPECS[kind].engine.idleRpm;
      w.run(8, (time) => {
        if (back < 0 && w.t().engine.rpm < idle + 50) back = time;
      });
      // (Real diesels: a small one in about two seconds, a big lorry's in about four.)
      expect(back, kind).toBeGreaterThan(1);
      expect(back, kind).toBeLessThan(5);
    }
  });
});

describe('the turbocharger', () => {
  it('gives nothing at idle, and nothing ever to an engine without one', () => {
    for (const kind of POWERED) {
      const w = running(kind);
      w.run(3);
      expect(boostOf(w.t().engine), kind).toBeLessThan(0.01);
      w.set('throttle', 1);
      w.run(4);
      if (PLAIN.includes(kind)) expect(boostOf(w.t().engine), kind).toBe(0);
    }
  });

  it('once caught up, she has all her air; until then, less', () => {
    for (const kind of TURBO) {
      const T = SPECS[kind];
      for (const rpm of [600, 1000, 1500, 2200]) expect(airLimit(T, rpm, steadyBoost(T, rpm, 1))).toBeCloseTo(1, 6);
      expect(airLimit(T, 2200, 0)).toBeLessThan(0.8);
    }
  });

  it('lags: pulling away flat out in a middle gear, the boost comes up a second or more behind the revs, in a black cloud', () => {
    for (const kind of TURBO) {
      const w = running(kind);
      const T = SPECS[kind];
      w.set('handbrake', 0);
      w.set('gear', middleGear(kind));
      w.set('throttle', 1);
      let revsUp = -1;
      let boostUp = -1;
      let blackest = 0;
      w.run(15, (time) => {
        const e = w.t().engine;
        if (revsUp < 0 && e.rpm > T.engine.turbo.fullRpm) revsUp = time;
        if (boostUp < 0 && boostOf(e) > 0.8) boostUp = time;
        blackest = Math.max(blackest, exhaustSmoke(w.t()).black);
      });
      expect(revsUp, kind).toBeGreaterThan(0);
      expect(boostUp - revsUp, kind).toBeGreaterThan(0.3);
      expect(boostUp - revsUp, kind).toBeLessThan(3);
      // The governor gives her full fuel before there is the air to burn it.
      expect(blackest, kind).toBeGreaterThan(0.5);
    }
  });

  it('spools down when she is lifted off, coasting, not at once', () => {
    for (const kind of TURBO) {
      const w = running(kind);
      w.set('handbrake', 0);
      w.set('gear', middleGear(kind));
      w.set('throttle', 1);
      for (let i = 0; i < 150 && boostOf(w.t().engine) < 0.8; i++) w.run(0.1);
      expect(boostOf(w.t().engine), kind).toBeGreaterThan(0.8);
      w.set('throttle', 0);
      w.run(0.3);
      expect(boostOf(w.t().engine), kind).toBeGreaterThan(0.3);
      w.run(2.7);
      expect(boostOf(w.t().engine), kind).toBeLessThan(0.15);
    }
  });
});
