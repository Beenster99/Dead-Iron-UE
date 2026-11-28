import { describe, expect, it } from 'vitest';
import type { Intent } from '../src/core/intents';
import { faultIn, partIn, setFault } from '../src/sim/catalogue';
import { mechanicHint } from '../src/sim/hints';
import { placeOf } from '../src/sim/parts';
import { severityOf } from '../src/sim/severity';
import { catalogueStock } from '../src/sim/shop';
import { Simulation } from '../src/sim/simulation';
import { groundHeight } from '../src/sim/terrain';
import { designToWorld, jibHead, towPoints } from '../src/sim/vehicle';
import type { TruckState } from '../src/sim/world';

/**
 * THE GEARBOX SWAP (run 2, P8; sim/parts.ts `gearboxOf`, sim/hoist.ts): a stripped gearbox is
 * cured by a new one. The gearbox is behind the engine: her engine out first, then her gearbox,
 * on the Drover's hook by its own lifting eye (a heavy one) or by hand (a light one).
 */
const DT = 1 / 60;
const RAD = Math.PI / 180;

function place(t: TruckState, x: number, z: number, yaw: number): void {
  t.quat = [0, Math.sin(yaw / 2), 0, Math.cos(yaw / 2)];
  t.pos = [x, groundHeight(x, z) + t.pos[1] - groundHeight(t.pos[0], t.pos[2]), z];
  t.vel = [0, 0, 0];
  t.angVel = [0, 0, 0];
}

/** A Drover working over her tail and behind her a Ranger whose gearbox is stripped, its eye under the jib's head, her engine already out (the engine swap: tests/hoist.test.ts). */
function setUp() {
  const sim = new Simulation(['healthy', 'healthy'], ['drover', 'ranger']);
  sim.addPlayer('op', 'Operator');
  sim.addPlayer('mech', 'Mechanic');
  const crane = sim.state.trucks['truck-1'];
  const wreck = sim.state.trucks['truck-2'];
  const run = (s: number, intents: Intent[] = []): void => {
    for (let i = 0, n = Math.round(s / DT); i < n; i++) sim.step(i === 0 ? intents : [], DT);
  };
  const op = (control: string, value = 1, extra: Partial<Intent> = {}): Intent => ({ playerId: 'op', targetId: crane.id, control, value, ...extra });
  const mech = (control: string, value = 1, extra: Partial<Intent> = {}): Intent => ({ playerId: 'mech', targetId: wreck.id, control, value, ...extra });
  setFault(wreck, 'gearbox', 'stripped', 1);
  place(crane, 90, 60, 0);
  crane.jib!.slew = 0;
  crane.jib!.luff = 30 * RAD;
  const head = designToWorld(crane, jibHead(crane));
  place(wreck, 90, head[2] + 2.2, 0);
  const eye = designToWorld(wreck, placeOf('ranger', 'gearbox')!.eye!);
  place(wreck, 90 + head[0] - eye[0], head[2] + 2.2 + head[2] - eye[2], 0);
  run(1, [op('master'), op('starter')]);
  run(4);
  run(DT, [op('starter', 0), op('handThrottle', 0.75)]);
  wreck.bonnet = [true, true];
  Object.assign(sim.state.items['spanner~mech'], { place: 'held', holder: 'mech', hand: 1 }); // (the mechanic's own spanner: docs/MP_BUGS_PLAN.md M5)
  return { sim, crane, wreck, run, op, mech };
}
const gearboxEye = (t: TruckState): number[] => designToWorld(t, placeOf(t.spec, 'gearbox')!.eye!);

