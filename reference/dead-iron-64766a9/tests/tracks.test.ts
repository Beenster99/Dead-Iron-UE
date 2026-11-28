import { describe, expect, it } from 'vitest';
import { TRUCK_ID } from '../src/sim/simulation';
import { SPECS } from '../src/sim/specs';
import { designToWorld, newTruck } from '../src/sim/vehicle';
import { groundHeight, softnessAt } from '../src/sim/terrain';
import { DT, heading, keepLine, kmh, startEngine, worldAt } from './helpers';

/**
 * TRACKS (run 4; CONFIG.truck.track, sim/vehicle.ts): the Torridon Thane, a 55 t tank, on the
 * proving ground. Lane D (x = 90) is 340 m of hard standing; lane A (x = 0) has the soft
 * section from about z = 15 to z = -45; the field between the lanes is grass.
 */
const T = SPECS.thane;

function tank(x: number, z: number, kind = 'thane'): ReturnType<typeof worldAt> {
  const w = worldAt(x, z);
  w.sim.state.trucks[TRUCK_ID] = newTruck(TRUCK_ID, x, z, 0, 'healthy', 0, undefined, kind);
  return w;
}

/** Started, handbrake off, driven up through the gears to `gear`, held on the line x = `x`. */
function underWay(x: number, z: number, gear: number, seconds: number): ReturnType<typeof worldAt> {
  const w = tank(x, z);
  startEngine(w);
  w.set('handbrake', 0);
  w.set('throttle', 1);
  for (let g = 1; g <= gear; g++) {
    w.set('gear', g);
    w.run(g === gear ? seconds : 3, keepLine(w, x));
  }
  return w;
}

