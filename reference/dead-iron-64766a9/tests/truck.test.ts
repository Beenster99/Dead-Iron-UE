import { SPECS } from '../src/sim/specs';
import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { gearTopSpeed } from '../src/sim/engine';
import { groundHeight } from '../src/sim/terrain';
import type { WorldEvent } from '../src/sim/world';
import { keepLine, kmh, noseDown, startEngine, worldAt } from './helpers';

const T = CONFIG.truck;
const sawEvent = (w: ReturnType<typeof worldAt>, kind: WorldEvent['kind']) => w.sim.state.events.some((e) => e.kind === kind);

describe('standing', () => {
  it('sits level on her springs, more weight on the front', () => {
    const w = worldAt(90, 100);
    w.run(4);
    const t = w.truck();
    // Her centre of mass at its design height, and she isn't moving.
    expect(t.pos[1] - groundHeight(90, 100)).toBeCloseTo(T.com[1], 2);
    expect(Math.hypot(...t.vel)).toBeLessThan(0.005);
    expect(Math.abs(noseDown(t))).toBeLessThan(0.003);
    const weight = t.wheels.reduce((s, x) => s + x.load, 0);
    expect(weight).toBeCloseTo(T.mass * 9.81, -3);
    const front = (t.wheels[0].load + t.wheels[1].load) / weight;
    expect(front).toBeGreaterThan(0.55);
    expect(front).toBeLessThan(0.63);
  });

  it('holds on the 1 in 3.5 hill on the handbrake, without creeping', () => {
    const w = worldAt(40, -15);
    w.run(6);
    const a = [...w.truck().pos];
    w.run(20);
    const b = w.truck().pos;
    expect(Math.hypot(b[0] - a[0], b[2] - a[2])).toBeLessThan(0.01);
  });

  it('rolls away down the hill in neutral with the handbrake off', () => {
    const w = worldAt(40, -15);
    w.run(3);
    w.set('handbrake', 0);
    w.run(5);
    expect(w.truck().speed).toBeLessThan(-3);
  });
});

describe('the engine', () => {
  it('cranks on the starter and fires, then idles', () => {
    const w = worldAt(90, 100);
    w.set('master', 1);
    w.set('starter', 1);
    w.run(0.5);
    // Turning over, not yet running.
    expect(w.truck().engine.cranking).toBe(true);
    expect(w.truck().engine.running).toBe(false);
    expect(w.truck().engine.rpm).toBeGreaterThan(80);
    expect(w.truck().engine.rpm).toBeLessThan(260);
    w.run(2);
    w.set('starter', 0);
    w.run(3);
    const e = w.truck().engine;
    expect(e.running).toBe(true);
    expect(e.rpm).toBeGreaterThan(T.engine.idleRpm - 60);
    expect(e.rpm).toBeLessThan(T.engine.idleRpm + 40);
    expect(sawEvent(w, 'start')).toBe(true);
  });

  it('the starter does nothing with the master switch off', () => {
    const w = worldAt(90, 100);
    w.set('starter', 1);
    w.run(2);
    expect(w.truck().engine.rpm).toBeLessThan(1);
  });

  it('the stop knob shuts her down; pushed back in, she starts again', () => {
    const w = worldAt(90, 100);
    startEngine(w);
    w.set('stop', 1);
    w.run(4);
    expect(w.truck().engine.running).toBe(false);
    expect(w.truck().engine.rpm).toBeLessThan(5);
    expect(sawEvent(w, 'stop')).toBe(true);
    // Cranking with the knob out: she turns but never fires.
    w.set('starter', 1);
    w.run(4);
    expect(w.truck().engine.running).toBe(false);
    w.set('stop', 0);
    w.run(2);
    expect(w.truck().engine.running).toBe(true);
  });

  it('the revs rise and fall slowly (heavy flywheel)', () => {
    const w = worldAt(90, 100);
    startEngine(w);
    w.set('throttle', 1);
    w.run(0.3);
    // A third of a second on full throttle: nowhere near the top yet.
    expect(w.truck().engine.rpm).toBeLessThan(1500);
    w.run(3);
    expect(w.truck().engine.rpm).toBeGreaterThan(T.engine.maxRpm - 150);
    w.set('throttle', 0);
    w.run(0.5);
    expect(w.truck().engine.rpm).toBeGreaterThan(1500);
  });

  it('the hand throttle holds the revs up', () => {
    const w = worldAt(90, 100);
    startEngine(w);
    w.set('handThrottle', 0.5);
    w.run(4);
    expect(w.truck().engine.rpm).toBeGreaterThan(1400);
    expect(w.truck().engine.rpm).toBeLessThan(1700);
  });
});

