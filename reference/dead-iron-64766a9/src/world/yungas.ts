import data from './yungas.json';
import { unpackPlace, type PlaceFile } from './realPlace';
import type { Region } from './region';

/**
 * THE YUNGAS ROAD, Bolivia (the third overlanding place): the old North Yungas road, "the death
 * road", its upper 11 km from Chuspipata, where it leaves the new road (RN3) at about 3,200 m,
 * down the cliffs of the Coroico valley into the cloud forest past San Juan. A ledge three to four
 * metres wide cut into the valley's walls. A field 6 by 4.4 km. There is no metre survey of
 * Bolivia: `yungas.json` is made by tools/terrain/copernicus.py (the Copernicus 30 m SURFACE
 * model, laid onto the 5 m grid by a smooth curve: under the forest it is the forest's top), then
 * build.py (every mapped road graded in: the old road as a track, `route.kind`) and fine.py (only
 * the barn: there is nothing finer to hold). The request is tools/terrain/requests/yungas.json.
 * Its wrecks are rumoured, as on every real place.
 */
export function yungas(): Region {
  return unpackPlace(data as unknown as PlaceFile);
}
