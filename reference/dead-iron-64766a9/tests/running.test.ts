import { describe, expect, it } from 'vitest';
import { faultIn, partIn } from '../src/sim/catalogue';
import { mechanicHint } from '../src/sim/hints';
import { canTakeOff, placeOf, placesOf } from '../src/sim/parts';
import { Simulation, TRUCK_ID } from '../src/sim/simulation';
import { SPECS, POWERED } from '../src/sim/specs';
import { newTruck } from '../src/sim/vehicle';
import type { TruckState } from '../src/sim/world';

/**
 * THE RUNNING GEAR (run 2, P5): road wheels that come off, the jack that lets them, a wheel off
 * her leaving her corner on its brake drum, a spare of her size off another truck, a jammed gear
 * selector. (The faults themselves, their symptoms and fixes: tests/faultModel.test.ts.)
 */
const DT = 1 / 60;

function yard(kinds: string[]): { sim: Simulation; trucks: TruckState[]; go: (truck: string, control: string, value: number, extra?: object) => void; run: (s: number) => void } {
  const sim = new Simulation(kinds.map(() => 'healthy'), kinds);
  sim.addPlayer('p', 'T');
  Object.assign(sim.state.items.spanner, { place: 'held', holder: 'p', hand: 1 });
  const go = (truck: string, control: string, value: number, extra: object = {}) => sim.step([{ playerId: 'p', targetId: truck, control, value, ...extra }], DT);
  const run = (s: number) => {
    for (let i = 0; i < Math.round(s / DT); i++) sim.step([], DT);
  };
  run(1);
  return { sim, trucks: kinds.map((_, i) => sim.state.trucks[`truck-${i + 1}`]), go, run };
}

/** A jack under wheel `k` of a truck (into the player's hand first). Returns its id. */
function jackUnder(w: ReturnType<typeof yard>, t: TruckState, k: number, id = 'jack#1'): string {
  w.sim.state.items[id] = { id, kind: 'jack', place: 'held', holder: 'p', hand: 0, amount: 0, on: null };
  w.go(t.id, 'jackOn', k, { ref: id });
  return id;
}
const pumpJack = (w: ReturnType<typeof yard>, t: TruckState, k: number, seconds: number, up = true): void => {
  for (let i = 0; i < Math.round(seconds / DT); i++) w.go(t.id, 'jack', (up ? 1 : -1) * DT, { args: [k] });
};
const nuts = (w: ReturnType<typeof yard>, t: TruckState, k: number, out: boolean): void => {
  const n = placeOf(t.spec, `wheel${k}`)!.bolts.length;
  for (let i = 0; i < n; i++) w.go(t.id, 'bolt', i, { ref: `wheel${k}`, args: [out ? 1 : 0] });
};

