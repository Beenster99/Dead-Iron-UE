import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { CONFIG } from '../src/config';
import { Simulation } from '../src/sim/simulation';
import { softnessAt, surfaceAt } from '../src/sim/terrain';
import { newTruck, towPointWorld } from '../src/sim/vehicle';
import { newWeather } from '../src/sim/weather';
import type { TruckState } from '../src/sim/world';

/**
 * Digging in on grass (owner, 23 Nov 2026: "Trucks should be able to dig in wherever they are
 * in the maps on the grass ... if you keep going, you ground out on your axles, and then you're
 * really stuck"). `CONFIG.truck.mud.turf.soil` and `CONFIG.truck.body.axleEnd`.
 *
 * On the proving ground's grass north of the yard (x = 7, z = 30 to 44): firm, too firm for the
 * mud's own digging. Post 7 stands at (6, 46): a truck driven into it from the north, facing south,
 * goes nowhere and spins her wheels.
 */
const DT = 1 / 60;
const X = 7;
const SO = CONFIG.truck.mud.turf.soil;
const R = CONFIG.truck.wheel.radius;

function world(wet = false): { sim: Simulation; t: () => TruckState; run: (s: number, intents?: Intent[]) => void; act: (control: string, value: number, target?: string, extra?: Partial<Intent>) => Intent } {
  const sim = new Simulation(['healthy', 'healthy']);
  sim.addPlayer('p1', 'Tester');
  // The second truck out of the way until wanted.
  sim.state.trucks['truck-2'] = newTruck('truck-2', 60, 20, 0, 'healthy');
  sim.state.trucks['truck-1'] = newTruck('truck-1', X, 41, Math.PI, 'healthy');
  if (wet) {
    // Heavy rain, and the ground soaked through.
    const w = newWeather(1);
    w.spells = [{ kind: 'heavy', from: w.hours, to: w.hours + 1000 }];
    w.open = 1;
    w.forest = 1;
    sim.state.weather = w;
  }
  const act = (control: string, value: number, target = 'truck-1', extra: Partial<Intent> = {}): Intent => ({ playerId: 'p1', targetId: target, control, value, ...extra });
  const run = (s: number, intents: Intent[] = []): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) sim.step(i === 0 ? intents : [], DT);
  };
  return { sim, t: () => sim.state.trucks['truck-1'], run, act };
}

/** Her engine started and driven at full throttle in four-wheel drive, low range, second, diff lock as asked. */
function floorIt(w: ReturnType<typeof world>, gear: number, lock = 0, target = 'truck-1', range = 0): void {
  w.run(3, [w.act('master', 1, target), w.act('starter', 1, target)]);
  w.run(1.5, [w.act('starter', 0, target)]);
  w.run(DT, [w.act('handbrake', 0, target), w.act('fourWD', 1, target), w.act('range', range, target), w.act('diffLock', lock, target), w.act('gear', gear, target), w.act('throttle', 1, target)]);
}

const deepest = (t: TruckState): number => Math.max(...t.wheels.map((x) => x.sink));
/** How many of her axles' ends rest on the ground (her chassis's touching points after her body's and tyre faces'). */
const axlesDown = (t: TruckState): number => {
  const n = CONFIG.truck.body.points.length + t.wheels.length;
  return (t.scrape ?? []).slice(n).filter(Boolean).length;
};

