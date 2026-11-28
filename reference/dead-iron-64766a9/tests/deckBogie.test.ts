import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { Simulation } from '../src/sim/simulation';
import { SPECS } from '../src/sim/specs';
import { homeOnDeck } from '../src/sim/deck';
import { designToWorld, newTruck, towPointWorld } from '../src/sim/vehicle';

/**
 * A SIX-WHEELER UP THE LOW TRAILER'S RAMPS (owner, 21 Nov 2026: a Surveyor "can't winch it on more
 * than this, the winch stopped"): her rear bogie bears on the rails at its middle (sim/deck.ts
 * `axlesOf`). The Cromarty Sixty behind a Carrick Surveyor on the proving ground's hard standing.
 */
const DT = 1 / 60;
const TR = SPECS.sixty.trailer!;

function rig(tugKind = 'surveyor', x = 90, z = 150) {
  const sim = new Simulation(['healthy'], [tugKind]);
  sim.addPlayer('p1', 'Driver');
  const tug = sim.state.trucks['truck-1'];
  Object.assign(tug, newTruck('truck-1', x, z, 0, 'healthy', 0, undefined, tugKind));
  // The trailer stands behind her, its bar's eye over her hook.
  const hook = designToWorld(tug, SPECS[tugKind].towPoints.rear);
  sim.state.trucks.trailer = newTruck('trailer', x, hook[2] + TR.bar - TR.pivot[2], 0, 'healthy', 0, undefined, 'sixty');
  const trailer = sim.state.trucks.trailer;
  const act = (control: string, value = 1, target = 'truck-1', extra: Partial<Intent> = {}): Intent => ({ playerId: 'p1', targetId: target, control, value, ...extra });
  const run = (s: number, intents: Intent[] = [], each?: () => void): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) {
      sim.step(i === 0 ? intents : [], DT);
      each?.();
    }
  };
  return { sim, tug, trailer, act, run };
}

describe('a six-wheeler up the low trailer', () => {
  for (const [kind, end] of [['surveyor', 'rear'], ['carrier', 'front']] as const) {
    it(`takes a ${kind} on her own winch, ${end} first, home to the headboard`, () => {
      const w = rig();
      const foot = designToWorld(w.trailer, [0, 0, SPECS.sixty.deck!.rail[0][0]]);
      w.sim.state.trucks.cas = newTruck('cas', 90, foot[2] + 6, end === 'front' ? 0 : Math.PI, 'healthy', 0, undefined, kind);
      const cas = w.sim.state.trucks.cas;
      w.run(1, [w.act('handbrake', 0, 'cas'), w.act('ramps', 1, 'trailer')]);
      const p = towPointWorld(w.sim.state.trucks, `cas/${end}`)!.at;
      w.run(DT, [w.act('hookTake', 1, 'trailer')]);
      w.run(DT, [w.act('hookAt', 1, 'trailer', { args: p })]);
      w.run(DT, [w.act('hookAttach', 1, 'trailer', { ref: `cas/${end}` })]);
      w.run(4, [w.act('master'), w.act('starter'), w.act('winch', 1, 'trailer')]);
      w.run(DT, [w.act('starter', 0), w.act('handThrottle', 0.75)]);
      for (let i = 0; i < 120 * 60 && !homeOnDeck(w.trailer, cas); i++) w.run(DT);
      expect(cas.carried?.by).toBe('trailer');
      expect(homeOnDeck(w.trailer, cas), 'home on the deck').toBe(true);
      expect(cas.pos[1], 'up on the deck').toBeGreaterThan(2);
    }, 120000);
  }
});
