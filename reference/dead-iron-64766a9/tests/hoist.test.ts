import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Intent } from '../src/core/intents';
import { faultIn } from '../src/sim/catalogue';
import { eyeOf } from '../src/sim/hoist';
import { mechanicHint } from '../src/sim/hints';
import { severityOf } from '../src/sim/severity';
import { placeOf } from '../src/sim/parts';
import { Simulation } from '../src/sim/simulation';
import { groundHeight } from '../src/sim/terrain';
import { designToWorld, jibHead } from '../src/sim/vehicle';
import type { TruckState } from '../src/sim/world';

/**
 * THE ENGINE SWAP BY CRANE (run 2, P7; sim/hoist.ts): a Wetherby Drover on the proving ground,
 * and behind her tail a Ranger whose engine has seized. Two players: the crane's operator at
 * her box (truck-1's intents), and a mechanic on the ground who takes the bolts out and guides
 * the load (the other's).
 */
const DT = 1 / 60;
const RAD = Math.PI / 180;

function yard() {
  const sim = new Simulation(['healthy', 'seized'], ['drover', 'ranger']);
  sim.addPlayer('op', 'Operator');
  sim.addPlayer('mech', 'Mechanic');
  const crane = sim.state.trucks['truck-1'];
  const wreck = sim.state.trucks['truck-2'];
  const run = (s: number, intents: Intent[] = [], each?: () => void): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) {
      sim.step(i === 0 ? intents : [], DT);
      each?.();
    }
  };
  const op = (control: string, value = 1, extra: Partial<Intent> = {}): Intent => ({ playerId: 'op', targetId: crane.id, control, value, ...extra });
  const mech = (truck: TruckState, control: string, value = 1, extra: Partial<Intent> = {}): Intent => ({ playerId: 'mech', targetId: truck.id, control, value, ...extra });
  return { sim, crane, wreck, run, op, mech };
}

function place(t: TruckState, x: number, z: number, yaw: number): void {
  t.quat = [0, Math.sin(yaw / 2), 0, Math.cos(yaw / 2)];
  t.pos = [x, groundHeight(x, z) + t.pos[1] - groundHeight(t.pos[0], t.pos[2]), z];
  t.vel = [0, 0, 0];
  t.angVel = [0, 0, 0];
}

/** The Drover working over her tail, running; the wreck behind her with her engine's eye right under the jib's head, her bonnet open and its top off. */
function setUp() {
  const w = yard();
  place(w.crane, 90, 60, 0);
  w.crane.jib!.slew = 0;
  w.crane.jib!.luff = 30 * RAD;
  const head = designToWorld(w.crane, jibHead(w.crane));
  place(w.wreck, 90, head[2] + 2.2, 0);
  const eye = designToWorld(w.wreck, placeOf('ranger', 'engine')!.eye!);
  place(w.wreck, 90 + head[0] - eye[0], head[2] + 2.2 + head[2] - eye[2], 0);
  w.run(1, [w.op('master'), w.op('starter')]);
  w.run(4);
  w.run(DT, [w.op('starter', 0), w.op('handThrottle', 0.75)]);
  // Her side panels up, the bonnet's top unbolted and lifted off by hand.
  w.wreck.bonnet = [true, true];
  Object.assign(w.sim.state.items['spanner~mech'], { place: 'held', holder: 'mech', hand: 1 }); // (the mechanic's own spanner: docs/MP_BUGS_PLAN.md M5)
  for (let i = 0; i < 4; i++) w.run(DT, [w.mech(w.wreck, 'bolt', i, { ref: 'bonnetTop', args: [1] })]);
  w.run(DT, [w.mech(w.wreck, 'partOff', 0, { ref: 'bonnetTop' })]);
  const top = Object.values(w.sim.state.parts).find((o) => o.place === 'bonnetTop')!;
  w.run(DT, [w.mech(w.wreck, 'partLay', 0, { ref: top.id, args: [95, 70, 0] })]);
  expect(w.wreck.gone).toContain('bonnetTop');
  return w;
}

/** The operator takes the hook from under the head and puts it on an eye (`ref`: the truck's engine, or a part's). */
function hookOn(w: ReturnType<typeof yard>, ref: string, at: number[]): void {
  w.run(DT, [w.op('hookTake', 1, { args: at })]);
  w.run(DT, [w.op('hookAt', 1, { args: at })]);
  w.run(DT, [w.op('hookAttach', 1, { ref })]);
}

const engineEye = (t: TruckState): number[] => designToWorld(t, placeOf(t.spec, 'engine')!.eye!);

