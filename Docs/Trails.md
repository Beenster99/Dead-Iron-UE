# Trails

Motorbikes plan stage M5 (plan doc "Dead Iron UE: motorbikes plan", 18 Dec 2026). Footpaths and bridleways from
OpenStreetMap, and the web of sheep trails nobody maps, worn into the estate and every baked map, so a bike has a
natural line across country where a truck cannot follow. The person's asks: some paths rocky and steep, needing
skill; burn crossings are frequent, so they must be manageable; and jumps across burns that the map does not have,
added by us.

| Part | Where |
| --- | --- |
| The trail maker | `Tools/map/make_trails.py` (does the ground types too: classify, trails, stamp, write) |
| The estate's trails | `Data/Maps/Estate/Trails/trails.json` (the OpenStreetMap cache it reads: `build/map/osm/osm.json`, `Tools/map/fetch_osm.py`) |
| Baked maps | `Tools/mapbaker/bake.py` runs `make_trails.py --pack` where it ran `ground_types.py`, before the plants |
| What a wheel feels | ground types 15 path, 16 rocky path (`Tools/map/ground_types.py`, `Types/ground_types.json`); built lips in the ground's heights; a rocky path's stones are rocks (`make_rocks.py` "cobble", a wheel climbs them) |
| Plants | `make_foliage.py`: a path is grazed short turf ("verge"), a rocky path bare |
| The ground's look | `make_terrain.py` `TRAIL_LOOK`: the track layer's earth (rocky: stones) at a share of the cell, never a hard band |
| Walls and burns | `make_barriers.py`: stiles, kissing gates, bridle gates, footbridges, waymarker posts |
| The game | `Sim/Map/Trails` (`FTrails`: the lines, crossings, jumps; the trail under a wheel, the jump ahead); the paper map's dashes (`Sim/Chart/PaperMap`, from `Features::Trails`) |
| Checks | SimTest `trails_test`, `ground_types_test`, `director_test` (the paper map); `Tools/mapbaker/test_bake.py` and `baked_pack_check` (a baked map has them) |

Rerun on the estate (about two minutes, then the tools that read the types):

    python3 -I Tools/map/fetch_osm.py          # once, if build/map/osm is empty
    python3 -I Tools/map/make_trails.py
    python3 -I Tools/map/make_foliage.py && python3 -I Tools/map/make_rocks.py
    python3 -I Tools/map/make_barriers.py --keep-trees && python3 -I Tools/map/make_episodes.py --no-preview

On the PC the estate's builders (`ue_build_estate.py`, `ue_foliage.py`) draw what changed.

## Where trails come from

**OpenStreetMap**: `highway=path, footway, bridleway, cycleway, steps` (not pavements), with `sac_scale`, `surface`,
`smoothness`, `width`, `bridge`. Widths: hill path 0.8 m, footpath 1 m, cycle track 1.5 m, bridleway 1.6 m.

**Sheep trails, by rules**: what a flock goes to is picked first (anchors): water every 300 m along each burn at the
easiest place down to it, the map's sites (fanks, ruins, the shieling), OpenStreetMap's gates, shelter (hollows out
of the wind, woods' edges, 420 m apart), the tracks, and grazing spread 300 m apart over the open hill. Routes are
found on a 4 m grid from every anchor at once. A step costs its length, times the ground's going for a sheep (bog
four times pasture; crags, plantations and water no way at all), times `1 + (grade / 0.2)^2` (so routes follow the
contours; steeper than 0.85 none), times a little unevenness tens of metres across (so a route over even ground
wanders). Anchors whose ground meets are joined if no third anchor is nearer to both (a relative neighbourhood
graph: a web with loops, not a star), each route traced back, cut where it runs on a track, on a mapped path or on
an earlier route, smoothed, and given a little wander. 30 to 60 cm wide.

The estate (18 Dec 2026): 1,092 trails, 353 km (9 mapped paths, 3.6 km; 1,083 sheep trails, 350 km), 13 km rocky,
525 burn crossings, 25 built jumps, 216 natural jumps.

## Rocky and steep