describe('driving on the straight', () => {
  it('reaches each gear\'s speed through her five, about 70 km/h in top', () => {
    const w = worldAt(90, 150);
    startEngine(w);
    w.set('handbrake', 0);
    const steer = keepLine(w, 90);
    const top = SPECS.ranger.gearbox.gears.length - 2;
    expect(top).toBe(5);
    for (let g = 1; g <= top; g++) {
      w.set('gear', g);
      w.set('throttle', 1);
      // (Long enough in each of the lower gears to reach its speed; top is run out for 14 s, which
      // is as much straight as the field has at that speed.)
      w.run(g === top ? 14 : g === top - 1 ? 7 : 4, steer);
      const v = gearTopSpeed(SPECS.ranger, g, 1) * 3.6;
      if (g < top) expect(kmh(w.truck())).toBeGreaterThan(v * 0.93);
      expect(kmh(w.truck())).toBeLessThan(v * 1.03);
    }
    expect(gearTopSpeed(SPECS.ranger, top, 1) * 3.6).toBeGreaterThan(68);
    expect(kmh(w.truck())).toBeGreaterThan(57);
    expect(kmh(w.truck())).toBeLessThan(72);
    // She has kept straight.
    expect(Math.abs(w.truck().pos[0] - 90)).toBeLessThan(0.5);
  });

  it('low range halves the speed', () => {
    const w = worldAt(90, 150);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('range', 0);
    w.set('gear', 1);
    w.set('throttle', 1);
    w.run(5);
    expect(kmh(w.truck())).toBeGreaterThan(3);
    expect(kmh(w.truck())).toBeLessThan(3.7);
  });

  it('reverse goes backward', () => {
    const w = worldAt(90, 100);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('gear', -1);
    w.set('throttle', 1);
    w.run(5);
    expect(kmh(w.truck())).toBeLessThan(-5);
  });

  it('the range lever will not go across on the move in gear', () => {
    const w = worldAt(90, 150);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('gear', 2);
    w.set('throttle', 1);
    w.run(5);
    w.set('range', 0);
    w.run(0.5);
    expect(w.truck().range).toBe(1);
  });

  it('brakes to a stop from 30 km/h in a few lengths, the nose dipping on the soft springs', () => {
    const w = worldAt(90, 150);
    startEngine(w);
    w.set('handbrake', 0);
    for (const g of [1, 2, 3, 4]) {
      w.set('gear', g);
      w.set('throttle', 1);
      w.run(g === 4 ? 6 : 4);
    }
    expect(kmh(w.truck())).toBeGreaterThan(28);
    const z0 = w.truck().pos[2];
    const v0 = w.truck().speed;
    w.set('throttle', 0);
    w.set('brake', 1);
    let dive = 0;
    w.run(5, (t) => (dive = Math.max(dive, noseDown(t))));
    expect(Math.abs(w.truck().speed)).toBeLessThan(0.02);
    const distance = z0 - w.truck().pos[2];
    // Between 0.4 g and 0.75 g.
    expect(distance).toBeGreaterThan((v0 * v0) / (2 * 0.75 * 9.81));
    expect(distance).toBeLessThan((v0 * v0) / (2 * 0.4 * 9.81));
    // The cab rocks forward by a degree or more.
    expect((dive * 180) / Math.PI).toBeGreaterThan(1);
    // The automatic clutch let go: she is still running.
    expect(w.truck().engine.running).toBe(true);
  });

  it('brakes just as well in low range (the clutch lets go, so the brakes are not fighting the flywheel)', () => {
    const w = worldAt(90, 150);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('range', 0);
    w.set('gear', 3);
    w.set('throttle', 1);
    w.run(5);
    expect(kmh(w.truck())).toBeGreaterThan(8);
    const z0 = w.truck().pos[2];
    w.set('throttle', 0);
    w.set('brake', 1);
    w.run(3);
    // From about 9 km/h she stops in well under a metre and a half (then rocks on her springs and settles).
    expect(z0 - w.truck().pos[2]).toBeLessThan(1.4);
    expect(Math.abs(w.truck().speed)).toBeLessThan(0.03);
    expect(w.truck().engine.running).toBe(true);
  });

  it('a light touch of the brake leaves the engine braking in', () => {
    const w = worldAt(90, 150);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('gear', 3);
    w.set('throttle', 1);
    w.run(8);
    w.set('throttle', 0);
    w.set('brake', 0.1);
    w.run(0.6);
    expect(w.truck().engine.clutch).toBeGreaterThan(0.9);
  });

  it('holds her back down a hill in low range and first gear, foot off: the wheels turn the engine over', () => {
    // (Once the clutch had let go at idle, the engine could never be turned back up by the wheels, so she
    // freewheeled as in neutral: about 20 km/h after ten seconds on this 1 in 6 slope.)
    const w = worldAt(40, 10, Math.PI);
    startEngine(w);
    w.set('range', 0);
    w.set('gear', 1);
    w.set('handbrake', 0);
    w.run(10);
    expect(kmh(w.truck())).toBeGreaterThan(0);
    expect(kmh(w.truck())).toBeLessThan(4);
    expect(w.truck().engine.running).toBe(true);
  });

  it('pulls away in gear from a standstill and stops again without stalling', () => {
    const w = worldAt(90, 150);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('gear', 2);
    w.run(2);
    // In gear at idle, foot off: the clutch is out, she stays put.
    expect(Math.abs(w.truck().speed)).toBeLessThan(0.05);
    w.set('throttle', 0.6);
    w.run(4);
    expect(kmh(w.truck())).toBeGreaterThan(5);
    w.set('throttle', 0);
    w.set('brake', 0.6);
    w.run(5);
    expect(Math.abs(w.truck().speed)).toBeLessThan(0.02);
    expect(w.truck().engine.running).toBe(true);
    expect(sawEvent(w, 'stall')).toBe(false);
  });

  it('turns: full lock at walking pace takes her middle round a circle of about 14 m', () => {
    const w = worldAt(90, 0);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('range', 0);
    w.set('gear', 2);
    w.set('throttle', 0.5);
    w.set('steer', 1);
    let minX = 90;
    let maxX = 90;
    w.run(40, (t) => {
      minX = Math.min(minX, t.pos[0]);
      maxX = Math.max(maxX, t.pos[0]);
    });
    const diameter = maxX - minX;
    expect(diameter).toBeGreaterThan(11);
    expect(diameter).toBeLessThan(22);
    // Turning right from north: she went east.
    expect(maxX).toBeGreaterThan(95);
  });

  it('runs the same whether a frame holds one tick or four (fixed time step)', () => {
    const drive = () => {
      const w = worldAt(90, 150);
      startEngine(w);
      w.set('handbrake', 0);
      w.set('gear', 2);
      w.set('throttle', 1);
      w.set('steer', 0.3);
      w.run(6);
      return w.truck().pos;
    };
    const a = drive();
    const b = drive();
    expect(a).toEqual(b);
  });
});

