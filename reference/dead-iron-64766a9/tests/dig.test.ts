import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { ClientSession } from '../src/net/clientSession';
import { HostSession } from '../src/net/hostSession';
import { LoopbackHost } from '../src/net/transport';
import { DigMap } from '../src/sim/dig';
import { Simulation, TRUCK_ID } from '../src/sim/simulation';
import { newTruck } from '../src/sim/vehicle';
import * as THREE from 'three';
import { groundHeight } from '../src/sim/terrain';
import { GroundPatch } from '../src/view/groundPatch';
import { DT, keepLine, startEngine, worldAt } from './helpers';

/**
 * The ground remembers (sim/dig.ts). On the proving ground: lane A (x = 0) is hard track to
 * about z = 20, its soft section (softness about 0.55) from z = 15 to z = -45, its bog round
 * z = -100. The truck's wheels run 0.95 m either side of her line.
 */
const tick = () => new Promise<void>((r) => setTimeout(r, 0));

/** One pass down lane A's soft section in four-wheel drive and low range, at a set throttle: the engine's mean torque on the way. */
function pass(w: ReturnType<typeof worldAt>, x = 0): { torque: number; seconds: number } {
  w.sim.state.trucks[TRUCK_ID] = newTruck(TRUCK_ID, x, 30, 0, 'healthy');
  startEngine(w);
  w.set('handbrake', 0);
  w.set('fourWD', 1);
  w.set('range', 0);
  w.set('gear', 2);
  w.set('throttle', 0.7);
  let sum = 0;
  let n = 0;
  let seconds = 0;
  for (let k = 0; k < 6000 && w.truck().pos[2] > -40; k++) {
    w.run(DT, keepLine(w, x));
    if (w.truck().pos[2] < 10) {
      sum += w.truck().engine.torque;
      n++;
      seconds += DT;
    }
  }
  return { torque: sum / n, seconds };
}

describe('the dig map', () => {
  it('holds a press where it was made, blends between its points, and never springs back', () => {
    const d = new DigMap();
    expect(d.depthAt(3, 4)).toBe(0);
    d.press(3, 4, 0.2);
    expect(d.depthAt(3, 4)).toBeCloseTo(0.2, 2);
    expect(d.depthAt(3 + CONFIG.dig.tread * 0.8, 4)).toBeGreaterThan(0.15); // under the tread
    expect(d.depthAt(3.6, 4)).toBe(0); // beside it
    d.press(3, 4, 0.05);
    expect(d.depthAt(3, 4)).toBeCloseTo(0.2, 2);
    expect(d.size).toBe(1); // one tile, and none anywhere a wheel hasn't been
    d.clear();
    expect(d.depthAt(3, 4)).toBe(0);
  });
});

describe('mud pushed up, and old ruts weathering away', () => {
  it('a rut has a berm of mud either side of it, which a wheel going over flattens', () => {
    const d = new DigMap();
    for (let z = 0; z < 4; z += 0.1) d.press(0, z, 0.3);
    expect(d.heightAt(0, 2)).toBeCloseTo(-0.3, 2); // the rut's floor
    const beside = CONFIG.dig.tread + CONFIG.dig.cell + 0.1;
    expect(d.heightAt(beside, 2)).toBeGreaterThan(0.03); // the berm
    expect(d.heightAt(beside, 2)).toBeLessThan(0.3 * CONFIG.dig.berm + 0.01);
    expect(d.heightAt(1.2, 2)).toBe(0); // further out, the ground as surveyed
    expect(d.depthAt(beside, 2)).toBe(0); // (the wheels' reckoning is on pressed ground only)
    // A wheel over the berm.
    for (let z = 0; z < 4; z += 0.1) d.press(beside, z, 0.05);
    expect(d.heightAt(beside, 2)).toBeLessThan(0);
  });

  it('keeps at most so many tiles: the one longest untouched goes back to surveyed ground', () => {
    const d = new DigMap();
    const span = CONFIG.dig.cell * CONFIG.dig.tile;
    const far = (k: number): number => (2 * k + 0.5) * span; // the middle of a tile of its own
    for (let k = 0; k < CONFIG.dig.maxTiles + 5; k++) d.press(far(k), 0.5 * span, 0.2);
    expect(d.size).toBe(CONFIG.dig.maxTiles);
    expect(d.forgot).toHaveLength(5);
    expect(d.depthAt(far(0), 0.5 * span)).toBe(0); // the first made has gone
    expect(d.depthAt(far(CONFIG.dig.maxTiles + 4), 0.5 * span)).toBeGreaterThan(0.15); // the last is there
    // One pressed again lately is kept in its turn.
    d.press(far(5), 0.5 * span, 0.25);
    for (let k = 0; k < 3; k++) d.press(far(k), -4.5 * span, 0.2);
    expect(d.depthAt(far(5), 0.5 * span)).toBeGreaterThan(0.2);
  });
});

