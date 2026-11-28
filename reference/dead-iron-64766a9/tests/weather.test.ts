import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { forecast, groundSoftness, newWeather, stepWeather, useWeather, weatherNow, wetSoftness, type WeatherState } from '../src/sim/weather';
import { softnessAt } from '../src/sim/terrain';
import { keepLine, startEngine, worldAt } from './helpers';

/** Weather and the ground's wetness (run 3, W1: sim/weather.ts), on the proving ground. */
const G = CONFIG.weather.ground;

/** A weather held in one kind for as long as asked (its spells replaced). */
function held(kind: keyof typeof CONFIG.weather.kinds, w: WeatherState = newWeather(1)): WeatherState {
  w.spells = [{ kind, from: w.hours, to: w.hours + 1000 }];
  return w;
}

describe('the weather', () => {
  it('is dealt the same from the same seed, and differs between seeds', () => {
    const a = newWeather(42, 'changeable');
    const b = newWeather(42, 'changeable');
    const c = newWeather(43, 'changeable');
    expect(a.spells).toEqual(b.spells);
    expect(a.spells).not.toEqual(c.spells);
    // (A game opens dry.)
    expect(a.spells[0].kind).toBe('dry');
  });

  it('the forecast is what comes: each spell forecast is the spell when its hour arrives', () => {
    const w = newWeather(7, 'wet');
    const said = forecast(w, 10).filter((f) => !f.now);
    const spells = w.spells.slice(1, 1 + said.length).map((s) => ({ ...s }));
    for (const s of spells) {
      while (w.hours < s.from + 0.01) stepWeather(w, 0.05);
      expect(weatherNow(w).kind).toBe(s.kind);
    }
  });

  it('harder difficulties bring more rain', () => {
    const rainy = (d: 'settled' | 'changeable' | 'wet'): number => {
      let sum = 0;
      for (let seed = 1; seed <= 20; seed++) {
        const w = newWeather(seed, d);
        for (let h = 0; h < 72; h += 0.1) {
          sum += weatherNow(w).rain;
          stepWeather(w, 0.1);
        }
      }
      return sum;
    };
    const easy = rainy('settled');
    const normal = rainy('changeable');
    const hard = rainy('wet');
    expect(normal).toBeGreaterThan(easy * 1.3);
    expect(hard).toBeGreaterThan(normal * 1.3);
  });

  it('rain wets the open ground faster than the forest; afterwards the open dries faster too', () => {
    const w = held('heavy');
    for (let h = 0; h < 3; h += 0.05) stepWeather(w, 0.05);
    expect(w.open).toBeGreaterThan(0.75);
    expect(w.forest).toBeGreaterThan(G.normal);
    expect(w.forest).toBeLessThan(w.open);
    // Then three dry days: both dry out, the open ground first.
    held('dry', w);
    const peak = { open: w.open, forest: w.forest };
    for (let h = 0; h < 12; h += 0.05) stepWeather(w, 0.05);
    expect(peak.open - w.open).toBeGreaterThan(peak.forest - w.forest);
    for (let h = 0; h < 60; h += 0.05) stepWeather(w, 0.05);
    expect(w.open).toBeLessThan(G.normal);
    expect(w.forest).toBeLessThan(G.normal + 0.05);
  });

  it('the burns rise in hard rain and fall back after', () => {
    const w = held('heavy');
    for (let h = 0; h < 2; h += 0.05) stepWeather(w, 0.05);
    expect(w.flood).toBeGreaterThan(0.4);
    held('dry', w);
    for (let h = 0; h < 10; h += 0.05) stepWeather(w, 0.05);
    expect(w.flood).toBeLessThan(0.05);
  });
});

describe('wet ground', () => {
  it('is the designed softness at normal wetness, softer wet, firmer dry; gravel takes little, tarmac none', () => {
    for (const s0 of [0, 0.2, 0.5, 0.9]) expect(wetSoftness(s0, G.normal, 0)).toBe(s0);
    expect(wetSoftness(0.4, 1, 0)).toBeGreaterThan(0.7);
    expect(wetSoftness(0.05, 1, 0)).toBeGreaterThan(0.2);
    expect(wetSoftness(0.4, 0.1, 0)).toBeLessThan(0.33);
    expect(wetSoftness(0.3, 1, 1) - 0.3).toBeLessThan((wetSoftness(0.3, 1, 0) - 0.3) * 0.6);
    expect(wetSoftness(0.1, 1, 2)).toBe(0.1);
    // (Never past bog.)
    expect(wetSoftness(0.95, 1, 3)).toBeLessThanOrEqual(1);
  });

  it('a world without weather reads the ground exactly as designed', () => {
    useWeather(undefined);
    for (const [x, z] of [[0, 0], [0, -20], [0, -100], [40, -30]]) expect(groundSoftness(x, z)).toBe(softnessAt(x, z));
  });

  it('she gets less far through the soft section when it is soaked, and further when it has dried', () => {
    const through = (wet: number | null): number => {
      const w = worldAt(0, 40);
      if (wet !== null) {
        w.sim.startWeather(1);
        held('dry', w.sim.state.weather!);
        Object.assign(w.sim.state.weather!, { open: wet, forest: wet });
        // (Held at this wetness: the clock stopped, so nothing dries.)
        w.sim.state.clockRate = 0;
      }
      startEngine(w);
      w.set('handbrake', 0);
      // (Four-wheel drive in high range, first: through the soft section as designed, at a jog.)
      w.set('fourWD', 1);
      w.set('range', 1);
      w.set('gear', 1);
      w.set('throttle', 1);
      w.run(40, keepLine(w, 0));
      useWeather(undefined);
      return 40 - w.truck().pos[2];
    };
    const normal = through(null);
    const soaked = through(1);
    const dried = through(0.1);
    expect(soaked).toBeLessThan(normal * 0.6);
    expect(dried).toBeGreaterThanOrEqual(normal);
  });
});
