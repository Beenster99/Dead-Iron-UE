import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { looseMass, placeOf } from '../src/sim/parts';
import { Simulation } from '../src/sim/simulation';
import { groundHeight } from '../src/sim/terrain';
import { designToWorld, jibHead } from '../src/sim/vehicle';
import { handleOf } from '../src/sim/workCrane';
import type { TruckState } from '../src/sim/world';

/**
 * THE WORKSHOP CRANE (change set 222; sim/workCrane.ts, CONFIG.vehicles.kelso): a Kelso engine
 * crane on the proving ground, and a Ranger. She stands; she is pushed by her handle; her legs
 * go under the Ranger's front and her boom over the engine; worked by hand, no engine, her hoist
 * lifts the engine out once its bolts are out, and lets it down again into the bay.
 */
const DT = 1 / 60;
const RAD = Math.PI / 180;

function yard() {
  const sim = new Simulation(['healthy', 'healthy'], ['kelso', 'ranger']);
  sim.addPlayer('p', 'Mechanic');
  const crane = sim.state.trucks['truck-1'];
  const truck = sim.state.trucks['truck-2'];
  const run = (s: number, intents: Intent[] = [], each?: () => void): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) {
      sim.step(i === 0 ? intents : [], DT);
      each?.();
    }
  };
  const on = (t: TruckState, control: string, value = 1, extra: Partial<Intent> = {}): Intent => ({ playerId: 'p', targetId: t.id, control, value, ...extra });
  return { sim, crane, truck, run, on };
}

function place(t: TruckState, x: number, z: number, yaw: number): void {
  t.quat = [0, Math.sin(yaw / 2), 0, Math.cos(yaw / 2)];
  t.pos = [x, groundHeight(x, z) + t.pos[1] - groundHeight(t.pos[0], t.pos[2]), z];
  t.vel = [0, 0, 0];
  t.angVel = [0, 0, 0];
}

const stand = (sim: Simulation, x: number, z: number): void => {
  sim.state.players.p.pose = { position: [x, groundHeight(x, z), z], head: [x, groundHeight(x, z) + 1.7, z, 0, 0, 0, 1], left: null, right: null };
};