describe('road wheels as parts', () => {
  it('every kind has a place for each of her wheels, its nuts on the hub, in her slots', () => {
    for (const kind of POWERED) {
      const t = newTruck('t', 0, 0, 0, 'healthy', 0, undefined, kind);
      const wheels = placesOf(kind).filter((p) => p.drawn === 'wheel');
      // (A tracked kind's road wheels do not come off: no jack lifts her.)
      expect(wheels.length, kind).toBe(SPECS[kind].track ? 0 : t.wheels.length);
      for (const p of wheels) {
        expect(p.bolts.length, `${kind} ${p.id}`).toBeGreaterThanOrEqual(4);
        expect(partIn(t, p.id)?.part).toMatch(/^wheel:/);
      }
    }
  });

  it('a jack under an axle end lifts that corner until the wheel carries nothing; the wheel comes off only then', () => {
    const w = yard(['ranger']);
    const [t] = w.trucks;
    nuts(w, t, 2, true);
    // (Nuts out, but she stands on it: it does not come off.)
    expect(canTakeOff(t, 'wheel2', w.sim.state)).toBe(false);
    jackUnder(w, t, 2);
    pumpJack(w, t, 2, 3);
    w.run(0.5);
    expect(t.wheels[2].load).toBeLessThan(200);
    expect(t.wheels[0].load, 'the others still carry her').toBeGreaterThan(1000);
    expect(canTakeOff(t, 'wheel2', w.sim.state)).toBe(true);
    w.go(t.id, 'partOff', 1, { ref: 'wheel2' });
    expect(t.gone).toContain('wheel2');
    // The jack holds her up: she stands where she was.
    const y = t.pos[1];
    w.run(2);
    expect(Math.abs(t.pos[1] - y)).toBeLessThan(0.01);
  });

  it('let down with her wheel off, her corner comes down on its brake drum, which drags', () => {
    const w = yard(['ranger', 'ranger']);
    const [t, u] = w.trucks;
    jackUnder(w, t, 2);
    nuts(w, t, 2, true);
    pumpJack(w, t, 2, 3);
    w.run(0.5);
    w.go(t.id, 'partOff', 1, { ref: 'wheel2' });
    const y = t.pos[1];
    pumpJack(w, t, 2, 6, false);
    w.run(2);
    expect(y - t.pos[1], 'she drops').toBeGreaterThan(0.03);
    // Towed, she skids on the drum: far harder to pull than her sister on four wheels.
    const pull = (truck: TruckState): number => {
      truck.handbrake = false;
      for (let i = 0; i < 120; i++) {
        truck.vel = [0, truck.vel[1], -1];
        w.sim.step([], DT);
      }
      return Math.abs(truck.wheels[2].omega);
    };
    expect(pull(t), 'the drum does not turn').toBeLessThan(0.01);
    expect(pull(u)).toBeGreaterThan(1);
  });

  it('a spare of her size goes on any truck of that size, off another one; not a light wheel on a heavy truck', () => {
    const w = yard(['ranger', 'drover', 'scout']);
    const [ranger, drover, scout] = w.trucks;
    // The Ranger's rear left off, with its tyre half down.
    ranger.wheels[2].pressure = 0.5;
    jackUnder(w, ranger, 2, 'j1');
    nuts(w, ranger, 2, true);
    pumpJack(w, ranger, 2, 3);
    w.run(0.5);
    w.go(ranger.id, 'partOff', 1, { ref: 'wheel2' });
    const wheel = Object.values(w.sim.state.parts).find((p) => p.place === 'wheel2')!;
    expect(wheel.fit).toMatchObject({ part: 'wheel:heavy', faults: { low: 0.5 } });
    // The Drover's front right off, and the Ranger's wheel onto her.
    jackUnder(w, drover, 1, 'j2');
    nuts(w, drover, 1, true);
    pumpJack(w, drover, 1, 4);
    w.run(0.5);
    w.go(drover.id, 'partOff', 0, { ref: 'wheel1' });
    const theirs = Object.values(w.sim.state.parts).find((p) => p.place === 'wheel1')!;
    // (Not to her rear left: a wheel goes where it came off. Her front right is the same size.)
    wheel.place = 'wheel1';
    w.go(drover.id, 'partFit', 0, { ref: wheel.id });
    expect(drover.gone).not.toContain('wheel1');
    expect(drover.wheels[1].pressure, 'its tyre as far down as it was').toBeCloseTo(0.5, 5);
    // The Drover's onto the Scout: no (heavy on a light truck).
    jackUnder(w, scout, 1, 'j3');
    nuts(w, scout, 1, true);
    pumpJack(w, scout, 1, 4);
    w.run(0.5);
    w.go(scout.id, 'partOff', 0, { ref: 'wheel1' });
    w.go(scout.id, 'partTake', 1, { ref: theirs.id });
    w.go(scout.id, 'partFit', 1, { ref: theirs.id });
    expect(scout.gone).toContain('wheel1');
  });

  it('the jack comes away only once it is let down', () => {
    const w = yard(['ranger']);
    const [t] = w.trucks;
    const id = jackUnder(w, t, 0);
    pumpJack(w, t, 0, 2);
    w.go(t.id, 'itemTake', 1, { ref: id });
    expect(w.sim.state.items[id].place).toBe('fitted');
    pumpJack(w, t, 0, 4, false);
    w.go(t.id, 'itemTake', 1, { ref: id });
    expect(w.sim.state.items[id].place).toBe('held');
    expect(t.jacks?.[0]).toBeUndefined();
  });

  it('every kind carries a jack', () => {
    // (All but a tracked kind: no jack lifts a tank.)
    const kinds = POWERED.filter((k) => !SPECS[k].track);
    const w = yard(kinds);
    for (const t of w.trucks) expect(Object.values(w.sim.state.items).some((i) => i.kind === 'jack' && i.stow === t.id), t.spec).toBe(true);
  });
});

