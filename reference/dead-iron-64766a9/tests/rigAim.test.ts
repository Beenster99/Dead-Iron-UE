import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { aimPick, candidates, inLine, named, wayOut, type AimTarget } from '../src/sim/rigAim';

// ONE WAY TO RIG (docs/RESCUE_KIT_EASE_PLAN.md K1): the aim picks the place looked at, not the
// nearest one to the hand, and the rings show every place a carried end could go.

const eye: [number, number, number] = [0, 1.6, 0];
const north: [number, number, number] = [0, 0, -1]; // looking straight ahead, -z
const at = (id: string, x: number, z: number, y = 1.6): AimTarget => ({ id, at: [x, y, z], name: id });

describe('the aim (K1)', () => {
  it('picks the place nearest the middle of the look, not the nearest to you', () => {
    // A tree 2 m off to the side (about 45 degrees) and one 6 m straight ahead.
    const side = at('side', 2, -2);
    const ahead = at('ahead', 0.3, -6);
    expect(aimPick([side, ahead], eye, north)?.target.id).toBe('ahead');
    // Nearest-first would have taken the side one: it is closer to the eye.
    expect(Math.hypot(side.at[0], side.at[2])).toBeLessThan(Math.hypot(ahead.at[0], ahead.at[2]));
  });

  it('chooses nothing outside the cone or beyond the reach', () => {
    const wide = at('wide', 5, -1); // about 79 degrees off
    expect(aimPick([wide], eye, north)).toBeNull();
    const far = at('far', 0, -(CONFIG.kit.aim.reach + 2));
    expect(aimPick([far], eye, north)).toBeNull();
  });

  it('never picks a place out of sight', () => {
    const hidden = at('hidden', 0, -4);
    const shown = at('shown', 0.5, -5);
    expect(aimPick([hidden, shown], eye, north, 14, 14, (p) => p[2] !== -4)?.target.id).toBe('shown');
  });

  it('reports the angle and the distance of what it picks', () => {
    const a = aimPick([at('a', 0, -4)], eye, north)!;
    expect(a.deg).toBeCloseTo(0, 6);
    expect(a.d).toBeCloseTo(Math.hypot(4, 1.6 - 1.6), 6);
  });

  it('rings nearest first, and no more than the configured number', () => {
    const many = Array.from({ length: CONFIG.kit.aim.rings + 10 }, (_, i) => at(`p${i}`, 0, -1 - i * 0.1));
    const c = candidates(many, eye);
    expect(c.length).toBeLessThanOrEqual(CONFIG.kit.aim.rings);
    expect(c[0].id).toBe('p0');
    for (let i = 1; i < c.length; i++) expect(Math.abs(c[i].at[2])).toBeGreaterThanOrEqual(Math.abs(c[i - 1].at[2]));
  });

  it('names a place with what it is and how far it is', () => {
    expect(named('the tree', eye, [0, 1.6, -6])).toBe('the tree, 6 m');
  });
});

describe('which tree (K3)', () => {
  const level = [0, 0, 0, 1]; // facing -z
  it('upright: the way out is ahead of her nose', () => {
    const w = wayOut(level);
    expect(w[0]).toBeCloseTo(0, 6);
    expect(w[1]).toBeCloseTo(-1, 6);
  });

  it('on her side: the way out is the way her underside faces', () => {
    // Rolled 90 degrees about her forward axis (-z), right side down.
    const s = Math.sin(Math.PI / 4);
    const onRight = [0, 0, s, s];
    // (Her right axis now points down: that is lying on her right side.)
    const w = wayOut(onRight);
    expect(Math.abs(w[0])).toBeCloseTo(1, 6);
    expect(Math.abs(w[1])).toBeCloseTo(0, 6);
  });

  it('rings the tree most in line, not the nearest', () => {
    const trees = [
      { id: 'near-side', at: [4, 0, -1] as [number, number, number] },
      { id: 'ahead', at: [0.5, 0, -15] as [number, number, number] },
      { id: 'behind', at: [0, 0, 5] as [number, number, number] },
    ];
    expect(inLine(trees, [0, 0], [0, -1], 40)?.id).toBe('ahead');
    expect(inLine(trees, [0, 0], [0, -1], 10)?.id ?? null, 'the one ahead beyond her cable: none').toBeNull();
  });
});
