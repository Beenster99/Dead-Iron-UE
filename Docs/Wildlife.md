# Wildlife

Environment plan stage E7 (plan doc "Dead Iron UE: whole-map environment plan", 17 Dec 2026). Sheep, deer, birds and
midges on every map, placed by the ground types, seen at a distance. The person, answering the plan: "I have bad
experiences of the models we will find for this, so maybe only seen at distance". So every beast and bird keeps its
distance the way real ones on a Scottish hill do, and nothing is ever drawn nearer than its kind's fade.

| Part | Where |
| --- | --- |
| Where they live (map data) | `Tools/map/make_wildlife.py` (its docstring has the rules) -> `<pack>/Wildlife/wildlife.json` |
| The estate's | `Data/Maps/Estate/Wildlife/wildlife.json` |
| Baked maps | `Tools/mapbaker/bake.py` step 8 runs `make_wildlife.py --pack` (`test_bake.py` checks it) |
| How they behave | `Source/DeadIron/Sim/Wildlife/Wildlife.h` (plain C++), SimTest `wildlife_test` |
| Drawn | `ADIWildlife` (`Source/DeadIron/Map/DIWildlife.h`), placed by `Tools/map/ue_wildlife.py` from `ue_foliage.place()` |
| Beasts' models | `Tools/wildlife/make_beasts.py` -> `Data/Env/Wildlife/Beasts` (`--check` in CI) |
| Birds' models | `Tools/wildlife/make_birds.py` (torque-shed-ue's Ride UK birds, cut to the moor's, three added) -> `Data/Env/Wildlife/Birds` |
| Midges | `/Game/Wildlife/NS_DIMidges`: `UDIFxNiagaraBuilder::BuildMidgesNiagara`, `Tools/wildlife/niagara_midges.hlsl` |

## Where they live (the estate, 18 Dec)