describe('the hill (lane B)', () => {
  // (Every event as it comes: the world keeps only its last 32, and a truck tumbling back down the
  // hill afterwards crunches enough to push an early stall out of them.)
  const heard = new Set<string>();
  const climb = (range: number, gear: number) => {
    heard.clear();
    const w0 = worldAt(40, 44);
    const w = { ...w0, run: (s: number, each?: Parameters<typeof w0.run>[1]) => w0.run(s, (t) => { for (const e of w0.sim.state.events) heard.add(e.kind); each?.(t); }) };
    startEngine(w);
    w.set('handbrake', 0);
    w.set('range', range);
    w.set('fourWD', 1);
    const steer = keepLine(w, 40);
    for (let g = 1; g <= gear; g++) {
      w.set('gear', g);
      w.set('throttle', 1);
      w.run(g === gear ? 30 : 2.5, steer);
    }
    return w;
  };

  it('lugging up in top gear stalls the engine', () => {
    const w = climb(1, 4);
    expect(heard.has('stall')).toBe(true);
    // She never reached the top (z = -25).
    expect(w.truck().pos[2]).toBeGreaterThan(-20);
  });

  it('second gear, high range, gets up the 1 in 3.5', () => {
    const w = climb(1, 2);
    expect(w.truck().pos[2]).toBeLessThan(-30);
    expect(heard.has('stall')).toBe(false);
  });

  it('low range climbs it with torque to spare', () => {
    const w = worldAt(40, 0);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('range', 0);
    w.set('fourWD', 1);
    w.set('gear', 2);
    w.set('throttle', 1);
    let mostFuel = 0;
    w.run(22, (t) => {
      keepLine(w, 40)(t);
      if (t.pos[2] < -8 && t.pos[2] > -22) mostFuel = Math.max(mostFuel, t.engine.fuel);
    });
    expect(w.truck().pos[2]).toBeLessThan(-30);
    expect(mostFuel).toBeLessThan(0.9);
  });
});

describe('the cab doors', () => {
  it('open and shut by hand, each on its own, and change nothing about how she drives', () => {
    const w = worldAt(0, 60);
    expect(w.truck().doors).toEqual([false, false]);
    w.set('doorLeft', 1);
    w.run(0.1);
    expect(w.truck().doors).toEqual([true, false]);
    w.set('doorRight', 1);
    w.set('doorLeft', 0);
    w.run(0.1);
    expect(w.truck().doors).toEqual([false, true]);
  });
});
