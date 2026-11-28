import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import type { Intent } from '../src/core/intents';
import { Simulation } from '../src/sim/simulation';
import { SPECS } from '../src/sim/specs';
import { groundHeight } from '../src/sim/terrain';
import { designToWorld, jibHead, legFoot, towPointWorld } from '../src/sim/vehicle';
import type { TruckState } from '../src/sim/world';

/**
 * The wrecker and her crane (plan steps V4 and V5): a Wetherby Drover on the proving ground's
 * hard standing, facing north, and a Ranger behind her tail with her nose under the jib.
 */
const DT = 1 / 60;
const C = CONFIG.vehicles.drover.crane;
const RAD = Math.PI / 180;

function pair() {
  const sim = new Simulation(['healthy', 'healthy'], ['drover', 'ranger']);
  sim.addPlayer('p1', 'Driver');
  const a = sim.state.trucks['truck-1'];
  const b = sim.state.trucks['truck-2'];
  const act = (control: string, value = 1, extra: Partial<Intent> = {}): Intent => ({ playerId: 'p1', targetId: 'truck-1', control, value, ...extra });
  const run = (s: number, intents: Intent[] = [], each?: () => void): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) {
      sim.step(i === 0 ? intents : [], DT);
      each?.();
    }
  };
  const start = (): void => {
    run(4, [act('master'), act('starter')]);
    run(DT, [act('starter', 0), act('handThrottle', 0.75)]);
  };
  return { sim, a, b, act, run, start };
}

function place(t: TruckState, x: number, z: number, yaw: number): void {
  t.quat = [0, Math.sin(yaw / 2), 0, Math.cos(yaw / 2)];
  t.pos = [x, groundHeight(x, z) + t.pos[1] - groundHeight(t.pos[0], t.pos[2]), z];
  t.vel = [0, 0, 0];
  t.angVel = [0, 0, 0];
}

/** The jib swung round from its stowed place to work over her tail, raised to `deg` (set directly: the buttons are tested on their own). */
function working(t: TruckState, deg = 30): void {
  t.jib!.slew = 0;
  t.jib!.luff = deg * RAD;
}

/** The Ranger stood behind the wrecker with her front tow hook right under the jib's head, her brake off; the hook on it; the wrecker's engine running. */
function hookedUp(w: ReturnType<typeof pair>): void {
  place(w.a, 90, 60, 0);
  working(w.a);
  const head = designToWorld(w.a, jibHead(w.a));
  // (Her front hook is 3.05 m ahead of her centre of mass.)
  place(w.b, 90, head[2] + 3.05, 0);
  w.run(1, [{ playerId: 'p1', targetId: 'truck-2', control: 'handbrake', value: 0 }]);
  const p = towPointWorld(w.sim.state.trucks, 'truck-2/front')!.at;
  w.run(DT, [w.act('hookTake')]);
  w.run(DT, [w.act('hookAt', 1, { args: p })]);
  w.run(DT, [w.act('hookAttach', 1, { ref: 'truck-2/front' })]);
  w.start();
}

const frontUp = (t: TruckState): number => designToWorld(t, [0, 0, CONFIG.truck.axles.front.z])[1] - groundHeight(t.pos[0], t.pos[2]);

