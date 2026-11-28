import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { anchorById, anchorPoint, softnessAt } from '../src/sim/terrain';
import { applyBiome } from '../src/world/biome';
import { hookTo, keepLine, kmh, startEngine, worldAt } from './helpers';

/**
 * Lane A's soft section runs from about z = 15 to z = -45; the bog from about z = -80 to
 * z = -118, its core round z = -100. Lane C's split strip (mud under the right-hand wheels)
 * from z = -42 to z = -78.
 */
function drive(x: number, z: number, o: { fourWD?: boolean; low?: boolean; lock?: boolean; gear?: number; throttle?: number; seconds: number }): ReturnType<typeof worldAt> {
  const w = worldAt(x, z);
  startEngine(w);
  w.set('handbrake', 0);
  w.set('fourWD', o.fourWD ? 1 : 0);
  w.set('range', o.low ? 0 : 1);
  w.set('diffLock', o.lock ? 1 : 0);
  w.set('gear', o.gear ?? 1);
  w.set('throttle', o.throttle ?? 1);
  w.run(o.seconds, keepLine(w, x));
  return w;
}

describe('the softness map', () => {
  it('is hard on the yard and the track, soft in the soft section, bog in the bog', () => {
    expect(softnessAt(0, 70)).toBeLessThan(0.05);
    expect(softnessAt(0, 35)).toBeLessThan(0.1);
    expect(softnessAt(0, -15)).toBeGreaterThan(0.45);
    expect(softnessAt(0, -15)).toBeLessThan(0.8);
    expect(softnessAt(0, -100)).toBeGreaterThan(0.85);
    // Lane C: mud under the right-hand wheels only.
    expect(softnessAt(-40.95, -60)).toBeLessThan(0.15);
    expect(softnessAt(-39.05, -60)).toBeGreaterThan(0.5);
  });
});

describe('sinkage', () => {
  it('a wheel standing on soft ground settles in; on hard ground it does not', () => {
    const soft = worldAt(0, -15);
    soft.run(5);
    for (const wheel of soft.truck().wheels) {
      expect(wheel.sink).toBeGreaterThan(0.04);
      expect(wheel.sink).toBeLessThan(0.2);
    }
    const hard = worldAt(90, 0);
    hard.run(5);
    for (const wheel of hard.truck().wheels) expect(wheel.sink).toBeLessThan(0.005);
  });

  it('grows while a wheel spins in place, and comes back as she rolls on', () => {
    // Rear-wheel drive into the soft section: she bogs with a rear wheel spinning.
    const w = drive(0, 40, { gear: 2, seconds: 45 });
    const t = w.truck();
    const settled = CONFIG.truck.mud.staticSink * 0.7;
    const spinning = t.wheels[2].slip > t.wheels[3].slip ? 2 : 3;
    expect(t.wheels[spinning].slip).toBeGreaterThan(1);
    expect(t.wheels[spinning].sink).toBeGreaterThan(settled * 1.5);
    const dug = t.wheels[spinning].sink;
    // Four-wheel drive, low range: she pulls out, and the wheel rides up again.
    w.set('fourWD', 1);
    w.set('range', 0);
    w.set('gear', 1);
    w.run(12, keepLine(w, 0));
    expect(kmh(w.truck())).toBeGreaterThan(2);
    expect(w.truck().wheels[spinning].sink).toBeLessThan(dug * 0.7);
  });
});

describe('the soft section (lane A)', () => {
  it('stops her in rear-wheel drive: one wheel spins on the open differential, the other stands', () => {
    const w = drive(0, 40, { gear: 2, seconds: 60 });
    const t = w.truck();
    expect(t.pos[2]).toBeGreaterThan(-40);
    expect(Math.abs(kmh(t))).toBeLessThan(1);
    const [fast, slow] = [Math.max(t.wheels[2].omega, t.wheels[3].omega), Math.min(t.wheels[2].omega, t.wheels[3].omega)];
    expect(fast).toBeGreaterThan(5);
    expect(Math.abs(slow)).toBeLessThan(1);
    // The engine is still running: this is stuck, not stalled.
    expect(t.engine.running).toBe(true);
  });

  it('lets her through in four-wheel drive and low range, at walking pace', () => {
    let fastest = 0;
    const w = worldAt(0, 40);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('fourWD', 1);
    w.set('range', 0);
    w.set('gear', 2);
    w.set('throttle', 1);
    w.run(65, (t) => {
      keepLine(w, 0)(t);
      if (t.pos[2] < 10 && t.pos[2] > -40) fastest = Math.max(fastest, kmh(t));
    });
    expect(w.truck().pos[2]).toBeLessThan(-50);
    expect(fastest).toBeLessThan(8);
  });

  it('labours the engine: more fuel for the same gear than on the hard track', () => {
    const w = worldAt(0, 45);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('fourWD', 1);
    w.set('range', 0);
    // (Third in low on her five-speed box goes as second did on the four-speed.)
    w.set('gear', 3);
    w.set('throttle', 1);
    let hard = 0;
    let soft = 0;
    w.run(40, (t) => {
      keepLine(w, 0)(t);
      if (t.pos[2] < 35 && t.pos[2] > 25) hard = Math.max(hard, t.engine.fuel);
      if (t.pos[2] < 0 && t.pos[2] > -30) soft = Math.max(soft, t.engine.fuel);
    });
    expect(soft).toBeGreaterThan(hard + 0.2);
  });
});

