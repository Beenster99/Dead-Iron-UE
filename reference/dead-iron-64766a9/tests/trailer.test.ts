import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { Simulation } from '../src/sim/simulation';
import { SPECS } from '../src/sim/specs';
import { deckBearing, homeOnDeck } from '../src/sim/deck';
import { designToWorld, newTruck, towPointWorld } from '../src/sim/vehicle';
import type { TruckState } from '../src/sim/world';
import { heading } from './helpers';

/**
 * THE DRAWBAR TRAILER (run 4, H3; CONFIG.truck.trailer, CONFIG.vehicles.sixty): the Cromarty
 * Sixty behind a Carrick Surveyor on the proving ground's hard standing (lane D, x = 90).
 */
const DT = 1 / 60;
const TR = SPECS.sixty.trailer!;

function rig(tugKind = 'surveyor', x = 90, z = 150) {
  const sim = new Simulation(['healthy'], [tugKind]);
  sim.addPlayer('p1', 'Driver');
  const tug = sim.state.trucks['truck-1'];
  Object.assign(tug, newTruck('truck-1', x, z, 0, 'healthy', 0, undefined, tugKind));
  // The trailer stands behind her, its bar's eye over her hook.
  const hook = designToWorld(tug, SPECS[tugKind].towPoints.rear);
  sim.state.trucks.trailer = newTruck('trailer', x, hook[2] + TR.bar - TR.pivot[2], 0, 'healthy', 0, undefined, 'sixty');
  const trailer = sim.state.trucks.trailer;
  const act = (control: string, value = 1, target = 'truck-1', extra: Partial<Intent> = {}): Intent => ({ playerId: 'p1', targetId: target, control, value, ...extra });
  const run = (s: number, intents: Intent[] = [], each?: () => void): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) {
      sim.step(i === 0 ? intents : [], DT);
      each?.();
    }
  };
  return { sim, tug, trailer, act, run };
}
const gap = (a: TruckState, b: TruckState): number => {
  const p = designToWorld(a, SPECS[a.spec].towPoints.rear);
  const q = designToWorld(b, TR.pivot);
  return Math.hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]);
};

