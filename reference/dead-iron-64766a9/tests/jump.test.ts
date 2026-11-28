import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { Locomotion } from '../src/player/locomotion';

/** On foot: a jump and the VR stick's crouch (owner, 21 Nov 2026: "the player doesn't seem to have a crouch or a jump"). */
describe('jumping and crouching on foot', () => {
  const DT = 1 / 72;
  it('a jump goes up about 0.4 m and comes back down to the ground, and not again in mid-air', () => {
    const l = new Locomotion(90, 100, 0);
    for (let i = 0; i < 72; i++) l.walk(0, 0, [], DT);
    const ground = l.position.y;
    expect(l.jump()).toBe(true);
    let top = 0;
    for (let i = 0; i < 10; i++) l.walk(0, 0, [], DT);
    expect(l.jump(), 'no second jump in the air').toBe(false);
    for (let i = 0; i < 72; i++) {
      l.walk(0, 0, [], DT);
      top = Math.max(top, l.position.y - ground);
    }
    const J = CONFIG.locomotion.jump;
    expect(top).toBeGreaterThan((J.speed * J.speed) / (2 * J.gravity) * 0.9);
    expect(top).toBeLessThan((J.speed * J.speed) / (2 * J.gravity) * 1.1);
    expect(l.position.y).toBeCloseTo(ground, 6);
    expect(l.jump(), 'landed: can jump again').toBe(true);
  });

  it('the stick crouch takes you down while held and stands you up after', () => {
    const l = new Locomotion(90, 100, 0);
    for (let i = 0; i < 72; i++) l.walk(0, 0, [], DT);
    const ground = l.position.y;
    for (let i = 0; i < 72; i++) {
      l.crouch(true, DT);
      l.walk(0, 0, [], DT);
    }
    expect(ground - l.position.y).toBeCloseTo(CONFIG.locomotion.crouch.depth, 6);
    for (let i = 0; i < 72; i++) {
      l.crouch(false, DT);
      l.walk(0, 0, [], DT);
    }
    expect(l.position.y).toBeCloseTo(ground, 6);
  });
});
