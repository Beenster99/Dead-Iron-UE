# The shed and its props

Owner: the shed thread ("Fit out the shed interior"). Folders: `Tools/shed/`, `Data/Shed/`,
`Source/DeadIron/Props/`, `.github/workflows/shed.yml`. Player side: help topic `shed`.

The players start in a shed: the Yard map's barn, on both maps (the estate's is the same barn, built again). Stage 0 built
it as grey boxes and build 0.1.0 shipped it bare. This area fills it with real, detailed models and
gives its walls, roof, floor and the yard real surfaces, and checks the packaged game for anything
still a placeholder.

## Where the models come from

| Set | What | Where |
|---|---|---|
| torque-shed-ue's props | The workbench and its pegboard of hand tools, engine stand, pressure washer, tyre stack, marker posts | `Data/Env/TorqueShed/Props/Blender` (committed, from torque-shed-ue) |
| Poly Haven scans (CC0) | Steel shelving, compressor, welding cart, generator, lamps, oil drums, tyres, wheel rim, the shop's stock tins and sprays, hose reel. Nothing stands for show (2026-11-30): the vice, toolbox, tool chest, pillar drill, ladder, broom, sledgehammer, crowbar, spade, clock, fuse box, wellies, gas bottle, bin and the bench's cans were taken out | `Data/Shed/polyhaven.json`; fetched on the PC into `build/shed` (not committed) |
| Ours | The barn's steel portal frame, purlins and the hoist's runway beam with its end stops; the overhead hoist's trolley, hook, chain links, remote and wall cradle (Docs/Hoist.md); axle stands; the noticeboard; the light switch; the office desk, its chair and the music radio (`office_desk`, `office_chair`, `shed_radio`: "The office corner" below); the 30 t bench press (`body_press`, tagged `DIBodyPress`: Docs/Repair.md) | `Tools/shed/make_shed_models.py` → `Data/Shed/Models` (committed) |
| The Shed Shop's | The parts book open on the office desk with a desk telephone (Docs/Shop.md), tagged `DIShopBook`; the delivery spot is the marker `DIShopDelivery`, in the yellow hatched delivery area painted on the concrete outside the front (`delivery` in `Data/Shed/layout.json`, drawn by `Tools/shed/bays.py`) | `Tools/shop/make_shop_models.py` → `Data/Shop/Models` (committed) |
| Surfaces (Poly Haven, CC0) | Box-profile sheeting over a blockwork dado, a corrugated roof, worn concrete, grass | `Data/Shed/skins.json` |

torque-shed-ue's props wear its own scanned materials (tint x a scanned surface: painted metal,
brushed metal, steel plate, worn wood, rubber...), built exactly as torque-shed-ue builds them on the
same PC. The scans keep their own. Nothing is a flat colour, nothing is an engine shape.

## The office corner

The person, 2026-12-09: "We should have an office table with a seat at it / On the table should be the parts
manual / The CB radio / The Haynes Manual bookshelf / The radio for music / Each should have clear click points so
that they are all easy to interact with. It's like a mini office in the workshop. The clipboard can stay on the
wall nearby". On the east wall, under and beside the noticeboard (the board, its order book and the contracts'
notes stay on the wall), in the walkway between the wall and bay 1:

| What | Where (yard cm) | Clicked |
|---|---|---|
| `office_desk`, a 1970s single-pedestal steel desk, 1.6 x 0.66 m, top 0.76 m (tag `DIOfficeDesk`) | x 1104-1170, y 1145-1305 | (not used) |
| `office_chair`, a swivel chair, pushed in at the kneehole (`overlap_ok`: its seat goes under the top) | x 1052-1113, y 1172-1228 | |
| The CB base station (`DICBSetSpot`, Docs/Director.md) | y 1150-1190 on the desk | its own shape: left mouse or E, the map and the CB |
| The parts book with the desk telephone (`parts_book_desk`, `DIShopBook`) | y 1193-1243 on the desk | its own shape + 3 cm: left mouse or E, the book |
| The music radio (`shed_radio`, upgrade `radio`) | y 1257-1299 on the desk | its own shape + 2 cm: left mouse on/off, E next station |
| The Haynes manuals' shelf (`manual_shelf`, 10 `manual_book`s) | on the wall over the radio, y 1225-1305, 1.25 m up | each book by the line through it (Docs/Manuals.md) |

