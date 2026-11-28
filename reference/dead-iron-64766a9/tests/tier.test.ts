import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { detectTier, getPath, setPath, TIERS } from '../src/tier';
import { keepLine, startEngine, worldAt } from './helpers';

/** The code that decides what happens: the simulation, the place, the network (as text). */
const DECIDING = import.meta.glob(['../src/sim/*.ts', '../src/world/*.ts', '../src/net/*.ts'], { query: '?raw', import: 'default', eager: true }) as Record<string, string>;

/**
 * The quality tiers (CONFIG.tiers, src/tier.ts): a tier changes only how the world is drawn.
 * Players on a Quest (light) and a PC (high) share one game, so nothing the simulation reads
 * may differ between them.
 */
type Tree = Record<string, unknown>;
const C = CONFIG as unknown as Tree;
const paths = (id: (typeof TIERS)[number]) => Object.keys(CONFIG.tiers[id].set).sort();

describe('the quality tiers', () => {
  it('each names the same settings, and every one is a real setting', () => {
    for (const id of TIERS) {
      expect(paths(id)).toEqual(paths('light'));
      for (const p of paths(id)) expect(getPath(C, p), p).not.toBeUndefined();
    }
  });

  it('the light tier is the game as it stands (the numbers tuned on the Quest)', () => {
    for (const [p, v] of Object.entries(CONFIG.tiers.light.set)) expect(getPath(C, p), p).toEqual(v);
    expect(CONFIG.tiers.light.hazeScale).toBe(1);
  });

  it('a standalone headset, a tablet or a phone is light; a PC is high', () => {
    expect(detectTier('Mozilla/5.0 (X11; Linux x86_64; Quest 3) AppleWebKit/537.36 (KHTML, like Gecko) OculusBrowser/35.0 Chrome/126.0 VR Safari/537.36')).toBe('light');
    expect(detectTier('Mozilla/5.0 (iPad; CPU OS 17_0 like Mac OS X) AppleWebKit/605.1.15 Mobile/15E148')).toBe('light');
    expect(detectTier('Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 Version/17.0 Safari/605.1.15', 5)).toBe('light');
    expect(detectTier('Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/130.0 Safari/537.36')).toBe('high');
    expect(detectTier('Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 Version/17.0 Safari/605.1.15', 0)).toBe('high');
  });

  it('no setting a tier changes is read by the simulation, the place, or the network', () => {
    // Each setting looked for by its last two names (`clutter.range`, `bake.parked`), and by
    // how the views take a section into a short name (`CONFIG.terrain.clutter`, `CONFIG.dig.patch`).
    const looks = paths('high').flatMap((p) => {
      const k = p.split('.');
      return [new RegExp(`\\b${k.slice(-2).join('\\.')}\\b`), ...(k.length > 2 ? [new RegExp(`CONFIG\\.${k.slice(0, -1).join('\\.')}\\b`)] : [])];
    });
    expect(Object.keys(DECIDING).length).toBeGreaterThan(20);
    for (const [file, text] of Object.entries(DECIDING)) for (const r of looks) expect(r.test(text), `${file} matches ${r}`).toBe(false);
    expect(Object.values(DECIDING).some((t) => /CONFIG\.tiers/.test(t))).toBe(false);
  });

  it('a truck driven through the mud does exactly the same on either tier', () => {
    const run = () => {
      const w = worldAt(0, 30);
      startEngine(w);
      w.set('handbrake', 0);
      w.set('fourWD', 1);
      w.set('gear', 1);
      w.set('throttle', 1);
      w.run(12, keepLine(w, 0));
      return JSON.stringify(w.sim.state.trucks);
    };
    const light = run();
    const was = Object.keys(CONFIG.tiers.high.set).map((p) => [p, structuredClone(getPath(C, p))] as const);
    for (const [p, v] of Object.entries(CONFIG.tiers.high.set)) setPath(C, p, v);
    try {
      expect(run()).toBe(light);
    } finally {
      for (const [p, v] of was) setPath(C, p, v);
    }
  });
});
