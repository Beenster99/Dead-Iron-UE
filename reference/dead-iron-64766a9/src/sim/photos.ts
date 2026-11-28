import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import type { Quat, Vec3 } from '../core/math';
import type { WorldState } from './world';

/**
 * THE DRONE'S PHOTOS, IN THE GAME ONLY (owner, 23 Nov 2026: "I don't want them saved locally
 * ever. They're just in-game pictures"; "a feature that adds them to the barn ... so you can see
 * the pictures that were taken back at home by other people"; CONFIG.photos).
 *
 * A photo is where the drone's camera was and which way it looked, never a picture file: it goes
 * over the wire as those few numbers, and each player's own drawing makes the picture from them
 * when it first sees it (view/photoWall.ts), so nothing is downloaded or kept on the device. The
 * newest `most` are kept (the oldest go), and hang on the photo wall at home. A photo looking down
 * is also the plan board's (sim/planBoard.ts `shotPlan`, sent beside it by the app).
 */
export interface Photo {
  id: string;
  by: EntityId;
  /** The taker's name as it was (they may have left by the time it is looked at). */
  name: string;
  pos: Vec3;
  quat: Quat;
  /** The lens's height of view (degrees). */
  fov: number;
  /** The world's clock (hours) when it was taken. */
  hour: number;
}

export function addPhoto(s: WorldState, by: EntityId, pos: Vec3, quat: Quat, fov: number): Photo | null {
  if (![...pos, ...quat, fov].every(Number.isFinite)) return null;
  const list = (s.photos ??= []);
  const n = (s.photoSeq = (s.photoSeq ?? 0) + 1);
  const p: Photo = {
    id: `ph-${n}`,
    by,
    name: (s.players[by]?.name ?? 'Someone').slice(0, 16),
    pos: [pos[0], pos[1], pos[2]],
    quat: [quat[0], quat[1], quat[2], quat[3]],
    fov: Math.max(10, Math.min(120, fov)),
    hour: s.clock,
  };
  s.photos = [...list, p].slice(-CONFIG.photos.most);
  return p;
}
