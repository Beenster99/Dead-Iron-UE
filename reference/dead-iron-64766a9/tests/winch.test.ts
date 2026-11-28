import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { TRUCK_ID } from '../src/sim/simulation';
import { anchorById, anchorPoint } from '../src/sim/terrain';
import { DT, hookTo, keepLine, kmh, startEngine, worldAt } from './helpers';

const W = CONFIG.truck.winch;
const tree1 = anchorPoint(anchorById('tree-1')!);
const post7 = anchorPoint(anchorById('post-7')!);

describe('the winch hook', () => {
  it('goes on an anchor only when it is carried there', () => {
    const w = worldAt(6, 60);
    const step = (control: string, extra = {}) => w.sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control, value: 1, ...extra }], DT);
    step('hookTake');
    expect(w.truck().winch.hook).toBe('held');
    // Still by the bumper, 10 m from the post: it won't hook on from here.
    step('hookAttach', { ref: 'post-7' });
    expect(w.truck().winch.hook).toBe('held');
    step('hookAt', { args: post7 });
    step('hookAttach', { ref: 'post-7' });
    expect(w.truck().winch.hook).toBe('anchored');
    expect(w.truck().winch.anchor).toBe('post-7');
    // The cable out is about the distance to the post.
    const d = Math.hypot(post7[0] - 6, post7[2] - (60 - 3.3 + 0.35));
    expect(w.truck().winch.cable).toBeGreaterThan(d - 0.5);
    expect(w.truck().winch.cable).toBeLessThan(d + 0.8);
  });

  it('is pulled from your hand when the cable runs out', () => {
    const w = worldAt(6, 60);
    const step = (control: string, extra = {}) => w.sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control, value: 1, ...extra }], DT);
    step('hookTake');
    step('hookAt', { args: [6, 1, 60 - 3.3 - W.maxCable - 5] });
    expect(w.truck().winch.hook).toBe('ground');
    expect(w.truck().winch.cable).toBeCloseTo(W.maxCable, 3);
  });

  it('put down by the bumper goes home; put down elsewhere lies on the ground and winds home', () => {
    const w = worldAt(6, 60);
    const step = (control: string, extra = {}) => w.sim.step([{ playerId: 'p1', targetId: TRUCK_ID, control, value: 1, ...extra }], DT);
    step('hookTake');
    step('hookDrop');
    expect(w.truck().winch.hook).toBe('home');
    step('hookTake');
    step('hookAt', { args: [6, 1, 48] });
    step('hookDrop');
    expect(w.truck().winch.hook).toBe('ground');
    startEngine(w);
    w.set('handThrottle', 1);
    w.set('winch', 1);
    w.run(40);
    expect(w.truck().winch.hook).toBe('home');
  });
});

describe('winching', () => {
  it('needs the engine: with it stopped the lever does nothing', () => {
    const w = worldAt(6, 60);
    hookTo(w, 'post-7', post7);
    const cable = w.truck().winch.cable;
    w.set('winch', 1);
    w.run(3);
    expect(w.truck().winch.cable).toBeCloseTo(cable, 3);
  });

  it('on hard ground, out of gear and off the brake, pulls her to the post; faster with more revs', () => {
    const pull = (handThrottle: number) => {
      const w = worldAt(6, 60);
      startEngine(w);
      hookTo(w, 'post-7', post7);
      w.set('handbrake', 0);
      w.set('handThrottle', handThrottle);
      w.set('winch', 1);
      w.run(8);
      return 60 - w.truck().pos[2];
    };
    const slow = pull(0);
    const fast = pull(1);
    expect(slow).toBeGreaterThan(0.4);
    expect(fast).toBeGreaterThan(slow * 2.5);
  });

  it('against the handbrake the cable comes up to its limit and the safety clutch slips', () => {
    const w = worldAt(6, 60);
    startEngine(w);
    hookTo(w, 'post-7', post7);
    w.set('handThrottle', 0.6);
    w.set('winch', 1);
    let most = 0;
    let slipped = false;
    w.run(12, (t) => {
      most = Math.max(most, t.winch.tension);
      slipped = slipped || t.winch.slipping;
    });
    // Her rear wheels are locked on a hard surface: the winch drags her or slips, but the
    // cable never carries more than its limit.
    expect(most).toBeLessThanOrEqual(W.pull + 1);
    expect(most).toBeGreaterThan(15000);
    expect(slipped || 60 - w.truck().pos[2] > 0.5).toBe(true);
  });

  it('winding in loads the engine', () => {
    const w = worldAt(6, 60);
    startEngine(w);
    w.set('handThrottle', 0.5);
    w.run(3);
    const free = w.truck().engine.fuel;
    hookTo(w, 'post-7', post7);
    w.set('winch', 1);
    w.run(6);
    expect(w.truck().engine.fuel).toBeGreaterThan(free + 0.08);
  });

  it('gets her out of the bog she bedded down in', () => {
    const w = worldAt(0, -62);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('fourWD', 1);
    w.set('range', 0);
    w.set('diffLock', 1);
    w.set('gear', 1);
    w.set('throttle', 1);
    w.run(100, keepLine(w, 0));
    const stuckAt = w.truck().pos[2];
    expect(Math.abs(kmh(w.truck()))).toBeLessThan(0.6);
    expect(stuckAt).toBeGreaterThan(-112);
    // Run the hook out to the tree beyond the bog, and wind in with the wheels helping.
    w.set('throttle', 0);
    w.run(1);
    hookTo(w, 'tree-1', tree1);
    expect(w.truck().winch.hook).toBe('anchored');
    w.set('handThrottle', 0.6);
    w.set('winch', 1);
    w.run(110, keepLine(w, 0));
    // Out the far side, on the hard.
    expect(w.truck().pos[2]).toBeLessThan(-121);
    expect(w.truck().engine.running).toBe(true);
  });

  it('a tree she is winched up to stops her (she cannot drive through it)', () => {
    const w = worldAt(0, -125);
    startEngine(w);
    w.set('handbrake', 0);
    w.set('gear', 1);
    w.set('throttle', 0.5);
    w.run(15);
    // Her bumper (3.3 m ahead of her middle) stops at the trunk (z = -136, 0.4 m thick).
    expect(w.truck().pos[2]).toBeGreaterThan(-136 + 3.3);
  });
});