describe('the drawbar trailer', () => {
  it('is a sixty-ton low trailer on six rows of wheels, with a deck, ramps and a winch, and no engine or seat', () => {
    const S = SPECS.sixty;
    expect(S.deck!.capacity).toBeGreaterThanOrEqual(55000);
    expect(S.axles.rear2).toBeTruthy();
    const w = rig();
    w.run(2);
    expect(w.trailer.wheels.length).toBe(6);
    expect(w.trailer.wheels.every((x) => x.contact)).toBe(true);
    w.run(0.1, [w.act('board', 1, 'trailer')]);
    expect(w.trailer.driver).toBeNull();
  });

  it("couples herself when a truck's hook comes to her bar's eye; the button lets her go, and she stays let go until the truck has drawn clear", () => {
    const w = rig();
    // (Stood with the eye over the hook: on at once, nobody touching her.)
    w.run(0.5);
    expect(w.trailer.hitch).toBe('truck-1');
    expect(w.tug.towing).toBe('trailer');
    expect(w.trailer.handbrake).toBe(false);
    // The button: off, on her own brake, and not straight back on though the hook is still there.
    w.run(1, [w.act('hitch', 1, 'trailer')]);
    expect(w.trailer.hitch).toBeNull();
    expect(w.tug.towing).toBeNull();
    expect(w.trailer.handbrake).toBe(true);
    // The truck drawn four metres off and stopped: she is free to couple again, but not from there.
    w.tug.pos = [w.tug.pos[0], w.tug.pos[1], w.tug.pos[2] - 4];
    w.run(0.5);
    expect(w.trailer.hitch).toBeNull();
    expect(w.trailer.unhitched).toBeUndefined();
    // Backed up to her again: on.
    w.tug.pos = [w.tug.pos[0], w.tug.pos[1], w.tug.pos[2] + 3.7];
    w.run(0.5);
    expect(w.trailer.hitch).toBe('truck-1');
    // (The eye slides home: within a second or two the bar is its own length again.)
    w.run(2);
    expect(w.trailer.hitchLen).toBeUndefined();
  });

  it('does not couple to a truck going past at speed, nor to one beside or behind her', () => {
    const w = rig();
    w.run(0.2);
    w.run(0.3, [w.act('hitch', 1, 'trailer')]);
    expect(w.trailer.hitch).toBeNull();
    w.tug.pos = [w.tug.pos[0], w.tug.pos[1], w.tug.pos[2] - 6];
    w.run(0.3);
    // Beside her, the same distance from her turntable as a bar's length: not in front.
    const piv = designToWorld(w.trailer, TR.pivot);
    const hook = designToWorld(w.tug, SPECS.surveyor.towPoints.rear);
    const put = (x: number, z: number): void => void (w.tug.pos = [w.tug.pos[0] + x - hook[0], w.tug.pos[1], w.tug.pos[2] + z - hook[2]]);
    put(piv[0] + TR.bar, piv[2]);
    w.tug.vel = [0, 0, 0];
    w.run(0.2);
    expect(w.trailer.hitch, 'beside her').toBeNull();
    // In front of her and in reach, but going past at 5 m/s: not taken.
    put(piv[0], piv[2] - TR.bar);
    w.tug.vel = [5, 0, 0];
    w.sim.step([], DT);
    expect(w.trailer.hitch, 'going past').toBeNull();
  });

  it('follows the truck that tows her, the bar holding its length; round a bend her front wheels steer after it', () => {
    const w = rig();
    w.run(1);
    w.run(4, [w.act('master'), w.act('starter')]);
    const z0 = w.trailer.pos[2];
    let far = 0;
    w.run(10, [w.act('starter', 0), w.act('handbrake', 0), w.act('range', 0), w.act('gear', 2), w.act('throttle', 1)], () => (far = Math.max(far, Math.abs(gap(w.tug, w.trailer) - TR.bar))));
    expect(z0 - w.trailer.pos[2], 'she comes along').toBeGreaterThan(8);
    expect(far, 'the bar holds').toBeLessThan(0.12);
    // A turn to the right: she comes round after the truck.
    w.run(10, [w.act('steer', 0.7)], () => (far = Math.max(far, Math.abs(gap(w.tug, w.trailer) - TR.bar))));
    expect(heading(w.tug)).toBeLessThan(-0.6);
    expect(heading(w.trailer), 'she follows round').toBeLessThan(-0.15);
    expect(far).toBeLessThan(0.15);
    expect(Math.abs(w.trailer.steer)).toBeGreaterThan(0.02);
    // The truck's brakes are hers too: they stop together.
    w.run(4, [w.act('throttle', 0), w.act('gear', 0), w.act('steer', 0), w.act('brake', 1)]);
    expect(Math.abs(w.trailer.speed)).toBeLessThan(0.05);
    expect(w.trailer.brake).toBe(1);
  });

  it('takes a 55 t tank up her ramps on her own winch, driven by the towing truck, and the rig takes her away', () => {
    const w = rig();
    // The tank stands dead behind the trailer, in line, her brake off, her front to the ramps.
    const foot = designToWorld(w.trailer, [0, 0, SPECS.sixty.deck!.rail[0][0]]);
    w.sim.state.trucks.tank = newTruck('tank', 90, foot[2] + 6, 0, 'healthy', 0, undefined, 'thane');
    const tank = w.sim.state.trucks.tank;
    w.run(1, [w.act('handbrake', 0, 'tank'), w.act('ramps', 1, 'trailer')]);
    expect(w.trailer.ramps).toBe(true);
    // With the truck's engine stopped her winch does not turn.
    const p = towPointWorld(w.sim.state.trucks, 'tank/front')!.at;
    w.run(DT, [w.act('hookTake', 1, 'trailer')]);
    w.run(DT, [w.act('hookAt', 1, 'trailer', { args: p })]);
    w.run(DT, [w.act('hookAttach', 1, 'trailer', { ref: 'tank/front' })]);
    expect(w.trailer.winch.hook).toBe('anchored');
    const z0 = tank.pos[2];
    w.run(3, [w.act('winch', 1, 'trailer')]);
    expect(Math.abs(tank.pos[2] - z0), 'no drive, no winding').toBeLessThan(0.05);
    // The truck started (her handbrake on, to hold the rig): the winch winds, the tank comes up and home.
    w.run(4, [w.act('master'), w.act('starter')]);
    w.run(DT, [w.act('starter', 0), w.act('handThrottle', 0.75)]);
    // (Part-way up she is a tank on her own tracks on the ramps, a share of her weight on the trailer: change set 154.)
    let partWay = 0;
    for (let i = 0; i < 300 * 60 && !homeOnDeck(w.trailer, tank); i++) {
      w.run(DT);
      if (!tank.carried && (deckBearing.get('tank')?.share ?? 0) > 0.3) partWay++;
    }
    expect(partWay, 'on her own tracks on the ramps for a good while').toBeGreaterThan(5 * 60);
    expect(homeOnDeck(w.trailer, tank), 'home on the deck').toBe(true);
    expect(tank.carried?.by).toBe('trailer');
    w.run(2, [w.act('winch', 0, 'trailer'), w.act('handThrottle', 0)]);
    // Her weight is on the trailer's springs, and she sits a metre and more up.
    const load = w.trailer.wheels.reduce((n, x) => n + x.load, 0);
    expect(load / 9.81).toBeGreaterThan(60000);
    expect(tank.pos[1]).toBeGreaterThan(2);
    // And the rig draws away with her (low range, first): 75 t behind a 10 t truck.
    const z1 = w.trailer.pos[2];
    w.run(12, [w.act('handbrake', 0), w.act('fourWD', 1), w.act('range', 0), w.act('gear', 1), w.act('throttle', 1)]);
    expect(z1 - w.trailer.pos[2], 'the rig moves off').toBeGreaterThan(4);
    expect(tank.carried?.by).toBe('trailer');
  });

  it('lets the tank down the ramps again on the cable: strapped for the first of it, then on her own tracks held by the drum', () => {
    const w = rig();
    const D = SPECS.sixty.deck!;
    // The tank put on the deck as the winch leaves her, and the winch run out.
    w.run(1, [w.act('ramps', 1, 'trailer')]);
    w.sim.state.trucks.tank = newTruck('tank', 90, w.trailer.pos[2], 0, 'healthy', 0, undefined, 'thane');
    const tank = w.sim.state.trucks.tank;
    // (Her handbrake off: with it on she would stay on the deck and the cable would only pay out slack.)
    tank.handbrake = false;
    tank.carried = { by: 'trailer', s: D.rail[0][0] - D.stop, end: 'front', s0: 0, from: null };
    w.run(DT);
    const p = towPointWorld(w.sim.state.trucks, 'tank/front')!.at;
    w.run(DT, [w.act('hookTake', 1, 'trailer')]);
    w.run(DT, [w.act('hookAt', 1, 'trailer', { args: p })]);
    w.run(DT, [w.act('hookAttach', 1, 'trailer', { ref: 'tank/front' })]);
    w.run(4, [w.act('master'), w.act('starter')]);
    w.run(DT, [w.act('starter', 0), w.act('handThrottle', 0.75), w.act('winch', -1, 'trailer')]);
    let fastest = 0;
    for (let i = 0; i < 200 * 60; i++) {
      w.run(DT);
      if (!tank.carried) fastest = Math.max(fastest, Math.hypot(tank.vel[0], tank.vel[2]));
      const f = designToWorld(tank, [0, 0, 0]);
      if (!tank.carried && f[1] < 0.3) break;
    }
    expect(tank.carried, 'let go as a tank on the ramps').toBeNull();
    expect(fastest, 'held back by the drum').toBeLessThan(1.2);
    // Down to the ground behind the trailer.
    w.run(10, [w.act('winch', 0, 'trailer')]);
    expect(tank.pos[2] - w.trailer.pos[2]).toBeGreaterThan(7.5);
    expect(tank.pos[1]).toBeLessThan(2);
  });

  it('behind the Strathmore Colossus, a tank aboard, the rig climbs the proving hill; behind a Surveyor it does not get up', () => {
    // (Lane B, x = 40: the ground rises from z = 30, 1 in 6 and steeper. Ninety tonnes behind the heavy tractor; eighty behind the Surveyor. Low range, first.)
    const climb = (tugKind: string): number => {
      const w = rig(tugKind, 40, 38);
      w.run(1);
      // The tank put straight onto the deck, as the winch leaves her (tests above wind her on).
      w.sim.state.trucks.tank = newTruck('tank', 40, 80, 0, 'healthy', 0, undefined, 'thane');
      const D = SPECS.sixty.deck!;
      w.sim.state.trucks.tank.carried = { by: 'trailer', s: D.rail[0][0] - D.stop, end: 'front', s0: 0, from: null };
      w.run(4, [w.act('master'), w.act('starter')]);
      const z0 = w.trailer.pos[2];
      w.run(60, [w.act('starter', 0), w.act('handbrake', 0), w.act('fourWD', 1), w.act('diffLock', 1), w.act('range', 0), w.act('gear', 1), w.act('throttle', 1)]);
      return z0 - w.trailer.pos[2];
    };
    const heavy = climb('colossus');
    const light = climb('surveyor');
    expect(heavy, 'the Colossus takes her up').toBeGreaterThan(38);
    expect(light, 'the Surveyor does not').toBeLessThan(heavy * 0.7);
  });
});
