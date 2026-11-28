import { SPECS } from '../src/sim/specs';
import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { gaugeReadings } from '../src/sim/gauges';
import { exhaustSmoke, newSystems, restVolts, stepSystems } from '../src/sim/systems';
import { faultDef } from '../src/sim/faults';
import { newTruck } from '../src/sim/vehicle';
import type { Condition, TruckState } from '../src/sim/world';
import { keepLine, worldAt } from './helpers';

type World = ReturnType<typeof worldAt>;
const yard = (c: Condition): World => worldAt(90, 100, 0, c);
const events = (w: World, kind: string): number => w.sim.state.events.filter((e) => e.kind === kind).length;

/** Master on, stop knob in, hold the starter for `seconds`, and say what happened. */
function tryStart(w: World, seconds = 6): { fired: boolean; topRpm: number; smoke: number; lowVolts: number; clicks: number } {
  const clicks0 = events(w, 'click');
  w.set('master', 1);
  w.set('stop', 0);
  w.run(0.5);
  w.set('starter', 1);
  let topRpm = 0;
  let smoke = 0;
  let lowVolts = 99;
  let fired = false;
  w.run(seconds, (t) => {
    if (t.engine.running) fired = true;
    if (!fired) {
      topRpm = Math.max(topRpm, t.engine.rpm);
      smoke = Math.max(smoke, exhaustSmoke(t).white);
      lowVolts = Math.min(lowVolts, gaugeReadings(t).volts);
    }
  });
  w.set('starter', 0);
  w.run(0.5);
  return { fired, topRpm, smoke, lowVolts, clicks: events(w, 'click') - clicks0 };
}

describe('a truck that has stood for years, with nothing else wrong', () => {
  it('starts on the button once the stop knob is pushed in, with white smoke while she cranks', () => {
    const w = yard('neglected');
    w.set('master', 1);
    w.set('starter', 1);
    w.run(5);
    expect(w.truck().engine.running).toBe(false); // the knob is still out
    w.set('starter', 0);
    const r = tryStart(w);
    expect(r.fired).toBe(true);
    expect(r.topRpm).toBeGreaterThan(140);
    expect(r.smoke).toBeGreaterThan(0.5);
  });

  it('catches unevenly from cold: cylinders miss, the revs stumble, then she settles to an even idle', () => {
    const cold = yard('neglected');
    const warm = yard('healthy');
    let roughest = 0;
    const toIdle = (w: World, track: boolean) => {
      w.set('master', 1);
      w.set('stop', 0);
      w.run(0.3);
      w.set('starter', 1);
      let at = -1;
      let since = -1;
      w.run(12, (t) => {
        if (t.engine.running && since < 0) since = w.sim.state.time;
        if (track) roughest = Math.max(roughest, t.engine.rough);
        if (at < 0 && t.engine.running && t.engine.rpm > CONFIG.truck.engine.idleRpm - 30) at = w.sim.state.time - since;
        if (t.engine.running) w.set('starter', 0);
      });
      return at;
    };
    const coldTime = toIdle(cold, true);
    const warmTime = toIdle(warm, false);
    expect(roughest).toBeGreaterThan(0.2);
    // (Later than warm, by a tick of the measuring or more. It was a quarter longer with the smaller
    // engine: with more torque she picks up quicker once enough cylinders fire. The roughness above is the tell.)
    expect(coldTime).toBeGreaterThan(warmTime + 0.04);
    cold.run(6);
    expect(cold.truck().engine.rough).toBeLessThan(0.02);
    expect(Math.abs(cold.truck().engine.rpm - CONFIG.truck.engine.idleRpm)).toBeLessThan(40);
    // The burst of white smoke at the first start has cleared: what is left is an old engine's
    // haze (tests/oldSmoke.test.ts), the same as the truck that started warm.
    expect(exhaustSmoke(cold.truck()).white).toBeLessThan(0.2);
    expect(exhaustSmoke(cold.truck()).white).toBeCloseTo(exhaustSmoke(warm.truck()).white, 1);
    expect(exhaustSmoke(cold.truck()).black).toBeLessThan(0.1);
  });

  it('builds oil pressure a moment after she fires, and loses it when she stops', () => {
    const w = yard('neglected');
    // (Fresh oil and filter: her years-old oil reads lower, which tests/oilChange.test.ts checks. Change set 233.)
    Object.assign(w.truck().systems, { oilAge: 0, filterAge: 0 });
    expect(gaugeReadings(w.truck()).oil).toBe(0);
    tryStart(w);
    w.run(4);
    expect(gaugeReadings(w.truck()).oil).toBeGreaterThan(1.8);
    w.set('stop', 1);
    w.run(8);
    expect(w.truck().engine.running).toBe(false);
    expect(gaugeReadings(w.truck()).oil).toBeLessThan(0.3);
  });

  it('blows black smoke with the rack wide open and the revs pulled down', () => {
    const w = worldAt(40, 44, 0, 'healthy');
    w.set('master', 1);
    w.set('starter', 1);
    w.run(3);
    w.set('starter', 0);
    w.set('handbrake', 0);
    w.set('gear', 3);
    w.set('throttle', 1);
    let black = 0;
    w.run(8, (t) => (black = Math.max(black, exhaustSmoke(t).black)));
    expect(black).toBeGreaterThan(0.6);
  });
});

