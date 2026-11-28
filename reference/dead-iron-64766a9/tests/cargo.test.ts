import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { cargoOn, footprint, heightOf, roomFor } from '../src/sim/cargo';
import { newPart } from '../src/sim/parts';
import { stepRewards } from '../src/sim/rewards';
import { Simulation } from '../src/sim/simulation';
import { specOf } from '../src/sim/specs';

/**
 * CARRYING (run 2, P8; sim/cargo.ts): a part on a load floor takes the room its shape takes and
 * goes only where it fits; its weight rides where it lies. And the time to get a dead truck going.
 */
const DT = 1 / 60;

function yard(kinds: string[] = ['ranger']) {
  const sim = new Simulation(kinds.map(() => 'healthy' as const), kinds, 0);
  sim.addPlayer('p', 'Loader');
  // (A Scout's small generator, change set 283, taken off her floor: these measure her floor empty.)
  for (const o of Object.values(sim.state.parts)) if (o.kind === 'generator') delete sim.state.parts[o.id];
  return sim;
}
/** A new part into the hand, then put on a truck's floor where asked (it goes where it fits nearest that). */
function load(sim: Simulation, truck: string, kind: string, place: string, x = 0, z = 1.5, yaw = 0): boolean {
  const id = newPart(sim.state, kind, place, 'p', 1)!;
  sim.step([{ playerId: 'p', targetId: truck, control: 'partStow', value: 1, ref: id, args: [x, z, yaw] }], DT);
  const ok = sim.state.parts[id].where === 'carried';
  if (!ok) delete sim.state.parts[id];
  return ok;
}