describe('the mechanic and the running gear', () => {
  it('names a wheel off, a missing tyre, a broken wheel, a perished tyre and a jammed selector', () => {
    const cases: [string, (t: TruckState) => void, RegExp][] = [
      ['off', (t) => t.gone.push('wheel3'), /wheel is off her/],
      ['noTyre', (t) => ((t.fit ??= {}).wheel1 = { part: 'wheel:heavy', wear: 0, faults: { noTyre: 1 } }), /no tyre/],
      ['broken', (t) => ((t.fit ??= {}).wheel0 = { part: 'wheel:heavy', wear: 0, faults: { broken: 1 } }), /broken/],
      ['perished', (t) => (((t.fit ??= {}).wheel2 = { part: 'wheel:heavy', wear: 0, faults: { perished: 1 } }), (t.wheels[2].pressure = 0.6)), /perished/],
      ['selector', (t) => ((t.fit ??= {}).gearbox = { part: 'gearbox:heavy', wear: 0, faults: { jammed: 1 } }), /gear lever/],
    ];
    for (const [name, deal, words] of cases) {
      const sim = new Simulation('healthy');
      const t = sim.state.trucks[TRUCK_ID];
      deal(t);
      expect(mechanicHint(t, sim.state).notice, name).toMatch(words);
    }
  });

  it('penetrating oil makes a jammed selector free far sooner', () => {
    const tries = (oil: boolean): number => {
      const sim = new Simulation('healthy');
      const t = sim.state.trucks[TRUCK_ID];
      (t.fit ??= {}).gearbox = { part: 'gearbox:heavy', wear: 0, faults: { jammed: 1 } };
      if (oil) sim.step([{ playerId: 'p', targetId: TRUCK_ID, control: 'selectorOil', value: 1 }], DT);
      let n = 0;
      while (faultIn(t, 'gearbox', 'jammed') > 0 && n < 200) {
        sim.step([{ playerId: 'p', targetId: TRUCK_ID, control: 'gear', value: 1 }], DT);
        n++;
      }
      return n;
    };
    expect(tries(true)).toBeLessThan(8);
    expect(tries(false)).toBeGreaterThan(30);
  });
});

describe('a jack from the shelves (owner, 21 Nov 2026: "I couldn\'t figure out how to get a jack")', () => {
  it('the shelves sell one, and it lifts a truck as her own does', () => {
    const w = yard(['ranger']);
    const t = w.trucks[0];
    w.sim.state.rewards!.total = 1000;
    w.sim.step([{ playerId: 'p', targetId: '', control: 'itemNew', value: 0, ref: 'jack' }], DT);
    const jack = Object.values(w.sim.state.items).find((i) => i.kind === 'jack' && i.shelf && i.holder === 'p');
    expect(jack, 'a jack in the hand').toBeTruthy();
    expect(w.sim.state.rewards!.total).toBe(1000 - 40);
    w.go(t.id, 'jackOn', 0, { ref: jack!.id });
    expect(t.jacks?.[0]).toBeDefined();
    pumpJack(w, t, 0, 20);
    w.run(1);
    expect(t.wheels[0].contact, 'the wheel off the ground').toBe(false);
  });
});