describe('fault: flat batteries', () => {
  const flat = (charge: number): World => {
    const w = yard('batteries');
    w.truck().systems.charge = charge;
    return w;
  };

  it('nearly dead: the voltmeter is low and the starter only clicks', () => {
    const w = flat(0.08);
    w.set('master', 1);
    w.run(0.5);
    expect(gaugeReadings(w.truck()).volts).toBeLessThan(22);
    const r = tryStart(w, 4);
    expect(r.fired).toBe(false);
    expect(r.clicks).toBeGreaterThan(4);
    expect(r.topRpm).toBeLessThan(5);
    expect(w.truck().engine.cranking).toBe(false);
  });

  it('a little left: a slow groan, the volts sagging, never fast enough to fire', () => {
    const r = tryStart(flat(0.3), 8);
    expect(r.fired).toBe(false);
    expect(r.clicks).toBe(0);
    expect(r.topRpm).toBeGreaterThan(40);
    expect(r.topRpm).toBeLessThan(CONFIG.truck.engine.starter.fireRpm);
    expect(r.lowVolts).toBeLessThan(15);
  });

  it('every charge the fault can start with fails to start her', () => {
    const [lo, hi] = CONFIG.truck.electrics.flat.charge;
    for (let c = lo; c <= hi + 1e-6; c += 0.03) expect(tryStart(flat(c), 6).fired).toBe(false);
  });

  it('a multimeter would read well under 24 V across them', () => {
    // (At the top of the charge the fault deals: sim/faults.ts.)
    const t = newTruck('t', 0, 0, 0, 'neglected');
    faultDef('flatBatteries')!.deal(t, () => 1);
    expect(restVolts(SPECS.ranger, t.systems)).toBeLessThan(22.5);
    expect(newSystems(SPECS.ranger, 'neglected').volts).toBeGreaterThan(25);
  });

  it('a booster pack starts her; but the old pair take no charge, so stalled later she will not restart', () => {
    const w = flat(0.1);
    w.set('boost', 1);
    expect(tryStart(w).fired).toBe(true);
    w.set('boost', 0);
    w.set('handThrottle', 0.5);
    w.run(120); // a good run with the dynamo charging
    expect(gaugeReadings(w.truck()).volts).toBeGreaterThan(27);
    expect(w.truck().systems.charge).toBeLessThanOrEqual(CONFIG.truck.electrics.flat.health + 1e-9);
    w.set('handThrottle', 0);
    w.set('stop', 1);
    w.run(8);
    expect(w.truck().engine.running).toBe(false);
    expect(tryStart(w, 8).fired).toBe(false);
  });

  it('the charged pair from the bench starts her, and she restarts', () => {
    const w = flat(0.1);
    w.set('fitBatteries', 1);
    expect(tryStart(w).fired).toBe(true);
    w.set('stop', 1);
    w.run(8);
    expect(tryStart(w).fired).toBe(true);
  });
});