| Kind | Ground | Estate |
| --- | --- | --- |
| Scottish Blackface sheep (ewes, lambs at foot from April to August) | pasture (the in-bye fields), and tussock in-bye: within 300 m of pasture or below 140 m | 584 ewes |
| Red deer (hinds' groups; stags' parties; a stag with the hinds in the rut) | the open hill (heather, tussock, bog, boulder, bracken) above 120 m and 400 m from the in-bye, quietest first | 102 |
| Roe deer (does, a buck) | open ground within 40 m of a wood's edge (clear-fell, rides, tussock, bracken) | 45 |
| Red grouse | coveys of 2-8 in the heather | 846 |
| Buzzards | a pair's range every 180 ha, over wood edges, the hill and the in-bye | 60 |
| Golden eagles | one pair over the highest, roughest ground (needs 300 ha over 250 m), only in their 1970s range (Scotland's hills, Galloway) | 2 |
| Kestrels | a range every 350 ha of rough grass | 6 |
| Hooded crows (carrion crows on a baked map outside hoodie country: England, Wales, the south and east of Scotland) | small groups on pasture, the shore, clear-fell | 60 |
| Rooks | feeding flocks on the in-bye within 1.2 km of a farm (the yard) | 120 |
| Herring gulls | along the shore | 75 |
| Greenland white-fronted geese | winter skeins between a roost (a loch, the shore) and the pasture | 4 skeins |
| Midges | a spot every 70 m along the burns' banks and on the bog | 6,609 spots |

Heights count from the map's floor (the sea, or inland the valley floor: `ground_types.floor_height`), and the map's place (map.json `place`) picks the crow and whether eagles breed there, so a baked Kielder gets carrion crows, sheep on its glen pasture and no eagles.

Nothing lives in the yard (250 m round it) or on the trucks' way out; no flock's home is within 25 m of a track.

## Keeping their distance

Each kind's distances from this machine's camera (m): hidden nearer than *fade near*, fully drawn from *fade full*
(dithered between, so nothing pops), not drawn past *far*; a group wakes when anyone is within *wake* of its home.

| Kind | Fade near | Fade full | Far | Wake | What they do when someone comes |
| --- | --- | --- | --- | --- | --- |
| sheep | 45 | 65 | 1,100 | 1,300 | look up at 140 m; walk off at 75 m (110 m for a vehicle coming on), run at 50 m, with the flock; drift home when nobody has been within 220 m |
| red deer | 90 | 130 | 2,200 | 2,500 | heads up at 420 m (550 for a vehicle); the herd bolts at 300 m (400), uphill and away, at a gallop then a trot, and keeps going to 650 m; home again once nobody is within 900 m |
| roe deer | 50 | 70 | 900 | 1,000 | out at the wood edge at dawn and dusk (some by day); at 110 m (150) they bound for the nearest trees and are gone until nobody has been near for a while |
| grouse | 15 | 22 | 600 | 700 | unseen in the heather until you are within 28 m (40 in a vehicle); then the covey whirrs up, flies low and fast 150-330 m on, glides on bowed wings, and drops into the heather out of sight there (back home after 15 minutes) |
| buzzard, eagle | 35 / 60 | 50 / 90 | 2,000 / 3,500 | 2,500 / 4,000 | soar round a thermal that wanders over their range, 70-150 m up (the eagle 160-320 m), banked into the turn, a few beats now and then; on a perch out of sight at night, in heavy rain or a gale |
| kestrel | 35 | 50 | 1,200 | 1,500 | hovers 15-25 m up, glides on to the next hover; moves off from anyone within 45 m |
| crows, rooks | 30 | 45 | 900 / 1,000 | 1,000 / 1,100 | feeding on the ground with a hop now and then; the flock lifts at 55 m (rooks 70; 25 m more for a vehicle) and lands 150-400 m on; home again after ten minutes when nobody is there; roosting (unseen) at night |
| gulls | 30 | 45 | 1,200 | 1,400 | wheel over the shore 10-35 m up |
| geese | 50 | 80 | 3,000 | | from mid-October to mid-April: out from the roost at first light, back at dusk, a V of 25-90 about 110 m up |

Everyone counts: every player's pawn on foot, in a truck or on a bike, and how fast they are going. Nothing replicates:
every machine runs its own from the same pack and the server's clock, so in co-op everyone sees near enough the same.

## Midges

`FWildlife::MidgeLevel`: summer (mid-May to the end of September, worst June to August), still air (none over about
3.5 m/s), dry (no rain), warm enough (over 7-12 C), worst within an hour or two of dawn and dusk, and on a dull, damp
day; some all day. When it is up, `ADIWildlife` puts a cloud over each of the four midge spots nearest the camera
within 80 m (a Niagara system of a few hundred 3-6 mm dark specks dancing in the air from 20 cm to 2.2 m up, drifting
with the breeze), and after four seconds standing still near one, a cloud of your own round you.

## Models

Our own, made for distance: the person had bad experiences of the animal models to be found. Every beast in the poses
it flips between (stand, graze, alert, lie, a walk and a run of four frames: the sheep trot, the deer gallop) with
coat variants, every bird in its wingbeat's four frames, glide, closed and perch; each with two hand-made distance
versions as its LODs (about a quarter of the triangles, then a silhouette of a couple of hundred). No collision, no
Nanite, no ray tracing or distance fields: small moving instances. One `M_DIWildlife` draws them all (vertex colour;
two instances, beast and bird).

## Checks

- SimTest `wildlife_test`: every kind is on the estate; walking into a flock, none is drawn nearer than 45 m and none
  comes within 25 m; a truck driven at a herd at 40 km/h never has a deer within 150 m; a covey sits unseen, flushes,
  and is down out of sight 300 m on a minute later; buzzards are over 50 m up by day and gone at night; a skein flies
  over on a January morning; midges come on a still July evening and not in wind, winter or rain; two machines see the
  same; under 0.02 ms a frame on the game thread at the busiest place on the map.
- `make_beasts.py --check`, `make_birds.py --check` (CI): the models in git are what the makers make.
- `test_bake.py`: a baked map has sheep, buzzards and midge spots.
- In the game: the log says every 30 s `[DeadIron] wildlife: N groups awake, M animals, K drawn (nearest X m), midges L`.
  `-DIWildlife=0` or `di.Wildlife 0` turns it all off.

## Still to do

- Sounds (all ElevenLabs, as every sound in the game): distant bleating, a stag's roar in the rut, the grouse's
  "go-back" as they rise, crows, a buzzard's mew, the geese's calls overhead.
- Seen on Si-Beast: the look and the poses at distance, and the frame time.
