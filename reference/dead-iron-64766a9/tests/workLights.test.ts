import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { POWERED, SPECS } from '../src/sim/specs';
import { Simulation } from '../src/sim/simulation';
import { newTruck } from '../src/sim/vehicle';
import { CONFIG } from '../src/config';
import { worksOf } from '../src/view/truck/works';
import { workTakesHeadlamps } from '../src/view/truck/workLights';

/**
 * Work lights (owner, 24 Nov 2026: "light over the working deck in the back", for the big
 * trucks; CONFIG.truck.workLights): the WORK switch in the cab (intent `workLights`) sets them
 * on her and off, only on a kind that has them; each such kind has the switch on her dash, and
 * her lamps stand on her and aim back over her deck.
 */
const BIG = ['surveyor', 'carrier', 'drover', 'colossus'];

function truckOf(kind: string) {
  const sim = new Simulation();
  sim.state.trucks['truck-1'] = newTruck('truck-1', 0, 0, 0, 'healthy', 0, undefined, kind);
  sim.addPlayer('p1', 'Tester');
  const send = (control: string, value: number) => sim.step([{ playerId: 'p1', targetId: 'truck-1', control, value } as Intent], 1 / 60);
  return { sim, send, truck: () => sim.state.trucks['truck-1'] };
}

describe('work lights', () => {
  it('the big trucks have them, the Ranger and the small kinds do not', () => {
    for (const k of BIG) expect(SPECS[k].workLights, k).toBeTruthy();
    for (const k of ['ranger', 'scout', 'wayfarer']) expect(SPECS[k].workLights, k).toBeNull();
  });

  it('the WORK switch puts them on and off on a big truck', () => {
    for (const k of BIG) {
      const { send, truck } = truckOf(k);
      expect(truck().workLights ?? false).toBe(false);
      send('board', 1);
      send('workLights', 1);
      expect(truck().workLights, k).toBe(true);
      send('workLights', 0);
      expect(truck().workLights, k).toBe(false);
    }
  });

  it('a truck without work lights ignores the switch', () => {
    const { send, truck } = truckOf('ranger');
    send('board', 1);
    send('workLights', 1);
    expect(truck().workLights ?? false).toBe(false);
  });

  it('every kind with work lights has her WORK switch on the dash, clear of the others', () => {
    for (const k of POWERED) {
      if (!SPECS[k].workLights) continue;
      const cab = worksOf(k).cab;
      expect(cab.work, k).toBeTruthy();
      // (The cab study's rule: 12 cm or more from the dash's other switches.)
      for (const o of [cab.master, cab.lamps, cab.starter, cab.stop]) expect(Math.hypot(cab.work!.x - o.x, cab.work!.u - o.u), k).toBeGreaterThanOrEqual(0.12);
    }
  });

  it('each lamp stands a little off her body and aims back and down over her deck', () => {
    for (const k of BIG) {
      for (const l of SPECS[k].workLights!.lamps) {
        const off = Math.hypot(l.at[0] - l.mount[0], l.at[1] - l.mount[1], l.at[2] - l.mount[2]);
        expect(off, k).toBeGreaterThan(0.05);
        expect(off, k).toBeLessThan(0.3);
        // (Back is +z in her design frame; down is -y.)
        expect(l.aim[2], k).toBeGreaterThan(l.at[2] + 1);
        expect(l.aim[1], k).toBeLessThan(l.at[1]);
      }
    }
  });

  it('on the light tier (the Quest) the work lights take the headlamps\' place while they are on; on the PC both shine', () => {
    const on = { workLights: true, master: true, spec: 'carrier' };
    const was = CONFIG.workLights.ownLight;
    try {
      (CONFIG.workLights as { ownLight: boolean }).ownLight = false;
      expect(workTakesHeadlamps(on)).toBe(true);
      expect(workTakesHeadlamps({ ...on, workLights: false })).toBe(false);
      expect(workTakesHeadlamps({ ...on, master: false })).toBe(false);
      // (A kind with no work lights never loses her headlamps to them.)
      expect(workTakesHeadlamps({ ...on, spec: 'ranger' })).toBe(false);
      (CONFIG.workLights as { ownLight: boolean }).ownLight = true;
      expect(workTakesHeadlamps(on)).toBe(false);
    } finally {
      (CONFIG.workLights as { ownLight: boolean }).ownLight = was;
    }
  });
});
