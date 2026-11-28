import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Intent } from '../src/core/intents';
import { Simulation } from '../src/sim/simulation';
import { roomOn } from '../src/view/itemsView';
import { deskAim, jetMass, newJet, stepJet, toggleLit, type JetInput, type JetState, type Vec3 } from '../src/jetsuit/flight';

// The jet suit (docs/JET_SUIT_PLAN.md): flown in Node on flat ground.
const J = CONFIG.jetSuit;
const flat = { ground: () => 0 };
const down: Vec3 = [0, -1, 0];
const input = (l: number, r = l, aim: [Vec3, Vec3] = [down, down]): JetInput => ({ throttle: [l, r], aim });

function lit(fuel = J.tank): JetState {
  const s = newJet([0, 0, 0], fuel);
  toggleLit(s);
  fly(s, input(0), J.startFor + 0.1);
  return s;
}
/** Run `secs` of flight at a steady input, in frames of 1/72 s. */
function fly(s: JetState, inp: JetInput, secs: number, env = flat) {
  const events: ReturnType<typeof stepJet> = [];
  for (let t = 0; t < secs; t += 1 / 72) events.push(...stepJet(s, inp, env, 1 / 72));
  return events;
}

describe('jet suit', () => {
  it('lights up over startFor seconds, and will not light dry', () => {
    const s = newJet([0, 0, 0], J.tank);
    toggleLit(s);
    expect(fly(s, input(1), J.startFor / 2).some((e) => e.type === 'lit')).toBe(false);
    expect(s.lit).toBe('starting');
    expect(fly(s, input(1), J.startFor).some((e) => e.type === 'lit')).toBe(true);
    const dry = newJet([0, 0, 0], 0);
    toggleLit(dry);
    expect(dry.lit).toBe('off');
  });

  it('does not lift at idle, and lifts at full throttle with thrust to spare', () => {
    const s = lit();
    fly(s, input(0), 2);
    expect(s.airborne).toBe(false);
    const weight = jetMass(s) * J.gravity;
    const full = 2 * J.arm + J.back;
    expect(full / weight).toBeGreaterThan(1.2);
    expect(full / weight).toBeLessThan(1.5);
    fly(s, input(1), 4);
    expect(s.airborne).toBe(true);
    expect(s.pos[1]).toBeGreaterThan(2);
  });

  it('spools up with lag: well short of full thrust half a second after the throttle opens', () => {
    const s = lit();
    fly(s, input(1), 0.5);
    const after = s.thrust[0] + s.thrust[1] + s.thrust[2];
    expect(after).toBeLessThan(0.75 * (2 * J.arm + J.back));
    fly(s, input(1), 3);
    expect(s.thrust[0] + s.thrust[1] + s.thrust[2]).toBeGreaterThan(0.95 * (2 * J.arm + J.back));
  });

  it('falls when the throttle drops, and lands', () => {
    const s = lit();
    fly(s, input(1), 4.5);
    const top = s.pos[1];
    const ev = fly(s, input(0), 8);
    expect(s.pos[1]).toBe(0);
    expect(s.airborne).toBe(false);
    const landed = ev.find((e) => e.type === 'landed');
    expect(landed && landed.type === 'landed' && landed.speed).toBeGreaterThan(J.hardLanding);
    expect(top).toBeGreaterThan(3);
  });

  it('hovers on a held throttle, and flies forward with the arms swung back', () => {
    const s = lit();
    // Find a hover throttle by holding height with a simple hand on it (as a pilot does).
    let thr = 0.8;
    for (let t = 0; t < 20; t += 1 / 72) {
      const want = 5;
      thr = Math.max(0, Math.min(1, 0.85 + 0.08 * (want - s.pos[1]) - 0.15 * s.vel[1]));
      stepJet(s, input(thr), flat, 1 / 72);
    }
    expect(Math.abs(s.pos[1] - 5)).toBeLessThan(0.6);
    expect(Math.abs(s.pos[0]) + Math.abs(s.pos[2])).toBeLessThan(0.01);
    const aim = deskAim(0, 1, 0, J.desk.armDeg, [0, 0, 0]);
    for (let t = 0; t < 6; t += 1 / 72) {
      thr = Math.max(0, Math.min(1, 0.9 + 0.08 * (5 - s.pos[1]) - 0.15 * s.vel[1]));
      stepJet(s, input(thr, thr, [aim, aim]), flat, 1 / 72);
    }
    // (Heading 0 looks north, -z.)
    expect(s.vel[2]).toBeLessThan(-5);
    expect(Math.abs(s.vel[0])).toBeLessThan(0.1);
  });

  it('steers by one arm: the right arm swung out to the right pushes you left', () => {
    const s = lit();
    const out: Vec3 = [0.5, -0.866, 0];
    fly(s, input(1, 1, [down, out]), 2);
    expect(s.vel[0]).toBeLessThan(-0.5);
  });

  it('turns by the arms: one pushing forward and one back twists you round, only in the air (owner, 28 Nov 2026)', () => {
    const tip = Math.sin(40 * Math.PI / 180);
    const dn = -Math.cos(40 * Math.PI / 180);
    // Left exhaust back (+z: pushed forward), right exhaust forward (-z: pushed back), arms 0.4 m out.
    const aim: [Vec3, Vec3] = [[0, dn, tip], [0, dn, -tip]];
    const arm: [Vec3, Vec3] = [[-0.4, -0.3, -0.2], [0.4, -0.3, -0.2]];
    const ground = lit();
    fly(ground, { throttle: [0.05, 0.05], aim, arm }, 1);
    expect(ground.airborne).toBe(false);
    expect(ground.turned).toBe(0);
    const s = lit();
    fly(s, input(1), 2);
    expect(s.airborne).toBe(true);
    s.turned = 0;
    fly(s, { throttle: [1, 1], aim, arm }, 1);
    // (Left pushed forward, right pushed back: round to the right, which is - about the vertical.)
    expect(s.turned).toBeLessThan(-0.5);
    expect(Math.abs(s.yawRate)).toBeLessThanOrEqual((J.yaw.most * Math.PI) / 180 + 1e-9);
    // Both the same way: pushed along, not turned; and let go of the twist, the turn stops.
    const t = lit();
    fly(t, input(1), 2);
    t.turned = 0;
    fly(t, { throttle: [1, 1], aim: [aim[0], aim[0]], arm }, 1);
    expect(Math.abs(t.turned)).toBeLessThan(1e-6);
    fly(s, { throttle: [1, 1], aim: [down, down], arm }, 0.5);
    expect(Math.abs(s.yawRate)).toBeLessThan(0.01);
  });

  it('hovers about eight minutes on a full tank (a little more than the real suit)', () => {
    const s = lit();
    let t = 0;
    let thr = 0.85;
    while (s.fuel > 0 && t < 1200) {
      thr = Math.max(0, Math.min(1, 0.85 + 0.08 * (3 - s.pos[1]) - 0.15 * s.vel[1]));
      stepJet(s, input(thr), flat, 1 / 30);
      t += 1 / 30;
    }
    expect(t / 60).toBeGreaterThan(6.5);
    expect(t / 60).toBeLessThan(10);
    // Out of fuel it flames out and comes down.
    expect(s.lit).toBe('off');
    fly(s, input(1), 10);
    expect(s.pos[1]).toBe(0);
  });

  it('is pushed off a tree trunk low down', () => {
    const s = lit();
    const env = { ground: () => 0, trunks: () => [{ x: 0, z: -3, r: 0.3 }] };
    const aim = deskAim(0, 1, 0, J.desk.armDeg, [0, 0, 0]);
    for (let t = 0; t < 4; t += 1 / 72) {
      const thr = Math.max(0, Math.min(1, 0.9 + 0.1 * (2 - s.pos[1]) - 0.2 * s.vel[1]));
      stepJet(s, input(thr, thr, [aim, aim]), env, 1 / 72);
      expect(Math.hypot(s.pos[0], s.pos[2] + 3)).toBeGreaterThan(0.64);
    }
  });
});

