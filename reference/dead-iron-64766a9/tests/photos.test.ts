import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Intent } from '../src/core/intents';
import { ClientSession } from '../src/net/clientSession';
import { HostSession } from '../src/net/hostSession';
import { LoopbackHost } from '../src/net/transport';
import { Simulation } from '../src/sim/simulation';

const DT = 1 / 60;
const tick = () => new Promise<void>((r) => setTimeout(r, 0));
/** A drone photo from (x, 30, z), looking straight down. */
const shot = (playerId: string, x: number, z: number): Intent => ({ playerId, targetId: 'truck-1', control: 'photo', value: 1, args: [x, 30, z, -Math.SQRT1_2, 0, 0, Math.SQRT1_2, 80] });

describe("the drone's photos, in the game only (sim/photos.ts)", () => {
  it('keeps where each was taken from, by whom and when; only the newest few', () => {
    const sim = new Simulation(['healthy']);
    sim.addPlayer('a', 'Alasdair');
    sim.step([shot('a', 10, 20)], DT);
    const p = sim.state.photos![0];
    expect(p).toMatchObject({ id: 'ph-1', by: 'a', name: 'Alasdair', pos: [10, 30, 20], fov: 80 });
    // (The hour it was taken: the clock has moved on a tick since.)
    expect(Math.abs(p.hour - sim.state.clock)).toBeLessThan(1 / 60);
    for (let k = 0; k < CONFIG.photos.most + 3; k++) sim.step([shot('a', k, 0)], DT);
    const list = sim.state.photos!;
    expect(list).toHaveLength(CONFIG.photos.most);
    // (The oldest went; the newest is last, its number still counting.)
    expect(list[list.length - 1].id).toBe(`ph-${CONFIG.photos.most + 4}`);
    // Nonsense from the wire is refused.
    sim.step([{ ...shot('a', 0, 0), args: [NaN, 0, 0, 0, 0, 0, 1, 80] }, { ...shot('a', 0, 0), args: [1, 2, 3] }], DT);
    expect(sim.state.photos![sim.state.photos!.length - 1].id).toBe(`ph-${CONFIG.photos.most + 4}`);
  });

  it("reach a joined player as a few numbers (no picture), and the taker's name stays after they leave", async () => {
    const sim = new Simulation(['healthy']);
    sim.addPlayer('player-1', 'Host');
    const wire = new LoopbackHost();
    const host = new HostSession(sim, wire, '12345');
    const client = new ClientSession(wire.client(), 'Mate', 1, () => 0);
    await tick();
    await tick();
    client.sendIntents([shot('player-2', 5, 6)]);
    await tick();
    sim.step(host.takeIntents(), DT);
    host.tick(1);
    await tick();
    const seen = client.latest!.photos!;
    expect(seen).toHaveLength(1);
    expect(seen[0]).toMatchObject({ by: 'player-2', name: 'Mate', pos: [5, 30, 6] });
    // (Only numbers: the whole photo is a few dozen bytes.)
    expect(JSON.stringify(seen[0]).length).toBeLessThan(200);
    sim.removePlayer('player-2');
    expect(sim.state.photos![0].name).toBe('Mate');
  });
});
