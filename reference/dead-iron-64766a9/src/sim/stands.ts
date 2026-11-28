import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import { toWorld } from '../world/barnPlan';
import { REGION } from '../world/region';
import { looseMass } from './parts';
import { groundHeight } from './terrain';
import type { LoosePart, WorldState } from './world';

/**
 * WORK STANDS (owner, 21 Nov 2026: "instead of doing everything on the floor ... a workbench,
 * maybe with a jig to hold things up in a convenient way ... and a way to turn things around";
 * CONFIG.restore.stand, tests/stands.test.ts). A steel stand in the workshop with a clamp on a
 * spindle at working height: a part off a truck is clamped on it (`mountPart`), held clear of
 * the floor where every side can be got at, and TURNED: round about its upright (`yaw`) and
 * tipped over about the spindle (`roll`: `turnPart`). On it, it is worked as a part lying in the
 * workshop is (restoration, rebuild kits); taken off, it is in your hands again (`takePart`).
 *
 * Where they stand: in the barn, along the back by the bench (`CONFIG.restore.stand.barn`, the
 * barn's own frame); on a place with no barn, beside the workbench (`stand.bench`).
 */
const S = CONFIG.restore.stand;

export interface Stand {
  id: string;
  /** Its foot (world) and which way its spindle points (rad about the upright, as a truck's heading). */
  x: number;
  z: number;
  yaw: number;
  /** The clamp's height (world): where a part's middle is held. */
  y: number;
}

let cached: Stand[] | null = null;
/** The workshop's stands. */
export function stands(): Stand[] {
  if (cached) return cached;
  const out: Stand[] = [];
  const b = REGION.barn;
  if (b) {
    S.barn.forEach(([bx, bz], k) => {
      const [x, z] = toWorld(b, bx, bz);
      // (Its spindle pointing out into the barn, toward its open front.)
      out.push({ id: `stand-${k}`, x, z, yaw: b.yaw, y: groundHeight(x, z) + S.height });
    });
  } else {
    const B = REGION.bench;
    // (In front of the bench as you face it, and to its side: `bench` gives m ahead of it and m to its right.)
    const f = [-Math.sin(B.yaw), -Math.cos(B.yaw)];
    const r = [Math.cos(B.yaw), -Math.sin(B.yaw)];
    S.bench.forEach(([ahead, right], k) => {
      const x = B.x + f[0] * ahead + r[0] * right;
      const z = B.z + f[1] * ahead + r[1] * right;
      out.push({ id: `stand-${k}`, x, z, yaw: B.yaw, y: groundHeight(x, z) + S.height });
    });
  }
  cached = out;
  return out;
}

export function standOf(id: string | null | undefined): Stand | undefined {
  return id ? stands().find((s) => s.id === id) : undefined;
}

/** The part on a stand, if any. */
export function onStand(s: WorldState, id: string): LoosePart | undefined {
  return Object.values(s.parts ?? {}).find((o) => o.where === 'stand' && o.on === id);
}

/** Whether a part may go on a stand: light enough for it (not an engine), and the stand free. */
export function standRefusal(s: WorldState, o: LoosePart, id: string): 'heavy' | 'taken' | 'none' | null {
  if (!standOf(id)) return 'none';
  if (looseMass(o) > S.most) return 'heavy';
  if (onStand(s, id)) return 'taken';
  return null;
}

/** A part in `player`'s hands clamped on stand `id`, as it sits on a truck, square to the stand. */
export function mountPart(s: WorldState, id: string, player: EntityId, standId: string): boolean {
  const o = s.parts[id];
  const st = standOf(standId);
  if (!o || !st || o.where !== 'held' || o.holder !== player || standRefusal(s, o, standId)) return false;
  Object.assign(o, { where: 'stand', on: standId, holder: null, at: [st.x, st.z], yaw: 0, roll: 0 });
  return true;
}

/** A part on a stand turned to (`yaw` round its upright, `roll` tipped about the spindle; rad). */
export function turnPart(s: WorldState, id: string, yaw: number, roll: number): boolean {
  const o = s.parts[id];
  if (!o || o.where !== 'stand' || !Number.isFinite(yaw + roll)) return false;
  const wrap = (a: number) => Math.atan2(Math.sin(a), Math.cos(a));
  o.yaw = wrap(yaw);
  o.roll = wrap(roll);
  return true;
}
