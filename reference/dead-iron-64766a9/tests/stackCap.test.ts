import { describe, expect, it } from 'vitest';
import { SPECS } from '../src/sim/specs';
import type { TruckState } from '../src/sim/world';
import { capFlow, stepCap, type CapState } from '../src/view/stackCap';

/**
 * THE RAIN CAP ON THE STACK (owner, 23 Nov 2026: "as you accelerate and air comes out the exhaust, it
 * goes up and it goes down when it's ticking over"): lifted by the gas the engine blows, from her
 * revs, fuel and each cylinder's puff (view/stackCap.ts).
 */
const T = SPECS.ranger;
const C = T.stackCap!;

/** The flap over `seconds` at these revs and fuel: its largest and its average angle (degrees). */
function run(rpm: number, fuel: number, running = true, seconds = 4, frame = 1 / 72): { most: number; mean: number } {
  const engine = { rpm, fuel, running, injecting: running, turbo: 0, phase: 0 };
  const t = { engine } as unknown as TruckState;
  const s: CapState = { a: 0, w: 0 };
  const dt = frame;
  let most = 0;
  let sum = 0;
  let n = 0;
  for (let k = 0; k < seconds / dt; k++) {
    stepCap(C, s, capFlow(C, T, t), dt);
    engine.phase += (rpm / 60) * (T.engine.cylinders / 2) * dt;
    if (k * dt > 1) {
      most = Math.max(most, s.a);
      sum += s.a;
      n++;
    }
  }
  return { most: (most * 180) / Math.PI, mean: ((sum / n) * 180) / Math.PI };
}

describe('the rain cap on the stack', () => {
  it('lies shut with the engine stopped', () => {
    expect(run(0, 0, false).most).toBe(0);
  });

  it('at tick-over it rattles: lifted a little by the puffs, never far open', () => {
    const idle = run(T.engine.idleRpm, 0.12);
    expect(idle.most).toBeGreaterThan(1);
    expect(idle.most).toBeLessThan(30);
  });

  it('revved hard it stands up in the stream, and higher the harder she works', () => {
    const light = run(2200, 0.25);
    const hard = run(2500, 1);
    expect(hard.mean).toBeGreaterThan(45);
    expect(hard.mean).toBeGreaterThan(light.mean);
    expect(light.mean).toBeGreaterThan(run(T.engine.idleRpm, 0.12).mean);
  });

  it('the same whatever the frame rate: the puffs are worked through within a frame, not sampled at it', () => {
    for (const frame of [1 / 90, 1 / 30, 1 / 10]) {
      expect(run(T.engine.idleRpm, 0.12, true, 4, frame).most, `idle at ${Math.round(1 / frame)} a second`).toBeLessThan(30);
      expect(run(2500, 1, true, 4, frame).mean, `revved at ${Math.round(1 / frame)} a second`).toBeGreaterThan(45);
    }
  });
});
