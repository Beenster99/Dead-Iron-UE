# Rebuilding the trucks in Blender: the recipe and the "nothing changed" checks

Stage B0a of the plan the person approved on 2 Dec 2026 ("rebuild the vehicles in Blender";
brief: project files `vehicle-rebuild/brief.md`). The nine trucks exported from Dead Iron
(`Data/Vehicles/<kind>/`, Docs/VEHICLES.md) are rebuilt as Blender-script models with real surfaces, at
AAA fidelity, in the same raw industrial style, without changing how any truck drives, comes apart, takes
upgrades or is diagnosed. This page is how a truck is rebuilt and how the checks prove nothing else moved.

## The person's rules (keep to them)

- **Style**: "raw, rugged, industrial styling ... I wouldn't want curved surfaces on the new models". Same
  silhouette and proportions. Flat plate, folded sheet, hard edges, chamfers of a few mm. Round only where
  the real thing is round: wheels, tyres, hubs, lamps, pipes, hoses, bolt heads, filler necks.
- **Fidelity**: "The rust, paint wear, holes, welds, marks, dents should all be high fidelity. It has to look
  like a AAA game model." Shape carries plate thickness, folded edges, weld beads, rivets, bolt heads,
  hinges, brackets, drain holes, louvres and dents; surfaces (the B0b surface library) carry rust, pitting,
  paint wear, primer, grime.
- **Nothing hangs in the air**: roof racks fitted properly (on small vehicles with gutter clamps or feet
  bolted through), external mounts and plates visibly attached by a bracket, weld or bolt. Checked.
- **Rear-view mirrors rectangular** on every truck (the person, 2 Dec 09:13): flat glass, plain steel frame,
  bolted arm. Allowed fleet-wide in `Data/Vehicles/fleet_changes.json`; pivot and bolts stay.
- **Raised roofs go back down** (Scout, Wayfarer; they were raised by `Tools/vehicles/raise_cab.py`, #271):
  the avatar is made smaller with a proper seat position instead. List the parts this moves in that truck's
  `changes.json` with the person's words.
- Cab interiors are rebuilt to the outside standard, in the same stage as the truck.
- Arrival look follows the requested condition (New, Rough runner, Non starter, Wreck), from the surface
  library's masks, not from different meshes.
- Judged on Unreal renders and a playable build, not on these checks: **passing the checks is not done**
  (the blasting rework passed every test and still looked wrong). Captures go in project files
  `vehicle-rebuild/captures/`.
- Saves need not carry over. Existing sounds untouched. No z-fighting. 60 fps in the worst places.
  Vehicles are "it".

## What must not change (the lock)

`Data/Vehicles/_lock/<kind>.json` was written from each old truck before any rebuild
(`check_rebuild.py --lock`; don't edit by hand, and don't re-lock a truck once its rebuild has started).
It holds:

| What | Kept how |
|---|---|
| Part names | the same set of part ids; none added, none gone |
| Every part's game data | everything in its vehicle.json entry but its mesh numbers (`file`, `triangles`, `bounds`, `surfaces` looks): group, label, fixing, bolts, grip, hinge, eye, mass, on, under, open, addon, upgrade data, slot, side, drives... Positions within 5 mm, the rest exactly |
| Surface tags | each part's set of tags and which are paintable; the mesh's materials must be exactly those tags |
| Place and size | each part's box within 5 mm of the old one |
| Outline | each part's silhouette from the side, front and top on a 1 cm grid, and the whole truck's, within 1 cell |
| Weight and handling | vehicle mass, wheels, wheel radius and width, upgrade allowance; `Data/Sim/Vehicles/<kind>.json` mass, centre of mass, inertia, axles, track, wheel |
| Upgrade fitting points | `points.json` within 5 mm |
| Levers | the cab levers' pivots, axes and notches |
| What hung in the air before | `floatingBefore`: a list to fix, not to keep (see below) |

A change the person asks for goes in `Data/Vehicles/<kind>/changes.json`, each entry with its reason:

```json
{"allow": [{"part": "roof", "fields": ["bounds", "pivot", "outline"], "why": "The person, 2 Dec: put the roof back to its original height"}],
 "floating": [{"parts": ["upg_x"], "why": "..."}]}
```

`part` may be `_truck` (the truck-wide fields: `outline`, `sim`, `points`, `levers`, `budget`) or `*`.
An entry without a `why` is refused. `floating` should stay empty.

## Where things go

| Path | What |
|---|---|
| `Tools/vehicles/rebuild/blender/<kind>.py` | the truck's Blender script (one per truck; shared pieces in `Tools/vehicles/rebuild/blender/kit_*.py` from B2) |
| `Tools/vehicles/rebuild/blender_kit.py` | Blender helpers: old parts as a guide, materials named by tag, export a part at its pivot |
| `Data/Vehicles/<kind>/parts/<partId>.glb` | the new meshes, same file names as the old |
| `Data/Vehicles/<kind>/vehicle.json` | written by `finish_vehicle.py`: the old entries with the new meshes' triangles and boxes |
| `Data/Vehicles/<kind>/changes.json` | the changes the person asked for, with reasons |
| `/Game/Vehicles/<Title>/SM_<Title>_<partId>` | where the PC imports them (`ue_import_vehicles.py`); `ADITruck` draws them. The only trucks since the swap (B4) |
| `Data/Vehicles/_lock/<kind>.json` | the original truck as it was locked before its rebuild (the meshes themselves are gone since the swap, B4) |

## The recipe, per truck

1. **Guide.** In Blender run `kit.reference("<kind>")`: every old part comes in at its place in a hidden
   "Old" collection. Frame: the game's data is glTF (x the truck's left, y up, z forward); in Blender model
   with X to its left, Z up, facing -Y (`gl_to_blender`).