describe('a tracked vehicle', () => {
  it('is a heavy tank of her kind (about 55 t, tracks 0.61 m wide at 2.72 m centres, six road wheels a side), with no winch', () => {
    expect(T.mass).toBeGreaterThan(50000);
    expect(T.track!.stations.length).toBe(6);
    expect(T.track!.halfTrack * 2).toBeCloseTo(2.72, 6);
    expect(T.noWinch).toBe(true);
    expect(SPECS.ranger.track).toBeNull();
  });

  it('stands level on her twelve road wheels, with her weight on them', () => {
    const w = tank(90, 160);
    w.run(3);
    const t = w.truck();
    expect(t.wheels.length).toBe(12);
    expect(t.wheels.every((x) => x.contact)).toBe(true);
    const foot = designToWorld(t, [0, 0, 0]);
    expect(Math.abs(foot[1] - groundHeight(foot[0], foot[2]))).toBeLessThan(0.02);
    const nose = designToWorld(t, [0, 0, -3]);
    const tail = designToWorld(t, [0, 0, 3]);
    expect(Math.abs(nose[1] - tail[1])).toBeLessThan(0.02);
    const load = t.wheels.reduce((n, x) => n + x.load, 0);
    expect(load / (T.mass * 9.81)).toBeGreaterThan(0.98);
    expect(load / (T.mass * 9.81)).toBeLessThan(1.02);
  });

  it("all one side's road wheels turn as one: the track joins them", () => {
    const w = underWay(90, 160, 2, 4);
    w.set('steer', 0.6);
    w.run(2);
    const t = w.truck();
    for (let i = 2; i < 12; i++) expect(t.wheels[i].omega).toBe(t.wheels[i % 2].omega);
    // (And steering right, the left track runs faster than the right.)
    expect(t.wheels[0].omega).toBeGreaterThan(t.wheels[1].omega + 0.5);
  });

  it('runs straight with the steering at rest, and reaches about 48 km/h in sixth on hard standing', () => {
    const w = tank(90, 180);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('throttle', 1);
    w.set('gear', 1);
    w.run(4);
    // (Nobody steering: she has not wandered.)
    expect(Math.abs(w.truck().pos[0] - 90)).toBeLessThan(0.05);
    expect(Math.abs(heading(w.truck()))).toBeLessThan(0.005);
    for (let g = 2; g <= 6; g++) {
      w.set('gear', g);
      w.run(g === 6 ? 14 : 3.5, keepLine(w, 90));
    }
    expect(kmh(w.truck())).toBeGreaterThan(42);
    expect(kmh(w.truck())).toBeLessThan(52);
  });

  it('stops on her brakes, and stands on her handbrake', () => {
    const w = underWay(90, 160, 3, 6);
    const v = w.truck().speed;
    expect(v).toBeGreaterThan(3);
    const z0 = w.truck().pos[2];
    w.set('throttle', 0);
    w.set('gear', 0);
    w.set('brake', 1);
    w.run(4);
    expect(Math.abs(w.truck().speed)).toBeLessThan(0.05);
    // (Half a g or so: a few metres from 13 km/h.)
    expect(z0 - w.truck().pos[2]).toBeLessThan(6);
    w.set('brake', 0);
    w.set('handbrake', 1);
    w.run(1);
    expect(Math.abs(w.truck().speed)).toBeLessThan(0.02);
  });

  it('turns about her own middle in neutral: one track forward, the other back', () => {
    const w = tank(90, 160);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('steer', 1);
    w.set('throttle', 0.8);
    // (How far she has turned, added up: she goes past half a turn, where a heading wraps round.)
    let turned = 0;
    w.run(6, (x) => (turned += x.angVel[1] * DT));
    const t = w.truck();
    // (To her right: the heading falls. Over a third of a turn in six seconds, without going anywhere.)
    expect(turned).toBeLessThan(-2.2);
    expect(Math.hypot(t.pos[0] - 90, t.pos[2] - 160)).toBeLessThan(1.5);
    expect(t.wheels[0].omega).toBeGreaterThan(0.5);
    expect(t.wheels[1].omega).toBeLessThan(-0.5);
    // And at tick-over she turns slower: the difference between the tracks goes by engine speed.
    const slow = tank(90, 160);
    startEngine(slow);
    slow.set('handbrake', 0);
    slow.set('steer', 1);
    let slowly = 0;
    slow.run(6, (x) => (slowly += x.angVel[1] * DT));
    expect(slowly).toBeLessThan(-0.3);
    expect(slowly).toBeGreaterThan(turned * 0.5);
  });

  it('steers by two levers: a lever pulled slows its own track, tighter the further it comes; right back she pivots on that track (change set 220)', () => {
    /** Under way in `gear`, her left lever pulled `pull` of the way back: the radius she turns on (m) and which way. */
    const turn = (gear: number, pull: number): { radius: number; dir: number } => {
      const w = underWay(90, 170, gear, 5);
      w.set('leverL', pull);
      w.run(1.5);
      const h0 = heading(w.truck());
      let run = 0;
      w.run(2, (t) => (run += Math.abs(t.speed) * DT));
      const dh = heading(w.truck()) - h0;
      return { radius: run / Math.abs(dh), dir: Math.sign(dh) };
    };
    const half = turn(2, 0.5);
    const full = turn(2, 1);
    // (To her left: the heading rises.)
    expect(half.dir).toBe(1);
    expect(full.dir).toBe(1);
    // Half back, a wide turn; right back, about her left track (a radius of about half her track's width, as her middle goes round it).
    expect(half.radius).toBeGreaterThan(full.radius * 1.5);
    expect(full.radius).toBeLessThan(2.5);
    // The levers' state, and her steering read from them: right less left.
    const w = tank(90, 160);
    w.set('leverR', 0.4);
    w.run(DT);
    expect(w.truck().levers).toEqual([0, 0.4]);
    expect(w.truck().steer).toBeCloseTo(0.4);
    // (The keys or a stick steer her by her levers: steering left is her left lever pulled.)
    w.set('steer', -0.7);
    w.run(DT);
    expect(w.truck().levers).toEqual([0.7, 0]);
  });

  it('backing, a lever pulled swings her tail to its side, as a car backs with its wheel turned that way', () => {
    const w = tank(90, 160);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('gear', -1);
    w.set('throttle', 0.6);
    w.run(4, keepLine(w, 90));
    expect(w.truck().speed).toBeLessThan(-0.5);
    const h0 = heading(w.truck());
    w.set('steer', -1);
    w.run(3);
    // (Steering left backing: her nose goes right, the heading falls; as a car's.)
    expect(heading(w.truck()) - h0).toBeLessThan(-0.15);
  });

  it('both levers pulled back together brake her', () => {
    const w = underWay(90, 160, 3, 6);
    expect(w.truck().speed).toBeGreaterThan(3);
    const h0 = heading(w.truck());
    w.set('throttle', 0);
    w.set('gear', 0);
    w.set('leverL', 1);
    w.set('leverR', 1);
    w.run(4);
    expect(Math.abs(w.truck().speed)).toBeLessThan(0.05);
    expect(Math.abs(heading(w.truck()) - h0)).toBeLessThan(0.05);
  });

  it('for all her weight, presses soft ground no harder than a truck: she settles no deeper, and crosses the soft section', () => {
    expect(softnessAt(0, -15)).toBeGreaterThan(0.45);
    const thane = tank(0, -15);
    thane.run(3);
    const ranger = worldAt(0, -15);
    ranger.run(3);
    const sink = (w: ReturnType<typeof worldAt>): number => Math.max(...w.truck().wheels.map((x) => x.sink));
    expect(sink(thane)).toBeGreaterThan(0.005);
    expect(sink(thane)).toBeLessThan(sink(ranger));
    // Through the soft section in second gear, from the firm ground before it.
    const w = underWay(0, 40, 2, 45);
    expect(w.truck().pos[2]).toBeLessThan(-50);
  });

  it('leaves a mark as wide as her track, and turning on the spot tears the ground under the ends of her tracks', () => {
    // Straight over soft ground: pressed across the whole plate, not in the gap between the tracks.
    const w = underWay(0, 12, 1, 12);
    const dig = w.sim.dig;
    const z = -2;
    expect(w.truck().pos[2]).toBeLessThan(z - 3);
    const h = T.track!.halfTrack;
    expect(softnessAt(0, z)).toBeGreaterThan(0.4);
    expect(dig.depthAt(h, z)).toBeGreaterThan(0.01);
    expect(dig.depthAt(h - 0.24, z)).toBeGreaterThan(0.01);
    expect(dig.depthAt(h + 0.24, z)).toBeGreaterThan(0.01);
    expect(dig.depthAt(0, z)).toBe(0);
    // A turn on the spot on grass (firm ground she hardly marks rolling over it).
    const g = tank(45, 150);
    g.run(1);
    startEngine(g);
    const before = g.sim.dig.depthAt(45 - h, 150 - 2.4);
    g.set('handbrake', 0);
    g.set('steer', 1);
    g.set('throttle', 0.8);
    g.run(10);
    const t = g.truck();
    const end = designToWorld(t, [-h, 0, -2.4]);
    expect(g.sim.dig.depthAt(end[0], end[2])).toBeGreaterThan(before + 0.03);
    expect(Math.max(...t.wheels.map((x) => x.sink))).toBeGreaterThan(0.04);
  });

  it('a track left slack is thrown by a turn on the spot; done up, it stays on (run 4, H2)', () => {
    const turn = (slack: boolean): number => {
      const w = tank(90, 160);
      startEngine(w);
      if (slack) w.sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control: 'trackSlack', value: 1, args: [0] }], DT);
      w.set('handbrake', 0);
      w.set('steer', 1);
      w.set('throttle', 0.8);
      w.run(6);
      return w.truck().fit?.trackL?.faults.thrown ?? 0;
    };
    expect(turn(false)).toBe(0);
    expect(turn(true)).toBe(1);
  });

  it('with a track off, that side\'s bare road wheels settle far deeper in soft ground than on their track', () => {
    const on = tank(0, -15);
    on.run(3);
    const off = tank(0, -15);
    off.truck().fit = { trackR: { part: 'track:tank', wear: 0, faults: { thrown: 1 } } };
    off.run(3);
    const right = (w: ReturnType<typeof worldAt>): number => Math.max(...w.truck().wheels.filter((_, i) => i % 2 === 1).map((x) => x.sink));
    expect(right(off)).toBeGreaterThan(right(on) * 2);
  });

  it('has no hook to take', () => {
    const w = tank(90, 160);
    w.sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control: 'hookTake', value: 1 }], DT);
    expect(w.truck().winch.hook).toBe('home');
  });
});

describe("a tank's cooling (owner, 21 Nov 2026: a brand new tank boiled at once)", () => {
  /** Turning on the spot at full throttle: the hardest steady work she does. `water`: her coolant. */
  function pivot(water: number, seconds: number): ReturnType<typeof worldAt> {
    const w = tank(90, 160);
    w.truck().systems.coolant = water;
    startEngine(w);
    w.set('handbrake', 0);
    w.set('steer', 1);
    w.set('throttle', 1);
    w.run(seconds);
    return w;
  }

  it('sound and full, she can be worked flat out for minutes and holds at about the thermostat', () => {
    const w = pivot(1, 240);
    const t = w.truck();
    expect(t.engine.running).toBe(true);
    expect(t.systems.temp).toBeLessThan(T.cooling.thermostat[1] + 4);
    expect(t.systems.temp).toBeGreaterThan(T.cooling.thermostat[0] - 10);
    expect(t.systems.coolant).toBe(1);
  }, 120000);

  it('low on water she still boils and stops', () => {
    const w = pivot(0.15, 400);
    const t = w.truck();
    expect(t.systems.coolant).toBeLessThan(0.15);
    expect(t.engine.running).toBe(false);
  }, 120000);
});
