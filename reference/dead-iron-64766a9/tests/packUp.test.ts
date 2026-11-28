import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import { packUpCount } from '../src/sim/kit';
import { Simulation } from '../src/sim/simulation';
import { specOf } from '../src/sim/specs';
import { designToWorld, wheelMountsDesign } from '../src/sim/vehicle';
import type { KitPiece } from '../src/sim/world';

// PACK UP (docs/RESCUE_KIT_EASE_PLAN.md K2's second half): every piece of a truck's kit near her
// that is doing no work comes home on her in one go; what is working stays where it is.

const DT = 1 / 60;
function yard() {
  const sim = new Simulation(['healthy', 'healthy'], ['ranger', 'ranger']);
  sim.addPlayer('p', 'Packer');
  sim.addPlayer('q', 'Mate');
  return sim;
}
const pieces = (sim: Simulation, kind: string): KitPiece[] => Object.values(sim.state.kit).filter((k) => k.kind === kind && k.on === 'truck-1');
const lay = (k: KitPiece, x: number, z: number, place: KitPiece['place'] = 'laid') => Object.assign(k, { place, holder: null, at: [x, z], yaw: 0 });
const packUp = (sim: Simulation) => sim.step([{ playerId: 'p', targetId: 'truck-1', control: 'kitPackUp', value: 1 }], DT);

describe('pack up her kit (K2)', () => {
  it('brings home what lies about near her, rigged or laid, and leaves what is out of reach', () => {
    const sim = yard();
    const t = sim.state.trucks['truck-1'];
    const [x, z] = [t.pos[0], t.pos[2]];
    const [p1, p2] = pieces(sim, 'plank');
    const [shovel] = pieces(sim, 'shovel');
    const [strap] = pieces(sim, 'strap');
    lay(p1, x + 6, z + 4);
    lay(p2, x + CONFIG.kit.packUp.near + 10, z);
    lay(shovel, x - 5, z + 8);
    // A strap round a tree with no cable through its block: doing no work.
    lay(strap, x + 3, z - 6, 'rigged');
    const count = packUpCount(sim.state, 'truck-1', 'p');
    expect(count.home.sort()).toEqual([p1.id, shovel.id, strap.id].sort());
    packUp(sim);
    for (const k of [p1, shovel, strap]) expect(sim.state.kit[k.id], k.id).toMatchObject({ place: 'stowed', on: 'truck-1', anchor: null });
    expect(sim.state.kit[p2.id].place, 'too far off: left where it lies').toBe('laid');
  });

  it('leaves what is doing work: a rope between two trucks, a plank with a wheel on it', () => {
    const sim = yard();
    const t = sim.state.trucks['truck-1'];
    const [rope] = pieces(sim, 'rope');
    Object.assign(rope, { place: 'rigged', holder: null, ends: ['truck-1/rear', 'truck-2/front'] });
    const [plank] = pieces(sim, 'plank');
    const w = designToWorld(t, [wheelMountsDesign(specOf(t))[0][0], 0, wheelMountsDesign(specOf(t))[0][2]]);
    lay(plank, w[0], w[2]);
    const count = packUpCount(sim.state, 'truck-1', 'p');
    expect(count.stay.sort()).toEqual([plank.id, rope.id].sort());
    packUp(sim);
    expect(sim.state.kit[rope.id].place).toBe('rigged');
    expect(sim.state.kit[plank.id].place).toBe('laid');
  });

  it("never takes a piece out of another player's hands", () => {
    const sim = yard();
    const [shovel] = pieces(sim, 'shovel');
    Object.assign(shovel, { place: 'held', holder: 'q', hand: 1 });
    packUp(sim);
    expect(sim.state.kit[shovel.id]).toMatchObject({ place: 'held', holder: 'q' });
  });
});