describe('ruts that stay', () => {
  it('soft ground keeps the wheels\' tracks after she has gone; the hard track keeps none', () => {
    const w = worldAt(0, 30);
    pass(w);
    const dig = w.sim.dig;
    // In the soft section, on each wheel's line, long after she passed.
    expect(dig.depthAt(-0.95, -10)).toBeGreaterThan(0.04);
    expect(dig.depthAt(0.95, -10)).toBeGreaterThan(0.04);
    // Between the ruts the ground is where it was: the ridge.
    expect(dig.depthAt(0, -10)).toBe(0);
    // On the hard track before it: nothing.
    expect(dig.depthAt(0.95, 26)).toBe(0);
  });

  it('a second pass in the same ruts is easier: the ground has been pressed firm', () => {
    const w = worldAt(0, 30);
    const first = pass(w);
    const second = pass(w);
    expect(second.torque).toBeLessThan(first.torque * 0.9);
    // And a third time easier again, or as easy.
    const third = pass(w);
    expect(third.torque).toBeLessThan(second.torque * 1.02);
    // (As tuned: about 132 N m the first time and 92 after.)
  });

  it('a rut holds the wheels: started a little off the line of old ruts, she is drawn into them', () => {
    const run = (rutted: boolean): number => {
      const w = worldAt(0, 30);
      if (rutted) pass(w);
      // The steering held straight, 0.2 m to one side of the old line.
      w.sim.state.trucks[TRUCK_ID] = newTruck(TRUCK_ID, 0.2, 5, 0, 'healthy');
      startEngine(w);
      w.set('handbrake', 0);
      w.set('fourWD', 1);
      w.set('range', 0);
      w.set('gear', 2);
      w.set('throttle', 0.6);
      w.run(12);
      return w.truck().pos[0];
    };
    const fresh = run(false);
    const inRuts = run(true);
    expect(Math.abs(fresh - 0.2)).toBeLessThan(0.08); // on fresh ground she holds her own line
    expect(inRuts).toBeLessThan(0.1); // in old ruts she is pulled toward theirs
  });

  it('bog is churned, not pressed firm: its ruts slump, and it is no easier the second time', () => {
    const stuckAt = (w: ReturnType<typeof worldAt>): number => {
      w.sim.state.trucks[TRUCK_ID] = newTruck(TRUCK_ID, 0, -62, 0, 'healthy');
      startEngine(w);
      w.set('handbrake', 0);
      w.set('fourWD', 1);
      w.set('range', 0);
      w.set('gear', 1);
      w.set('throttle', 1);
      w.run(90, keepLine(w, 0));
      return w.truck().pos[2];
    };
    const w = worldAt(0, -62);
    const first = stuckAt(w);
    const deepest = Math.max(...w.truck().wheels.map((x) => x.sink));
    // What the bog kept under a bedded wheel is well short of how far the wheel went down.
    expect(w.sim.dig.depthAt(-0.95, first + 1.95)).toBeLessThan(deepest * 0.6);
    const second = stuckAt(w);
    expect(second).toBeGreaterThan(first - 3); // she gets no further (north is -z)
  });

  it('between deep ruts the ridge catches her axles', () => {
    const w = worldAt(0, 60);
    // Two ruts cut to the axles along the hard track, by hand.
    for (let z = 50; z > 30; z -= 0.1) for (const x of [-0.95, 0.95]) w.sim.dig.press(x, z, 0.42);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('range', 0);
    w.set('gear', 1);
    w.set('throttle', 0.5);
    let least = Infinity;
    w.run(25, (t) => {
      keepLine(w, 0)(t);
      if (t.pos[2] < 46 && t.pos[2] > 34) least = Math.min(least, t.wheels.reduce((s, x) => s + x.load, 0));
    });
    // With all four wheels on the ruts' floors the differentials are on the ridge and carry some of her.
    expect(least).toBeLessThan(CONFIG.truck.mass * 9.81 * 0.93);
  });

  it('a new game puts the ground back as surveyed', () => {
    const w = worldAt(0, 30);
    pass(w);
    expect(w.sim.dig.size).toBeGreaterThan(0);
    w.sim.reset('healthy');
    expect(w.sim.dig.size).toBe(0);
  });
});