describe('carrying', () => {
  it("a part lies on her floor where it fits, clear of what is there, and every one within her floor's bounds", () => {
    const sim = yard();
    // (A Ranger comes without her old load (CONFIG.parts.leftOff): her bed takes a heavy wheel.
    // With her load put back in, a spare wheel and crates, one wheel and no more. The Carrier's deck takes several.)
    expect(load(sim, 'truck-1', 'ranger', 'wheel0')).toBe(true);
    const old = yard();
    old.state.trucks['truck-1'].gone = old.state.trucks['truck-1'].gone.filter((g) => g !== 'load');
    expect(load(old, 'truck-1', 'ranger', 'wheel0')).toBe(true);
    const lorry = yard(['carrier']);
    const F = specOf(lorry.state.trucks['truck-1']).loadFloor!;
    const C = CONFIG.parts.cargo;
    // Heavy wheels, all asked for in the same place: each goes beside the last, until her bed is full.
    let n = 0;
    while (n < 40 && load(lorry, 'truck-1', 'ranger', 'wheel0')) n++;
    expect(n).toBeGreaterThanOrEqual(3);
    expect(n).toBeLessThan(40);
    // (Those on her floor, side by side; the rest stacked on them: change set 214.)
    const on = cargoOn(lorry.state, 'truck-1').filter((o) => !o.lift);
    const rooms = on.map((o) => footprint(o.kind, o.place, o.at[0], o.at[1], o.yaw)!);
    for (const r of rooms) {
      expect(r.x0).toBeGreaterThanOrEqual(-F.x - C.overhang - 1e-6);
      expect(r.x1).toBeLessThanOrEqual(F.x + C.overhang + 1e-6);
      expect(r.z0).toBeGreaterThanOrEqual(F.z[0] - C.overhang - 1e-6);
      expect(r.z1).toBeLessThanOrEqual(F.z[1] + C.tail + 1e-6);
    }
    for (let i = 0; i < rooms.length; i++)
      for (let j = i + 1; j < rooms.length; j++) {
        const [a, b] = [rooms[i], rooms[j]];
        expect(a.x1 <= b.x0 || b.x1 <= a.x0 || a.z1 <= b.z0 || b.z1 <= a.z0, `${i} and ${j} overlap`).toBe(true);
      }
    // Full of wheels, she still takes a starter in a corner.
    expect(load(lorry, 'truck-1', 'ranger', 'starter')).toBe(true);
  });

  it('a Ranger as she comes takes three wheels, two wings, a radiator and a starter, stacked, in any order (owner: "fill the bed")', () => {
    for (const order of [
      ['wheel0', 'wheel1', 'wingL', 'wingR', 'wheel2', 'radiator', 'starter'],
      ['wingL', 'wingR', 'wheel0', 'wheel1', 'wheel2', 'radiator', 'starter'],
      ['radiator', 'wheel0', 'wingL', 'wheel1', 'wingR', 'starter', 'wheel2'],
    ]) {
      const sim = yard();
      // (Her own spare wheel, when she carries one (change set 216), is the third wheel.)
      const spare = Object.keys(sim.state.parts).some((k) => k.startsWith('wheel@spare'));
      for (const p of order.filter((p) => !(spare && p === 'wheel2'))) expect(load(sim, 'truck-1', 'ranger', p, 0, 2.5), `${order.join(' ')}: ${p}`).toBe(true);
      const on = cargoOn(sim.state, 'truck-1');
      const C = CONFIG.parts.cargo;
      // Nothing higher than the pile is let go, and nothing hangs in the air: each rests on what is under it.
      for (let i = 0; i < 10; i++) sim.step([], DT);
      for (const o of on) expect((o.lift ?? 0) + heightOf(o.kind, o.place)).toBeLessThanOrEqual(C.high + 1e-6);
      expect(on.some((o) => (o.lift ?? 0) > 0.3), 'stacked').toBe(true);
    }
  });

  it('takes what is under a pile out, and what was on it comes down onto the floor', () => {
    const sim = yard();
    expect(load(sim, 'truck-1', 'ranger', 'wheel0', -0.5, 2.3)).toBe(true);
    expect(load(sim, 'truck-1', 'ranger', 'wheel1', -0.5, 2.3)).toBe(true);
    const [low, high] = cargoOn(sim.state, 'truck-1').sort((a, b) => (a.lift ?? 0) - (b.lift ?? 0));
    expect(high.lift).toBeGreaterThan(0.3);
    sim.step([{ playerId: 'p', targetId: 'truck-1', control: 'partTake', value: 1, ref: low.id }], DT);
    expect(sim.state.parts[low.id].where).toBe('held');
    sim.step([], DT);
    expect(sim.state.parts[high.id].lift ?? 0).toBe(0);
  });

  it("a whole engine fills much of a small truck's floor; a long thing does not go on it at all", () => {
    const sim = yard(['scout']);
    // A Scout carries a Ranger's engine (turned to fit) and then has little room left.
    expect(load(sim, 'truck-1', 'ranger', 'engine')).toBe(true);
    expect(load(sim, 'truck-1', 'ranger', 'wheel0')).toBe(false);
    // A Ranger's bed side is longer than her floor every way round.
    const sim2 = yard(['scout']);
    const id = newPart(sim2.state, 'ranger', 'bedSideR', 'p', 1)!;
    expect(roomFor(sim2.state, sim2.state.parts[id], 'truck-1', 0, 1, 0)).toBeNull();
  });

  it('a long part rides sticking out over her tail', () => {
    const sim = yard(['scout']);
    // A Ranger's bonnet top is longer than a Scout's floor: it goes in, over her tail, and only so.
    const id = newPart(sim.state, 'ranger', 'bonnetTop', 'p', 1)!;
    const at = roomFor(sim.state, sim.state.parts[id], 'truck-1', 0, 1, 0)!;
    expect(at).toBeTruthy();
    const r = footprint('ranger', 'bonnetTop', at.x, at.z, at.yaw)!;
    expect(r.z1).toBeGreaterThan(specOf(sim.state.trucks['truck-1']).loadFloor!.z[1] + CONFIG.parts.cargo.overhang);
  });

  it('its weight rides where it lies: an engine in her bed, behind her middle, sits her down at the back', () => {
    const settle = (sim: Simulation) => {
      for (let i = 0; i < 60 * 4; i++) sim.step([], DT);
      const t = sim.state.trucks['truck-1'];
      // (Her springs' lengths: front pair, back pair.)
      return { front: (t.wheels[0].length + t.wheels[1].length) / 2, back: (t.wheels[2].length + t.wheels[3].length) / 2 };
    };
    const empty = yard();
    empty.state.trucks['truck-1'].gone.push('load');
    const bare = settle(empty);
    const sim = yard();
    const F = specOf(sim.state.trucks['truck-1']).loadFloor!;
    // (Her own load out of her bed first, to make room; the truck to compare her with likewise.)
    sim.state.trucks['truck-1'].gone.push('load');
    expect(load(sim, 'truck-1', 'ranger', 'engine', 0, F.z[1])).toBe(true);
    const laden = settle(sim);
    expect(sim.state.trucks['truck-1'].cargo).toBeGreaterThan(400);
    // The back springs pressed down far more than the front.
    expect(bare.back - laden.back).toBeGreaterThan(0.01);
    expect(bare.back - laden.back).toBeGreaterThan(2 * Math.abs(bare.front - laden.front));
  });

  it('the time to get a dead truck going is counted from when someone first came to her, and told when she runs', () => {
    const sim = yard();
    const t = sim.state.trucks['truck-1'];
    sim.state.players.p.pose = { position: [t.pos[0] + 2, 0, t.pos[2]], head: [t.pos[0] + 2, 1.7, t.pos[2], 0, 0, 0, 1], left: null, right: null };
    sim.state.tick = 0;
    stepRewards(sim.state);
    expect(t.reached).toBe(sim.state.time);
    sim.state.time += 754;
    t.engine.running = true;
    stepRewards(sim.state);
    expect(sim.state.rewards!.log.some((l) => /after 12 min 34 s/.test(l.label))).toBe(true);
  });
});