2. **Build each part round its old one**, in the script (no hand-made .blend): plate with real thickness,
   folded flanges, chamfers 2 to 5 mm (flat, no rounded fillets on panels), weld beads along joins,
   rivets and bolt heads where Dead Iron's boxes met, hinge knuckles, brackets that reach what they hold.
   Use Blender modifiers where they keep edges hard (Solidify, Bevel with 1 segment, Array, Mirror) and
   apply them. Keep each part's origin rules: a hinged part turns about its hinge, a wheel at its hub,
   anything else at its grip (all already in vehicle.json; `export_part` puts the origin there).
3. **Materials are surface tags.** One material per tag, named exactly as the tag (`kit.material("paint")`),
   only the tags that part had (`paint`, `paint_frame`, `paint_engine`, `paint_trim`, `raw_steel`,
   `black_metal`, `brass`, `rubber`, `canvas`, `wood`, `glass`, `lamp_lens`, `lamp_red`, `lamp_amber`).
   Blasting, priming and painting act on the `paint*` slots. The look in Unreal comes from the surface
   library (B0b); UVs: box-projected in metres is enough (the importer makes rust and fine UVs).
4. **Separate parts 2 mm apart** where they meet, as now; no two faces of different pieces on one plane
   (z-fighting). Every piece touches what holds it (the floating check is 6 mm).
5. **Export**: `kit.export_part("<kind>", "<partId>", [objects])`. Unchanged parts can be left out: they
   are copied across from the old truck.
6. **Write vehicle.json**: `python3 Tools/vehicles/rebuild/finish_vehicle.py <kind>`.
7. **Check**: `python3 Tools/vehicles/rebuild/check_rebuild.py --kind <kind>`. Fix or, if the person asked
   for it, list the change in `changes.json`. CI runs the same on every pull request.
8. **Import and look** on the PC (Releases thread): import to `/Game/Vehicles/<Title>/` with Nanite on
   for opaque parts (off for any part with glass or lamp slots), capture in game lighting both sides, top,
   front, back and arm's-length close-ups, in the shed and outdoors, beside the old truck. The person
   says yes before any other truck is swapped in (the gate after the Scout).

