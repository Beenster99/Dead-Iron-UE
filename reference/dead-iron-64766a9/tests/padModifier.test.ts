import { describe, expect, it } from 'vitest';
import { Gamepad, PAD, type PadButton } from '../src/player/gamepad';
import { CONFIG } from '../src/config';
import { hornShare } from '../src/sim/systems';
import { specOf } from '../src/sim/specs';
import { Simulation } from '../src/sim/simulation';
import type { Intent } from '../src/core/intents';

/**
 * The controller's modifier (owner, 22 Nov 2026: "use modifiers, just like Farming Simulator"):
 * LB held makes the other buttons a second set; LB tapped is its own press. Driven through the
 * gamepad's `virtual` controller, as the touchscreen does, with our own clock.
 */
function pad() {
  const g = new Gamepad();
  g.virtual = { axes: [0, 0, 0, 0], buttons: new Array(17).fill(0) };
  let clock = 0;
  const frame = (held: PadButton[], dt = 1 / 60) => {
    g.virtual!.buttons.fill(0);
    for (const b of held) g.virtual!.buttons[PAD[b]] = 1;
    clock += dt;
    g.update(clock);
  };
  return { g, frame };
}

describe('the controller modifier (LB)', () => {
  it('a quick tap of LB is its own press (gear down), seen as it is let go', () => {
    const { g, frame } = pad();
    frame([]);
    frame(['lb']);
    expect(g.pressed('lb')).toBe(false);
    frame(['lb']);
    frame([]);
    expect(g.pressed('lb')).toBe(true);
    frame([]);
    expect(g.pressed('lb')).toBe(false);
  });

  it('LB held with A is a combo: A is not also seen as A, and LB is then no tap', () => {
    const { g, frame } = pad();
    frame([]);
    frame(['lb']);
    frame(['lb', 'a']);
    expect(g.combo('a')).toBe(true);
    expect(g.comboDown('a')).toBe(true);
    expect(g.pressed('a')).toBe(false);
    expect(g.down('a')).toBe(false);
    frame(['lb', 'a']);
    expect(g.combo('a')).toBe(false);
    expect(g.comboDown('a')).toBe(true);
    frame([]);
    expect(g.pressed('lb')).toBe(false);
  });

  it('LB held a long time and let go is no tap; the triggers are never changed by it', () => {
    const { g, frame } = pad();
    frame([]);
    frame(['lb', 'rt']);
    expect(g.value('rt')).toBe(1);
    for (let i = 0; i < Math.ceil(CONFIG.gamepad.tap * 60) + 5; i++) frame(['lb']);
    frame([]);
    expect(g.pressed('lb')).toBe(false);
  });

  it('A on its own is still A', () => {
    const { g, frame } = pad();
    frame([]);
    frame(['a']);
    expect(g.pressed('a')).toBe(true);
    expect(g.combo('a')).toBe(false);
  });
});

describe('the horn', () => {
  const DT = 1 / 60;
  it('sounds only pressed and with the master on, weaker on flat batteries; let go when the driver gets out', () => {
    const sim = new Simulation(['healthy'], ['ranger']);
    sim.addPlayer('p1', 'Tester');
    const t = Object.values(sim.state.trucks)[0];
    const go = (control: string, value: number) => sim.step([{ playerId: 'p1', targetId: t.id, control, value } as Intent], DT);
    go('board', 1);
    const T = specOf(t);
    go('horn', 1);
    expect(t.horn).toBe(true);
    go('master', 0);
    expect(hornShare(T, t)).toBe(0);
    go('master', 1);
    for (let i = 0; i < 10; i++) sim.step([], DT);
    const full = hornShare(T, t);
    expect(full).toBeGreaterThan(0.5);
    // Flat batteries: the volts fall, and so does the horn.
    const flat = hornShare(T, { ...t, systems: { ...t.systems, volts: t.systems.volts * 0.7 } });
    expect(flat).toBeLessThan(full);
    go('horn', 0);
    expect(hornShare(T, t)).toBe(0);
    go('horn', 1);
    go('leave', 1);
    expect(t.horn).toBe(false);
  });
});