describe('fault: air in the fuel system (the tank is empty)', () => {
  it('cranks strongly, makes no smoke, never fires', () => {
    const r = tryStart(yard('fuel'), 10);
    expect(r.fired).toBe(false);
    expect(r.topRpm).toBeGreaterThan(140);
    expect(r.smoke).toBe(0);
    expect(r.clicks).toBe(0);
  });

  it('the bleed screw gives air or nothing; pumping with it shut, or with the tank still dry, does no good', () => {
    const w = yard('fuel');
    w.set('bleed', 1);
    for (let i = 0; i < 20; i++) w.set('prime', 1);
    w.run(0.5);
    expect(w.truck().systems.bleedFlow).toBe(0);
    w.set('bleed', 0);
    w.set('addFuel', 20);
    for (let i = 0; i < 40; i++) w.set('prime', 1);
    w.run(0.5);
    expect(tryStart(w, 8).fired).toBe(false);
  });

  it('filled, bled until solid fuel flows, and shut: she starts', () => {
    const w = yard('fuel');
    w.set('addFuel', 20);
    w.set('bleed', 1);
    let strokes = 0;
    let frothSeen = false;
    while (w.truck().systems.bleedFlow < CONFIG.truck.fuelSystem.solidAt && strokes < 60) {
      w.set('prime', 1);
      w.run(0.1);
      strokes++;
      const flow = w.truck().systems.bleedFlow;
      if (flow > 0.2 && flow < 0.9) frothSeen = true;
    }
    expect(strokes).toBeGreaterThan(8);
    expect(strokes).toBeLessThan(25);
    expect(frothSeen).toBe(true);
    w.set('bleed', 0);
    const r = tryStart(w);
    expect(r.fired).toBe(true);
    expect(r.smoke).toBeGreaterThan(0.5);
  });

  it('run dry on the road, she dies, and wants bleeding again after filling', () => {
    const w = yard('neglected');
    tryStart(w);
    w.truck().systems.tank = 0.002;
    w.set('handThrottle', 1);
    w.run(200);
    expect(w.truck().engine.running).toBe(false);
    w.set('handThrottle', 0);
    w.set('addFuel', 20);
    expect(tryStart(w, 8).fired).toBe(false);
  });
});

describe('fault: the stop lever seized at stop', () => {
  it('cranks strongly, makes no smoke, never fires, wherever the cab knob is', () => {
    const w = yard('stop');
    const r = tryStart(w, 8);
    expect(r.fired).toBe(false);
    expect(r.topRpm).toBeGreaterThan(140);
    expect(r.smoke).toBe(0);
    w.set('stop', 1);
    w.run(1);
    expect(tryStart(w, 6).fired).toBe(false);
    expect(w.truck().systems.stopLever).toBe(1);
  });

  it('from the cab it cannot be told from the empty tank: same cranking, same gauges, no smoke', () => {
    const trace = (c: Condition) => {
      const w = yard(c);
      w.set('master', 1);
      w.set('stop', 0);
      w.set('starter', 1);
      const rows: number[][] = [];
      w.run(5, (t) => {
        const g = gaugeReadings(t);
        const s = exhaustSmoke(t);
        rows.push([t.engine.rpm, g.oil, g.coolant, g.volts, g.fuel, s.white, s.black]);
      });
      return rows;
    };
    expect(trace('stop')).toEqual(trace('fuel'));
  });

  it('but the bleed screw tells them apart: here it gives solid fuel at the first stroke', () => {
    const seized = yard('stop');
    const empty = yard('fuel');
    for (const w of [seized, empty]) {
      w.set('bleed', 1);
      w.set('prime', 1);
      w.run(0.2);
    }
    expect(seized.truck().systems.bleedFlow).toBeGreaterThan(0.95);
    expect(empty.truck().systems.bleedFlow).toBe(0);
  });

  it('will not be worked free dry; with penetrating oil it comes free in a dozen strokes, and she starts', () => {
    const w = yard('stop');
    for (let i = 0; i < 30; i++) w.set('stopWork', 1);
    w.run(0.5);
    expect(w.truck().systems.stopSeized).toBe(true);
    w.set('stopOil', 1);
    let strokes = 0;
    while (w.truck().systems.stopSeized && strokes < 40) {
      w.set('stopWork', 1);
      w.run(0.1);
      strokes++;
    }
    expect(strokes).toBeGreaterThan(3);
    expect(strokes).toBeLessThan(14);
    expect(tryStart(w).fired).toBe(true);
    // ...and the knob stops her again.
    w.set('stop', 1);
    w.run(8);
    expect(w.truck().engine.running).toBe(false);
  });
});

