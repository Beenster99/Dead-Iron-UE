import data from './saddell.json';
import { unpackPlace, type PlaceFile } from './realPlace';
import type { Region } from './region';

/**
 * Saddell, on the east side of Kintyre (the owner's choice, Nov 2026): the whole 3 km x 3 km
 * block of hill behind the village, from the shore at the Kilbrannan Sound up through the plantations
 * to the open tops, with every mapped forest track and the shore road. The slice's drive is
 * the first kilometre used of the main forest road. Real ground: `saddell.json` is made by
 * tools/terrain/build.py from Scotland's national LiDAR survey (50 cm terrain model) and
 * OpenStreetMap's lines of the tracks; the request it was made from, with every number, is
 * tools/terrain/requests/saddell.json. This file only unpacks it.
 *
 * THE PILOT OF REAL PLACES (change set 268; the owner, 27 Nov 2026: back to real ground, wrecks
 * by rumour): a second tool, tools/terrain/fine.py, gave it a barn for the home base and FINE
 * GROUND only where the real ground is rough (`Region.fine`: the true 0.5 m survey there).
 * No wreck is placed on it.
 */
export function saddell(): Region {
  // (The packing is shared by every real place: world/realPlace.ts.)
  return unpackPlace(data as unknown as PlaceFile);
}
