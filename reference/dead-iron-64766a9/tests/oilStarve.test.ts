import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { faultIn } from '../src/sim/catalogue';
import { faultDef } from '../src/sim/faults';
import { mechanicHint } from '../src/sim/hints';
import { startEngine, worldAt } from './helpers';

/**
 * OIL STARVATION (change set 241; CONFIG.truck.oil.starveBelow, scuffRate...): run without
 * oil, she heats, scuffs her bearings and seizes for good; an oil leak is how she gets there.
 */
function idling() {
  const w = worldAt(90, 100, 0);
  const t = w.truck();
  t.systems.oilLevel = 0.9;
  t.systems.oilAge = 0;
  t.systems.coolant = 1;
  startEngine(w);
  w.set('handbrake', 0);
  expect(t.engine.running).toBe(true);
  return { w, t };
}

describe('running without oil', () => {
  it('with her oil in, she idles for ten minutes and nothing is hurt', () => {
    const { w, t } = idling();
    w.run(600);
    expect(t.engine.running).toBe(true);
    expect(faultIn(t, 'engine', 'scuff')).toBeLessThan(0.01);
    expect(t.systems.temp).toBeLessThan(CONFIG.truck.cooling.boilAt);
  });

  it('the sump drained and her run on: the oil pressure goes, she heats, scuffs and seizes solid in a few minutes, and stays seized when she is cool', () => {
    const { w, t } = idling();
    // (All the oil out of her: no pump, a plug out and let run, as the owner put it.)
    t.systems.oilLevel = 0;
    w.run(6);
    expect(t.systems.oilPressure, 'the OIL dial falls').toBeLessThan(0.3);
    const t0 = t.systems.temp;
    w.run(30);
    expect(t.systems.temp, 'she heats beyond her usual').toBeGreaterThan(t0 + 3);
    expect(faultIn(t, 'engine', 'scuff'), 'her bearings scuff').toBeGreaterThan(0.1);
    expect(t.engine.running, 'still going, for now').toBe(true);
    let seizedAt = 0;
    for (let i = 0; i < 400 && !seizedAt; i++) {
      w.run(1);
      if (!t.engine.running) seizedAt = i + 32;
    }
    expect(seizedAt, 'she seizes').toBeGreaterThan(0);
    expect(seizedAt, 'in minutes, not seconds: she is not killed at once').toBeGreaterThan(40);
    expect(seizedAt, 'and not hours').toBeLessThan(200);
    expect(faultIn(t, 'engine', 'seized'), 'solid, for good').toBe(1);
    // Cool, filled with oil: the starter will not turn her.
    t.systems.temp = 12;
    t.systems.oilLevel = 0.9;
    w.set('starter', 1);
    w.run(4);
    w.set('starter', 0);
    expect(t.engine.running).toBe(false);
    expect(Math.abs(t.engine.rpm), 'nothing turns').toBeLessThan(30);
    expect(mechanicHint(t, w.sim.state).notice).toMatch(/seized/);
  });

  it('a little low is no harm: a quarter of her oil still holds pressure', () => {
    const { w, t } = idling();
    t.systems.oilLevel = 0.3;
    w.run(120);
    expect(t.engine.running).toBe(true);
    expect(faultIn(t, 'engine', 'scuff')).toBeLessThan(0.01);
  });

  it('an oil leak runs her dry, and then she seizes: standing it takes an age, running minutes', () => {
    const { w, t } = idling();
    faultDef('oilLeak')!.deal(t, () => 1);
    expect(faultDef('oilLeak')!.present(t)).toBe(1);
    let dryAt = 0;
    for (let i = 0; i < 900 && t.engine.running; i++) {
      w.run(1);
      if (!dryAt && t.systems.oilLevel <= 0.01) dryAt = i;
    }
    expect(dryAt, 'the oil is gone in minutes').toBeGreaterThan(60);
    expect(dryAt).toBeLessThan(600);
    expect(t.engine.running, 'and she seized after').toBe(false);
    expect(faultIn(t, 'engine', 'seized')).toBe(1);
  });

  it('a new engine starts with clean bearings: the scuffing is the part\'s', () => {
    const { w, t } = idling();
    t.systems.oilLevel = 0;
    w.run(40);
    const had = faultIn(t, 'engine', 'scuff');
    expect(had).toBeGreaterThan(0);
    // (The engine part's faults are its own: another engine has none of them.)
    expect(t.fit?.engine?.faults.scuff).toBe(had);
  });
});
