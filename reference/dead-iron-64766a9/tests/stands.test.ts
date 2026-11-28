import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { newPart } from '../src/sim/parts';
import { rebuildRefusal } from '../src/sim/rebuild';
import { surfaceCells } from '../src/sim/restore';
import { Simulation } from '../src/sim/simulation';
import { onStand, stands } from '../src/sim/stands';
import { REGION } from '../src/world/region';
import type { ItemState } from '../src/sim/world';

/**
 * WORK STANDS (sim/stands.ts; owner, 21 Nov 2026: a jig to hold a part up conveniently, and turn
 * it): a part clamped at working height in the workshop, turned round and tipped over, worked on
 * there, taken off again. On the proving ground, whose stands are by its bench.
 */
const DT = 1 / 60;
const R = CONFIG.restore;

function yard() {
  const sim = new Simulation(['healthy'], ['ranger'], 0);
  sim.addPlayer('p', 'Fitter');
  const t = sim.state.trucks['truck-1'];
  const go = (control: string, value = 1, extra: object = {}) => sim.step([{ playerId: 'p', targetId: t.id, control, value, ...extra }], DT);
  return { sim, t, go };
}
const item = (sim: Simulation, kind: ItemState['kind']): ItemState => {
  const it: ItemState = { id: `${kind}#t`, kind, place: 'held', holder: 'p', hand: 0, amount: R.cans, on: null };
  sim.state.items[it.id] = it;
  return it;
};

describe('work stands', () => {
  it('stand in the workshop, by the bench, at working height', () => {
    const all = stands();
    expect(all.length).toBeGreaterThanOrEqual(2);
    for (const st of all) {
      expect(Math.hypot(st.x - REGION.bench.x, st.z - REGION.bench.z)).toBeLessThan(8);
      expect(st.y).toBeGreaterThan(0.9);
    }
  });

  it('a panel in your hands is clamped on one; the stand takes one part; an engine is too heavy for it', () => {
    const { sim, go } = yard();
    const id = newPart(sim.state, 'ranger', 'wingR', 'p', 1)!;
    go('partStand', 0, { ref: id });
    expect(sim.state.parts[id]).toMatchObject({ where: 'stand', on: 'stand-0', holder: null });
    expect(onStand(sim.state, 'stand-0')?.id).toBe(id);
    // A second on the same stand: no.
    const door = newPart(sim.state, 'ranger', 'doorR', 'p', 1)!;
    go('partStand', 0, { ref: door });
    expect(sim.state.parts[door].where).toBe('held');
    // On the other: yes.
    go('partStand', 1, { ref: door });
    expect(sim.state.parts[door].where).toBe('stand');
    // An engine (off the crane, as it were, into hands it cannot be in): refused.
    const eng = newPart(sim.state, 'ranger', 'engine', 'p', 1)!;
    sim.state.parts[eng].where = 'held';
    sim.state.parts[eng].holder = 'p';
    delete sim.state.parts[door];
    go('partStand', 1, { ref: eng });
    expect(sim.state.parts[eng].where).toBe('held');
  });

  it('turned round and tipped over, and taken off square again', () => {
    const { sim, go } = yard();
    const id = newPart(sim.state, 'ranger', 'bonnetTop', 'p', 1)!;
    go('partStand', 0, { ref: id });
    go('standTurn', 1, { ref: id, args: [Math.PI / 4, Math.PI / 2] });
    expect(sim.state.parts[id].yaw).toBeCloseTo(Math.PI / 4);
    expect(sim.state.parts[id].roll).toBeCloseTo(Math.PI / 2);
    // (Right round comes back to the start.)
    go('standTurn', 1, { ref: id, args: [Math.PI * 2 + 0.1, 0] });
    expect(sim.state.parts[id].yaw).toBeCloseTo(0.1);
    go('partTake', 1, { ref: id });
    expect(sim.state.parts[id].where).toBe('held');
    expect(sim.state.parts[id].roll).toBeUndefined();
  });

  it('on a stand a panel is worked as in the workshop: brushed, primed, painted', () => {
    const { sim, go } = yard();
    const id = newPart(sim.state, 'ranger', 'wingR', 'p', 1)!;
    sim.state.parts[id].look = { age: 0.8, livery: 0 };
    go('partStand', 0, { ref: id });
    const key = [...surfaceCells('ranger', 'wingR')!.keys][40];
    const at = key.split(',').map((n) => (Number(n) + 0.5) * R.cell);
    for (const [kind, want] of [['brush', 1], ['primer', 2], ['paint', 3]] as const) {
      for (const it of Object.values(sim.state.items)) if (it.holder === 'p') it.place = 'home';
      item(sim, kind);
      for (let i = 0; i < 20; i++) go('restore', 0.1, { ref: `part:${id}`, args: at });
      expect(sim.state.parts[id].work?.[key]?.[0], kind).toBe(want);
    }
  });

  it("a rebuild kit goes on a part on a stand (it is down, in the workshop)", () => {
    const { sim, go } = yard();
    const id = newPart(sim.state, 'ranger', 'starter', 'p', 1)!;
    go('partStand', 0, { ref: id });
    const kit = item(sim, 'kitStarter');
    expect(rebuildRefusal(sim.state, kit, sim.state.parts[id])).toBeNull();
  });
});
