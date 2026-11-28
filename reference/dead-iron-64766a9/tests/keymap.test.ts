import { afterEach, describe, expect, it } from 'vitest';
import { DEFAULT_CODES, KEYS, keyName, loadKeys, rebind, resetKeys } from '../src/core/keybindings';

/** Your own keys (owner, 22 Nov 2026: "configurable key mapping for his special needs"): core/keybindings.ts. */
function store() {
  const m = new Map<string, string>();
  return { getItem: (k: string) => m.get(k) ?? null, setItem: (k: string, v: string) => void m.set(k, v), removeItem: (k: string) => void m.delete(k) };
}

describe('your own keys', () => {
  afterEach(() => resetKeys(null));

  it('a key given to an action moves its prompts and help with it', () => {
    rebind('map', 'KeyP', null);
    expect(KEYS.map.codes).toEqual(['KeyP']);
    expect(keyName('map')).toBe('P');
  });

  it('a key another action has in the same place swaps: nothing is left without a key, no key does two things', () => {
    // H is the horn in the seat; the handbrake (Space, the seat) takes H, the horn takes Space.
    const other = rebind('handbrake', 'KeyH', null);
    expect(other).toBe('horn');
    expect(KEYS.handbrake.codes).toEqual(['KeyH']);
    expect(KEYS.horn.codes).toEqual(['Space']);
    // H on foot (the old mechanic) is another place: not touched.
    expect(KEYS.hint.codes).toEqual(['KeyH']);
  });

  it('the game\'s and the browser\'s own keys cannot be had', () => {
    expect(rebind('map', 'Escape', null)).toBe('reserved');
    expect(rebind('map', 'ControlLeft', null)).toBe('reserved');
    expect(rebind('map', 'Digit5', null)).toBe('reserved');
    expect(KEYS.map.codes).toEqual(DEFAULT_CODES.map);
  });

  it('is kept and laid back on as the game loads; Reset puts every key back', () => {
    const s = store();
    rebind('lights', 'KeyP', s);
    resetKeys(null);
    expect(KEYS.lights.codes).toEqual(DEFAULT_CODES.lights);
    loadKeys(s);
    expect(KEYS.lights.codes).toEqual(['KeyP']);
    resetKeys(s);
    expect(KEYS.lights.codes).toEqual(DEFAULT_CODES.lights);
    loadKeys(s);
    expect(KEYS.lights.codes).toEqual(DEFAULT_CODES.lights);
  });
});