/** The suit as a thing (change set 292; owner, 28 Nov 2026): bought at the barn, carried on any vehicle, put on and taken off where it lies. */
describe('jet suit: buying, carrying, wearing', () => {
  const DT = 1 / 60;
  function game() {
    const kinds = Object.keys(CONFIG.kit.loadout);
    const sim = new Simulation(kinds.map(() => 'healthy' as const), kinds);
    sim.addPlayer('p1', 'Tester');
    sim.state.rewards!.total = 10000;
    const go = (control: string, extra: Partial<Intent> = {}) => sim.step([{ playerId: 'p1', targetId: '', control, value: 1, ...extra } as Intent], DT);
    return { sim, go, kinds };
  }

  it('no truck goes out with one: it is bought off the shelves, its tank full', () => {
    const { sim, go } = game();
    expect(Object.values(sim.state.items).some((i) => i.kind === 'jetsuit')).toBe(false);
    const before = sim.state.rewards!.total;
    go('itemNew', { ref: 'jetsuit', value: 1 });
    const suit = Object.values(sim.state.items).find((i) => i.kind === 'jetsuit')!;
    expect(suit.place).toBe('held');
    expect(suit.amount).toBe(J.comesWith);
    expect(before - sim.state.rewards!.total).toBe(CONFIG.shop.kit.jetsuit);
  });

  it('every vehicle with stores takes one beside her own loadout', () => {
    const { sim, kinds } = game();
    kinds.forEach((kind, i) => {
      if (kind === 'kelso') return;
      expect(roomOn(sim.state, `truck-${i + 1}`, kind, 'jetsuit'), kind).toBeGreaterThanOrEqual(0);
    });
  });

  it('set down on the ground, it is put on there; taken off, it is set down where asked', () => {
    const { sim, go } = game();
    go('itemNew', { ref: 'jetsuit', value: 1 });
    const id = Object.values(sim.state.items).find((i) => i.kind === 'jetsuit')!.id;
    go('itemLay', { ref: id, args: [3, 4, 0] });
    expect(sim.state.items[id].place).toBe('ground');
    go('suitWear', { ref: id, value: 1 });
    expect(sim.state.items[id].place).toBe('worn');
    expect(sim.state.items[id].holder).toBe('p1');
    go('suitWear', { ref: id, value: 0, args: [5, 6, 1] });
    const it = sim.state.items[id];
    expect(it.place).toBe('ground');
    expect(it.holder).toBe(null);
    expect(it.at![0]).toBe(5);
    expect(it.at![2]).toBe(6);
    // (Picked up from there and stowed on a truck as anything else.)
    go('itemTake', { ref: id, value: 1 });
    expect(sim.state.items[id].place).toBe('held');
    go('itemStow', { ref: id, targetId: 'truck-1' });
    expect(sim.state.items[id].place).toBe('stowed');
    expect(sim.state.items[id].stow).toBe('truck-1');
  });
});
