import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { ClientSession } from '../src/net/clientSession';
import { HostSession } from '../src/net/hostSession';
import { LoopbackHost } from '../src/net/transport';
import { Simulation } from '../src/sim/simulation';

const DT = 1 / 60;
const tick = () => new Promise<void>((r) => setTimeout(r, 0));

describe('three trucks', () => {
  it('stand side by side at the start, each her own truck with her own state', () => {
    const sim = new Simulation(['healthy', 'batteries', 'fuel']);
    const t = Object.values(sim.state.trucks);
    expect(t.map((x) => x.id)).toEqual(['truck-1', 'truck-2', 'truck-3']);
    expect(Math.hypot(t[1].pos[0] - t[0].pos[0], t[1].pos[2] - t[0].pos[2])).toBeGreaterThan(4);
    expect(t[2].systems.tank).toBe(0);
    expect(t[0].systems.tank).toBeGreaterThan(10);
    for (let i = 0; i < 300; i++) sim.step([], DT);
    // Parked, none has moved or been pushed by her neighbours.
    for (const x of Object.values(sim.state.trucks)) expect(Math.abs(x.speed)).toBeLessThan(0.05);
  });

  it('one truck cannot drive through another', () => {
    const sim = new Simulation(['healthy', 'healthy']);
    sim.addPlayer('p1', 'A');
    const a = sim.state.trucks['truck-1'];
    const b = sim.state.trucks['truck-2'];
    // Put the second one square across the first one's path, 9 m ahead (north).
    b.pos[0] = a.pos[0];
    b.pos[2] = a.pos[2] - 9;
    const go = (control: string, value: number): Intent => ({ playerId: 'p1', targetId: 'truck-1', control, value });
    sim.step([go('master', 1), go('starter', 1)], DT);
    for (let i = 0; i < 240; i++) sim.step([], DT);
    sim.step([go('starter', 0), go('handbrake', 0), go('gear', 1), go('throttle', 1)], DT);
    for (let i = 0; i < 60 * 20; i++) sim.step([], DT);
    // She has pushed up against her and is held (or shoves her a little): never past her middle.
    expect(a.pos[2]).toBeGreaterThan(b.pos[2] + 2.5);
  });
});

