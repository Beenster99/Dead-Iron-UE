import data from './alpine.json';
import { unpackPlace, type PlaceFile } from './realPlace';
import type { Region } from './region';

/**
 * THE ALPINE LOOP, San Juan Mountains, Colorado (docs/REAL_PLACES_PLAN.md stage R5, the first
 * overlanding place): the Engineer Pass road from Animas Forks, the old mining town at 3,410 m, up
 * the North Fork of the Animas to Engineer Pass at 3,930 m, with Mineral Point's mine tracks, the
 * Engineer Mountain trail and the starts of the Cinnamon Pass and California Gulch roads. A
 * corridor 4.1 km by 6.3 km along the route. Real ground: `alpine.json` is made by
 * tools/terrain/usgs.py (the USGS 1 m survey, four surveys laid into one), build.py (the 4 m grid,
 * every mapped track moved onto the real one and graded in) and fine.py (the barn, and the 1 m
 * survey itself in the squares where the 4 m grid loses the most of it: nearly every square a
 * track crosses, and the roughest open ground). The request with every number is
 * tools/terrain/requests/alpine.json. No wreck is placed on it.
 */
export function alpine(): Region {
  return unpackPlace(data as unknown as PlaceFile);
}
