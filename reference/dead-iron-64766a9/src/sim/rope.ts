import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import { towPointWorld } from './vehicle';
import type { WorldState } from './world';
import { len3 } from '../core/math';

/**
 * THE KINETIC ROPE (CONFIG.kit.rope; the owner's brief, docs/RECOVERY_KIT.md): a stretchy
 * rope between two trucks' tow hooks, for snatching a stuck one free with a run-up.
 *
 * What is modelled: a spring that only pulls, between the two hooks. Slack, it does
 * nothing. Stretched, it pulls both trucks toward each other with the same force, which
 * each feels in her own step (`TruckState.snatch`). The towing truck's motion goes into
 * the stretch and comes out as a long pull on the stuck one: more than a steady tow could
 * give, because it is the towing truck's weight in motion that is pulling, not her tyres'
 * grip. Pulled over its strength it breaks; pulled hard it frays, and a frayed rope is
 * weaker. Nothing here decides whether the stuck truck comes out.
 */
const R = CONFIG.kit.rope;

/** A held rope's end goes on a tow hook: the first end, then (on another truck, within the rope's length) the second, and it is rigged. */
export function hookRope(s: WorldState, id: string, player: EntityId, ref: string): boolean {
  const k = s.kit[id];
  if (!k || k.kind !== 'rope' || k.place !== 'held' || k.holder !== player || k.health <= 0) return false;
  const at = towPointWorld(s.trucks, ref);
  if (!at) return false;
  if (!k.ends[0]) {
    k.ends = [ref, null];
    return true;
  }
  const first = towPointWorld(s.trucks, k.ends[0]);
  if (!first || first.truck === at.truck) return false;
  if (len3(at.at[0] - first.at[0], at.at[1] - first.at[1], at.at[2] - first.at[2]) > R.length + 0.3) return false;
  k.ends = [k.ends[0], ref];
  k.place = 'rigged';
  k.holder = null;
  return true;
}

/** Each tick, before the trucks: every rigged rope's pull on its two trucks. */
export function stepRopes(s: WorldState, dt: number, emit: (kind: 'crack') => void): void {
  for (const t of Object.values(s.trucks)) t.snatch = null;
  for (const k of Object.values(s.kit)) {
    if (k.kind !== 'rope' || k.place !== 'rigged') continue;
    const a = towPointWorld(s.trucks, k.ends[0]);
    const b = towPointWorld(s.trucks, k.ends[1]);
    if (!a || !b) {
      // (A truck has gone: a new game.)
      k.place = 'stowed';
      k.ends = [null, null];
      continue;
    }
    if (a.truck.carried || b.truck.carried) continue;
    const dx = b.at[0] - a.at[0];
    const dy = b.at[1] - a.at[1];
    const dz = b.at[2] - a.at[2];
    const d = len3(dx, dy, dz);
    const stretch = d - R.length;
    if (stretch <= 0 || d < 1e-6) continue;
    const ux = dx / d;
    const uy = dy / d;
    const uz = dz / d;
    // How fast it is stretching.
    const opening = (b.vel[0] - a.vel[0]) * ux + (b.vel[1] - a.vel[1]) * uy + (b.vel[2] - a.vel[2]) * uz;
    const f = Math.max(0, R.stiffness * stretch + R.damping * opening);
    const strength = R.strength * (R.worn + (1 - R.worn) * k.health);
    if (f > R.frayFrom * strength) k.health = Math.max(0, k.health - R.fray * (f / strength) * dt);
    if (f > strength) {
      // It parts, and lies where its middle was.
      k.health = 0;
      k.place = 'laid';
      k.ends = [null, null];
      k.at = [(a.at[0] + b.at[0]) / 2, (a.at[2] + b.at[2]) / 2];
      k.yaw = Math.atan2(-ux, -uz);
      emit('crack');
      continue;
    }
    a.truck.snatch = { at: a.at, f: [ux * f, uy * f, uz * f] };
    b.truck.snatch = { at: b.at, f: [-ux * f, -uy * f, -uz * f] };
  }
}
