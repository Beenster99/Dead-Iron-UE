import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { Simulation } from '../src/sim/simulation';
import { groundHeight } from '../src/sim/terrain';
import { towPointWorld } from '../src/sim/vehicle';
import type { TruckState } from '../src/sim/world';

/**
 * One truck's winch on another truck: towing her, and pulling her back onto her wheels.
 * On the proving ground's hard standing (round x = 0, z = 70).
 */
const DT = 1 / 60;

function two(): { sim: Simulation; a: TruckState; b: TruckState; run: (s: number, intents?: Intent[]) => void; act: (control: string, value: number, extra?: Partial<Intent>) => Intent } {
  const sim = new Simulation(['healthy', 'healthy']);
  sim.addPlayer('p1', 'Puller');
  const a = sim.state.trucks['truck-1'];
  const b = sim.state.trucks['truck-2'];
  const act = (control: string, value: number, extra: Partial<Intent> = {}): Intent => ({ playerId: 'p1', targetId: 'truck-1', control, value, ...extra });
  const run = (s: number, intents: Intent[] = []): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) sim.step(i === 0 ? intents : [], DT);
  };
  return { sim, a, b, run, act };
}

/** Puts a truck at (x, z) with a heading (rad about +y, 0 north) and a roll (rad about her own length; +90 degrees lays her on her right side). */
function place(t: TruckState, x: number, z: number, yaw: number, roll = 0, lift = 0): void {
  const cy = Math.cos(yaw / 2);
  const sy = Math.sin(yaw / 2);
  const cr = Math.cos(-roll / 2);
  const sr = Math.sin(-roll / 2);
  // yaw about y, then roll about her own z.
  t.quat = [-sy * sr, sy * cr, cy * sr, cy * cr];
  t.pos = [x, groundHeight(x, z) + t.pos[1] - groundHeight(t.pos[0], t.pos[2]) + lift, z];
  t.vel = [0, 0, 0];
  t.angVel = [0, 0, 0];
}

/** How upright she is: 1 on her wheels, 0 on her side, -1 on her roof. */
const upright = (t: TruckState): number => 1 - 2 * (t.quat[0] * t.quat[0] + t.quat[2] * t.quat[2]);

function hookOn(w: ReturnType<typeof two>, ref: string): void {
  const p = towPointWorld(w.sim.state.trucks, ref)!.at;
  w.run(DT, [w.act('hookTake', 1)]);
  w.run(DT, [w.act('hookAt', 1, { args: p })]);
  w.run(DT, [w.act('hookAttach', 1, { ref })]);
}

describe('one truck\'s winch on another', () => {
  it('the hook goes on a tow point of another truck, but not on her own', () => {
    const w = two();
    place(w.a, 0, 74, 0);
    place(w.b, 0, 60, 0);
    w.run(1);
    hookOn(w, 'truck-2/rear');
    expect(w.a.winch.hook).toBe('anchored');
    expect(w.a.winch.anchor).toBe('truck-2/rear');
    // Her own: refused (the hook stays in the hand).
    const v = two();
    place(v.a, 0, 74, 0);
    place(v.b, 0, 60, 0);
    v.run(1);
    v.run(DT, [v.act('hookTake', 1)]);
    v.run(DT, [v.act('hookAttach', 1, { ref: 'truck-1/rear' })]);
    expect(v.a.winch.hook).toBe('held');
  });

  it('tows her: winding in draws a truck out of gear with her brake off toward the winch, and pulls on both alike', () => {
    const w = two();
    place(w.a, 0, 76, 0); // facing north
    place(w.b, 0, 58, 0); // ahead of her
    w.run(1, [{ playerId: 'p1', targetId: 'truck-2', control: 'handbrake', value: 0 }]);
    hookOn(w, 'truck-2/rear');
    const gap = () => w.a.pos[2] - w.b.pos[2];
    const before = gap();
    const a0 = w.a.pos[2];
    w.run(4, [w.act('board', 1), w.act('master', 1), w.act('starter', 1)]);
    // While the cable is tight she feels the same pull the winch does, the other way.
    let tight = 0;
    w.run(DT, [w.act('starter', 0), w.act('winch', 1), w.act('handThrottle', 0.75)]);
    for (let i = 0; i < 40 * 60; i++) {
      w.run(DT);
      if (w.a.winch.tension > 1000 && w.b.pulled) {
        tight++;
        expect(Math.hypot(...w.b.pulled.f)).toBeCloseTo(w.a.winch.tension, -1);
      }
    }
    expect(tight).toBeGreaterThan(20);
    expect(w.a.engine.running).toBe(true);
    expect(before - gap()).toBeGreaterThan(2); // she has come toward the winch
    expect(Math.abs(w.a.pos[2] - a0)).toBeLessThan(0.5); // and the winching truck, on her handbrake, has stood
    // Hook off: no pull left on her.
    w.run(0.2, [w.act('hookTake', 1)]);
    expect(w.b.pulled).toBeNull();
  });

  it('rights her: a truck lying on her side is pulled back onto her wheels by the rail that is uppermost', () => {
    const w = two();
    place(w.b, 0, 70, 0, Math.PI / 2, 0.4); // on her right side, nose north: her belly faces west, her left side is up
    place(w.a, -13, 70, -Math.PI / 2); // to the west of her, facing her
    w.run(4);
    expect(Math.abs(upright(w.b))).toBeLessThan(0.3); // she lies there
    hookOn(w, 'truck-2/left');
    w.run(4, [w.act('board', 1), w.act('master', 1), w.act('starter', 1)]);
    w.run(60, [w.act('starter', 0), w.act('winch', 1), w.act('handThrottle', 0.75)]);
    expect(upright(w.b)).toBeGreaterThan(0.95);
    expect(w.b.wheels.filter((x) => x.contact).length).toBe(4);
  });
});