describe('the workshop crane', () => {
  it('stands still on her own small wheels, level, with nothing pushing her', () => {
    const w = yard();
    place(w.crane, 90, 60, 0);
    const at = [...w.crane.pos];
    w.run(4);
    expect(w.crane.pos.every(Number.isFinite)).toBe(true);
    expect(Math.hypot(w.crane.pos[0] - at[0], w.crane.pos[2] - at[2])).toBeLessThan(0.05);
    // (Her base on her wheels, not on the ground.)
    const foot = designToWorld(w.crane, [0, 0, 0])[1] - groundHeight(w.crane.pos[0], w.crane.pos[2]);
    expect(Math.abs(foot)).toBeLessThan(0.05);
  });

  it('goes where her handle is taken, at a walk, and turns as a trolley does', () => {
    const w = yard();
    place(w.crane, 90, 60, 0);
    place(w.truck, 120, 60, 0);
    w.run(1);
    const h0 = handleOf(w.crane);
    stand(w.sim, h0[0], h0[2] - 0.6);
    // Pulled back 3 m along her (her handle is at her back, -z): she follows straight.
    for (let i = 0; i < 240; i++) w.run(DT, [w.on(w.crane, 'cranePush', 1, { args: [h0[0], h0[2] - Math.min(3, i * 0.02)] })]);
    const h1 = handleOf(w.crane);
    expect(h0[2] - h1[2]).toBeGreaterThan(2.5);
    expect(Math.abs(h1[0] - h0[0])).toBeLessThan(0.05);
    // No faster than a walk: the hand drawn away at a run (3 m in a second), she goes about a metre.
    stand(w.sim, h1[0], h1[2] - 0.6);
    for (let i = 0; i < 60; i++) w.run(DT, [w.on(w.crane, 'cranePush', 1, { args: [h1[0] - Math.min(3, (i + 1) * 0.05), h1[2]] })]);
    const h2 = handleOf(w.crane);
    expect(Math.hypot(h2[0] - h1[0], h2[2] - h1[2])).toBeLessThan(1.3);
    expect(Math.hypot(h2[0] - h1[0], h2[2] - h1[2])).toBeGreaterThan(0.6);
    // Walked round to her side, she has turned toward it.
    const yaw = Math.atan2(2 * w.crane.quat[3] * w.crane.quat[1], 1 - 2 * w.crane.quat[1] ** 2);
    expect(Math.abs(yaw)).toBeGreaterThan(0.2);
    // Let go, she stands.
    w.run(DT, [w.on(w.crane, 'cranePush', -1)]);
    const h3 = handleOf(w.crane);
    w.run(2);
    expect(Math.hypot(handleOf(w.crane)[0] - h3[0], handleOf(w.crane)[2] - h3[2])).toBeLessThan(0.03);
  });

  it("is not pushed from across the yard, and her mast stops at a truck's front while her legs go under it", () => {
    const w = yard();
    place(w.crane, 90, 60, 0);
    place(w.truck, 90, 64.5, 0);
    w.run(1);
    const h = handleOf(w.crane);
    stand(w.sim, h[0] + 6, h[2]);
    w.run(DT, [w.on(w.crane, 'cranePush', 1, { args: [h[0], h[2] + 0.3] })]);
    expect(w.crane.push ?? null).toBeNull();
    // Pushed on toward the Ranger's front: she stops short of it.
    stand(w.sim, h[0], h[2] - 0.6);
    for (let i = 0; i < 400; i++) {
      const hh = handleOf(w.crane);
      stand(w.sim, hh[0], hh[2] - 0.6);
      w.run(DT, [w.on(w.crane, 'cranePush', 1, { args: [hh[0], hh[2] + 0.05] })]);
    }
    const mast = designToWorld(w.crane, [0, 1, 0]);
    const front = designToWorld(w.truck, [0, 1, -2.3]);
    expect(front[2] - mast[2]).toBeGreaterThan(1.2);
    // Her legs' end is under the Ranger, past her bumper.
    const legs = designToWorld(w.crane, [0, 0.1, 1.85]);
    expect(legs[2]).toBeGreaterThan(designToWorld(w.truck, [0, 1, -3.3])[2]);
  });

  it("lifts a Ranger's engine out by hand, no engine of her own, and lets it down into the bay again", () => {
    const w = yard();
    place(w.crane, 90, 60, 0);
    w.crane.jib!.luff = 25 * RAD;
    const head = designToWorld(w.crane, jibHead(w.crane));
    place(w.truck, 90, 66, 0);
    const eye0 = designToWorld(w.truck, placeOf('ranger', 'engine')!.eye!);
    place(w.truck, 90 + head[0] - eye0[0], 66 + head[2] - eye0[2], 0);
    w.run(1);
    // Her bonnet open and its top off; the engine's bolts out.
    w.truck.bonnet = [true, true];
    w.truck.gone.push('bonnetTop');
    w.truck.unbolted.engine = 0b1111;
    const eye = designToWorld(w.truck, placeOf('ranger', 'engine')!.eye!);
    stand(w.sim, eye[0] + 1.2, eye[2]);
    w.run(DT, [w.on(w.crane, 'hookTake', 1, { args: eye })]);
    w.run(DT, [w.on(w.crane, 'hookAt', 1, { args: eye })]);
    w.run(DT, [w.on(w.crane, 'hookAttach', 1, { ref: 'truck-2/engine' })]);
    expect(w.crane.winch.hook).toBe('anchored');
    expect(w.crane.engine.running).toBe(false);
    w.run(14, [w.on(w.crane, 'hoistIn')]);
    w.run(DT, [w.on(w.crane, 'hoistIn', 0)]);
    expect(w.truck.gone).toContain('engine');
    const L = w.crane.winch.load!;
    expect(L).toBeTruthy();
    w.run(3);
    expect(looseMass(w.sim.state.parts[L.part])).toBeGreaterThan(200);
    expect(L.pos[1] - eye[1], 'up out of her').toBeGreaterThan(0.2);
    // She stands with it hung over her legs: not tipped.
    const up = 1 - 2 * (w.crane.quat[0] ** 2 + w.crane.quat[2] ** 2);
    expect(up).toBeGreaterThan(0.97);
    // (Change set 243: standing with it hung, she is quiet: no chatter of her frame against the chain, the owner saw her "moving around slightly".)
    const quiet: number[][] = [];
    w.run(3, [], () => quiet.push([w.crane.quat[0], w.crane.vel[1], L.pos[1]]));
    const range = (k: number) => Math.max(...quiet.map((q) => q[k])) - Math.min(...quiet.map((q) => q[k]));
    expect(range(0), 'her rocking').toBeLessThan(0.0008);
    expect(Math.sqrt(quiet.reduce((a, q) => a + q[1] ** 2, 0) / quiet.length), 'her bounce').toBeLessThan(0.015);
    expect(range(2), 'the engine bobbing').toBeLessThan(0.003);
    // Let down again: it seats in the bay.
    w.run(16, [w.on(w.crane, 'hoistOut')]);
    w.run(1, [w.on(w.crane, 'hoistOut', 0)]);
    expect(w.truck.gone).not.toContain('engine');
  });
});
