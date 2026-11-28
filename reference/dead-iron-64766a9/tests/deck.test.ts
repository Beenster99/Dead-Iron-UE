import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { deckBearing, homeOnDeck } from '../src/sim/deck';
import { Simulation } from '../src/sim/simulation';
import { SPECS } from '../src/sim/specs';
import { groundHeight } from '../src/sim/terrain';
import { designToWorld, towPointWorld } from '../src/sim/vehicle';
import type { TruckState } from '../src/sim/world';
import { lashAll } from './helpers';

/**
 * The lorry that carries a casualty (sim/deck.ts; plan step T1): a Lomond Carrier and a
 * Ranger on the proving ground's hard standing. The carrier faces north; the Ranger stands
 * behind her tail.
 */
const DT = 1 / 60;

function pair(kind = 'ranger') {
  const sim = new Simulation(['healthy', 'healthy'], ['carrier', kind]);
  sim.addPlayer('p1', 'Driver');
  const a = sim.state.trucks['truck-1'];
  const b = sim.state.trucks['truck-2'];
  const act = (control: string, value: number, extra: Partial<Intent> = {}): Intent => ({ playerId: 'p1', targetId: 'truck-1', control, value, ...extra });
  const run = (s: number, intents: Intent[] = []): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) sim.step(i === 0 ? intents : [], DT);
  };
  const hookOn = (ref: string): void => {
    const p = towPointWorld(sim.state.trucks, ref)!.at;
    run(DT, [act('hookTake', 1)]);
    run(DT, [act('hookAt', 1, { args: p })]);
    run(DT, [act('hookAttach', 1, { ref })]);
  };
  return { sim, a, b, act, run, hookOn };
}

function place(t: TruckState, x: number, z: number, yaw: number): void {
  t.quat = [0, Math.sin(yaw / 2), 0, Math.cos(yaw / 2)];
  t.pos = [x, groundHeight(x, z) + t.pos[1] - groundHeight(t.pos[0], t.pos[2]), z];
  t.vel = [0, 0, 0];
  t.angVel = [0, 0, 0];
}

/** Stood ready: the carrier at z = 60, the casualty `back` m behind and `yaw` off line, her brake off; the carrier's engine running, her ramps down. */
function ready(w: ReturnType<typeof pair>, back = 22, yaw = 0, x = 0): void {
  place(w.a, 0, 60, 0);
  place(w.b, x, 60 + back, yaw);
  w.run(1, [{ playerId: 'p1', targetId: 'truck-2', control: 'handbrake', value: 0 }, w.act('ramps', 1)]);
  w.run(4, [w.act('board', 1), w.act('master', 1), w.act('starter', 1)]);
  w.run(DT, [w.act('starter', 0), w.act('handThrottle', 0.75)]);
}

/** Wind in until she is home on the deck (or `limit` s have gone). */
function load(w: ReturnType<typeof pair>, limit = 240): void {
  w.run(DT, [w.act('winch', 1)]);
  for (let i = 0; i < limit * 60 && !homeOnDeck(w.a, w.b); i++) w.run(DT);
  w.run(DT, [w.act('winch', 0)]);
}

/** The rear springs' mean length (m): shorter under a load. */
const rearRide = (t: TruckState): number => t.wheels.slice(2).reduce((n, x) => n + x.length, 0) / (t.wheels.length - 2);

