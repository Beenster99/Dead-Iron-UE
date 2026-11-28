import { describe, expect, it } from 'vitest';
import { FoveationGovernor } from '../src/app/xrGovernor';

const S = { on: true, max: 1, raise: 0.25, lower: 0.1, slowFactor: 1.2, calmFactor: 1.05, slowWindows: 2, calmWindows: 4 };
const F = 1 / 72;

describe('foveation governor', () => {
  it('leaves a steady frame rate alone', () => {
    const g = new FoveationGovernor(0.5, S);
    for (let i = 0; i < 50; i++) expect(g.window(F, F)).toBeNull();
    expect(g.level).toBe(0.5);
  });
  it('raises after two slow windows in a row, never one, and stops at its top', () => {
    const g = new FoveationGovernor(0.5, S);
    expect(g.window(2 * F, F)).toBeNull();
    expect(g.window(F, F)).toBeNull(); // (a good one between: the count starts again)
    expect(g.window(2 * F, F)).toBeNull();
    expect(g.window(2 * F, F)).toBe(0.75);
    for (let i = 0; i < 10; i++) g.window(2 * F, F);
    expect(g.level).toBe(1);
  });
  it('eases back down only after a long calm, to its base and no lower', () => {
    const g = new FoveationGovernor(0.5, S);
    g.window(2 * F, F);
    g.window(2 * F, F);
    expect(g.level).toBe(0.75);
    for (let i = 0; i < 3; i++) expect(g.window(F, F)).toBeNull();
    expect(g.window(F, F)).toBeCloseTo(0.65);
    for (let i = 0; i < 40; i++) g.window(F, F);
    expect(g.level).toBe(0.5);
  });
  it('does nothing when switched off', () => {
    const g = new FoveationGovernor(0.5, { ...S, on: false });
    for (let i = 0; i < 10; i++) g.window(3 * F, F);
    expect(g.level).toBe(0.5);
  });
});
