import { describe, expect, it } from 'vitest';
import { ownPart } from '../src/sim/catalogue';
import { SPECS } from '../src/sim/specs';
import { exhaustSize, exhaustSmoke } from '../src/sim/systems';
import type { TruckState } from '../src/sim/world';
import { startEngine, worldAt } from './helpers';

/** A healthy truck, warm and idling; `wear` given, a rebuilt (or new) engine is in her. */
function idling(wear?: number): ReturnType<typeof worldAt> {
  const w = worldAt(90, 100);
  if (wear !== undefined) w.truck().fit = { ...(w.truck().fit ?? {}), engine: { part: ownPart(w.truck().spec, 'engine')!, wear, faults: {} } };
  startEngine(w);
  w.run(4);
  return w;
}

/** The most black she makes in the second after the accelerator goes flat, out of gear. */
function blip(w: ReturnType<typeof worldAt>): { top: number; after: number } {
  let top = 0;
  w.set('throttle', 1);
  w.run(1, (t: TruckState) => void (top = Math.max(top, exhaustSmoke(t).black)));
  w.set('throttle', 0);
  w.run(3);
  return { top, after: exhaustSmoke(w.truck()).black };
}

describe("an old engine's smoke comes from the wear of the engine in her", () => {
  it('an old truck, warm and idling, hazes; one with a rebuilt engine burns clean', () => {
    const old = exhaustSmoke(idling().truck());
    const rebuilt = exhaustSmoke(idling(0.1).truck());
    expect(old.white).toBeGreaterThan(0.05);
    expect(old.white).toBeLessThan(0.3); // a haze, not a cloud
    expect(old.black).toBeGreaterThan(0);
    expect(rebuilt.white).toBeLessThan(0.01);
    expect(rebuilt.black).toBe(0);
  });

  it('she puffs black when the accelerator is opened, and it clears; a rebuilt engine hardly does', () => {
    const old = blip(idling());
    const rebuilt = blip(idling(0.1));
    expect(old.top).toBeGreaterThan(0.4);
    expect(old.after).toBeLessThan(0.1);
    expect(rebuilt.top).toBeLessThan(old.top * 0.5);
  });

  it('no fuel, no smoke, however worn', () => {
    const w = idling();
    w.set('stop', 1);
    w.run(4);
    expect(w.truck().engine.running).toBe(false);
    expect(exhaustSmoke(w.truck())).toEqual({ white: 0, black: 0 });
  });

  it('a cold start is a white cloud from an old engine and far less from one in good order', () => {
    const coldWhite = (wear?: number): number => {
      const w = worldAt(90, 100);
      if (wear !== undefined) w.truck().fit = { engine: { part: ownPart(w.truck().spec, 'engine')!, wear, faults: {} } };
      w.truck().engine.warm = 0;
      w.set('master', 1);
      w.set('starter', 1);
      let top = 0;
      w.run(4, (t: TruckState) => void (t.engine.running && (top = Math.max(top, exhaustSmoke(t).white))));
      return top;
    };
    const old = coldWhite();
    const good = coldWhite(0.1);
    expect(old).toBeGreaterThan(0.5);
    expect(good).toBeLessThan(old * 0.6); // (what is left is mostly her cold misfires: unburnt fuel whatever her condition)
  });

  it("a small engine's exhaust is drawn smaller: the Scout's less than the Ranger's, the tank's more", () => {
    expect(exhaustSize(SPECS.ranger)).toBeCloseTo(1, 5);
    expect(exhaustSize(SPECS.scout)).toBeLessThan(0.8);
    expect(exhaustSize(SPECS.thane)).toBeGreaterThan(1.3);
  });
});

