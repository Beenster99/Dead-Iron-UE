# Off-road episodes and wild sites (environment plan E5)

The person (17 Dec 2026): wrecks can be anywhere on the map, not only by the tracks, with challenging off-road
episodes on the way in, but avoidable: there is always a way round.

## The tool

`Tools/map/make_episodes.py` (numpy only, deterministic, about 15 s on the estate) reads a pack's ground types
([GroundTypes.md](GroundTypes.md)), heights, softness and `features.json` ways, and writes `<pack>/episodes.json`
and `build/map/preview/episodes.png`. The map baker runs it after the rocks and the ground's look
([MapBaker.md](MapBaker.md) step 8), so every baked map gets its own.

1. **Going.** Every 10 m gets the seconds a laden 4x4 takes per metre (`GOING`): made 0.25, pasture 0.45, heather 0.7,
   bracken 0.8, tussock 0.9, broadleaf 1.6, clear-fell 2.0, boulders 2.2, bog 2.5, burn 3.0, crag 3.5. Plantation
   under canopy, water, the sea and slopes steeper than 0.55 are no way through. Slope adds to the cost; softness too.
2. **Routes.** A Dijkstra from every point of every way the yard reaches, twice: once over everything, once with the
   hard going (bog, boulders, crag, burn, clear-fell) left out.
3. **Sites.** Level open country (slope under 0.12) 120 to 1,500 m from a way, 60 m or more apart. Difficulty 1: the
   best route keeps to easy going. 2: it crosses an episode and the way round takes at most twice as long. 3: the
   way round takes longer. A site with no way round is dropped.
4. **Episodes.** The runs of hard going on each best route: `bog`, `boulders`, `rockstep`, `burn`, `clearfell`,
   `sideslope` (slope across the route over 0.33), with position and length.

## The file

`{"about", "cell", "sites": [{"id", "x", "y", "z", "type", "difficulty", "way": {"x", "z"}, "off", "route": [[x, z], ...],
"time", "timeRound", "episodes": [{"kind", "x", "z", "length"}]}]}` in sim metres (X east, Z south).

On the estate (17 Dec): 5,635 sites (difficulty 1/2/3: 3,920 / 1,606 / 109), median 320 m off the tracks; episodes
on their routes: side slope 1,200, bog 809, clear-fell 414, burn 251, boulders 18, rock step 3.

## In the game

`Sim/Director/Sites.cpp` reads `episodes.json` beside `features.json` (`Features::Wild`) and adds the sites as spot
`wild` (never in water, below the sea or by a trunk, and clear of the yard and fixed jobs as every spot is). Each
keeps its difficulty and way-in point. `Director::Fits` keeps a difficulty above `max(1, tier)` from a job of that
tier. `Data/Director/director.json`: `rumouredWreck` takes wild places (lies trees, buried, sections, fire). Callers
and the despatcher say it is off the track across the open hill (`Data/Radio/lines.json`, `despatcher.json` "wild").

## Checks

`SimTest/Director/director_test` (wild sites load, easy and harder ones, way-in points on reachable ways, dry and
clear of trunks, a wild deal never harder than its tier), `Tools/mapbaker/test_bake.py` (a baked pack has them).
