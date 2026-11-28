import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Intent } from '../src/core/intents';
import { ClientSession } from '../src/net/clientSession';
import { HostSession } from '../src/net/hostSession';
import { LoopbackHost } from '../src/net/transport';
import { WorkReceiver, WorkSender, withoutWork } from '../src/net/workSync';
import { allOut, placeOf } from '../src/sim/parts';
import { stepRestore, surfaceCells } from '../src/sim/restore';
import { Simulation } from '../src/sim/simulation';
import type { ItemState, TruckState } from '../src/sim/world';

/**
 * RESTORING ONE TRUCK TOGETHER (run 3, S4; net/workSync.ts): two players working the same
 * truck, one hosting and one joined; the host's work reaches the joined player cell by cell, and
 * each snapshot carries only what has changed.
 */
const R = CONFIG.restore;
const DT = 1 / 60;
const tick = () => new Promise<void>((r) => setTimeout(r, 0));

function oldTruck(sim: Simulation): TruckState {
  const t = sim.state.trucks['truck-1'];
  t.decay = { seed: 1, livery: 0, age: 0.8, missing: { doors: [false, false], panels: [false, false], parts: [] }, trouble: { coolant: 1, oil: 1 }, tyres: [1, 1, 1, 1], brakes: [false, false] } as unknown as TruckState['decay'];
  t.gone = t.gone.filter((g) => !['wingL', 'wingR', 'doorL', 'doorR'].includes(g));
  return t;
}
const brush = (sim: Simulation, who: string): ItemState => {
  const it: ItemState = { id: `brush@${who}`, kind: 'brush', place: 'held', holder: who, hand: 1, amount: 0, on: null };
  sim.state.items[it.id] = it;
  return it;
};
const middles = (place: string): [number, number, number][] => [...surfaceCells('ranger', place)!.keys].map((k) => k.split(',').map((n) => (Number(n) + 0.5) * R.cell) as [number, number, number]);

async function room() {
  const sim = new Simulation(['healthy'], ['ranger'], 0);
  sim.addPlayer('player-1', 'Host');
  const wire = new LoopbackHost();
  const host = new HostSession(sim, wire, '12345');
  const c = wire.client();
  const client = new ClientSession(c, 'Mate', 0, () => sim.state.time);
  // (Every message the joined player is sent, as the wire carries it: to measure it.)
  const sizes: number[] = [];
  const hear = c.onMessage;
  c.onMessage = (m) => {
    sizes.push(JSON.stringify(m).length);
    hear(m);
  };
  await tick();
  await tick();
  const t = oldTruck(sim);
  return { sim, host, client, t, sizes };
}