## Triangle budget

Nanite draws the dense opaque parts, so the budget is generous: at most 3,000,000 triangles a truck and
600,000 a part, and at most 20,000 glass or lens triangles a part (not Nanite, drawn see-through). The
real limit is 60 fps in the worst places on the PC, measured in the capture run.

## Things that hang in the air on the old trucks

The lock's `floatingBefore` lists every group of pieces that doesn't touch the body on the old truck
(`check_rebuild.py --floating <kind>` prints them). On the Scout, for instance, the roof lamp bar, the
wireless set and the searchlight sit 5 cm over the roof, the flood lamps and oil cooler 9 cm off the
bumper, the winch 6 to 22 cm off, the work lamps 6 to 14 cm off the back, and two long thin pieces of the
fixtures 6 cm off at roof height (likely rails left behind when the roof was raised; not yet looked at). Several are fitted upgrades: rebuilt,
each gets the bracket it needs. A rebuilt truck must have none.

## Files

- `Tools/vehicles/rebuild/check_rebuild.py`: the checks, `--lock`, `--floating`.
- `Tools/vehicles/rebuild/floating.py`, `outline.py`, `meshes.py`: the floating-piece test, outlines, .glb reading.
- `Tools/vehicles/rebuild/test_check_rebuild.py`: the checks' own test (CI): an unchanged Scout passes;
  a moved pivot, a changed tag, a heavier part, a lost part and a reshaped door fail; a rectangular mirror
  passes; a box 3 cm off a plate hangs in the air, 2 mm off or set inside does not.
- `.github/workflows/vehicle_rebuild.yml`: runs both on every pull request.
- `Tools/vehicles/rebuild/blender/kit_vehicle.py`: the truck helpers every `blender/<kind>.py` shares (old parts,
  pivots, tags with `addSurfaces`, mirrored builds, carrying an old mesh over, finishing and export, `--only`).
- `Tools/vehicles/rebuild/blender/ranger.py`: the Tarbert Ranger. Body and cab (roof with its crew hatch, cab
  sides, back, doors, windscreen and panes, scuttle with flap vents and washer jets, bonnet top and louvred
  sides, grille, headlamps, wings, inner wings, bumper, mirrors, drop-sides, tailgate, headboard, rear
  wings) and, in `fixed`, the seats, ribbed mats, chequer-plate steps and tail lamps. Chrome bezels, handles
  and badge, rubber seals on every pane. `python3 .../ranger.py [--only a,b] && python3 .../finish_vehicle.py
  ranger`; its changes.json says what grew and why. Still the old meshes: chassis, wheels, running gear,
  engine bay, upgrades (round 2).

# The swap (stage B4, 7 Dec 2026): the rebuilds are the only trucks

The person, 7 Dec 2026: "please remove the original trucks from the game so that the basis is the V2 ones
that we have just made in blender ... we should not need to run the rebuilt trucks.bat file to start".

- `Data/Vehicles/<kind>/` (vehicle.json, parts/, points.json) is the Blender rebuild for all nine trucks and
  the box trailer. Its `changes.json` and `refined.json` sit beside it; the locks are `Data/Vehicles/_lock/`
  and the fleet changes `Data/Vehicles/fleet_changes.json`. `Data/VehiclesRebuild` is gone.
- The game draws `/Game/Vehicles/<Title>/SM_<Title>_<id>` (imported by `ue_import_vehicles.py`, run once with
  `all` after the swap). `/Game/VehiclesRebuild`, `ADITruck::ModelLook`, `-DIRebuild`, `-DISideBySide` and the
  packaged `Rebuilt trucks.bat` / `Side by side.bat` are gone. Every truck part mesh counts as rebuilt
  (`DIPartShapes::IsRebuilt`): the surface library, bolt seats, holes and welds work as they did on the rebuilt look.
