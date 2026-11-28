import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import type { Vec3 } from '../core/math';
import type { WorldState } from './world';
import { len3 } from '../core/math';

/**
 * THE LASER POINTER'S TAGS (owner, 19 Nov 2026: "Laser pointer to tag things in the game
 * worlds"; CONFIG.tags): a player points at a place (a truck, a tree, the ground) and leaves a
 * marker on it that everyone in the game sees, in that player's colour, for `life` seconds.
 * Each player has up to `perPlayer` at once (a new one takes the place of their oldest); tagging
 * within `clear` m of one of your own takes it away. Run on the host, so a shared game shares them.
 */
export function tag(s: WorldState, by: EntityId, at: Vec3): void {
  const T = CONFIG.tags;
  const tags = (s.tags ??= []);
  const mine = tags.filter((g) => g.by === by);
  const near = mine.find((g) => len3(g.at[0] - at[0], g.at[1] - at[1], g.at[2] - at[2]) < T.clear);
  if (near) {
    tags.splice(tags.indexOf(near), 1);
    return;
  }
  if (mine.length >= T.perPlayer) tags.splice(tags.indexOf(mine[0]), 1);
  tags.push({ by, at: [at[0], at[1], at[2]], time: s.time });
}

/** Tags older than their life go (each tick). */
export function stepTags(s: WorldState): void {
  if (!s.tags?.length) return;
  const life = CONFIG.tags.life;
  if (s.tags.some((g) => s.time - g.time > life)) s.tags = s.tags.filter((g) => s.time - g.time <= life);
}