describe('an engine is lifted by crane, never by hand', () => {
  it('is too heavy for hands: not off her, nor off the ground', () => {
    const w = setUp();
    for (let i = 0; i < 4; i++) w.run(DT, [w.mech(w.wreck, 'bolt', i, { ref: 'engine', args: [1] })]);
    w.run(DT, [w.mech(w.wreck, 'partOff', 0, { ref: 'engine' })]);
    expect(w.wreck.gone).not.toContain('engine');
    expect(Object.values(w.sim.state.parts).some((o) => o.place === 'engine')).toBe(false);
  });

  it('with her mounting bolts in, the hoist lifts HER by her engine; with them out, the engine comes up out of her and hangs', () => {
    const w = setUp();
    hookOn(w, 'truck-2/engine', engineEye(w.wreck));
    expect(w.crane.winch.hook).toBe('anchored');
    const nose = (): number => designToWorld(w.wreck, [0, 0, -2.2])[1];
    const before = nose();
    w.run(5, [w.op('hoistIn')]);
    w.run(1, [w.op('hoistIn', 0)]);
    expect(nose() - before, 'her front is lifted by it').toBeGreaterThan(0.05);
    expect(w.wreck.gone).not.toContain('engine');
    // Let her down again; the mechanic takes the four bolts out.
    w.run(6, [w.op('hoistOut')]);
    w.run(2, [w.op('hoistOut', 0)]);
    for (let i = 0; i < 4; i++) w.run(DT, [w.mech(w.wreck, 'bolt', i, { ref: 'engine', args: [1] })]);
    w.run(12, [w.op('hoistIn')]);
    w.run(DT, [w.op('hoistIn', 0)]);
    expect(w.wreck.gone).toContain('engine');
    const L = w.crane.winch.load!;
    expect(L).toBeTruthy();
    const part = w.sim.state.parts[L.part];
    expect(part.where).toBe('hook');
    expect(faultIn({ ...w.wreck, gone: [], fit: { engine: part.fit! } } as TruckState, 'engine', 'seized'), 'the seized engine comes out with its fault').toBeGreaterThan(0);
    // It hangs: her jib's head carries its weight.
    w.run(3);
    expect(L.rest).toBe(false);
    expect(w.crane.winch.tension / (L.mass * 9.81)).toBeGreaterThan(0.8);
    expect(w.crane.winch.tension / (L.mass * 9.81)).toBeLessThan(1.25);
    // And the Ranger without it: nothing turns.
    w.run(2, [w.mech(w.wreck, 'master'), w.mech(w.wreck, 'starter')]);
    expect(w.wreck.engine.rpm).toBe(0);
  });

  it('swings as the jib slews, a hand steadies it, and let down it rests; the hook comes off it only then', () => {
    const w = setUp();
    for (let i = 0; i < 4; i++) w.run(DT, [w.mech(w.wreck, 'bolt', i, { ref: 'engine', args: [1] })]);
    hookOn(w, 'truck-2/engine', engineEye(w.wreck));
    w.run(8, [w.op('hoistIn')]);
    w.run(DT, [w.op('hoistIn', 0)]);
    const L = w.crane.winch.load!;
    // Slewed round: the load lags behind the head, and swings.
    let most = 0;
    w.run(3, [w.op('jibRight')], () => {
      const h = designToWorld(w.crane, jibHead(w.crane));
      most = Math.max(most, Math.hypot(h[0] - L.pos[0], h[2] - L.pos[2]));
    });
    w.run(DT, [w.op('jibRight', 0)]);
    expect(most, 'it swings').toBeGreaterThan(0.08);
    // The mechanic's hand on it: it steadies under the head.
    for (let i = 0; i < 180; i++) {
      const h = designToWorld(w.crane, jibHead(w.crane));
      w.run(DT, [w.mech(w.crane, 'guide', 1, { args: [h[0], L.pos[1] - 0.3, h[2]] })]);
    }
    const h = designToWorld(w.crane, jibHead(w.crane));
    expect(Math.hypot(h[0] - L.pos[0], h[2] - L.pos[2]), 'steadied').toBeLessThan(0.1);
    // Hanging, the hook will not come off it.
    w.run(DT, [w.op('hookTake', 1, { args: L.pos })]);
    expect(w.crane.winch.load).toBeTruthy();
    // Let down onto the ground: it rests, and then the hook comes off: it lies there.
    w.run(12, [w.op('hoistOut')]);
    w.run(1, [w.op('hoistOut', 0)]);
    expect(L.rest).toBe(true);
    const id = L.part;
    w.run(DT, [w.op('hookTake', 1, { args: L.pos })]);
    expect(w.crane.winch.load).toBeNull();
    expect(w.sim.state.parts[id].where).toBe('lying');
    // (And a hand cannot lift it from there.)
    w.run(DT, [w.mech(w.wreck, 'partTake', 0, { ref: id })]);
    expect(w.sim.state.parts[id].where).toBe('lying');
  });

  it('a new engine from the ground into her empty bay, guided by hand: it seats, loose; bolted in, she starts and runs', () => {
    const w = setUp();
    // Her seized one out and away (as above, quickly).
    for (let i = 0; i < 4; i++) w.run(DT, [w.mech(w.wreck, 'bolt', i, { ref: 'engine', args: [1] })]);
    hookOn(w, 'truck-2/engine', engineEye(w.wreck));
    w.run(8, [w.op('hoistIn')]);
    w.run(DT, [w.op('hoistIn', 0)]);
    w.run(3, [w.op('jibRight')]);
    w.run(DT, [w.op('jibRight', 0)]);
    w.run(14, [w.op('hoistOut')]);
    w.run(DT, [w.op('hoistOut', 0)]);
    const old = w.crane.winch.load!;
    expect(old.rest).toBe(true);
    w.run(DT, [w.op('hookTake', 1, { args: old.pos })]);
    w.run(DT, [w.op('hookDrop')]);
    // A new one, bought: lying on the ground by her, the other way round under the jib.
    const head0 = designToWorld(w.crane, jibHead(w.crane));
    w.run(3, [w.op('jibLeft')]);
    w.run(3, [w.op('jibLeft')]);
    w.run(DT, [w.op('jibLeft', 0)]);
    const head = designToWorld(w.crane, jibHead(w.crane));
    void head0;
    w.sim.state.parts['engine@new#1'] = { id: 'engine@new#1', kind: 'ranger', place: 'engine', from: 'rack', where: 'lying', holder: null, hand: 0, at: [head[0], head[2]], yaw: 0, on: null, fit: { part: 'engine:diesel-heavy', wear: 0, faults: {} } };
    const eye = eyeOf(w.sim.state, w.sim.state.parts['engine@new#1'])!;
    w.run(6, [w.op('hoistOut')]);
    w.run(DT, [w.op('hoistOut', 0)]);
    hookOn(w, 'part:engine@new#1', eye);
    const L = w.crane.winch.load!;
    expect(L).toBeTruthy();
    // Up, and slewed back over her bay.
    w.run(10, [w.op('hoistIn')]);
    w.run(DT, [w.op('hoistIn', 0)]);
    expect(L.rest).toBe(false);
    w.run(3, [w.op('jibRight')]);
    w.run(DT, [w.op('jibRight', 0)]);
    // Lowered, the mechanic guiding it onto her engine's place, eye to eye.
    const bay = engineEye(w.wreck);
    let seated = false;
    for (let i = 0; i < 60 * 20 && !seated; i++) {
      w.run(DT, [w.mech(w.crane, 'guide', 1, { args: [bay[0], L.pos[1] - 0.3, bay[2]] }), w.op('hoistOut', Math.hypot(bay[0] - L.pos[0], bay[2] - L.pos[2]) < 0.06 ? 1 : 0)]);
      seated = !w.wreck.gone.includes('engine');
    }
    w.run(DT, [w.op('hoistOut', 0)]);
    expect(seated, 'it seats in her').toBe(true);
    expect(w.crane.winch.load).toBeNull();
    expect(w.crane.winch.anchor).toBe('truck-2/engine');
    expect(w.wreck.unbolted.engine, 'loose').toBe(15);
    expect(faultIn(w.wreck, 'engine', 'seized')).toBe(0);
    // Bolted in, the hook off, she starts.
    for (let i = 0; i < 4; i++) w.run(DT, [w.mech(w.wreck, 'bolt', i, { ref: 'engine', args: [0] })]);
    expect(w.wreck.unbolted.engine ?? 0).toBe(0);
    w.run(DT, [w.op('hookTake', 1, { args: bay })]);
    w.run(DT, [w.op('hookDrop')]);
    w.run(1, [w.mech(w.wreck, 'master'), w.mech(w.wreck, 'stop', 0), w.mech(w.wreck, 'starter')]);
    w.run(5);
    w.run(DT, [w.mech(w.wreck, 'starter', 0)]);
    w.run(3);
    expect(w.wreck.engine.running).toBe(true);
    expect(CONFIG.hoist.seatReach).toBeGreaterThan(0);
  });

  it('the mechanic says when her engine is loose, or out; an engine out is a crane job', () => {
    const w = yard();
    w.wreck.unbolted.engine = 1;
    expect(mechanicHint(w.wreck, w.sim.state).notice).toMatch(/loose on its mounts/);
    w.wreck.gone.push('engine');
    expect(mechanicHint(w.wreck, w.sim.state).notice).toMatch(/no engine/);
    expect(severityOf(w.wreck)).toBe(3);
  });
});
