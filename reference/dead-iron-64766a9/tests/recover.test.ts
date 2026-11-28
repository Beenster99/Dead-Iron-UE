import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { Simulation } from '../src/sim/simulation';

// Recovered to the yard (Simulation.recover): a player's truck, wherever and however she lies,
// is stood back on her place at the start; a wreck is not.
const DT = 1 / 60;
describe('recovery to the yard', () => {
  const act = (targetId: string, control: string, value = 1): Intent => ({ playerId: 'p1', targetId, control, value });

  it('stands a rolled, moving truck back on her own place, stopped, with her driver still in her', () => {
    const sim = new Simulation(['healthy', 'healthy']);
    sim.addPlayer('p1', 'One');
    const t = sim.state.trucks['truck-1'];
    const home = [...t.pos];
    sim.step([act('truck-1', 'board')], DT);
    // Away, on her side, sliding, in gear.
    t.pos = [home[0] + 60, home[1] + 1, home[2] - 80];
    t.quat = [0, 0, Math.SQRT1_2, Math.SQRT1_2];
    t.vel = [3, 0, -2];
    t.gear = 2;
    t.handbrake = false;
    sim.step([act('truck-1', 'recover')], DT);
    for (let i = 0; i < 180; i++) sim.step([], DT);
    expect(Math.hypot(t.pos[0] - home[0], t.pos[2] - home[2])).toBeLessThan(0.5);
    expect(1 - 2 * (t.quat[0] * t.quat[0] + t.quat[2] * t.quat[2])).toBeGreaterThan(0.98);
    expect(Math.abs(t.speed)).toBeLessThan(0.05);
    expect(t.gear).toBe(0);
    expect(t.handbrake).toBe(true);
    expect(t.driver).toBe('p1');
  });

  it('takes the next place along if hers is taken, and lets go of what was made fast to her', () => {
    const sim = new Simulation(['healthy', 'healthy']);
    sim.addPlayer('p1', 'One');
    const a = sim.state.trucks['truck-1'];
    const b = sim.state.trucks['truck-2'];
    const homeA = [...a.pos];
    // B stands on A's place with her hook on A; A is far off.
    b.pos = [...homeA] as typeof b.pos;
    a.pos = [homeA[0] + 100, homeA[1], homeA[2] + 100];
    b.winch = { ...b.winch, hook: 'anchored', anchor: 'truck-1/rear', hookPos: [...a.pos] };
    sim.step([act('truck-1', 'recover')], DT);
    expect(Math.hypot(a.pos[0] - homeA[0], a.pos[2] - homeA[2])).toBeGreaterThan(3);
    expect(Math.hypot(a.pos[0] - homeA[0], a.pos[2] - homeA[2])).toBeLessThan(30);
    expect(b.winch.hook).toBe('home');
  });

  it('is not for another driver\'s truck', () => {
    const sim = new Simulation(['healthy', 'healthy']);
    sim.addPlayer('p1', 'One');
    sim.addPlayer('p2', 'Two');
    const b = sim.state.trucks['truck-2'];
    sim.step([{ playerId: 'p2', targetId: 'truck-2', control: 'board', value: 1 }], DT);
    b.pos = [b.pos[0] + 50, b.pos[1], b.pos[2]];
    const x = b.pos[0];
    sim.step([act('truck-2', 'recover')], DT);
    expect(Math.abs(b.pos[0] - x)).toBeLessThan(1);
  });
});