describe('the bog (lane A)', () => {
  it('cannot be crossed in high range and rear-wheel drive', () => {
    for (const gear of [1, 2]) {
      const w = drive(0, -62, { gear, seconds: 90 });
      // Not even to its core.
      expect(w.truck().pos[2]).toBeGreaterThan(-95);
    }
  });

  it('cannot be rushed either: flat out in third from the hard track, she is stopped in it', () => {
    const w = worldAt(0, -50);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('fourWD', 1);
    for (const g of [1, 2, 3]) {
      w.set('gear', g);
      w.set('throttle', 1);
      w.run(g === 3 ? 60 : 2, keepLine(w, 0));
    }
    expect(w.truck().pos[2]).toBeGreaterThan(-116);
    expect(Math.abs(kmh(w.truck()))).toBeLessThan(1.5);
  });

  it('beds her down even in four-wheel drive, low range and with the differential locked', () => {
    const w = drive(0, -62, { fourWD: true, low: true, lock: true, gear: 1, seconds: 120 });
    const t = w.truck();
    // Well into it, but not out of the far side (z = -118).
    expect(t.pos[2]).toBeLessThan(-90);
    expect(t.pos[2]).toBeGreaterThan(-112);
    expect(Math.abs(kmh(t))).toBeLessThan(0.6);
    // Dug in: the spinning wheels are down to their axles' worth.
    expect(Math.max(...t.wheels.map((x) => x.sink))).toBeGreaterThan(0.3);
  });

  it('the differential lock gets her further than open differentials do', () => {
    const open = drive(0, -62, { fourWD: true, low: true, gear: 1, seconds: 90 });
    const locked = drive(0, -62, { fourWD: true, low: true, lock: true, gear: 1, seconds: 90 });
    expect(locked.truck().pos[2]).toBeLessThan(open.truck().pos[2] - 1.5);
  });
});

describe('split grip (lane C): mud under the right-hand wheels only', () => {
  it('open differential: the wheel in the mud spins and she stops', () => {
    const w = drive(-40, -30, { gear: 1, throttle: 0.6, seconds: 60 });
    const t = w.truck();
    expect(t.pos[2]).toBeGreaterThan(-78);
    expect(Math.abs(kmh(t))).toBeLessThan(0.8);
    // Rear right (in the mud) spins; rear left (on the hard) stands.
    expect(t.wheels[3].omega).toBeGreaterThan(3);
    expect(Math.abs(t.wheels[2].omega)).toBeLessThan(0.6);
  });

  it('differential lock: both rear wheels turn together and she drives out', () => {
    const w = drive(-40, -30, { lock: true, gear: 1, throttle: 0.6, seconds: 60 });
    const t = w.truck();
    expect(t.pos[2]).toBeLessThan(-82);
    expect(t.wheels[2].omega).toBeCloseTo(t.wheels[3].omega, 2);
  });

  it('stuck and dug in on the open differential, the lock alone gives more pull, and the lock with four-wheel drive recovers her', () => {
    const w = drive(-40, -30, { gear: 1, throttle: 0.6, seconds: 50 });
    const stuckAt = w.truck().pos[2];
    expect(Math.abs(kmh(w.truck()))).toBeLessThan(0.8);
    w.set('diffLock', 1);
    w.run(6, keepLine(w, -40));
    // Locked, the wheel on the hard drives too: the clutch carries more than it could before.
    expect(w.truck().wheels[2].omega).toBeCloseTo(w.truck().wheels[3].omega, 2);
    w.set('fourWD', 1);
    w.run(40, keepLine(w, -40));
    expect(w.truck().pos[2]).toBeLessThan(stuckAt - 8);
  });

  it('stuck and dug in, the lock and the winch (to the post beyond the strip) recover her', () => {
    const w = drive(-40, -30, { gear: 1, throttle: 0.6, seconds: 50 });
    const stuckAt = w.truck().pos[2];
    expect(Math.abs(kmh(w.truck()))).toBeLessThan(0.8);
    w.set('throttle', 0);
    w.run(1);
    hookTo(w, 'post-6', anchorPoint(anchorById('post-6')!));
    expect(w.truck().winch.hook).toBe('anchored');
    w.set('diffLock', 1);
    w.set('handThrottle', 0.5);
    w.set('winch', 1);
    w.run(45);
    expect(w.truck().pos[2]).toBeLessThan(stuckAt - 6);
  });
});

describe('snow (the snowy mountain\'s settings on the same soft ground)', () => {
  it('is lighter going than mud: in low range and four-wheel drive she keeps her speed across it, and even rear-wheel drive gets further than it does in mud', () => {
    const careful = (): number => kmh(drive(0, 10, { fourWD: true, low: true, gear: 2, throttle: 0.7, seconds: 30 }).truck());
    const rearOnly = (): number => drive(0, 10, { gear: 1, throttle: 0.8, seconds: 45 }).truck().pos[2];
    const mud = { speed: careful(), z: rearOnly() };
    applyBiome('snow');
    let snow: typeof mud;
    try {
      snow = { speed: careful(), z: rearOnly() };
    } finally {
      applyBiome('forest');
    }
    expect(snow.speed).toBeGreaterThan(4);
    expect(snow.speed).toBeGreaterThanOrEqual(mud.speed - 0.2);
    expect(snow.z).toBeLessThan(mud.z - 2); // further north in the same time
  });
});
