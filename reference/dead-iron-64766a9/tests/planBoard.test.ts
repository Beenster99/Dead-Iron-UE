import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { ClientSession } from '../src/net/clientSession';
import { HostSession } from '../src/net/hostSession';
import { LoopbackHost } from '../src/net/transport';
import { planId, tableSpan } from '../src/sim/planBoard';
import { Simulation } from '../src/sim/simulation';

const DT = 1 / 60;
const tick = () => new Promise<void>((r) => setTimeout(r, 0));
const say = (playerId: string, control: string, value: number, ref?: string, args?: number[]): Intent => ({ playerId, targetId: 'truck-1', control, value, ...(ref !== undefined ? { ref } : {}), ...(args ? { args } : {}) });
/** A board laid on the ground at (x, z). */
const lay = (p: string, x: number, z: number) => say(p, 'planLay', 1, '', [x, 0.5, z, 0, 0, 0, 1]);

describe('the plan board (docs/PLAN_BOARD_PLAN.md PB1)', () => {
  it('rolls out, takes lines from anyone, undoes only your own, and rolls up only for its owner', () => {
    const sim = new Simulation(['healthy']);
    sim.addPlayer('a', 'A');
    sim.addPlayer('b', 'B');
    const id = planId('a');
    sim.step([lay('a', 10, 20)], DT);
    const b0 = sim.state.plans![id];
    expect(b0).toMatchObject({ owner: 'a', rolled: false, on: null, centre: [10, 20], span: 60, photo: 1, shot: false });
    // A draws a line in three goes; B draws one.
    sim.step([say('a', 'planDraw', 0, id, [1, 10, 20, 11, 20])], DT);
    sim.step([say('a', 'planDraw', 0, id, [1, 12, 20, 12.1, 20, 13, 21])], DT);
    sim.step([say('b', 'planDraw', 2, id, [1, 5, 5, 6, 6])], DT);
    const lines = sim.state.plans![id].lines;
    expect(lines.map((l) => l.id)).toEqual(['a#1', 'b#1']);
    // (In centimetres; the point 10 cm from the last is left out.)
    expect(lines[0].pts).toEqual([1000, 2000, 1100, 2000, 1200, 2000, 1300, 2100]);
    expect(lines[1].pen).toBe(2);
    // B's undo takes B's line, not A's.
    sim.step([say('b', 'planUndo', 0, id)], DT);
    expect(sim.state.plans![id].lines.map((l) => l.id)).toEqual(['a#1']);
    // B can't roll A's board up; A can, and its lines are kept for the next time.
    sim.step([say('b', 'planRoll', 0, id)], DT);
    expect(sim.state.plans![id].rolled).toBe(false);
    sim.step([say('a', 'planRoll', 0, id)], DT);
    expect(sim.state.plans![id].rolled).toBe(true);
    sim.step([say('a', 'planDraw', 0, id, [2, 1, 1, 2, 2])], DT);
    expect(sim.state.plans![id].lines).toHaveLength(1);
    sim.step([lay('a', 12, 20)], DT);
    expect(sim.state.plans![id]).toMatchObject({ rolled: false, photo: 2 });
    expect(sim.state.plans![id].lines).toHaveLength(1);
  });

  it('a straight line in place of the drawn one; clear', () => {
    const sim = new Simulation(['healthy']);
    sim.addPlayer('a', 'A');
    const id = planId('a');
    sim.step([lay('a', 0, 0)], DT);
    sim.step([say('a', 'planDraw', 1, id, [1, 0, 0, 1, 1, 2, 3, 4, 4])], DT);
    sim.step([say('a', 'planLine', 1, id, [1, 0, 0, 8, 6])], DT);
    expect(sim.state.plans![id].lines[0].pts).toEqual([0, 0, 800, 600]);
    sim.step([say('a', 'planClear', 0, id)], DT);
    expect(sim.state.plans![id].lines).toHaveLength(0);
  });

  it("the drone is the camera: a shot goes on your board, else the nearest out, else waits for yours", () => {
    const sim = new Simulation(['healthy']);
    sim.addPlayer('a', 'A');
    sim.addPlayer('b', 'B');
    const A = planId('a');
    const B = planId('b');
    // B's board is out by the wreck; A has none out. A's shot goes on B's.
    sim.step([lay('b', 100, 100)], DT);
    sim.step([say('a', 'planDraw', 0, B, [1, 100, 100, 104, 100])], DT);
    sim.step([say('a', 'planShot', 1, '', [110, 95, 48])], DT);
    expect(sim.state.plans![B]).toMatchObject({ shot: true, centre: [110, 95], span: 48, photo: 2 });
    // (The lines stay on the ground they meant.)
    expect(sim.state.plans![B].lines[0].pts).toEqual([10000, 10000, 10400, 10000]);
    // A rolls theirs out near it: it comes with A's shot.
    sim.step([lay('a', 105, 112)], DT);
    expect(sim.state.plans![A]).toMatchObject({ shot: true, centre: [110, 95], span: 48 });
    // Now A's own board takes A's next shot (too low: kept to the least), not B's.
    sim.step([say('a', 'planShot', 1, '', [104, 108, 3])], DT);
    expect(sim.state.plans![A]).toMatchObject({ centre: [104, 108], span: 15 });
    expect(sim.state.plans![B].centre).toEqual([110, 95]);
    // Rolled out far from any shot: plain paper.
    sim.step([lay('b', 900, 900)], DT);
    expect(sim.state.plans![B]).toMatchObject({ shot: false, centre: [900, 900] });
    // A shot far from every board is only kept.
    sim.step([say('b', 'planShot', 1, '', [-800, -800, 60])], DT);
    expect(sim.state.plans![B].shot).toBe(false);
    expect(sim.state.planShots!.b).toEqual({ centre: [-800, -800], span: 60 });
  });

  it('lies on a truck, is rolled up if she goes, and goes with a player who leaves', () => {
    const sim = new Simulation(['healthy']);
    sim.addPlayer('a', 'A');
    const id = planId('a');
    sim.step([say('a', 'planLay', 1, 'truck-1', [0, 1.6, -1.5, 0, 0, 0, 1])], DT);
    expect(sim.state.plans![id].on).toBe('truck-1');
    delete sim.state.trucks['truck-1'];
    sim.step([], DT);
    expect(sim.state.plans![id].rolled).toBe(true);
    // (Nonsense from the wire changes nothing.)
    sim.step([say('a', 'planLay', 1, '', [NaN, 0, 0, 0, 0, 0, 1]), say('a', 'planLay', 1, 'truck-9', [0, 0, 0, 0, 0, 0, 1]), say('a', 'planShot', 1, '', [NaN, 0, 50])], DT);
    expect(sim.state.plans![id].rolled).toBe(true);
    sim.removePlayer('a');
    expect(sim.state.plans![id]).toBeUndefined();
  });

  it('a joined player sees every line as it is drawn, and only the changed lines go over the wire', async () => {
    const sim = new Simulation(['healthy']);
    sim.addPlayer('player-1', 'Host');
    const wire = new LoopbackHost();
    const host = new HostSession(sim, wire, '12345');
    const client = new ClientSession(wire.client(), 'Mate', 1, () => 0);
    await tick();
    await tick();
    const id = planId('player-1');
    // The host lays a board and draws on it before the mate's first look at it.
    sim.step([lay('player-1', 0, 0), say('player-1', 'planDraw', 0, id, [1, 0, 0, 2, 0])], DT);
    host.tick(1);
    await tick();
    expect(client.latest!.plans![id].lines.map((l) => l.pts)).toEqual([[0, 0, 200, 0]]);
    // The mate draws, through the host.
    client.sendIntents([say('player-2', 'planDraw', 3, id, [1, 5, 5, 6, 5])]);
    await tick();
    sim.step(host.takeIntents(), DT);
    host.tick(1);
    await tick();
    const seen = client.latest!.plans![id].lines;
    expect(seen.map((l) => l.id)).toEqual(['player-1#1', 'player-2#1']);
    expect(seen[1]).toMatchObject({ by: 'player-2', pen: 3, pts: [500, 500, 600, 500] });
    // Nothing changed: the next snapshot carries no lines, yet the mate still has them all.
    host.tick(1);
    await tick();
    expect(client.latest!.plans![id].lines).toHaveLength(2);
    // The host's undo reaches the mate.
    sim.step([say('player-1', 'planUndo', 0, id)], DT);
    host.tick(1);
    await tick();
    expect(client.latest!.plans![id].lines.map((l) => l.id)).toEqual(['player-2#1']);
    // A second mate joining later gets the whole board at once.
    const late = new ClientSession(wire.client(), 'Late', 2, () => 0);
    await tick();
    await tick();
    expect(late.latest!.plans![id].lines.map((l) => l.id)).toEqual(['player-2#1']);
    host.tick(1);
    await tick();
    expect(late.latest!.plans![id].lines.map((l) => l.id)).toEqual(['player-2#1']);
  });

  it('a snapshot with no new lines carries none', async () => {
    const { PlanSender, withoutPlans } = await import('../src/net/planSync');
    const sim = new Simulation(['healthy']);
    sim.addPlayer('a', 'A');
    const id = planId('a');
    sim.step([lay('a', 0, 0), say('a', 'planDraw', 0, id, [1, 0, 0, 3, 0])], DT);
    const s = new PlanSender();
    expect(s.diff(sim.state)![id].set).toHaveLength(1);
    expect(s.diff(sim.state)).toBeNull();
    sim.step([say('a', 'planDraw', 0, id, [1, 6, 0])], DT);
    expect(s.diff(sim.state)![id].set![0].pts).toEqual([0, 0, 300, 0, 600, 0]);
    expect(withoutPlans(sim.state).plans![id].lines).toHaveLength(0);
    expect(sim.state.plans![id].lines).toHaveLength(1);
  });
  it('your map rolled out from the hand (docs/MAP_FEATURE_PLAN.md M1): the whole place as a table, yours to roll up, lines kept, no drone photo on it', () => {
    const sim = new Simulation(['healthy']);
    sim.addPlayer('a', 'A');
    sim.addPlayer('b', 'B');
    const id = planId('a');
    // (A drone shot first: it does not go onto the map.)
    sim.step([say('a', 'planShot', 1, '', [10, 20, 50]), say('a', 'planLay', 2, '', [10, 0.75, 20, 0, 0, 0, 1])], DT);
    const b0 = sim.state.plans![id];
    expect(b0).toMatchObject({ owner: 'a', rolled: false, on: null, table: true, centre: [0, 0], shot: false });
    expect(b0.span).toBeCloseTo(tableSpan(), 6);
    sim.step([say('b', 'planDraw', 1, id, [1, 5, 5, 60, 60])], DT);
    expect(sim.state.plans![id].lines).toHaveLength(1);
    sim.step([say('a', 'planShot', 1, '', [10, 20, 50])], DT);
    expect(sim.state.plans![id]).toMatchObject({ centre: [0, 0], shot: false });
    // Only its owner rolls it up; laid again (on a truck this time), its lines are still there.
    sim.step([say('b', 'planRoll', 0, id)], DT);
    expect(sim.state.plans![id].rolled).toBe(false);
    sim.step([say('a', 'planRoll', 0, id)], DT);
    expect(sim.state.plans![id].rolled).toBe(true);
    sim.step([say('a', 'planLay', 2, 'truck-1', [0, 1.6, -1.5, 0, 0, 0, 1])], DT);
    expect(sim.state.plans![id]).toMatchObject({ rolled: false, on: 'truck-1', table: true });
    expect(sim.state.plans![id].lines).toHaveLength(1);
  });
});