describe('the gearbox swap', () => {
  it('every kind but the tank has a gearbox that comes off, behind her engine; the board sells them', () => {
    for (const kind of ['ranger', 'surveyor', 'carrier', 'drover', 'scout', 'wayfarer']) {
      const p = placeOf(kind, 'gearbox')!;
      expect(p, kind).toBeTruthy();
      expect(p.under, kind).toContain('engine');
      expect(p.eye, kind).toBeTruthy();
    }
    expect(placeOf('thane', 'gearbox')).toBeUndefined();
    const sold = catalogueStock().map((s) => s.part.id);
    expect(sold).toContain('gearbox:heavy');
    expect(sold).toContain('gearbox:light');
  });

  it('not with her engine in her: its bolts cannot be got at, nor its eye', () => {
    const w = setUp();
    for (let i = 0; i < 4; i++) w.run(DT, [w.mech('bolt', i, { ref: 'gearbox', args: [1] })]);
    expect(w.wreck.unbolted?.gearbox ?? 0).toBe(0);
    expect(towPoints(w.wreck).some((p) => p.id.endsWith('/gearbox'))).toBe(false);
  });

  it('her engine out, the stripped gearbox comes out on the hook; a new one goes in and she drives', () => {
    const w = setUp();
    // (Her engine out: the swap in tests/hoist.test.ts; here it is simply gone.)
    w.wreck.gone.push('engine');
    expect(mechanicHint(w.wreck, w.sim.state).todo).toMatch(/engine/i);
    // Four bolts out of its case.
    for (let i = 0; i < 4; i++) w.run(DT, [w.mech('bolt', i, { ref: 'gearbox', args: [1] })]);
    expect(w.wreck.unbolted?.gearbox).toBe(15);
    // Too heavy for hands.
    w.run(DT, [w.mech('partOff', 0, { ref: 'gearbox' })]);
    expect(w.wreck.gone).not.toContain('gearbox');
    // The hook on its eye, and up.
    const at = gearboxEye(w.wreck);
    w.run(DT, [w.op('hookTake', 1, { args: at })]);
    w.run(DT, [w.op('hookAt', 1, { args: at })]);
    w.run(DT, [w.op('hookAttach', 1, { ref: 'truck-2/gearbox' })]);
    expect(w.crane.winch.anchor).toBe('truck-2/gearbox');
    w.run(10, [w.op('hoistIn')]);
    w.run(DT, [w.op('hoistIn', 0)]);
    expect(w.wreck.gone).toContain('gearbox');
    const L = w.crane.winch.load!;
    const old = w.sim.state.parts[L.part];
    expect(old.place).toBe('gearbox');
    expect(old.fit!.faults.stripped, 'the stripped one comes out with its fault').toBeGreaterThan(0);
    expect(severityOf(w.wreck)).toBeGreaterThanOrEqual(3);
    expect(mechanicHint(w.wreck, w.sim.state).notice).toMatch(/no gearbox/i);
    // A new one hung on the hook in its place (as one ordered from the board would be), let down onto her.
    old.fit = { part: 'gearbox:heavy', wear: 0, faults: {} };
    w.run(14, [w.op('hoistOut')]);
    w.run(1, [w.op('hoistOut', 0)]);
    expect(w.wreck.gone).not.toContain('gearbox');
    expect(faultIn(w.wreck, 'gearbox', 'stripped')).toBe(0);
    // Bolted in, the hook off, her engine back (as before), she drives in gear.
    for (let i = 0; i < 4; i++) w.run(DT, [w.mech('bolt', i, { ref: 'gearbox', args: [0] })]);
    expect(w.wreck.unbolted?.gearbox ?? 0).toBe(0);
    w.wreck.gone = w.wreck.gone.filter((g) => g !== 'engine');
    w.crane.winch.hook = 'home';
    w.crane.winch.anchor = null;
    place(w.wreck, 40, 40, 0);
    w.run(1, [w.mech('board'), w.mech('master'), w.mech('starter')]);
    w.run(4);
    w.run(DT, [w.mech('starter', 0), w.mech('handbrake', 0), w.mech('gear', 1), w.mech('throttle', 0.6)]);
    w.run(6);
    expect(Math.abs(w.wreck.speed)).toBeGreaterThan(0.5);
  });

  it("a light one (a Scout's) comes out by hand, and with it out nothing drives her; it is a carried part's job", () => {
    const sim = new Simulation(['healthy'], ['scout']);
    sim.addPlayer('mech', 'Mechanic');
    const t = sim.state.trucks['truck-1'];
    const go = (control: string, value = 1, extra: Partial<Intent> = {}) => sim.step([{ playerId: 'mech', targetId: t.id, control, value, ...extra }], DT);
    t.bonnet = [true, true];
    t.gone.push('engine');
    Object.assign(sim.state.items.spanner, { place: 'held', holder: 'mech', hand: 1 }); // (the only player: the first set's spanner)
    for (let i = 0; i < 4; i++) go('bolt', i, { ref: 'gearbox', args: [1] });
    go('partOff', 0, { ref: 'gearbox' });
    expect(t.gone).toContain('gearbox');
    expect(Object.values(sim.state.parts).find((o) => o.place === 'gearbox')?.where).toBe('held');
    expect(severityOf(t)).toBeGreaterThanOrEqual(2);
    // (Her engine back, and no gearbox: she runs and goes nowhere in gear.)
    t.gone = t.gone.filter((g) => g !== 'engine');
    expect(partIn(t, 'gearbox')).toBeNull();
  });
});
