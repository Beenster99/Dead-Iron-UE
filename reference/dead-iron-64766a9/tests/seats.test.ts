import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { Simulation } from '../src/sim/simulation';
import { seatBoardable, seatLanding, seatRing } from '../src/sim/seats';
import { specOf } from '../src/sim/specs';

/**
 * THE SEAT RING (owner, 21 Nov 2026: teleport into any free seat on the map from the D-pad;
 * src/sim/seats.ts). The ring is the trucks by id, each one's driver's place then her passenger's;
 * a seat is free when nobody has it and it can be sat in. The board intents keep the same rule.
 */
const DT = 1 / 60;

function world() {
  const sim = new Simulation(['healthy', 'healthy', 'healthy'], ['ranger', 'surveyor', 'sixty']);
  sim.addPlayer('p1', 'One');
  sim.addPlayer('p2', 'Two');
  const act = (playerId: string, control: string, targetId: string): Intent => ({ playerId, targetId, control, value: 1 });
  const run = (intents: Intent[]): void => sim.step(intents, DT);
  return { sim, act, run };
}

describe('the seat ring', () => {
  it('lists a driver and a passenger place for each vehicle, but no trailer', () => {
    const { sim } = world();
    const ring = seatRing(sim.state);
    const keys = ring.map((s) => s.key);
    expect(keys).toContain('truck-1/driver');
    expect(keys).toContain('truck-1/passenger');
    expect(keys.some((k) => k.startsWith('trailer'))).toBe(false);
    // Each vehicle gives two seats (the sixty is a trailer in this world, so she gives none), in id order.
    const vehicles = Object.keys(sim.state.trucks).filter((id) => !specOf(sim.state.trucks[id]).trailer);
    expect(vehicles).toEqual(['truck-1', 'truck-2']);
    expect(ring.length).toBe(vehicles.length * 2);
    expect(keys).toEqual(['truck-1/driver', 'truck-1/passenger', 'truck-2/driver', 'truck-2/passenger']);
  });

  it('marks a taken seat as not free, and leaves the other one free', () => {
    const { sim, act, run } = world();
    run([act('p1', 'board', 'truck-1')]);
    expect(sim.state.trucks['truck-1'].driver).toBe('p1');
    const ring = seatRing(sim.state);
    expect(ring.find((s) => s.key === 'truck-1/driver')!.free).toBe(false);
    expect(ring.find((s) => s.key === 'truck-1/passenger')!.free).toBe(true);
  });

  it('seats a passenger in a free passenger place, and not a second one in a taken place', () => {
    const { sim, act, run } = world();
    run([act('p1', 'board', 'truck-1')]);
    run([act('p2', 'board', 'truck-1')]); // the driver's place is taken
    expect(sim.state.trucks['truck-1'].driver).toBe('p1');
    expect(sim.state.trucks['truck-1'].passenger).toBeNull();
    run([act('p2', 'boardPassenger', 'truck-1')]);
    expect(sim.state.trucks['truck-1'].passenger).toBe('p2');
    expect(seatRing(sim.state).find((s) => s.key === 'truck-1/passenger')!.free).toBe(false);
  });

  it('does not seat someone already in a seat somewhere else', () => {
    const { sim, act, run } = world();
    run([act('p1', 'board', 'truck-1')]);
    run([act('p1', 'boardPassenger', 'truck-2')]);
    expect(sim.state.trucks['truck-2'].passenger).toBeNull();
  });

  it('gives no seat in a trailer, under a tarpaulin, or in a cab that is tipped up', () => {
    const { sim } = world();
    const t = sim.state.trucks['truck-1'];
    expect(specOf(sim.state.trucks['truck-3']).trailer).toBeTruthy();
    expect(seatBoardable(sim.state.trucks['truck-3'], 'driver')).toBe(false);
    expect(seatBoardable({ ...t, parts: { ...t.parts, tarp: true } }, 'passenger')).toBe(false);
    // A cab that tips (the Drover's): nobody climbs in while she is tipped.
    const drover = { ...t, spec: 'drover', bonnet: [true, true] as [boolean, boolean] };
    expect(seatBoardable(drover, 'driver')).toBe(false);
    expect(seatBoardable({ ...drover, bonnet: [false, false] as [boolean, boolean] }, 'driver')).toBe(true);
  });
});

describe('where a teleport lands', () => {
  it('stands by the door, close to the truck, facing her front', () => {
    const { sim } = world();
    const t = sim.state.trucks['truck-1'];
    for (const seat of ['driver', 'passenger'] as const) {
      const { at, yaw } = seatLanding(t, seat);
      const d = Math.hypot(at[0] - t.pos[0], at[2] - t.pos[2]);
      expect(d).toBeGreaterThan(0.5);
      expect(d).toBeLessThan(5);
      expect(Number.isFinite(yaw)).toBe(true);
    }
  });
});