describe('bodge: bled in a hurry (air left in the line)', () => {
  it('she starts and idles, but hunts', () => {
    const w = yard('rushed');
    expect(tryStart(w, 10).fired).toBe(true);
    w.run(8);
    let lo = 1e9;
    let hi = 0;
    w.run(40, (t) => {
      lo = Math.min(lo, t.engine.rpm);
      hi = Math.max(hi, t.engine.rpm);
    });
    expect(w.truck().engine.running).toBe(true);
    expect(hi - lo).toBeGreaterThan(70);
    // A properly bled one holds steady.
    const good = yard('neglected');
    tryStart(good);
    good.run(8);
    let glo = 1e9;
    let ghi = 0;
    good.run(20, (t) => {
      glo = Math.min(glo, t.engine.rpm);
      ghi = Math.max(ghi, t.engine.rpm);
    });
    expect(ghi - glo).toBeLessThan(15);
  });

  it('and dies under load: on the hill a sound truck climbs, she stalls', () => {
    const climb = (c: Condition) => {
      const w = worldAt(40, 44, 0, c);
      tryStart(w, 10);
      w.run(8);
      w.set('handbrake', 0);
      w.set('range', 0);
      w.set('fourWD', 1);
      w.set('gear', 2);
      w.set('throttle', 1);
      let stalled = false;
      w.run(40, (t) => {
        keepLine(w, 40)(t);
        if (!t.engine.running) stalled = true;
      });
      return { stalled, z: w.truck().pos[2] };
    };
    const good = climb('neglected');
    const bad = climb('rushed');
    expect(good.stalled).toBe(false);
    expect(bad.stalled).toBe(true);
    expect(bad.z).toBeGreaterThan(good.z + 5); // she got nowhere near as far up (north is -z)
  });
});

describe('bodge: jump-started, the dead batteries still in', () => {
  it('is running when you find her like that; stalled, she only clicks or groans', () => {
    const w = yard('jumped');
    w.run(5);
    expect(w.truck().engine.running).toBe(true);
    w.set('stop', 1);
    w.run(8);
    expect(w.truck().engine.running).toBe(false);
    expect(tryStart(w, 8).fired).toBe(false);
  });
});