describe('restoring one truck together', () => {
  it('two players brush the same truck at once, one on the host and one joined: both see all of it', async () => {
    const { sim, host, client, t } = await room();
    brush(sim, 'player-1');
    brush(sim, 'player-2');
    const wing = middles('wingR');
    const door = middles('doorR');
    for (let i = 0; i < 40; i++) {
      // The host's player at the wing, the mate at the door: their intents, each in their own hand.
      const mate: Intent[] = [{ playerId: 'player-2', targetId: t.id, control: 'restore', value: 0.1, args: door[(i * 7) % door.length] }];
      client.sendIntents(mate);
      await tick();
      sim.step([{ playerId: 'player-1', targetId: t.id, control: 'restore', value: 0.1, args: wing[(i * 7) % wing.length] }, ...host.takeIntents()], DT);
      host.tick(1);
      await tick();
    }
    expect(Object.keys(t.work!.wingR).length).toBeGreaterThan(20);
    expect(Object.keys(t.work!.doorR).length).toBeGreaterThan(20);
    // The joined player's copy is the host's, cell for cell (by state).
    const theirs = client.latest!.trucks[t.id].work!;
    for (const place of ['wingR', 'doorR']) {
      expect(Object.keys(theirs[place]).sort()).toEqual(Object.keys(t.work![place]).sort());
      for (const [k, c] of Object.entries(t.work![place])) expect(theirs[place][k][0]).toBe(c[0]);
    }
  });

  it('a snapshot is small while work goes on: the cells changed, not the whole of it', async () => {
    const { sim, host, client, t, sizes } = await room();
    brush(sim, 'player-1');
    // Half her right side already bare: thousands of cells.
    const map: Record<string, [number, number, number, number?]> = {};
    for (const place of ['wingR', 'doorR', 'bedSideR']) for (const k of surfaceCells('ranger', place)!.keys) map[k] = [1, sim.state.time, 0];
    t.work = { bedSideR: map };
    host.tick(1);
    await tick();
    const whole = sizes[sizes.length - 1];
    expect(Object.keys(client.latest!.trucks[t.id].work!.bedSideR).length).toBe(Object.keys(map).length);
    // Then a few seconds of brushing: each snapshot far smaller than the work there is.
    const wing = middles('wingR');
    let biggest = 0;
    for (let i = 0; i < 30; i++) {
      sim.step([{ playerId: 'player-1', targetId: t.id, control: 'restore', value: 0.1, args: wing[i * 3] }], DT);
      host.tick(1);
      await tick();
      biggest = Math.max(biggest, sizes[sizes.length - 1]);
    }
    expect(whole).toBeGreaterThan(100_000);
    expect(biggest).toBeLessThan(whole / 10);
  });

  it('work finished, rusted back, or gone off with its part: the same on the joined player', async () => {
    const { sim, host, client, t } = await room();
    brush(sim, 'player-1');
    const wing = middles('wingR');
    // (Held there till it is bright.)
    for (let i = 0; i * 0.1 < R.brush.time * 1.2; i++) sim.step([{ playerId: 'player-1', targetId: t.id, control: 'restore', value: 0.1, args: wing[5] }], DT);
    expect(Object.values(t.work!.wingR).every((c) => c[0] === 1)).toBe(true);
    host.tick(1);
    await tick();
    expect(Object.keys(client.latest!.trucks[t.id].work?.wingR ?? {}).length).toBeGreaterThan(0);
    // The wing off her, in the hands: its work goes with it.
    t.unbolted.wingR = allOut(placeOf('ranger', 'wingR')!);
    sim.step([{ playerId: 'player-1', targetId: t.id, control: 'partOff', value: 1, ref: 'wingR' }], DT);
    const o = Object.values(sim.state.parts).find((q) => q.place === 'wingR')!;
    expect(o.work).toBeTruthy();
    host.tick(1);
    await tick();
    expect(client.latest!.trucks[t.id].work?.wingR).toBeUndefined();
    expect(Object.keys(client.latest!.parts[o.id].work!).length).toBe(Object.keys(o.work!).length);
    // Left bare too long, it rusts back as found: the cells go on the joined player too.
    sim.state.time += R.rerust + 1;
    stepRestore(sim.state);
    expect(Object.keys(o.work!).length).toBe(0);
    host.tick(1);
    await tick();
    expect(Object.keys(client.latest!.parts[o.id].work ?? {}).length).toBe(0);
  });

  it('two players, each with a brush of their own from the backpack (docs/MP_BUGS_PLAN.md M5), both work at once', () => {
    const sim = new Simulation(['healthy'], ['ranger'], 0);
    sim.addPlayer('a', 'A');
    sim.addPlayer('b', 'B');
    sim.state.rewards!.total = 100;
    const t = oldTruck(sim);
    // Each takes "the brush" from their backpack: A the first set's, B their own. Nobody pays.
    sim.step([{ playerId: 'a', targetId: t.id, control: 'itemTake', value: 1, ref: 'brush' }], DT);
    sim.step([{ playerId: 'b', targetId: t.id, control: 'itemTake', value: 1, ref: 'brush' }], DT);
    expect(sim.state.items.brush.holder).toBe('a');
    expect(sim.state.items['brush~b'].holder).toBe('b');
    expect(sim.state.rewards!.total).toBe(100);
    const wing = middles('wingR');
    const door = middles('doorR');
    for (let i = 0; i < 20; i++)
      sim.step(
        [
          { playerId: 'a', targetId: t.id, control: 'restore', value: 0.1, args: wing[i] },
          { playerId: 'b', targetId: t.id, control: 'restore', value: 0.1, args: door[i] },
        ],
        DT,
      );
    expect(Object.keys(t.work?.wingR ?? {}).length).toBeGreaterThan(0);
    expect(Object.keys(t.work?.doorR ?? {}).length).toBeGreaterThan(0);
  });

  it('the sender and receiver alone: a moved map is sent whole, a dropped one goes', () => {
    const sim = new Simulation(['healthy'], ['ranger'], 0);
    const t = oldTruck(sim);
    const send = new WorkSender();
    const get = new WorkReceiver();
    const copy = JSON.parse(JSON.stringify(withoutWork(sim.state)));
    t.work = { wingR: { '1,2,3': [1, 0, 0] } };
    get.apply(send.diff(sim.state));
    get.graft(copy);
    expect(copy.trucks[t.id].work.wingR['1,2,3'][0]).toBe(1);
    expect(send.diff(sim.state)).toEqual({ set: [], drop: [] });
    delete t.work.wingR;
    const d = send.diff(sim.state);
    expect(d.drop).toEqual([`t:${t.id}:wingR`]);
    // (And a snapshot's world has no work in it, while the host's own keeps it.)
    t.work = { wingR: { '1,2,3': [1, 0, 0] } };
    expect(withoutWork(sim.state).trucks[t.id].work).toBeUndefined();
    expect(t.work.wingR).toBeTruthy();
  });
});