describe('the wrecker', () => {
  it('is a six-wheeler with a crane; the others have none', () => {
    const w = pair();
    expect(w.a.spec).toBe('drover');
    expect(w.a.wheels.length).toBe(6);
    expect(w.a.jib).not.toBeNull();
    expect(w.b.jib).toBeNull();
    expect(SPECS.surveyor.crane).toBeNull();
    // Travelling, the jib lies forward along her, its head over the cab, low.
    const stowed = jibHead(w.a);
    expect(stowed[2]).toBeLessThan(0);
    expect(stowed[1]).toBeLessThan(3.4);
    // Swung round to work, her hook hangs from its head, out over her tail and well up.
    working(w.a);
    const head = jibHead(w.a);
    expect(head[2]).toBeGreaterThan(5.5);
    expect(head[1]).toBeGreaterThan(4);
    expect(w.sim.hookHome(w.a)[1] - groundHeight(90, 100)).toBeGreaterThan(2.5);
  });

  it('is laid out to the real proportions of her kind, on her own numbers, with her cab over the front axle', () => {
    const D = SPECS.drover;
    // The army's 6x6 recovery lorries: 8.2 to 9.1 m long, 2.5 m wide, 3.1 to 3.5 m high.
    expect(D.body.rub.ends[1] - D.body.rub.ends[0]).toBeGreaterThan(8.0);
    expect(D.body.rub.ends[1] - D.body.rub.ends[0]).toBeLessThan(9.2);
    expect((D.axles.front.halfTrack + D.wheel.width / 2) * 2).toBeLessThan(2.55);
    expect(Math.max(...D.body.points.map((p) => p[1]))).toBeGreaterThan(3.0);
    expect(Math.max(...D.body.points.map((p) => p[1]))).toBeLessThan(3.5);
    expect(D.wheel.radius * 2).toBeGreaterThan(1.2);
    // The driver sits over the front axle, high up; her doors and exits are ahead with the cab.
    expect(Math.abs(D.driverEye[2] - D.axles.front.z)).toBeLessThan(0.4);
    expect(D.driverEye[1]).toBeGreaterThan(2.6);
    expect(D.doors.driver[2]).toBeLessThan(D.axles.front.z);
    // Nothing of her is the Ranger's numbers.
    expect(D.wheel.radius).not.toBe(SPECS.ranger.wheel.radius);
  });

  it('her cab tips forward off the engine: that opens her engine, and nobody climbs into a tipped cab or tips one with someone in it', () => {
    const w = pair();
    expect(SPECS.drover.cabTilt).not.toBeNull();
    expect(SPECS.ranger.cabTilt).toBeNull();
    expect(w.a.bonnet).toEqual([false, false]);
    w.run(DT, [w.act('cabTilt')]);
    expect(w.a.bonnet).toEqual([true, true]); // her engine is open, as a bonnet with both panels up
    w.run(DT, [w.act('board')]);
    expect(w.a.driver).toBeNull();
    // (It goes all the way before a press brings it back: a press while it moves does nothing, docs/MP_BUGS_PLAN.md M3.)
    w.run(SPECS.drover.cabTilt!.deg / SPECS.drover.cabTilt!.rate);
    w.run(DT, [w.act('cabTilt')]);
    expect(w.a.bonnet).toEqual([false, false]);
    w.run(DT, [w.act('board')]);
    expect(w.a.driver).toBe('p1');
    w.run(DT, [w.act('cabTilt')]);
    expect(w.a.bonnet).toEqual([false, false]); // not with you in it
    // She has no bonnet panels to lift; and the Ranger's cab does not tip.
    w.run(DT, [w.act('bonnetLeft')]);
    expect(w.a.bonnet[0]).toBe(false);
    w.run(DT, [{ playerId: 'p1', targetId: 'truck-2', control: 'cabTilt', value: 1 }]);
    expect(w.b.bonnet).toEqual([false, false]);
  });

  it('the jib slews right round and luffs while its buttons are held, with the engine running, and holds where it is left', () => {
    const w = pair();
    place(w.a, 90, 60, 0);
    const stow = C.stowDeg * RAD;
    expect(w.a.jib!.slew).toBeCloseTo(stow, 6);
    // Engine stopped: nothing.
    w.run(2, [w.act('jibRight')]);
    expect(w.a.jib!.slew).toBeCloseTo(stow, 6);
    w.run(DT, [w.act('jibRight', 0)]);
    w.start();
    const turned = (): number => {
      const d = w.a.jib!.slew - stow;
      return Math.atan2(Math.sin(d), Math.cos(d)) / RAD;
    };
    w.run(2, [w.act('jibRight')]);
    expect(turned()).toBeCloseTo(2 * C.slewRate, 0);
    w.run(2, [w.act('jibRight', 0)]);
    expect(turned()).toBeCloseTo(2 * C.slewRate, 0); // let go: it stays
    // Right round: half a turn brings it out over her tail.
    w.run(180 / C.slewRate - 2, [w.act('jibRight')]);
    w.run(DT, [w.act('jibRight', 0)]);
    expect(Math.abs(w.a.jib!.slew)).toBeLessThan(2 * RAD);
    expect(jibHead(w.a)[2]).toBeGreaterThan(6);
    // Luffing stops at its limits.
    w.run(30, [w.act('jibUp')]);
    expect(w.a.jib!.luff / RAD).toBeCloseTo(C.luffDeg[1], 3);
    w.run(30, [w.act('jibUp', 0), w.act('jibDown')]);
    expect(w.a.jib!.luff / RAD).toBeCloseTo(C.luffDeg[0], 3);
  });

  it("lifts a casualty's front end: her front wheels come off the ground, her back ones stay on", () => {
    const w = pair();
    hookedUp(w);
    const before = frontUp(w.b);
    w.run(8, [w.act('hoistIn')]);
    w.run(3, [w.act('hoistIn', 0)]);
    expect(frontUp(w.b) - before).toBeGreaterThan(0.25);
    expect(w.b.wheels[0].contact || w.b.wheels[1].contact).toBe(false);
    expect(w.b.wheels[2].contact && w.b.wheels[3].contact).toBe(true);
    // The wrecker has all six wheels down, and carries what she lifted: most of the Ranger's front axle load, from a hook ahead of that axle.
    expect(w.a.wheels.every((x) => x.contact)).toBe(true);
    expect(w.a.winch.tension).toBeGreaterThan(20000);
    expect(w.a.winch.tension).toBeLessThan(60000);
    // Let down again she stands on all four.
    w.run(10, [w.act('hoistOut')]);
    w.run(2, [w.act('hoistOut', 0)]);
    expect(w.b.wheels.every((x) => x.contact)).toBe(true);
  });

  it('tows her on her back wheels: a suspended tow', () => {
    const w = pair();
    hookedUp(w);
    w.run(8, [w.act('hoistIn')]);
    w.run(2, [w.act('hoistIn', 0)]);
    const gap = () => w.b.pos[2] - w.a.pos[2];
    const [g0, z0] = [gap(), w.a.pos[2]];
    let swing = 0;
    // (Gently, in first: since 21 Nov 2026 the hook is on one towing eye, her right front's, not in
    // the middle of her bumper (owner: not on her winch). Lifted by one corner she hangs square
    // enough to tow at a walk; taken briskly in second she rolls over. A bar or bridle across both
    // eyes, for a brisk suspended tow, is kit for later.)
    w.run(16, [w.act('handbrake', 0), w.act('handThrottle', 0), w.act('gear', 1), w.act('throttle', 0.5)], () => (swing = Math.max(swing, Math.abs(gap() - g0))));
    expect(z0 - w.a.pos[2]).toBeGreaterThan(6); // the wrecker has gone up the standing
    expect(swing).toBeLessThan(1.5); // (the cable stretches a little under her front end's weight) and the casualty with her, a jib's length behind
    expect(w.b.wheels[0].contact || w.b.wheels[1].contact).toBe(false);
    expect(w.b.wheels[2].contact && w.b.wheels[3].contact).toBe(true);
    expect(Math.abs(w.b.pos[0] - 90)).toBeLessThan(1);
    // Both still the right way up.
    const upright = (t: TruckState): number => 1 - 2 * (t.quat[0] * t.quat[0] + t.quat[2] * t.quat[2]);
    expect(upright(w.a)).toBeGreaterThan(0.97);
    expect(upright(w.b)).toBeGreaterThan(0.88); // (nose up on the hook, not over)
  });

  it('her hoist lets the hook down from the jib to the ground, where a hand can take it, and winds it back up to hang from the head', () => {
    const w = pair();
    place(w.a, 90, 60, 0);
    working(w.a);
    w.start();
    const ground = (): number => groundHeight(...([w.sim.hookHome(w.a)[0], w.sim.hookHome(w.a)[2]] as [number, number]));
    const high = w.sim.hookHome(w.a)[1] - ground();
    expect(high).toBeGreaterThan(3); // out of reach, as the owner found
    // Let down: it comes down on its cable at the empty hook's speed (not the drum's crawl at tick-over), then lies on the ground under the head.
    w.run(DT, [w.act('handThrottle', 0)]);
    w.run(4, [w.act('hoistOut')]);
    expect(high - (w.sim.hookHome(w.a)[1] - ground())).toBeGreaterThan(C.hookSpeed * 4 - 0.2);
    expect(w.a.winch.hook).toBe('home');
    expect(w.sim.hookHome(w.a)[1] - ground()).toBeLessThan(high - 0.3);
    w.run(40);
    expect(w.a.winch.hook).toBe('ground');
    const lying = w.a.winch.hookPos!;
    const head = designToWorld(w.a, jibHead(w.a));
    expect(Math.hypot(lying[0] - head[0], lying[2] - head[2])).toBeLessThan(0.3);
    w.run(DT, [w.act('hoistOut', 0)]);
    // Taken up off the ground and let go in the air under the head: it hangs where it was let go.
    w.run(DT, [w.act('hookTake')]);
    expect(w.a.winch.hook).toBe('held');
    const at: [number, number, number] = [head[0], groundHeight(head[0], head[2]) + 1.5, head[2] + 0.2];
    w.run(DT, [w.act('hookAt', 1, { args: at })]);
    w.run(DT, [w.act('hookDrop')]);
    expect(w.a.winch.hook).toBe('home');
    expect(w.sim.hookHome(w.a)[1]).toBeCloseTo(at[1], 1);
    // Wound in, it goes up to hang under the head again.
    w.run(30, [w.act('hoistIn')]);
    expect(w.a.winch.hook).toBe('home');
    expect(head[1] - w.sim.hookHome(w.a)[1]).toBeCloseTo(C.hookDrop, 2);
    // And let down onto the ground and wound in again, it is lifted back off it to hang.
    // (Stopped as soon as it is down: paid out on, the cable only lies slack beside it.)
    w.run(DT, [w.act('hoistIn', 0), w.act('hoistOut')]);
    for (let i = 0; i < 60 / DT && w.a.winch.hook !== 'ground'; i++) w.sim.step([], DT);
    w.run(DT, [w.act('hoistOut', 0)]);
    expect(w.a.winch.hook).toBe('ground');
    w.run(30, [w.act('hoistIn')]);
    expect(w.a.winch.hook).toBe('home');
    expect(head[1] - w.sim.hookHome(w.a)[1]).toBeCloseTo(C.hookDrop, 2);
  });

  it('her stabiliser legs go out and down while their button is held (engine running), take some of her weight, and hold her steadier with a load lifted out to her side', () => {
    const L = C.legs;
    const lean = (braced: boolean): number => {
      const w = pair();
      place(w.a, 90, 60, 0);
      w.start();
      if (braced) {
        w.run(2, [w.act('legsOut')]);
        // Not out yet: two seconds is less than their travel.
        expect(w.a.jib!.legs[0]).toBeLessThan(L.reach);
        w.run(12);
        w.run(DT, [w.act('legsOut', 0)]);
        // Set on the ground: down past the beam's travel, short of the jack's end; each foot on the ground, well out beyond her tyres.
        for (const s of [0, 1]) {
          expect(w.a.jib!.legs[s]).toBeGreaterThan(L.reach);
          expect(w.a.jib!.legs[s]).toBeLessThan(L.reach + L.drop);
          const f = designToWorld(w.a, legFoot(w.a, s));
          expect(Math.abs(f[1] - groundHeight(f[0], f[2]))).toBeLessThan(0.05);
          expect(Math.abs(f[0] - 90)).toBeGreaterThan(L.at[0] + L.reach - 0.05);
        }
        expect(w.a.wheels.every((x) => x.contact)).toBe(true); // still on her wheels: eased, not lifted off
      }
      // The jib swung out to her right, the Ranger's front hook under its head, lifted.
      w.a.jib!.slew = Math.PI / 2;
      w.a.jib!.luff = 30 * RAD;
      const head = designToWorld(w.a, jibHead(w.a));
      place(w.b, head[0] + 3.05, head[2], Math.PI / 2);
      w.run(1, [{ playerId: 'p1', targetId: 'truck-2', control: 'handbrake', value: 0 }]);
      const p = towPointWorld(w.sim.state.trucks, 'truck-2/front')!.at;
      w.run(DT, [w.act('hookTake')]);
      w.run(DT, [w.act('hookAt', 1, { args: p })]);
      w.run(DT, [w.act('hookAttach', 1, { ref: 'truck-2/front' })]);
      // (How far she leans: her "up" tipped to her right, the +x side.)
      const roll = (): number => {
        const [x, y, z, q] = w.a.quat;
        return 2 * (x * y - q * z);
      };
      const r0 = roll();
      w.run(8, [w.act('hoistIn')]);
      w.run(3, [w.act('hoistIn', 0)]);
      expect(w.a.winch.tension).toBeGreaterThan(15000);
      return roll() - r0;
    };
    const free = lean(false);
    const braced = lean(true);
    expect(free).toBeGreaterThan(0.004); // she leans toward the load
    expect(braced).toBeLessThan(free * 0.5);
  });

  it('her legs come up and in again, and do nothing with the engine stopped', () => {
    const w = pair();
    place(w.a, 90, 60, 0);
    w.run(2, [w.act('legsOut')]);
    expect(w.a.jib!.legs).toEqual([0, 0]);
    w.start();
    w.run(14);
    w.run(DT, [w.act('legsOut', 0)]);
    expect(w.a.jib!.legs[0]).toBeGreaterThan(C.legs.reach);
    w.run(20, [w.act('legsIn')]);
    expect(w.a.jib!.legs).toEqual([0, 0]);
  });
});