describe('multiplayer', () => {
  it('a joining player gets an id and the world, drives a truck on the host, and sees it move', async () => {
    const sim = new Simulation(['healthy', 'healthy', 'healthy']);
    sim.addPlayer('player-1', 'Host', 3);
    const wire = new LoopbackHost();
    const host = new HostSession(sim, wire, '12345');
    let now = 0;
    const client = new ClientSession(wire.client(), 'Mate', 7, () => now);
    await tick();
    await tick();
    expect(client.status).toBe('connected');
    expect(client.playerId).toBe('player-2');
    expect(Object.keys(client.latest!.trucks)).toHaveLength(3);
    expect(sim.state.players['player-2']).toMatchObject({ name: 'Mate', look: 7 });
    expect(host.playerCount).toBe(2);
    // The mate takes the second truck and starts her. Whatever id they claim, the host stamps their own.
    const mine = (control: string, value: number): Intent => ({ playerId: 'player-1', targetId: 'truck-2', control, value });
    client.sendIntents([mine('board', 1), mine('master', 1), mine('starter', 1)]);
    client.sendPose({ position: [1, 0, 2], head: [1, 1.7, 2, 0, 0, 0, 1], left: null, right: null });
    await tick();
    for (let i = 0; i < 300; i++) {
      sim.step(i === 0 ? host.takeIntents() : [], DT);
      now += DT;
      host.tick(DT);
    }
    await tick();
    expect(sim.state.trucks['truck-2'].driver).toBe('player-2');
    expect(sim.state.trucks['truck-2'].engine.running).toBe(true);
    expect(sim.state.trucks['truck-1'].engine.running).toBe(false);
    expect(sim.state.players['player-2'].pose?.head[1]).toBe(1.7);
    expect(client.latest!.trucks['truck-2'].engine.running).toBe(true);
    const b = client.bracket(client.renderTime())!;
    expect(b.alpha).toBeGreaterThanOrEqual(0);
    expect(b.alpha).toBeLessThanOrEqual(1);
    // They leave: out of the seat, gone from the world.
    client.close();
    await tick();
    expect(sim.state.players['player-2']).toBeUndefined();
    expect(sim.state.trucks['truck-2'].driver).toBeNull();
    host.close();
  });

  it("a joined player takes a part off a truck, and everyone's world has it in their hand", async () => {
    const sim = new Simulation(['healthy', 'healthy']);
    sim.addPlayer('player-1', 'Host', 3);
    const wire = new LoopbackHost();
    const host = new HostSession(sim, wire, '12345');
    let now = 0;
    const client = new ClientSession(wire.client(), 'Mate', 7, () => now);
    await tick();
    await tick();
    // (Its screws out already: the screwdriver's work, tests/parts.test.ts.)
    sim.state.trucks['truck-2'].unbolted.lampL = 3;
    client.sendIntents([{ playerId: 'x', targetId: 'truck-2', control: 'partOff', value: 0, ref: 'lampL' }]);
    await tick();
    for (let i = 0; i < 30; i++) {
      sim.step(i === 0 ? host.takeIntents() : [], DT);
      now += DT;
      host.tick(DT);
    }
    await tick();
    expect(sim.state.trucks['truck-2'].gone).toContain('lampL');
    expect(Object.values(client.latest!.parts)).toMatchObject([{ place: 'lampL', holder: 'player-2', hand: 0, where: 'held' }]);
    expect(client.latest!.trucks['truck-2'].gone).toContain('lampL');
    client.close();
    host.close();
  });

  it('an infinity in a message never stops a game (the "Invalid integer" frame error, change set 267)', async () => {
    // The real wire (PeerJS's BinaryPack, which the test links use too) throws on an infinity.
    const { packed } = await import('../src/net/transport');
    expect(() => packed({ v: Infinity })).toThrow(/Invalid integer/);
    const sim = new Simulation(['healthy', 'healthy']);
    sim.addPlayer('player-1', 'Host', 3);
    const wire = new LoopbackHost();
    const host = new HostSession(sim, wire, '12345');
    let now = 0;
    const client = new ClientSession(wire.client(), 'Mate', 7, () => now);
    await tick();
    await tick();
    // A guest's intent with an infinity in it is sent (its bad numbers as null) and dropped by the
    // host, as an infinity from the host's own player is; the good intents beside it still go.
    const warn = console.warn;
    console.warn = () => {};
    expect(() =>
      client.sendIntents([
        { playerId: 'x', targetId: 'truck-2', control: 'jack', value: Infinity, args: [0] },
        { playerId: 'x', targetId: 'truck-2', control: 'master', value: 1 },
      ]),
    ).not.toThrow();
    await tick();
    sim.step(host.takeIntents(), DT);
    expect(sim.state.trucks['truck-2'].master).toBe(true);
    // And an infinity in the host's world goes out to the guest as null, with the rest of the snapshot.
    (sim.state.items.spanner as unknown as Record<string, unknown>).oops = -Infinity;
    expect(() => {
      for (let i = 0; i < 6; i++) {
        now += DT;
        host.tick(DT);
      }
    }).not.toThrow();
    console.warn = warn;
    await tick();
    expect((client.latest!.items.spanner as unknown as Record<string, unknown>).oops).toBeNull();
    expect(client.latest!.trucks['truck-2'].master).toBe(true);
    client.close();
    host.close();
  });

  it("a guest says in words when a truck or a player goes from the host's world, or the host falls silent (change set 272)", async () => {
    const { netNotes } = await import('../src/net/netLog');
    const sim = new Simulation(['healthy', 'healthy']);
    sim.addPlayer('player-1', 'Host', 3);
    const wire = new LoopbackHost();
    const host = new HostSession(sim, wire, '12345');
    let now = 0;
    const client = new ClientSession(wire.client(), 'Mate', 7, () => now);
    await tick();
    await tick();
    const warn = console.warn;
    console.warn = () => {};
    const said = () => netNotes().map((n) => n.text).join(' | ');
    const send = (s: number) => {
      for (let i = 0; i < Math.round(s / DT); i++) {
        sim.step([], DT);
        now += DT;
        host.tick(DT);
      }
    };
    send(0.5);
    await tick();
    expect(said()).toMatch(/Mate \(player-\d+\) joined/);
    expect(said()).not.toMatch(/gone from/);
    delete sim.state.trucks['truck-2'];
    send(0.2);
    await tick();
    expect(said()).toMatch(/truck-2 gone from the host's world/);
    // Two seconds with nothing from the host, then a world again.
    now += 2;
    send(0.1);
    await tick();
    expect(said()).toMatch(/nothing from the host for 2\.\d s/);
    console.warn = warn;
    client.close();
    host.close();
  });

  it('refuses a pose that is not a pose', async () => {
    const { validPose } = await import('../src/net/hostSession');
    expect(validPose({ position: [0, 0, 0], head: [0, 0, 0, 0, 0, 0, 1], left: null, right: null })).toBe(true);
    expect(validPose({ position: [0, 0], head: [0, 0, 0, 0, 0, 0, 1] })).toBe(false);
    expect(validPose({ position: [0, 0, 0], head: 'x' })).toBe(false);
    expect(validPose(null)).toBe(false);
  });
});

describe('two in one truck', () => {
  it('one drives, one rides: each seat takes one player, nobody sits in two, and getting out frees the seat', () => {
    const sim = new Simulation(['healthy', 'healthy']);
    sim.addPlayer('a', 'Driver');
    sim.addPlayer('b', 'Mate');
    const act = (playerId: string, targetId: string, control: string): Intent => ({ playerId, targetId, control, value: 1 });
    const t = sim.state.trucks['truck-1'];
    sim.step([act('a', 'truck-1', 'board'), act('b', 'truck-1', 'boardPassenger')], DT);
    expect([t.driver, t.passenger]).toEqual(['a', 'b']);
    // The seats are taken: nobody else gets in, and neither of them gets into another truck without getting out.
    sim.addPlayer('c', 'Third');
    sim.step([act('c', 'truck-1', 'board'), act('c', 'truck-1', 'boardPassenger'), act('b', 'truck-2', 'board'), act('a', 'truck-2', 'boardPassenger')], DT);
    expect([t.driver, t.passenger]).toEqual(['a', 'b']);
    expect([sim.state.trucks['truck-2'].driver, sim.state.trucks['truck-2'].passenger]).toEqual([null, null]);
    // The passenger works nothing by being there: the driver's controls are the driver's.
    sim.step([act('a', 'truck-1', 'master')], DT);
    expect(t.master).toBe(true);
    // The passenger gets out; the driver is still driving. Then the driver goes too.
    sim.step([act('b', 'truck-1', 'leave')], DT);
    expect([t.driver, t.passenger]).toEqual(['a', null]);
    sim.step([act('c', 'truck-1', 'boardPassenger')], DT);
    expect(t.passenger).toBe('c');
    // A player who drops out of the game leaves their seat free.
    sim.removePlayer('c');
    expect(t.passenger).toBeNull();
  });
});

describe('the weather in a shared game (run 3, W1)', () => {
  it("a joined player has the host's weather: the same spell, wetness, spate and forecast", async () => {
    const { forecast, groundSoftness, useWeather } = await import('../src/sim/weather');
    const sim = new Simulation(['healthy']);
    sim.addPlayer('player-1', 'Host', 3);
    sim.startWeather(99, 'wet', 'heavy');
    const wire = new LoopbackHost();
    const host = new HostSession(sim, wire, '12345');
    let now = 0;
    const client = new ClientSession(wire.client(), 'Mate', 7, () => now);
    await tick();
    await tick();
    // An hour of heavy rain on the host.
    for (let i = 0; i < 60 * 75; i++) {
      sim.step([], DT);
      now += DT;
      host.tick(DT);
    }
    await tick();
    const mine = client.latest!.weather!;
    expect(mine).toEqual(sim.state.weather);
    expect(mine.open).toBeGreaterThan(0.45);
    expect(mine.flood).toBeGreaterThan(0.2);
    expect(forecast(mine, client.latest!.clock)).toEqual(forecast(sim.state.weather, sim.state.clock));
    // The ground the joiner's drawing reads is the host's.
    useWeather(sim.state.weather);
    const onHost = groundSoftness(0, -20);
    useWeather(mine);
    expect(groundSoftness(0, -20)).toBe(onHost);
    useWeather(undefined);
    client.close();
    host.close();
  });
});