describe('digging in on grass', () => {
  it('the test ground is grass, too firm for the mud alone to dig', () => {
    for (const z of [44, 41, 38, 30]) {
      expect(surfaceAt(X, z)).toBe(0);
      expect(softnessAt(X, z)).toBeLessThan(CONFIG.truck.mud.digFrom);
    }
  });

  it('wheels spinning on firm dry grass dig down until she grounds out on her axles, and then she cannot drive out', () => {
    const w = world();
    const y0 = w.t().pos[1];
    floorIt(w, 2);
    // Up against the post, her wheels spin. The turf alone would let them down only `turf.tear`.
    w.run(10);
    expect(deepest(w.t())).toBeGreaterThan(CONFIG.truck.mud.turf.tear * 2);
    w.run(25);
    const t = w.t();
    // Down to her hubs, nearly, and the dig map keeps the hole.
    expect(deepest(t)).toBeGreaterThan(SO.deep[0] * R * 0.95);
    expect(axlesDown(t)).toBeGreaterThan(0);
    expect(y0 - t.pos[1]).toBeGreaterThan(0.15);
    let hole = 0;
    for (let x = X - 2; x <= X + 2; x += 0.05) for (let z = 37; z <= 46; z += 0.05) hole = Math.max(hole, w.sim.dig.depthAt(x, z));
    expect(hole).toBeGreaterThan(0.45);
    // Now try to drive out: back the way she came, flat out, every lock in. She does not come out.
    const z0 = t.pos[2];
    w.run(1, [w.act('throttle', 0)]);
    w.run(20, [w.act('gear', -1), w.act('diffLock', 1), w.act('throttle', 1)]);
    expect(Math.abs(w.t().pos[2] - z0)).toBeLessThan(1);
    // Nor forward and back, rocking her.
    for (let k = 0; k < 3; k++) {
      w.run(3, [w.act('gear', 1)]);
      w.run(3, [w.act('gear', -1)]);
    }
    expect(Math.abs(w.t().pos[2] - z0)).toBeLessThan(1.2);
  });

  it('wet grass digs faster than dry', () => {
    const timeTo = (wet: boolean): number => {
      const w = world(wet);
      floorIt(w, 2);
      for (let s = 0; s < 60; s += 0.5) {
        if (deepest(w.t()) > 0.4) return s;
        w.run(0.5);
      }
      return 60;
    };
    const dry = timeTo(false);
    const wet = timeTo(true);
    expect(dry).toBeLessThan(40);
    expect(wet).toBeLessThan(dry * 0.7);
  });

  for (const wet of [false, true]) {
    it(`driven across the ${wet ? 'soaked' : 'dry'} grass she rolls on, and does not dig herself in`, () => {
      for (const throttle of [0.5, 1]) {
        const w = world(wet);
        // From the south end of the grass, northward, away from the post.
        w.sim.state.trucks['truck-1'] = newTruck('truck-1', X + 10, 41, 0, 'healthy');
        // (High range, second.)
        floorIt(w, 2, 0, 'truck-1', 1);
        w.run(DT, [w.act('throttle', throttle)]);
        let most = 0;
        for (let s = 0; s < 6; s += 0.25) {
          w.run(0.25);
          most = Math.max(most, deepest(w.t()));
        }
        expect(41 - w.t().pos[2]).toBeGreaterThan(12);
        expect(most).toBeLessThan(0.15);
        expect(axlesDown(w.t())).toBe(0);
      }
    });
  }

  it("another truck's winch draws her out of her holes", () => {
    const w = world();
    floorIt(w, 2);
    w.run(35);
    w.run(1, [w.act('throttle', 0), w.act('gear', 0)]);
    expect(deepest(w.t())).toBeGreaterThan(0.45);
    // The second truck behind her (to the north), facing her, her hook on the casualty's rear tow hook.
    w.sim.state.trucks['truck-2'] = newTruck('truck-2', X, 24, Math.PI, 'healthy');
    w.run(1);
    const p = towPointWorld(w.sim.state.trucks, 'truck-1/rear')!.at;
    w.run(DT, [w.act('hookTake', 1, 'truck-2')]);
    w.run(DT, [w.act('hookAt', 1, 'truck-2', { args: p })]);
    w.run(DT, [w.act('hookAttach', 1, 'truck-2', { ref: 'truck-1/rear' })]);
    expect(w.sim.state.trucks['truck-2'].winch.anchor).toBe('truck-1/rear');
    const z0 = w.t().pos[2];
    w.run(3, [w.act('master', 1, 'truck-2'), w.act('starter', 1, 'truck-2')]);
    w.run(DT, [w.act('starter', 0, 'truck-2'), w.act('winch', 1, 'truck-2'), w.act('handThrottle', 0.75, 'truck-2'), w.act('brake', 1, 'truck-2'), w.act('gear', 1, 'truck-2')]);
    w.run(60);
    // Drawn back out of her holes (slowly: about 40 kN on the cable), clear of them.
    expect(z0 - w.t().pos[2]).toBeGreaterThan(3);
    expect(axlesDown(w.t())).toBe(0);
  });
});
