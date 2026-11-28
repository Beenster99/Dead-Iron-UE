import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { groundSpeed, headRelative, launchDrone, stepDrone, type DroneEnv, type DroneEvent, type DroneInput, type DroneState } from '../src/drone/flight';

/** The drone's flight (drone/flight.ts, Workboat World's): flown here over flat ground at height 0. */
const D = CONFIG.drone;
const still: DroneInput = { fwd: 0, right: 0, up: 0, turn: 0, tilt: 0, sport: false, cine: false };
const env = (floor = 0): DroneEnv => ({ floor: () => floor, home: [0, 1.3, 0] });
function fly(s: DroneState, input: Partial<DroneInput>, seconds: number, e = env()): DroneEvent[] {
  const events: DroneEvent[] = [];
  for (let i = 0; i < seconds * 60; i++) events.push(...stepDrone(s, { ...still, ...input }, e, 1 / 60));
  return events;
}

describe('the drone', () => {
  it('holds its place when the sticks are let go', () => {
    const s = launchDrone([0, 1.3, 0], 0);
    fly(s, { fwd: 1 }, 3);
    fly(s, {}, 3);
    const at = [...s.pos];
    fly(s, {}, 2);
    expect(Math.hypot(s.pos[0] - at[0], s.pos[2] - at[2])).toBeLessThan(0.01);
    expect(groundSpeed(s)).toBeLessThan(0.01);
  });

  it('flies ahead along its heading: its speed, faster in sport, slow in cine', () => {
    const run = (extra: Partial<DroneInput>) => {
      const s = launchDrone([0, 20, 0], 0);
      fly(s, { fwd: 1, ...extra }, 6);
      expect(s.pos[2]).toBeLessThan(-10); // heading 0 is north, -z
      expect(Math.abs(s.pos[0])).toBeLessThan(0.01);
      return groundSpeed(s);
    };
    expect(run({})).toBeCloseTo(D.speedMs, 1);
    expect(run({ sport: true })).toBeCloseTo(D.sportMs, 1);
    expect(run({ cine: true })).toBeCloseTo(D.cineMs, 1);
  });

  it('turns to the right with the stick to the right', () => {
    const s = launchDrone([0, 20, 0], 0);
    fly(s, { turn: 1 }, 0.5);
    fly(s, { fwd: 1 }, 3);
    expect(s.pos[0]).toBeGreaterThan(1); // east
  });

  it('will not go into the ground, nor above its ceiling over the ground under it', () => {
    const s = launchDrone([0, 5, 0], 0);
    fly(s, { up: -1 }, 5, env(2));
    expect(s.pos[1]).toBeCloseTo(2 + D.minAltM, 5);
    fly(s, { up: 1 }, 60, env(2));
    expect(s.pos[1]).toBeCloseTo(2 + D.maxAltM, 3);
  });

  it("stops at its radio's reach, and says so once", () => {
    const s = launchDrone([0, 30, -(D.rangeM - 40)], 0);
    const events = fly(s, { fwd: 1, sport: true }, 8);
    expect(Math.hypot(s.pos[0], s.pos[2])).toBeLessThanOrEqual(D.rangeM + 1e-6);
    expect(events.filter((e) => e.type === 'range')).toHaveLength(1);
  });

  it('comes home to your hand by itself, and when its battery is flat', () => {
    const s = launchDrone([0, 1.3, 0], 0);
    fly(s, { fwd: 1, up: 1 }, 6);
    s.mode = 'home';
    expect(fly(s, {}, 20).some((e) => e.type === 'home')).toBe(true);
    const t = launchDrone([0, 1.3, 0], 0);
    fly(t, { fwd: 1 }, 2);
    t.battery = 0.5 / D.batteryS;
    const events = fly(t, { fwd: 1 }, 20);
    expect(events.map((e) => e.type)).toContain('empty');
    expect(events.map((e) => e.type)).toContain('home');
  });

  it('keeps the stick\'s forward your forward when your head is turned (VR)', () => {
    // Head turned a quarter turn to the left of the drone's heading: stick forward is the drone's left.
    const r = headRelative(1, 0, Math.PI / 2);
    expect(r.fwd).toBeCloseTo(0, 6);
    expect(r.right).toBeCloseTo(-1, 6);
  });
});