- Seats: the rebuilt seats ("scout@rebuild", ...) are each kind's own seat in `Data/Avatar/seats.json`; the cab
  lights (`Data/Vehicles/cab_lights.json`) and mirror glass (`Data/Mirrors/glass.json`) have one look.
- The original export (`export_vehicles.py`, `Tools/vehicles/exporter`, `raise_cab.py`, `find_baked_copies.py`)
  and the one-off rebuild steps (`scout_roof.py`, `wayfarer_roof.py`, `colossus_finish.py`, `surveyor_finish.py`,
  `sixty_wheels.py`) are removed. The old export's patch tools (`running_gear.py`, `ancillaries.py`, `plugs.py`,
  `drains.py`, `engine_parts.py`, `running_parts.py`, `vehicle_upgrades/upgrades.py`, `mirrors.py`) wrote
  Dead Iron's meshes: their work is in the rebuilds, their CI checks are retired, and **running them would
  overwrite rebuilt meshes**. Change a truck in its Blender script, then `finish_vehicle.py <kind>`.
- The Blender scripts now take the truck in `Data/Vehicles` as their guide and write back over it; the lock
  still holds them to the original truck's names, places, pivots and outlines.
- The dash dials (`Data/Fix/works.json`) of the Colossus, Drover and Surveyor stand out to the rebuilt dash
  faces (the Colossus's is 6 cm proud of Dead Iron's).

## The pictures