describe('cooling', () => {
  /** A truck working at `kW` at the flywheel and `rpm` for `seconds`: only her systems are stepped. */
  const work = (t: TruckState, kW: number, rpm: number, seconds: number, speed = 2): number => {
    t.engine.running = true;
    t.engine.rpm = rpm;
    t.speed = speed;
    let hottest = 0;
    for (let i = 0; i < seconds * 60; i++) {
      stepSystems(t, 1 / 60, kW * 1000, 0, null);
      hottest = Math.max(hottest, t.systems.temp);
    }
    return hottest;
  };
  /** The slice's drive: out of the yard, the soft section, the bog, then the climb. */
  const drive = (t: TruckState): number => {
    work(t, 6, 700, 90, 0); // warming up, moving off
    work(t, 22, 1300, 150, 4); // the track
    work(t, 48, 1500, 120, 1.2); // the soft section and the bog
    return work(t, 55, 1450, 100, 1.5); // the climb
  };

  it('with the radiator topped up she runs at her thermostat and survives the whole drive', () => {
    const t = newTruck('t', 90, 100, 0, 'neglected');
    t.systems.coolant = 1;
    expect(drive(t)).toBeLessThan(102);
    expect(t.systems.temp).toBeGreaterThan(75);
  });

  it('left low, as she is found, she is all right on the flat and boils on the climb', () => {
    const t = newTruck('t', 90, 100, 0, 'neglected');
    expect(t.systems.coolant).toBeLessThan(0.6);
    work(t, 6, 700, 90, 0);
    work(t, 22, 1300, 150, 4);
    expect(t.systems.temp).toBeLessThan(104);
    work(t, 48, 1500, 120, 1.2);
    expect(work(t, 55, 1450, 100, 1.5)).toBeGreaterThan(CONFIG.truck.cooling.derate[0] + 4);
  });

  it('left low she can still tick over all day', () => {
    const t = newTruck('t', 90, 100, 0, 'neglected');
    expect(work(t, 0, 560, 1800, 0)).toBeLessThan(98);
  });

  it('the gauge follows it with the master on', () => {
    const t = newTruck('t', 90, 100, 0, 'neglected');
    work(t, 30, 1400, 120);
    t.master = true;
    expect(gaugeReadings(t).coolant).toBeCloseTo(t.systems.temp, 5);
  });

  it('boiling, she loses power, then nips up and stops; she will not fire again until she has cooled', () => {
    const w = worldAt(40, 44, 0, 'neglected');
    tryStart(w);
    w.run(8);
    w.truck().systems.temp = 112;
    w.truck().systems.coolant = 0.2;
    w.set('handbrake', 0);
    w.set('range', 0);
    w.set('fourWD', 1);
    w.set('gear', 2);
    w.set('throttle', 1);
    w.run(90, keepLine(w, 40));
    expect(events(w, 'overheat')).toBe(1);
    expect(w.truck().engine.running).toBe(false);
    w.set('throttle', 0);
    w.set('gear', 0);
    w.set('handbrake', 1);
    expect(tryStart(w, 6).fired).toBe(false);
    w.truck().systems.temp = 90;
    w.run(1);
    expect(tryStart(w, 8).fired).toBe(true);
  });

  it('the dash: the rev counter reads with the master off; the warning lamps want it on, and the water lamp says back off before she boils', async () => {
    const { gaugeReadings } = await import('../src/sim/gauges');
    const { CONFIG } = await import('../src/config');
    const { Simulation } = await import('../src/sim/simulation');
    const sim = new Simulation('healthy');
    const t = sim.state.trucks['truck-1'];
    t.engine.rpm = 1200;
    expect(gaugeReadings(t).rpm).toBe(1200);
    expect(gaugeReadings(t).lamps).toEqual({ oil: false, temp: false, charge: false });
    t.master = true;
    // Master on, not running: no oil pressure, not charging.
    expect(gaugeReadings(t).lamps).toEqual({ oil: true, temp: false, charge: true });
    t.engine.running = true;
    t.systems.oilPressure = 3.5;
    expect(gaugeReadings(t).lamps).toEqual({ oil: false, temp: false, charge: false });
    // The water lamp comes on short of the boil, so there is time to back off.
    expect(CONFIG.truck.dash.tempWarn).toBeLessThan(CONFIG.truck.cooling.boilAt - 5);
    t.systems.temp = CONFIG.truck.dash.tempWarn + 1;
    expect(gaugeReadings(t).lamps.temp).toBe(true);
  });
});