describe('ruts in multiplayer', () => {
  it('a joined player gets the ground as it is, then every press after, and a new game wipes theirs too', async () => {
    const sim = new Simulation(['healthy']);
    sim.addPlayer('player-1', 'Host');
    sim.dig.press(10, 10, 0.1); // made before anyone joined
    const wire = new LoopbackHost();
    const host = new HostSession(sim, wire, '12345');
    const client = new ClientSession(wire.client(), 'Mate', 0, () => 0);
    await tick();
    await tick();
    expect(client.dig.depthAt(10, 10)).toBeCloseTo(0.1, 2);
    sim.dig.press(20, -5.37, 0.3);
    sim.dig.press(20.1, -5.37, 0.25);
    host.tick(1);
    await tick();
    for (const [x, z] of [[20, -5.37], [20.1, -5.4], [19.9, -5.3], [10, 10]]) expect(client.dig.depthAt(x, z)).toBe(sim.dig.depthAt(x, z));
    expect(sim.dig.outbox).toHaveLength(0);
    // (The mud pushed up beside the ruts is the same on both, too.)
    expect(client.dig.heightAt(20.6, -5.37)).toBe(sim.dig.heightAt(20.6, -5.37));
    expect(sim.dig.heightAt(20.6, -5.37)).toBeGreaterThan(0);
    // An old rut that weathers away on the host goes from the joined player's copy as well.
    const span = CONFIG.dig.cell * CONFIG.dig.tile;
    for (let k = 0; k < CONFIG.dig.maxTiles + 2; k++) sim.dig.press((2 * k + 200.5) * span, 300.5 * span, 0.2);
    host.tick(1);
    await tick();
    expect(sim.dig.depthAt(10, 10)).toBe(0);
    expect(client.dig.depthAt(10, 10)).toBe(0);
    expect(client.dig.size).toBe(sim.dig.size);
    sim.reset(['healthy']);
    host.tick(1);
    await tick();
    expect(client.dig.size).toBe(0);
  });
});

describe('the ground patch (ruts as shapes)', () => {
  const heights = (p: GroundPatch): Float32Array => p.mesh.geometry.getAttribute('position').array as Float32Array;
  it('with nothing dug it is the surveyed ground exactly; a rut lowers it there and nowhere else, and fades out at its rim', () => {
    const dig = new DigMap();
    const patch = new GroundPatch(new THREE.MeshBasicMaterial());
    const eye = new THREE.Vector3(1, 1.7, -2);
    patch.update(eye, dig);
    const a = heights(patch);
    let worst = 0;
    for (let i = 0; i < a.length; i += 3) worst = Math.max(worst, Math.abs(a[i + 1] - groundHeight(a[i], a[i + 2])));
    expect(worst).toBeLessThan(1e-4);
    // (It has stepped to a multiple of its snap, and is as wide as it is set.)
    expect(patch.box.x % CONFIG.dig.patch.snap).toBe(0);
    expect(a[0]).toBeCloseTo(patch.box.x - CONFIG.dig.patch.span / 2, 5);
    // A rut straight across it, rim to rim.
    for (let x = -20; x <= 20; x += 0.1) dig.press(x, -2, 0.3);
    patch.update(eye, dig);
    const at = (x: number, z: number): number => {
      let best = 0;
      let d = Infinity;
      for (let i = 0; i < a.length; i += 3) {
        const q = Math.hypot(a[i] - x, a[i + 2] - z);
        if (q < d) [d, best] = [q, i];
      }
      return groundHeight(a[best], a[best + 2]) - a[best + 1];
    };
    expect(at(0, -2)).toBeGreaterThan(0.2); // in the rut, in the middle of the patch
    expect(at(0, -4)).toBeCloseTo(0, 4); // beside it
    expect(at(patch.box.x + CONFIG.dig.patch.span / 2, -2)).toBeCloseTo(0, 4); // at the rim: the surveyed ground again
    // It steps with the eye, and is right again where it lands.
    eye.x += 40;
    patch.update(eye, dig);
    expect(patch.box.x).toBe(40);
    expect(at(40, -2)).toBeCloseTo(0, 4);
  });
});
