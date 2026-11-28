import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { shouldCall, voiceRoute } from '../src/net/voice';

/** How one player's voice reaches another (net/voice.ts; Workboat World's rules). */
describe('voice', () => {
  const V = CONFIG.voice;
  it('near: full close to, fading to nothing across the yard, whoever holds a radio', () => {
    expect(voiceRoute(1, false, false).near).toBe(1);
    expect(voiceRoute((V.nearFull + V.nearMax) / 2, false, false).near).toBeCloseTo(0.5, 5);
    expect(voiceRoute(V.nearMax + 1, false, false).near).toBe(0);
    expect(voiceRoute(1, true, true).near).toBe(1);
  });

  it('the radio: only while they press to talk, only within range, and not while you are talking yourself', () => {
    expect(voiceRoute(800, false, false).radio).toBe(0);
    expect(voiceRoute(800, true, false).radio).toBe(V.radioGain);
    expect(voiceRoute(800, true, true).radio).toBe(0);
    expect(voiceRoute(V.radioRange + 1, true, false).radio).toBe(0);
    // Hiss comes up toward the edge of the range.
    expect(voiceRoute(V.radioRange * 0.3, true, false).hiss).toBe(0);
    expect(voiceRoute(V.radioRange * 0.95, true, false).hiss).toBeGreaterThan(0.5);
  });

  it('of two players exactly one places the call', () => {
    expect(shouldCall('abc', 'deadiron-room-12345')).toBe(true);
    expect(shouldCall('deadiron-room-12345', 'abc')).toBe(false);
  });
});