describe('the lorry that carries a casualty', () => {
  it('the carrier is a six-wheeler with a deck, and her ramps let down', () => {
    const w = pair();
    expect(w.a.spec).toBe('carrier');
    expect(w.a.wheels.length).toBe(6);
    expect(SPECS.carrier.deck).not.toBeNull();
    expect(SPECS.ranger.deck).toBeNull();
    w.run(DT, [w.act('ramps', 1)]);
    expect(w.a.ramps).toBe(true);
    // (A truck with no deck has no ramps.)
    w.run(DT, [{ playerId: 'p1', targetId: 'truck-2', control: 'ramps', value: 1 }]);
    expect(w.b.ramps).toBe(false);
  });

  it('winds a truck up the ramps onto the deck, and carries her weight', () => {
    const w = pair();
    ready(w);
    const empty = rearRide(w.a);
    w.hookOn('truck-2/front');
    load(w);
    expect(w.b.carried?.by).toBe('truck-1');
    expect(homeOnDeck(w.a, w.b)).toBe(true);
    w.run(3);
    // She stands on the deck: her wheels' feet 1.35 m above the lorry's ground line, over the lorry.
    const foot = designToWorld(w.b, [0, 0, 0]);
    expect(foot[1] - groundHeight(foot[0], foot[2])).toBeGreaterThan(1.1);
    expect(Math.abs(foot[0] - w.a.pos[0])).toBeLessThan(0.1);
    expect(foot[2]).toBeGreaterThan(w.a.pos[2] - 1);
    expect(foot[2]).toBeLessThan(w.a.pos[2] + 4);
    // The lorry's rear springs have taken her.
    expect(empty - rearRide(w.a)).toBeGreaterThan(0.02);
    expect(w.a.wheels.every((x) => x.contact)).toBe(true);
  });

  it('carries her: she goes where the lorry goes, and the lorry is slower away for it', () => {
    const away = (laden: boolean): { lorry: number; gap: number } => {
      const w = pair();
      ready(w);
      if (laden) {
        w.hookOn('truck-2/front');
        load(w);
        w.run(2);
        lashAll(w.sim, 'truck-1', 'truck-2');
        w.run(DT, [w.act('ramps', 0)]);
        expect(w.a.ramps).toBe(false);
      }
      const z0 = w.a.pos[2];
      const gap0 = w.b.pos[2] - w.a.pos[2];
      w.run(5, [w.act('handbrake', 0), w.act('handThrottle', 0), w.act('gear', 4), w.act('throttle', 1)]);
      return { lorry: z0 - w.a.pos[2], gap: w.b.pos[2] - w.a.pos[2] - gap0 };
    };
    const light = away(false);
    const heavy = away(true);
    expect(heavy.lorry).toBeGreaterThan(1.5);
    expect(Math.abs(heavy.gap)).toBeLessThan(0.05); // she rode with the lorry
    expect(heavy.lorry).toBeLessThan(light.lorry * 0.93); // 7 t more to get moving
  });

  it('pays her back down the ramps on her own wheels, held by the cable, and she is a truck on the ground again', () => {
    const w = pair();
    ready(w);
    w.hookOn('truck-2/front');
    load(w);
    w.run(2);
    w.run(DT, [w.act('winch', -1)]);
    // Lowered on the straps at the winch's pace first, a metre or two, then let go: a truck again, on the ramps.
    w.run(2);
    expect(w.b.carried, 'still strapped for the first of it').not.toBeNull();
    for (let i = 0; i < 60 * 60 && w.b.carried; i++) w.run(DT);
    expect(w.b.carried).toBeNull();
    // She rolls down the ramps' slope against the cable, paid out at the drum's speed: never away from it.
    let fastest = 0;
    const low = (): number => {
      const f = designToWorld(w.b, [0, 0, 0]);
      return f[1] - groundHeight(f[0], f[2]);
    };
    for (let i = 0; i < 180 * 60 && low() > 0.1; i++) {
      w.run(DT);
      fastest = Math.max(fastest, Math.hypot(w.b.vel[0], w.b.vel[2]));
    }
    expect(low(), 'down and off the ramps').toBeLessThan(0.15);
    expect(w.b.pos[2] - w.a.pos[2], 'behind the tail').toBeGreaterThan(8.5);
    expect(fastest, 'held back by the cable').toBeLessThan(1.2);
    w.run(4, [w.act('winch', 0)]);
    expect(w.b.wheels.filter((x) => x.contact).length).toBe(4);
    const foot = designToWorld(w.b, [0, 0, 0]);
    expect(Math.abs(foot[1] - groundHeight(foot[0], foot[2]))).toBeLessThan(0.15);
    expect(w.b.carried).toBeNull();
  });

  it('with no winch she climbs nowhere: left at the foot of the ramps, she stays a truck on the ground', () => {
    const w = pair();
    ready(w, 12);
    w.run(10);
    expect(w.b.carried).toBeNull();
    expect(w.b.pos[2] - w.a.pos[2]).toBeGreaterThan(11.5);
  });

  it('will not take her with the ramps up, askew, or if she is too heavy', () => {
    // Ramps up: there is no surface, and she is only drawn up against the tail.
    const up = pair();
    ready(up);
    up.run(DT, [up.act('ramps', 0)]);
    up.hookOn('truck-2/front');
    up.run(60, [up.act('winch', 1)]);
    expect(up.b.carried).toBeNull();
    // Standing well across the line of the deck.
    const skew = pair();
    ready(skew, 14, Math.PI / 2, 0);
    skew.hookOn('truck-2/front');
    skew.run(8, [skew.act('winch', 1)]);
    expect(skew.b.carried).toBeNull();
    // The ten-tonne Surveyor: over what the deck is rated for (8 t), she is not strapped down, however she got there.
    const big = pair('surveyor');
    ready(big);
    big.hookOn('truck-2/front');
    big.run(80, [big.act('winch', 1)]);
    expect(big.b.carried).toBeNull();
  });

  it('the ramps stay down while she is on them, and part-way up she stays where the cable holds her', () => {
    const w = pair();
    ready(w);
    w.hookOn('truck-2/front');
    w.run(DT, [w.act('winch', 1)]);
    // Wound until her front wheels are well up the slope (a share of her weight on the deck).
    for (let i = 0; i < 120 * 60 && !((deckBearing.get('truck-2')?.share ?? 0) > 0.3); i++) w.run(DT);
    expect(w.b.carried, 'on her own wheels').toBeNull();
    expect(deckBearing.get('truck-2')?.lorry).toBe('truck-1');
    w.run(DT, [w.act('winch', 0), w.act('ramps', 0)]);
    expect(w.a.ramps, 'not folded up under her').toBe(true);
    expect(w.a.winch.hook).toBe('anchored');
    // Stopped part-way the cable holds her on the slope.
    const z = w.b.pos[2];
    w.run(4);
    expect(Math.abs(w.b.pos[2] - z)).toBeLessThan(0.3);
    expect(w.b.wheels.every((x) => x.contact)).toBe(true);
  });

  it('her weight comes onto the lorry as she climbs: the lorry settles at the tail, and her wheels feel the slope', () => {
    const w = pair();
    ready(w);
    const empty = rearRide(w.a);
    w.hookOn('truck-2/front');
    w.run(DT, [w.act('winch', 1)]);
    let tilt = 0;
    for (let i = 0; i < 120 * 60 && !w.b.carried; i++) {
      w.run(DT);
      // How far she is pitched nose-up (the ramps' slope under her front wheels).
      tilt = Math.max(tilt, designToWorld(w.b, [0, 0, -1])[1] - designToWorld(w.b, [0, 0, 1])[1]);
    }
    expect(w.b.carried?.by).toBe('truck-1');
    expect(tilt, 'she pitched up the ramps').toBeGreaterThan(0.5);
    w.run(3);
    expect(empty - rearRide(w.a)).toBeGreaterThan(0.02);
  });

  it('a truck can drive up the ramps on her own engine, in low range, no cable at all, and is strapped at the top', () => {
    const w = pair();
    ready(w, 14);
    w.sim.addPlayer('p2', 'Second');
    const mine = (control: string, value: number): Intent => ({ playerId: 'p2', targetId: 'truck-2', control, value });
    w.run(DT, [mine('board', 1)]);
    w.run(3, [mine('master', 1), mine('starter', 1), mine('handbrake', 0)]);
    w.run(DT, [mine('starter', 0), mine('fourWD', 1), mine('range', 0), mine('gear', 1), mine('throttle', 0.7)]);
    for (let i = 0; i < 90 * 60 && !w.b.carried; i++) w.run(DT);
    expect(w.b.carried?.by, 'she drove up and was strapped down').toBe('truck-1');
    expect(w.a.winch.hook, 'no cable was used').not.toBe('anchored');
  });
});
