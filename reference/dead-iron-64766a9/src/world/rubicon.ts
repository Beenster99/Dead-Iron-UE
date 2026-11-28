import data from './rubicon.json';
import { unpackPlace, type PlaceFile } from './realPlace';
import type { Region } from './region';

/**
 * THE RUBICON TRAIL, Sierra Nevada, California (docs/REAL_PLACES_PLAN.md, the second overlanding
 * place): the old wagon road from Ellis Creek, where the way from Wentworth Springs comes in,
 * across the granite to Walker Hill, the Little Sluice, Buck Island Lake, Big Sluice, Rubicon
 * Springs and up Cadillac Hill toward Lake Tahoe, with the side trails mapped off it. A field
 * 9.2 km by 6.6 km. Real ground: `rubicon.json` is made by tools/terrain/usgs.py (the USGS 1 m
 * survey of the Sierra Nevada), build.py (the 5 m grid, every mapped trail moved onto the real
 * one and graded in) and fine.py (the barn, and the 1 m survey itself in the 500 roughest squares
 * the trail crosses: there, the ground is the granite as it lies, not graded). The request with
 * every number is tools/terrain/requests/rubicon.json. Its wrecks are rumoured, as on every real place.
 */
export function rubicon(): Region {
  return unpackPlace(data as unknown as PlaceFile);
}
