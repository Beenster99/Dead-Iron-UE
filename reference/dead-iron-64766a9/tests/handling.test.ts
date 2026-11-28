import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { Simulation } from '../src/sim/simulation';
import { specOf } from '../src/sim/specs';
import { groundHeight } from '../src/sim/terrain';
import { heading } from './helpers';

/**
 * Steady at speed (change set 259; owner, 25 Nov 2026: the Scout "always" losing her rear end
 * at speed in third, then the Surveyor weaving and losing her back downhill in fifth).
 *
 * The cause was in the sums, not the trucks: the tyre's brush (what holds her on a slope) lets
 * go at (ground speed + tread speed) / `bristleRelax` a second, and it was stepped plainly, so
 * above 14.4 m/s (52 km/h; less with any wheelspin) each step overshot by more than it
 * corrected: the brush flapped between its limits and shoved every tyre sideways with up to its
 * whole grip, at random. A nudge then never died away. These run each kind fast on the level
 * straight, nudge her, and ask that she straightens herself with the wheel held straight.
 */
const DT = 1 / 60;

/** A truck rolling at `kmh` in `gear` on the proving ground's level straight, wheel straight, then nudged round; how her turning dies away. */
function nudged(kind: string, kmh: number, gear: number, throttle: number): { late: number; turned: number; kmh: number } {
  const sim = new Simulation(['healthy'], [kind]);
  sim.addPlayer('p1', 'D');
  const t = sim.state.trucks['truck-1'];
  const act = (control: string, value = 1): Intent => ({ playerId: 'p1', targetId: 'truck-1', control, value });
  const step = (i: Intent[] = []) => sim.step(i, DT);
  for (let i = 0; i < 240; i++) step(i === 0 ? [act('board'), act('master'), act('starter')] : []);
  step([act('starter', 0), act('handbrake', 0)]);
  const x = 90, z = 150;
  t.pos = [x, groundHeight(x, z) + t.pos[1] - groundHeight(t.pos[0], t.pos[2]), z];
  // Set rolling north at speed, her wheels turning with the ground, in gear.
  const v = kmh / 3.6;
  for (const w of t.wheels) w.omega = v / specOf(t).wheel.radius;
  step([act('gear', gear), act('throttle', throttle)]);
  t.vel = [0, t.vel[1], -v];
  for (let i = 0; i < 90; i++) step([act('throttle', throttle)]);
  const speed = t.speed * 3.6;
  const h0 = heading(t);
  // The nudge: 8.6 degrees a second of turn, as a bump under one wheel or a gust would give.
  t.angVel = [t.angVel[0], 0.15, t.angVel[2]];
  let late = 0;
  for (let i = 0; i < 240; i++) {
    step([act('throttle', throttle), act('steer', 0)]);
    if (i >= 120) late = Math.max(late, Math.abs(t.angVel[1]));
  }
  return { late: (late * 180) / Math.PI, turned: (Math.abs(heading(t) - h0) * 180) / Math.PI, kmh: speed };
}

describe('steady at speed', () => {
  for (const [kind, gear] of [['scout', 5], ['surveyor', 5], ['ranger', 4], ['wayfarer', 5]] as [string, number][]) {
    for (const throttle of [0.5, 0]) {
      it(`the ${kind} at 70 km/h, ${throttle ? 'pulling' : 'lifted off'}: a nudge dies away with the wheel straight`, () => {
        const r = nudged(kind, 75, gear, throttle);
        expect(r.kmh).toBeGreaterThan(60);
        // Two seconds on she is running straight (it was 3 to 16 degrees a second, and growing)...
        expect(r.late).toBeLessThan(0.5);
        // ...and the nudge turned her only a few degrees in all (it was 13 to 31).
        expect(r.turned).toBeLessThan(6);
      });
    }
  }

  it('the brush still holds her on a slope with the brakes on (what it is for)', () => {
    const sim = new Simulation(['healthy'], ['scout']);
    sim.addPlayer('p1', 'D');
    const t = sim.state.trucks['truck-1'];
    // The proving ground's hill (lane B, x = 40): parked on the climb, handbrake on.
    const x = 40, z = -20;
    t.pos = [x, groundHeight(x, z) + t.pos[1] - groundHeight(t.pos[0], t.pos[2]) + 0.1, z];
    for (let i = 0; i < 240; i++) sim.step([], DT);
    const at = [...t.pos];
    for (let i = 0; i < 600; i++) sim.step([], DT);
    expect(Math.hypot(t.pos[0] - at[0], t.pos[2] - at[2])).toBeLessThan(0.03);
  });
});