Every one is picked by where the eyes really are on it and the nearest wins (`UDIKitComponent::ClaimAim`), so
nothing on the desk takes another's click. The welder, the generator and the hoist remote's cradle moved along
the wall to make room (welder y 1010-1094, cradle y 1120, generator under the noticeboard at y 1344-1406).

## Layout and its check

`Data/Shed/layout.json` says, by hand, where each prop goes: on the floor, on a bench or shelf (at the
height of one of that prop's real flat tops), on a wall, or hung from the frame.
`python3 Tools/shed/make_layout.py` turns it into `Data/Shed/placed.json` (each actor's exact
transform) and checks it; CI runs it on every pull request (the **Shed** workflow) with
`make_shed_models.py --check`. It fails when:

- anything stands in a clear box: the truck bay, the player starts, the way out (the spawn thread's);
- anything pokes through the shed's walls or roof, or below its floor;
- two props overlap by more than 1 cm (unless one stands on the other, or hangs through the frame);
- something on a bench or shelf hangs off it, or sits at a height that isn't one of its real tops;
- our own models have two faces in one plane facing the same way (z-fighting).

Every floor prop stands 2 mm proud of the floor and everything on a top 1 mm proud, so no bottom
shares the floor's plane. Each prop's bounds and flat tops are measured once into
`Data/Shed/measured.json` (`make_layout.py --measure`, after `fetch_shed.py`), so CI needs no downloads.

The Yard barn's clear boxes (Unreal cm): truck bay x 0..1050, y 820..1780 (below 3.2 m: the hoist and
lamps hang above it); starts x -1100..-350, y 820..1200 (below 3 m); the way out x 0..1050 south of
y 820. The bench stays centred near x -600 on the back wall.

The estate's start shed (`estate` in `layout.json`) is the Yard map's barn again (the person,
2026-11-28: "the shed which is used in the yard map is all we need in the estate map"). `items_from:
"yard"` gives it the Yard shed's fit-out, lights, inside, clear boxes and floor, in the same frame; its
walls, roof and floor slab, which `Tools/ue_build_yard.py` makes as blocks on the Yard map, are built by
`ue_shed.py` from its `shell` (the same engine cubes, the same skins; the dado's height follows the
estate's ground, `MI_Skin_shed_wall_estate`). It's placed at the spot `Tools/map/make_sites.py` writes
(`shed.yard_barn` in `Data/Maps/Estate/sites.json`, set `Shed`, which `ue_estate_sites.py` skips): on the
levelled yard down the left of the way out, the barn's middle at (u, v) = (1, -22) m from the yard's
middle, its open front to the yard. So it works whether or not World Partition has anything loaded. The
starts and the truck bay are the Yard's, in that frame (`Tools/map/ue_build_estate.py` `starts()`). The
shed's actors are always loaded (not spatially), so a rerun finds and replaces them.

The baked maps' shed (`baked`) is the estate's whole again (`like: "estate"`) in `/Game/Maps/Baked`, every
actor movable and tagged `DIYardRig` (`rig_tag`) so the map carries it to its own yard at load
(Docs/MapBaker.md "The shed"). Run `ue_shed.py` after `Tools/mapbaker/ue_build_baked.py`.

## A lonely shed

The person's ask (2026-11-28): "this is a lonely shed we work at (just like Dead Iron original)". The
players start in the shed with nothing else about: no other buildings, no loose things, no truck, no
engine crane and no trailer in the yard.

- **The estate**: `Tools/map/make_sites.py` stands nothing on the yard but the shed's spot (the black
  barn, tin shed, lean-to, feed bin, drums, IBC, diesel tank, tractor, bales, logs, troughs and stones are
  gone, and so is the Dutch barn: the shed is the Yard's barn). Its three walls are the truck sim's
  obstacle circles (`obstacles_sites.json`); the open front isn't. The level builder rebuilds the level
  from scratch, so the next estate build has them gone.
- **The Yard map**: the props outside its barn (`"group": "yard"` in `layout.json`: bins, crates, cement,
  drums, jerry cans, a tyre, barriers and posts) are gone from the layout; `ue_shed.py` takes out what it
  placed last time, so a rerun clears them.
- **Three walls**: the barn's back and both ends, open to the south (the yard), on both maps.
- No trolleys or stools (the person, 2026-11-28): the tool cart, parts trolley, creeper and sack truck are out of both sheds.
- No blast cabinet (the person, 2026-11-28). The blast and paint rooms that followed went on 1 Dec 2026: parts are blasted, primed and painted anywhere in the shed, held up in the hands (Docs/Workshop.md).
- The truck bay stays where the spawn thread put it: what's ordered stands there.

## The noticeboard

The board is for contracts (Docs/Contracts.md "The board is for contracts"): it shows them and nothing else,
and the notes pinned to it in the world are the live contracts. Vehicles (each price from the team's purse, the first truck of a game free) are ordered from the
parts book's Vehicles chapter (Docs/Shop.md). Reports and Upgrades are in the
**order book**, a ledger on a shelf under the board (`order_book`, our own model, tagged `DIOrderBook`): the same
panel, opened there (`UDINoticeboardHands::OpenBook`). `UDINoticeboardHands::HostNearBoard()` is the check every page's server call makes
(near the board or the book).

On a wall in each shed (`noticeboard`, our own model: a bare cork board in a dark timber frame under a painted header; the game pins a note to it for each contract; tagged `DINoticeboard`): the barn's east wall (on both maps), flat on the wall. A player walks up and looks at it (within 2.6 m)
and the prompt says **E** (or the pad's **A**: the Interact binding) reads it: a panel
(`Shed/SDINoticeboard`) lists everything that can be ordered, mouse, keyboard or pad.

| Code | What |
|---|---|
| `Sim/Shed/Orders` (plain C++, `SimTest/Shed`) | The board's list from `Data/Vehicles/index.json` (every kind the truck sim drives: trucks first, the Ranger at the top, then trailers, then the engine crane); the places an ordered vehicle may stand round the bay; at most six ordered at once |
| `Shed/UDIShedSubsystem` | Every machine: the boards, the list. Host: gives every character their `UDINoticeboardHands`; `HostOrder(World, Kind, For, &Why)` / `HostOrderAny` stand what's ordered: a vehicle at the truck bay or the first clear place beside, ahead of or behind it (`ClearFor`), righting herself if she lands over; the crane beside the bay. `StartsEmpty(World)`: a level with a board starts with no truck (`UDITruckSubsystem` asks) |
| `Shed/UDINoticeboardHands` | The owner's machine: the board you look at (`ClaimAim`, "noticeboard"), the prompt, Interact opens the panel; the order goes to the host (`ServerOrder`, checked within 6 m of a board), which says back what happened |
| `Shed/SDINoticeboard` | The panel: a button per line, Close; B or Esc closes. Put up by `ADIPlayerController::OpenPanel` (the game carries on) |

Vehicles come in the condition picked on the parts book's order sheet (Docs/Shop.md "The Vehicles
chapter"; `UDIFixSubsystem` fits them out as they arrive, sound when none is asked for). In a game nothing else is laid: the shed starts empty (the person, 2026-11-29) and the booster, charged
pair, cans of diesel, water and oil are bought from the parts book (Docs/Shop.md). In a hands-off test
run only, the bench's things are still laid in a row
on the shed floor at the `supplies` marker (`"marker": "DIShedSupplies"` in `layout.json`, a TargetPoint
`ue_shed.py` places; its footprint kept clear like a floor prop's) by `UDIFixSubsystem` once the floor
there is loaded.

A level whose shed hasn't been dressed since (no board) keeps the old start: the Ranger in the bay.
Hands-off test runs keep her too (they were written for her), all but `-DISpawnTest` and `-DIStartTest`,
which order theirs at the board through `HostOrder`. The spawn check checks the yard starts empty and the
board is within 30 m of the start (Docs/Spawn.md).

## The light switch

The person's ask (2026-11-28): "the shed needs a light switch for when its dark". `light_switch` (our own
model: a galvanised surface box, a grey plate and black rocker, its conduit up the wall; tagged
`DILightSwitch`) is on the west wall just inside the open front (x -1166.5, y 790, 1.25 m up), by the
starts; the estate's shed has it too. The lamps are the spot lights `ue_shed.py` hangs under the high-bay
lamps, tagged `DIShedLamp`.

| Code | What |
|---|---|
| `Shed/ADIShedLights` | One per level with a switch, spawned by the host's `UDIShedSubsystem`: replicates whether the lamps are on (they start on), and every machine shows or hides each `DIShedLamp`'s lights to match |
| `Shed/UDINoticeboardHands` | Also the switch's hands: looking at it within 2.6 m the prompt says **E** / **A**: the shed's lights off (or on); Interact asks the host (`ServerSwitch`, checked within 6 m), which flips them |

The lamps' brightness is the lighting thread's (`lights` in `layout.json`, lumens).

### The roof lamps and the raised barn

0.8.0 (PR #322) swapped the hanging Poly Haven lamps (1.34 m drop, spots at 4.5 m) for flat fittings
tight under the roof, because the hoist's travelling bridge sweeps the whole shed just under it (front to
back, wall to wall, 5.37 to 5.73 m). PR #350 made those glow; the person then said (2026-12-01) "these were
the ceiling lamps I wanted back!" and "lift the roof and walls a little to both accommodate the pendant
lights and to allow for the big trucks to be lifted". Now:

- The barn is a metre taller: 7 m to the eaves, the roof's underside at z 704 (`Tools/ue_build_yard.py`,
  the estate's `shell` in `layout.json`, `make_shed_models.py` `RAISE`: the frame, purlins and eaves
  beam). What hangs off the eaves or roof went up with it (`make_upgrade_models.py` `RAISE`: the gutter and
  downpipe, the stove's flue, the fourth wall's header; the better-lamps fluorescents at 703.5, the
  floodlights, the CB aerial's pole).
- The hoist's runway is half a metre higher (`HOIST_RAISE`: rails, girders and brackets; the four
  `DIHoist*` markers at `zo` 587), so the hook tops out at 4.58 m. Every truck within its 10 t lifts whole;
  the tallest, the Surveyor (3.7 m), comes about 0.5 m off the floor. The Drover, the Colossus and the
  Thane are over 10 t: the limiter stops them, and only an end of them lifts by a bumper.
- Six dome pendants (`shed_pendant`, our own: canopy, 25 cm drop rod, galvanised dome white inside, a
  bulb) hang from the purlins at y 1000 and 1600, their rims 15 cm over the bridge's top. Each is tagged
  `DIShedLampFitting`; `ADIShedLights` sets its bulb's (`led_white`) `Glow` to 30 with the lights on and 0
  off. The fittings cast no shadow; each spot hangs in its shade under the bulb (`PENDANT_LIGHT`) at
  12,500 lm, so the floor under it gets 0.7.1's light (75 lux against 73).
- The floodlights moved 17 cm south onto the eaves beam's front face: before, the bridge at its south stop
  ran through their backs.
- `ue_shed.py` re-imports our own models (every set but Poly Haven's: the shed's, the washer's, the
  fault-finding board's, ...) whenever their `.glb` changes, by its sha1, so a changed fitting reaches the PC's
  build without `ue_shed.py all` (0.8.0 kept the old fault board's mesh, its set left out).
- `make_layout.py --check` fails any prop inside a shed that stands in one of the frame's steel columns
  (`FRAME_COLUMNS`: the yard shed's back and front posts, 15 cm square).
- Checks: CI runs `Tools/shed/check_lamps.py` (each roof lamp in a fitting with a glowing bulb and no
  glass, the floor as bright as 0.7.1's, no lamp of any kind in the bridge's way, and SimTest/Hoist's
  runway no higher than the shed's) and `SimTest/Hoist` ("Every truck within the hoist's rating lifts
  whole"); on the PC, the help shots' `light-shed-lamps` looks up at lamp 3 at 23:00 and needs 1% of the
  middle of the picture burnt out (the bulb glaring).

## The air

A thin dusty haze indoors, so the lamps' cones and the light through the open front show in the air (2026-12).
`Shed/ADIShedAir`, spawned by `ADIShedLights` on every machine that draws, finds the shed's inside
(`ADIWorkPower::ShedSpace`: its walls from `Data/Lights/spots.json`, its floor traced) and runs
`/Game/Shed/NS_DIShedAir` (`Tools/shed/niagara_shed_air.hlsl`): about one lump of haze to every 8 m² of floor
(30 to 200), each 2.4 to 4.2 m across, drifting a few cm a second, turned back off the walls, floor and roof,
fading in and out over 40 s. They are volume-domain sprites (`M_DIShedAir`): the volumetric fog takes each in
with albedo 0.6 and extinction up to 0.03 a metre at a thick lump's heart (0.01 at a thin one's), thinning to
nothing at its edge. Nothing of it is outside. Built by `Tools/shed/ue_shed_air.py` (run by `ue_shed.py`, or on its
own; ends `[DeadIron] shed air PASS`). Needs volumetric fog on (`r.VolumetricFog`: the settings' fog option not Off).

## Painted bays and the pit

The person's ask (2026-11-30): "Please can you paint bays on the floor (not with 3D strips but paint on the
floor) - Can you add a working pit in one of the bays which can be accessed for working underneath a
vehicle". Worked out by `Tools/shed/bays.py` from `layout.json`, checked by `make_layout.py --check` (the
**Shed** workflow), written into `placed.json` and built by `ue_shed.py`.

**The bays** (`bays` in the Yard shed's entry; the estate's and the baked maps' take them with its items):
yellow side lines 10 cm wide at x -240, 60, 360, 660 and 960 from y 800 to a stop line across the back at
y 1780. Four bays 3 m wide (the person, 2026-11-30: "number the bays in yellow paint on the floor (we should
have 4 plus working space around the outside)"), numbered 1 to 4 east to west at their fronts (left to right walking in: Unreal's frame is left-handed, so looking in along +y, +x is on your left; 0.7.1 had them the other way and each figure mirrored, and `figures_read_right` now fails that): each figure
90 x 50 cm in 10 cm strokes, made of the same line decals (`figure_paint`). Bay 2 is the truck bay (an
ordered vehicle stands at x 500, over the pit); the next ones stand in the bays beside it, 3 m apart
(`Sim/Shed/Orders` `SpotsRound`). The working space round them: the workshop's floor to the west (bench,
press, stands), a walkway along the east wall's kit, the back shelves and the open front. The Thane (3.5 m
wide) is wider than a bay and stands over a line. They are paint, nothing standing proud of the floor: decals (`DecalActor`, tagged `DIFloorPaint`,
projecting 2 cm either side of the floor so a tyre on a line barely takes it). Their material,
`M_FloorPaint` (a deferred decal), wears the paint with the floor scan's own roughness and draws the pit
edge's yellow and black stripes from the floor's world position, square to the shed, so nothing stretches
whatever a decal's size. The check fails a line that runs under anything standing on the floor (bought or
not: the paint would be projected onto it) or across the pit.

**The pit** (`pit` in the estate's entry; the baked maps' takes it whole): inside 0.9 m wide, 6.9 m long and
1.4 m deep, x 455..545, y 950..1640, down the middle of the truck bay under where an ordered truck stands
(the DITruckBay at (500, 1300)). Concrete walls and floor 20 cm thick (skin `pit_concrete`, the floor's scan
a little darker), seven steps (17.5 cm risers on 25 cm treads) down from its front end, two lamps in its
west wall (point lights tagged `DIShedLamp`, no shadows: the shed's switch turns them with the rest), all
engine cubes tagged `DIShedPit` (folder Shed/Pit). Two spots: `DIPitSteps` on the floor at the top of the
steps facing in, `DIPitWork` on the pit's floor past the steps. Its edge (the walls' tops) is painted in
stripes.

- **The floor**: the shell block `cut` names ("Barn floor") is built as four pieces round the pit's outside.
- **The ground**: the estate's ground would fill the pit, so `Tools/map/make_terrain.py` leaves out every
  2 m cell of the tiles that touches the pit (`bays.estate_ground_holes`, from `placed.json` and the shed's
  spot in `sites.json`); the slab covers the ragged edge, and the check proves every cut cell is under it,
  20 cm in. A baked map's ground is built in the game (`MapBaker/ADIBakedGround`): once the yard rig is
  carried, the pit blocks' bounds become a hole its full-detail chunks leave out
  (`Sim/Map/GroundMesher` `GroundChunkSpec::Holes`, `SimTest/Map/ground_mesher_test`).
- **The rut patch** (`Ground/ARutPatch`, the ground drawn as real shapes 48 m round the player, with the
  base ground under it dropped 1.5 m): 0.5.0 showed the pit full of gravel to the floor because the patch
  drew the survey's height straight across it. `ADIEstate` now gives the map's ground the pit blocks' bounds
  as a hole (`FEstateGround::SetHoles`), and the patch draws nothing in any cell touching it
  (`FEstateSurvey::Drawn`), the same cells the tiles leave out.
- **On the PC**: `make_terrain.py` stamps the cut cells into `terrain.json` (`pit_cells`) and `ue_shed.py`
  fails if they aren't the pit's as it is now (tiles made before the pit: re-run `make_terrain.py`, the estate
  builder, then `ue_shed.py`). `Tools/release/package.ps1` runs `pit_test.ps1`, so a release with a filled
  pit fails.
- **Trucks**: the estate's and a baked map's trucks drive on the map's own ground (`FEstateGround`), so a
  wheel never drops in; the check makes sure every truck's tyres stand on the floor either side of it at the
  bay (her narrowest axle's half track less half her tyre, wider than half the pit by 5 cm).
- **The player**: 90 cm leaves 11 cm either side of the capsule; the steps are well under the 40 cm step-up.
  Standing on the pit floor the eye is about 30 cm over the shed's floor, under a truck's frame; her axles
  hang lower, so a player crouches to pass them.
- **Not on the Yard test map**: its pad and field are level-builder blocks the pit can't be cut through
  without rebuilding them; the Yard has the paint only.

The game's check: `Shed/ADIPitTest` with `-DIPitTest`, run by `Tools/shed/pit_test.ps1 -Game <exe>` (or
`-Editor`) on the estate. It ends `PIT TEST: PASS` when: the pit's blocks, spots and lamps and the paint are
there (`pit:built`); a trace down the pit meets its own concrete, not the map's ground (`pit:open`); a truck
stands level over it (`pit:truck`); the player walks down the steps onto its floor (`pit:down`), looks up
at her underside within 1.6 m (`pit:under`), and walks back up and out (`pit:out`).

## On the PC
## On the PC

After the level builders (`Tools/ue_build_yard.py`, the estate's) and before packaging:

```
UnrealEditor-Cmd.exe G:\Dev\Dead-Iron-UE\DeadIron.uproject -ExecutePythonScript="G:\Dev\Dead-Iron-UE\Tools\shed\ue_shed.py" -unattended
```

It fetches the Poly Haven scans it needs (about 430 MB the first time, cached in `build/shed`),
imports every prop to `/Game/Shed/Props/<id>/SM_<id>` (a scan made of several nodes, such as the vice, the generator or the tool chest, is first baked into one mesh by `gltf_flatten.py`, or Interchange would make one mesh per piece) (Nanite for every opaque one; the few
torque-shed props with glass stay plain meshes), builds the materials in `/Game/Shed/Materials`,
opens each shed's level, takes out the grey boxes `layout.json` names (the Stage 0 bench, crates,
drums and posts), puts the skins on the barn's walls and roof, the pad, ramp, bank and field, places
every prop (tagged `DIShed`, static, box collision unless it's small or hangs overhead; the frame
collides by its own shape) and six warm spot lights in the pendants, and saves. It ends with
`[DeadIron] shed: PASS ...` or `[DeadIron] shed: FAILED: ...` (each problem logged above it). Run
again at will: it takes out what it placed last time first. `ue_shed.py all` re-imports every prop.

Cooking: the levels use every prop, and `Config/DefaultGame.ini` cooks `/Game/Shed` as well.

## 60 fps and z-fighting

- Small things are culled beyond 30 m (under 0.5 m) or 80 m (under 1.5 m); the scans are Nanite.
- The six shed lights are movable spots (Lumen), 1,100 cm reach, shadows on (their own fittings cast none).
- The frame's columns stand 1 cm off the walls; its purlins and lips, beams and webs are kept apart
  by whole millimetres; `make_shed_models.py` proves no coplanar faces.

## The placeholder check

`Source/DeadIron/Props/DIPropCheck`: with `-DIPropCheck[=seconds]` the game waits for the level to
settle (15 s), looks at every visible static mesh and logs `DI TEST PASS props:<map>: ...` or
`DI TEST FAILED props:<map>: ...`, then quits. A mesh fails when it has no mesh, when a slot shows
the checker (no material or the engine's default), or when it's an engine basic shape still in
grey-box clothes (the basic shape material, an engine material or the Stage 0 `M_GreyBox`). Your own
body (owner-no-see) and hidden things are skipped, except what is hidden only until it is bought or
stocked: a shed upgrade's props (`DIUpgrade_<id>`) and the supplies shelves' stock (`DIShopStock_<class>`),
judged as if shown.

**Shop deliveries** (since 2026-11-30, after the person was sent grey boxes): deliveries are made long
after the level loads, so the sweep never saw them, and the hand tools' class excused every kit item.
Now the check first makes one of everything the shop sells, new, as the van would bring it
(`UDIShopSubsystem::HostMakeSample`: every part on every truck, every vehicle upgrade, every kit and
every consumable that comes as a thing), judges each, and destroys it. No allow-list applies: a
delivery that is an engine box, draws nothing, or can't be made at all fails the release
(`shop <sku>: ...`). The PASS line says how many it made. In CI, `Tools/ci/check_models.py`
(`.github/workflows/tools.yml`) fails a pull request when a kind of kit has no model of its own
(Data/Tools, unless its actor draws itself: the fluid cans, the filler caps, the hoist remote), a sold
consumable comes as nothing, a class on the supplies shelf has no stock prop, a vehicle upgrade has no
model, or `placeholder_allow.json` excuses a class the shop delivers or the player carries.

`Data/Shed/placeholder_allow.json` lists the actor classes whose placeholders are known and being
replaced, with the thread that owns each (the recovery jobs' markers, the estate's posts, the
co-op body). Those are counted and named in the PASS line, not failed. Take a class out as soon as
its real model lands. The trucks, the shed and the yard are never on it.

Nothing floats: every shed prop stood on the floor or on another prop is tagged `DIStands` by
`make_layout.py` (props hung by `zc`/`zo`, the structure, and repeats are not). The check traces down
from the middle of each one's bottom and fails it when what is under it is more than 3 cm below
(`Prop:<id> at <x,y,z> floats N cm over what's under it`).

`Tools/shed/props_test.ps1 -Exe <exe>` opens each cooked map (Yard, Estate, Proving) in the packaged
game with the check and ends `PROPS TEST: PASS` or `PROPS TEST: FAILED: <maps>`;
`Tools/release/package.ps1` runs it after every package and fails the release on a placeholder.

## Credits

Poly Haven models and textures are CC0 (polyhaven.com); torque-shed-ue's props are the person's own.