`rocky` 0..1 at every point: boulder field 0.85, crag 0.95, burn bank 0.55, heather (stones under it) 0.3, felled
ground 0.25, shore 0.4; the knolls and shoulders of the open hill (standing 0.8 to 2.5 m over the ground round, 40 m)
up to 0.8; steep stretches (grade 0.25 to 0.55) up to 0.9, scoured to their stones; OpenStreetMap's tags as a floor
(`sac_scale` mountain_hiking 0.45 and up, `surface` rock/stones/scree, `smoothness` bad and worse); averaged over
10 m. From 0.5 the ground is type 16, its stones laid as rocks 12 to 42 cm tall.

## Burns

Every place a trail crosses a burn is in `crossings`: its depth (water over the bed), the burn's width, the bank-top
to bank-top `gap` along the trail, the bed (stones where the water falls faster than 3 in 100, gravel from 0.8 in
100, else mud) and a current from that fall (Manning, n 0.07, clamped 0.05 to 3 m/s). The kind: a footbridge where a
mapped path is a bridge or crosses water deeper than 45 cm or wider than 5 m; stepping stones where a mapped path
crosses 1.2 m or more; otherwise a ford. Sheep trails ford: their routes cross where the banks are easiest.

## Jumps

**Built** (`"built": true`, kind `burn`): on about a third of the crossings whose gap is 2.5 to 14 m, at least 120 m
from another built jump, an earth lip on the higher bank (leaving toward the lower: a drop is a kinder landing), at
least 35 cm over the water. A ramp 5 m long rising to the lip (0.7 to 1.4 m, more for wider gaps), steepening as it
comes (power 1.7), full height 1.6 m either side of the line and easing out over another 1.6 m, falling away over the
metre past the lip. Kept only if its face is 12 degrees or more and a take-off speed under 17 m/s clears it; the speed
kept is 15% over that. The lip is in the Ground chunks' heights, so the trucks, bikes, drawing and every tool read it.
Its numbers are kept in `lifts`, and a rerun takes the last run's lips off before it works anything out, so the
ground never grows twice (two reruns give the same files).

**Natural** (`"built": false`): along every trail, a fall of 1.4 m within 6 m after a level run: a `hag` in bog, a
`rockstep` on boulders, crags or a rocky path, a `quarry` lip on the rock class, else a `bank`; 120 m apart, none
within 12 m of a crossing (a burn's own bank). Marked, not built.

## trails.json

    {"trails": [{id, kind (sheep|path|footway|bridleway|cycleway|steps), source (osm|rule), name, width m,
                 line [[x, z], ...] (every 2 m), y [...] m OD, rocky [...] 0..1}],
     "crossings": [{x, z, trail, kind (ford|stones|footbridge), depth, width, gap, bed, current, yaw, water, jump}],
     "jumps": [{kind, built, x, z, yaw, lip, face (degrees), gap, land [x, z], speed (m/s or null), trail, crossing}],
     "lifts": [{x, z, dir [dx, dz], len, h}],
     "counts": {...}}

Sim metres, x east, z south; yaw radians, 0 north (-z), clockwise.

## Walls, fences and furniture

Where a trail meets a wall or fence (`make_barriers.py`): a footpath climbs a stile on a dyke (three in four) or goes
through a kissing gate; a bridleway or cycle track has a bridle gate, swung open; a sheep trail has a gap in a dyke
and stops at (or runs along) a fence, whose wires stay whole. A bike gets through a gate and over a footbridge, never
over a stile or through a kissing gate, so some footpaths need a way round (the plan). Footbridges are the set's
20 m span scaled to the gap; waymarker posts stand where a mapped path leaves a track and every 400 m along it.

## Not yet

- The line drawn finer than the 2 m ground: today a trail shows as a share of the track layer's earth over its cell
  and as the plants kept off it. A decal or mesh ribbon along `line` at its true width is the next look step (needs
  the PC).
- Stepping stones are a crossing kind only; no stones are laid in the bed yet.
- Stiles and kissing gates have the set's collision ("all"); whether a person climbs a stile is for the PC check.
