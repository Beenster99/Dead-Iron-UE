import { describe, expect, it } from 'vitest';
import { categoryOf, packRefusal } from '../src/sim/items';
import { placeGen } from '../src/sim/generator';
import { storesNear } from '../src/sim/stores';
import { worldAt } from './helpers';

/**
 * Everything you carry, one way (docs/RESCUE_KIT_EASE_PLAN.md 6, I2): each thing's category by use;
 * equipment and parts never in the backpack; her stores, everything the truck beside you carries.
 */
describe('what you carry, by category', () => {
  it('names each thing by what it is for', () => {
    expect(categoryOf('spanner')).toBe('tool');
    expect(categoryOf('pump')).toBe('tool');
    expect(categoryOf('jerry')).toBe('supply');
    expect(categoryOf('kitCarb')).toBe('supply');
    expect(categoryOf('jack')).toBe('equipment');
    expect(categoryOf('welder')).toBe('equipment');
    expect(categoryOf('batteries')).toBe('part');
  });

  it('keeps equipment and parts out of the backpack, whatever their size', () => {
    const w = worldAt(90, 100);
    const s = w.sim.state;
    const of = (kind: string) => Object.values(s.items).find((x) => x.kind === kind)!;
    expect(packRefusal(s, of('jack'), 'p1')).toBe('truck');
    expect(packRefusal(s, of('batteries'), 'p1')).toBe('truck');
    expect(packRefusal(s, of('spray'), 'p1')).toBeNull();
  });

  it("lists her stores: her kit, what is stowed on her, and the parts on her floor", () => {
    const w = worldAt(90, 100);
    const s = w.sim.state;
    // (Something of hers stowed, and the generator put on her floor.)
    const can = Object.values(s.items).find((x) => x.kind === 'jerry')!;
    Object.assign(can, { place: 'stowed', stow: 'truck-1', holder: null });
    const gen = placeGen(s, 95, 100, 0, 0);
    Object.assign(s.parts[gen], { where: 'carried', on: 'truck-1', at: [0, 2] });
    const st = storesNear(s, 91, 100)!;
    expect(st.truck).toBe('truck-1');
    expect(st.kit.length).toBeGreaterThan(0);
    expect(st.items.find((x) => x.id === can.id)?.cat).toBe('supply');
    expect(st.parts.map((p) => p.id)).toContain(gen);
    // Taken from the list: in your hand (the same intents as by hand).
    w.sim.step([{ playerId: 'p1', targetId: 'truck-1', control: 'itemTake', value: 1, ref: can.id }], 1 / 60);
    expect(s.items[can.id].place).toBe('held');
    w.sim.step([{ playerId: 'p1', targetId: 'truck-1', control: 'partTake', value: 0, ref: gen }], 1 / 60);
    expect(s.parts[gen].where).toBe('held');
    expect(storesNear(s, 91, 100)!.parts.length).toBe(0);
  });
});
