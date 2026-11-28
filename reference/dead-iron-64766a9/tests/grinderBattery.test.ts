import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { genPlug, genStart, placeGen } from '../src/sim/generator';
import { refusal, surfaceCells, workAt } from '../src/sim/restore';
import { Simulation } from '../src/sim/simulation';
import { REGION } from '../src/world/region';

/**
 * THE CORDLESS GRINDER (change set 283; CONFIG.restore.grinderBattery; owner: "The grinder can be
 * battery powered and batteries could be changed in the shed or on the generator"): out of the
 * workshop it runs on its battery and stops flat; its battery charges on the bench in the barn, or on
 * a running generator's socket; in the workshop it never runs down.
 */
const B = CONFIG.restore.grinderBattery;
const R = CONFIG.restore;

function field() {
  const sim = new Simulation(['healthy'], ['ranger'], 0);
  sim.addPlayer('p', 'Grinder');
  const s = sim.state;
  const t = s.trucks['truck-1'];
  const g = s.items.grinder;
  Object.assign(g, { place: 'held', holder: 'p', hand: 1 });
  // (Out on the field, well away from the bench: the proving ground's workshop is by the bench.)
  const out: [number, number, number] = [REGION.bench.x + 60, 1, REGION.bench.z + 60];
  const shop: [number, number, number] = [REGION.bench.x, 0, REGION.bench.z];
  return { sim, s, t, g, out, shop };
}

describe('the cordless grinder', () => {
  it('comes charged, grinds out on the field, and runs down to flat; in the workshop it never runs down', () => {
    const { s, t, g, out, shop } = field();
    expect(g.amount).toBe(1);
    const target = { truck: t, place: 'wingR' };
    t.gone = t.gone.filter((x) => x !== 'wingR');
    expect(refusal(target, g, out, s), 'out on the field, on its battery').toBeNull();
    const surf = surfaceCells('ranger', 'wingR')!;
    const p = [...surf.keys][0].split(',').map((n) => (Number(n) + 0.5) * R.cell) as [number, number, number];
    workAt(s, target, g, p, 30, out);
    expect(g.amount).toBeCloseTo(1 - 30 / B.runFor, 3);
    g.amount = 0;
    expect(refusal(target, g, out, s)).toBe('flat');
    expect(refusal(target, g, shop, s), 'in the workshop: on the mains').toBeNull();
    const before = g.amount;
    workAt(s, target, g, p, 5, shop);
    expect(g.amount).toBe(before);
  });

  it('charges back up put back on the bench in the barn', () => {
    const { sim, g } = field();
    g.amount = 0;
    Object.assign(g, { place: 'home', holder: null });
    for (let k = 0; k < 60 * B.shedFor * 0.5; k++) sim.step([], 1 / 60);
    expect(g.amount).toBeGreaterThan(0.45);
    expect(g.amount).toBeLessThan(0.55);
    for (let k = 0; k < 60 * B.shedFor * 0.6; k++) sim.step([], 1 / 60);
    expect(g.amount).toBe(1);
  });

  it('charges on a running generator, put down beside it with its charger in a socket; not on a stopped one', () => {
    const { sim, s, t, g, out } = field();
    g.amount = 0;
    const id = placeGen(s, out[0], out[2], 0, 5, true);
    s.players.p.pose = { position: [out[0] + 2, 1.6, out[2]], quat: [0, 0, 0, 1] } as never;
    expect(genPlug(s, id, g.id, 'p', true)).toBe(true);
    expect(refusal({ truck: t, place: 'wingR' }, g, out, s), 'on charge: it does not grind').toBe('charging');
    // Put down beside it.
    Object.assign(g, { place: 'ground', holder: null, at: [out[0] + 1, 0, out[2]] });
    for (let k = 0; k < 600; k++) sim.step([], 1 / 60);
    expect(g.amount, 'its generator stopped: nothing').toBe(0);
    genStart(s, id);
    for (let k = 0; k < 60 * 5; k++) sim.step([], 1 / 60);
    const at = g.amount;
    for (let k = 0; k < 60 * 30; k++) sim.step([], 1 / 60);
    expect(g.amount - at, 'thirty seconds on a running generator').toBeGreaterThan((0.85 * 30) / B.genFor);
    expect(g.plug).toBe(id);
  });
});
