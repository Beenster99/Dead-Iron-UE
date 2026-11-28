import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { kitNear } from '../src/sim/kit';
import { worldAt } from './helpers';

/**
 * Her kit, listed (sim/kit.ts `kitNear`, CONFIG.kit.list; owner, 22 Nov 2026: "getting it out the
 * truck is hard"): standing by a truck, what is stowed on her, by kind, with one piece of each to
 * take. The panel and the VR ring are drawn from this; taking and putting back are the same
 * `kitTake` and `kitStow` intents as at the pieces' own places.
 */
describe("her kit, listed", () => {
  it('lists the kit of the truck beside you by kind, with counts; none from further off', () => {
    const w = worldAt(90, 100);
    const near = kitNear(w.sim.state, 92, 101);
    expect(near?.truck).toBe('truck-1');
    const plank = near!.kinds.find((k) => k.kind === 'plank');
    expect(plank?.count).toBe(4);
    expect(near!.kinds.map((k) => k.kind)).toEqual(['plank', 'shovel', 'strap', 'rope', 'ramp']);
    expect(kitNear(w.sim.state, 90 + CONFIG.kit.list.near + 1, 100)).toBeNull();
  });

  it('a piece taken from the list is in your hand and off her list; put back, it is on it again', () => {
    const w = worldAt(90, 100);
    const shovel = kitNear(w.sim.state, 91, 100)!.kinds.find((k) => k.kind === 'shovel')!.id;
    const act = (control: string, ref: string) => w.sim.step([{ playerId: 'p1', targetId: 'truck-1', control, value: 1, ref }], 1 / 60);
    act('kitTake', shovel);
    expect(w.sim.state.kit[shovel].place).toBe('held');
    expect(kitNear(w.sim.state, 91, 100)!.kinds.some((k) => k.kind === 'shovel')).toBe(false);
    // (Planks: one fewer.)
    const plank = kitNear(w.sim.state, 91, 100)!.kinds.find((k) => k.kind === 'plank')!.id;
    act('kitTake', plank);
    expect(kitNear(w.sim.state, 91, 100)!.kinds.find((k) => k.kind === 'plank')?.count).toBe(3);
    act('kitStow', plank);
    expect(kitNear(w.sim.state, 91, 100)!.kinds.find((k) => k.kind === 'plank')?.count).toBe(4);
  });

  it('a whole plank is offered before a broken one', () => {
    const w = worldAt(90, 100);
    const planks = Object.values(w.sim.state.kit).filter((k) => k.kind === 'plank').sort((a, b) => (a.id < b.id ? -1 : 1));
    planks[0].health = 0;
    const offered = kitNear(w.sim.state, 91, 100)!.kinds.find((k) => k.kind === 'plank')!;
    expect(offered.id).not.toBe(planks[0].id);
    expect(offered.count).toBe(4);
  });
});
