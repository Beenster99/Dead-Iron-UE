import { describe, expect, it } from 'vitest';
import { brakeSqueal } from '../src/audio/brakeSqueal';
import { loopWeights } from '../src/audio/engineVoice';
import { CONFIG } from '../src/config';
import { worldAt } from './helpers';

/** The engine's recorded voice: which loops are heard at each engine speed, and how far they are stretched. */
describe('engine voice', () => {
  const A = CONFIG.audio.engine;
  const E = CONFIG.truck.engine;

  it('plays the idle loop alone, as recorded, at idle', () => {
    const w = loopWeights(E.idleRpm, A.loops);
    expect(w[0]).toBeCloseTo(1, 5);
    expect(w.slice(1).every((x) => x === 0)).toBe(true);
    expect(E.idleRpm / A.loops[0].rpm).toBeCloseTo(1, 1);
  });

  it('crossfades two neighbouring loops at constant power all the way up the range', () => {
    for (let rpm = 100; rpm <= E.maxRpm + 200; rpm += 25) {
      const w = loopWeights(rpm, A.loops);
      const power = w.reduce((s, x) => s + x * x, 0);
      expect(power).toBeCloseTo(1, 5);
      expect(w.filter((x) => x > 1e-6).length).toBeLessThanOrEqual(2);
    }
  });

  it('never stretches a loop that can be heard far from the speed it was recorded at', () => {
    for (let rpm = E.idleRpm; rpm <= E.maxRpm; rpm += 20) {
      const w = loopWeights(rpm, A.loops);
      A.loops.forEach((L, i) => {
        // A loop carrying more than a third of the power is within about half an octave of its own speed.
        if (w[i] * w[i] > 0.33) {
          expect(rpm / L.rpm).toBeGreaterThan(0.7);
          expect(rpm / L.rpm).toBeLessThan(1.45);
        }
      });
    }
  });

  it('has the loops in order of speed', () => {
    for (let i = 1; i < A.loops.length; i++) expect(A.loops[i].rpm).toBeGreaterThan(A.loops[i - 1].rpm);
  });
});

describe("the engine's beat", () => {
  it('is all there at idle and steps back as the blows run together', async () => {
    const { beatShare } = await import('../src/audio/engineBeat');
    const { CONFIG } = await import('../src/config');
    const B = CONFIG.audio.engine.beat;
    expect(beatShare(CONFIG.truck.engine.idleRpm, B)).toBe(1);
    expect(beatShare(B.fadeTo + 500, B)).toBeCloseTo(B.atSpeed);
    expect(beatShare(1400, B)).toBeLessThan(1);
    expect(beatShare(1400, B)).toBeGreaterThan(B.atSpeed);
  });
});


/** The drum brakes' squeal: from the brakes and the wheels' own turning. */
describe('brake squeal', () => {
  const rolling = (speed: number, set: (t: ReturnType<ReturnType<typeof worldAt>['truck']>) => void): number => {
    const w = worldAt(90, 100, 0, 'healthy');
    const t = w.truck();
    t.handbrake = false;
    for (const x of t.wheels) x.omega = speed / 0.61;
    set(t);
    return brakeSqueal(t).level;
  };
  it('squeals with a brake on and the wheels turning slowly; silent with no brake, at a stand, and at speed', () => {
    expect(rolling(1.4, (t) => (t.brake = 0.5))).toBeGreaterThan(0.6);
    expect(rolling(1.4, () => undefined)).toBe(0);
    expect(rolling(0, (t) => (t.brake = 1))).toBe(0);
    expect(rolling(9, (t) => (t.brake = 1))).toBe(0);
    // A light pedal squeals too, a little less.
    expect(rolling(1.4, (t) => (t.brake = 0.15))).toBeGreaterThan(0.3);
    expect(rolling(1.4, (t) => (t.brake = 0.15))).toBeLessThan(rolling(1.4, (t) => (t.brake = 1)));
  });
  it('a handbrake left on, or a brake rusted on, sings as she is dragged', () => {
    expect(rolling(1, (t) => (t.handbrake = true))).toBeGreaterThan(0.5);
    expect(rolling(1, (t) => (t.wheels[2].seized = 0.8))).toBeGreaterThan(0.5);
  });
});