`Tools/capture/vehicle_shots.ps1 -Game <exe> -Kinds scout` runs the Estate with `-DIVehicleShots=scout`
(`Source/DeadIron/Vehicle/DIVehicleShots.h`). For today's model and the rebuild (if any of it is imported),
in every condition, in the truck bay and on open ground outside, it stands the truck as the board would (her
body at the condition's age) and takes the same 28 views each time (no `top` where the roof is too low over her):

- whole: `left`, `right`, `front`, `back`, `top`, `front-left`, `front-right`, `rear-left`, `rear-right`,
  `walk-up` (a man's eye, walking up to her);
- arm's length (70 cm off her surface): `close-left-cab`, `close-left-front`, `close-left-rear`, the same on
  the right, `close-front`, `close-front-corner`, `close-back`, `close-back-corner`, `close-roof`, `close-bonnet`;
- under her: `under-side`, `under-front`;
- her cab: `cab-dash` (from her seat), `cab-across`, `cab-door` (her door from her mate's seat), `cab-window`.

The light is the game's own, the same each time: `-Clock 13 -Weather dry` by default. The pictures land in
the game's `Saved\VehicleShots\<kind>\<old|rebuild>\<place>-<condition>-<view>.png`, with 1600-wide JPEGs and
today's-beside-rebuilt pictures under `ready\`. The script stops at once if the STOP file exists.

Each round goes to `/mnt/project-files/vehicle-rebuild/captures/<round>/` and into the plan doc. Passing
checks is not done: the person judges the pictures.

## The Cromarty Sixty (B3)

`Tools/vehicles/rebuild/blender/sixty.py` builds every part of the low trailer: a 10 mm deck plate in welded
sheets with grip bars, edge channels with stake pockets, D-rings and amber marker lamps, two I-beams with
stiffeners, fish-bellied channel crossmembers, an end sill with tail lamp clusters (red and amber lenses),
triangle reflectors and the number plate and its lamp, ribbed mud flaps, a coupling jaw, climbing steps with
serrated grating treads, the turntable, spring hangers and carrier rails, the deck winch with its rope wound
on and a roller fairlead; the kerb rails and a framed, riveted headboard; the ramps (channel rails, recessed
plate, round-bar rungs, hinge knuckles); the box-section drawbar with its round towing eye and the air and
lamp hoses parked along it; axles with drums, air brake chambers, slack adjusters and U-bolts; leaf springs;
and the seven upgrades, each with the bracket that holds it on.

Dead Iron drew **no wheels** for the Sixty. `sixty.py` makes six twin wheels (round tyres with four ribs and
notched shoulders, red steel discs with hand holes, ten studs and nuts, valves) and
`Tools/vehicles/rebuild/sixty_wheels.py` adds them to today's truck as `wheel0`..`wheel5` (group `wheels`:
drawn and spun on the sim's wheels in either look, not workshop parts or shop lines, since nothing on the
trailer comes off), adds the new surface tags to `fixed` and `fixtures`, and locks the Sixty again.

    python3 Tools/vehicles/rebuild/blender/sixty.py
    python3 Tools/vehicles/rebuild/sixty_wheels.py
    python3 Tools/vehicles/rebuild/finish_vehicle.py sixty
    python3 Tools/vehicles/rebuild/check_rebuild.py --kind sixty

On the PC import it again for the wheels: `ue_import_vehicles.py sixty`.

## The Thane (stage B3)

`Tools/vehicles/rebuild/blender/thane.py` builds the Torridon Thane (a tank: no cab, an open driver's well)
with `kit_vehicle.py`, then `finish_vehicle.py thane`; `check_rebuild.py --kind thane` passes.

- Shell: welded plate hull (plate edges show at the corners, weld beads at every joint), sponsons with tread
  plate walkways, an open engine bay under the louvred lid, the faceted welded turret on its ring, mantlet,
  gun with fume extractor and a blackened muzzle brake, low commander's hatch with glass periscopes (under the roof rails, so the roof upgrades clear it) and its lid on
  a stay, loader's hatch, smoke dischargers, lifting eyes, bustle rack with a rolled tarp, a steel tow rope
  coiled on the right rear sponson, exhausts and tail lamps on the rear plate; sprockets, return rollers
  (rubber tyred) and the idler axles.
- Upgrade brackets in the shell: box-section rails on the turret roof with their tops at the roof fitting
  height (2.77), a shelf over the dash for the hatch-console gauges, the rear fitting beam (its face at the rear
  fitting point, z -3.83) and shelves for the rear work lamps.
- `roadWheel` and `trackPlate` are one mesh each drawn at every copy (`instances`): twin rubber-tyred wheels
  with their arm and housing to the hull side (local +x is inboard at every copy), cast track shoes with
  grouser, horn, knuckles and pins.
- `fixed` keeps Dead Iron's engine and fittings; its idlers, driver's seat, pedals and floor are rebuilt.
- New surfaces (changes.json `addSurfaces`): chrome bezels and fluted lenses on the headlamps, steel, rubber,
  glass, canvas and lamp lenses on the shell, rubber mud flaps, steel hasps and seals on the bins.
- Nothing on the Thane itself hangs in the air (the old one had 171 groups): the track shoes' knuckles
  interleave on the pin line (`TRACK_PITCH`), the fan has a bearing arm off the engine, the sump plug a boss,
  the tool clips pedestals, the dozer blade push-arm mounts under the nose. `changes.json` `floating` lists
  only carried-over upgrades whose own pieces don't meet (dozer blade, recovery spade, work lamps, jerry rack)
  and the wide-track pads (drawn on the shoes by the game); they go when the upgrades are rebuilt.
- The driver's seat is raised for head-out driving: its cushion (`SEAT_TOP` 1.62) is 76 cm under the eye in
  Data/Vehicles/cabs.json. Data/Avatar/seats.json has no Thane cushion yet; measure "thane" with
  SimTest/Avatar on the PC.
- Round 2 (upgrades): ten of the Thane's upgrades are rebuilt in `thane.py` (`UPGRADES`; `--only upgrades`
  rewrites them): the roof rack, roof lamp bar and rear winch from `kit_upgrades.py`; the square work lamps,
  can rack, plank mounts, dozer blade, recovery spade, air horns and stack exhaust built there (the kit has
  no square lamp or tank role kit yet). Each stands on the shell's steel: roof rails, rear beam (now to the
  hull sides, for the spade), lamp shelves, push-arm mounts. The commander's hatch is a low ring under the
  rails' height so the rack, stack and horns clear it. Still Dead Iron's meshes: the engine-bay and underside
  upgrades, the gauges, locker, compressor, wireless set, davit and A-frame, refined with `kit_refine.py`
  (round pieces truly round, plates chamfered; `--only refined`), and the wide-track pads as they were.
- `floating.py` is faster on dense trucks (same answers: checked on the Scout and Ranger): pairs with a big
  piece first, triangles pruned to the points' box, a cell grid for big-against-big. The Thane's whole check
  takes about 11 minutes.

## Shared kit pieces (B2)

Use these from every truck's script rather than writing the piece again.

- `blender/kit_running.py`: `build_wheel(P, centre, side, tyre_r, width, ...)`, a truly round 96-segment wheel and tyre (chevron lugs, sidewall ribs, flanged rim, dished disc with hand holes, studs, hub cap, valve). Pass `studs=` the wheel's bolt points.
- `blender/kit_upgrades.py`: `roof_rack` (raised on clamp feet, with tie-down posts), `lamp_bar`, `front_lamps`, `round_lamp` (fluted lens, chrome rim, bracket), `winch` (plate bolted to a face, drum with cable wound on, motor, gearbox, open roller fairlead, hook; front or rear), `oil_cooler`, `roll_cage` (round tube on bolted foot plates), `bullbar` (round tube on plates bolted to the bumper), `cable_coil`, `hank`, `rope_loop`, `hook`, `clamp_foot`, `square_tube`. A piece uses a tag only if the part has it (`pick`); give a part new tags with `addSurfaces` in `changes.json`.
- More add-ons in `blender/kit_upgrades.py` (7 Dec): `square_lamp`, `air_horns`, `jerry_can` and `jerry_rack` (against a side or an end), `aerial`, `wireless_set`, `tow_hitch` (pintle jaw and ball on a bolted plate), `sump_guard` (on four hangers to the chassis rails) and `rock_slider` (on outriggers to a rail). Each takes the old part's box and the face it bolts to. `blender/test_kit_upgrades.py` builds each onto a plain block and fails if any piece of it hangs in the air; run it by hand after changing the kit.
- `blender/kit_refine.py`: `refine(P, old_glb_path)` for every part a truck's script does not model anew (axles, brakes, drive, engine parts, add-ons). It takes the old mesh piece by piece: a piece that is a solid of revolution (8 sides or more) is turned again through 24 to 64 segments, a convex plate or block gets a small chamfer, anything else stays. Nothing moves, so fixings and fits hold. See the loop at the end of `scout.py` `main()`; `scout_roof.py` lists the refined parts in `changes.json`.
- `blender/refine_rest.py <kind>` runs `kit_refine` over every part of a rebuilt truck that still carries the old mesh (all but `fixed` and `fixtures`), for a truck whose own script has no refine loop: the Ranger, Drover, Surveyor, Colossus and Sixty. It lists them in `Data/Vehicles/<kind>/refined.json`, which `check_rebuild.py` reads beside `changes.json`: `allow` (the refined parts), `keep` (parts left as the old mesh because refining pulled pieces that only just touched apart) and `floating` (kept by hand, with a why). Run it again after a truck's script rebuilds the truck from nothing; `--check` says whether anything is left.
- The box trailer (`blender/boxtrailer.py`, lock `_lock/boxtrailer.json`) is checked like the nine trucks (`meshes.TRAILERS`): every old mesh refined, the shared wheel, rear lamp clusters, marker lamps, rivets, mud flaps, and its axles, wheels and add-ons made to sit on the body (27 pieces hung in the air on the old one). `python3 Tools/vehicles/rebuild/blender/boxtrailer.py; python3 Tools/vehicles/rebuild/finish_vehicle.py boxtrailer`.
