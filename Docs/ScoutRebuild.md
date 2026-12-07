# The Lochaber Scout rebuilt (vehicle rebuild pilot, stage B1)

The person's plan (2 Dec 2026, "rebuild the vehicles in Blender"): the nine trucks remade as Blender models
with real surfaces, at AAA detail, in the same raw industrial style, without changing how any truck drives,
comes apart, takes upgrades or is diagnosed. The Scout is the pilot. **Gate:** no other truck is swapped in
until the person has seen the Scout in Unreal (renders and the side-by-side build) and said yes.

## Where it lives

- `Tools/vehicles/rebuild/blender/scout.py` (Blender, or the `bpy` module from pip): makes every rebuilt part
  into `Data/Vehicles/scout/parts/<partId>.glb`. `blender/kit_shapes.py` is its modelling kit
  (plate, box and channel section, chamfered hard edges, rivets, hex bolts with washers, weld beads, mesh,
  round only for round things), meant to become the shared kit of stage B2. `--render DIR` also saves the
  scene as a .blend for preview shots.
- `Tools/vehicles/rebuild/scout_roof.py`: moves the upgrades that stood on the raised roof or hung under it,
  writes `points.json` and `changes.json` (every change, with the person's words, and the pieces still
  floating as on the old truck, to be fixed in round 2), then runs `finish_vehicle.py scout` for
  `vehicle.json`. CI runs it with `--check`; `check_rebuild.py --kind scout` (Docs/VehicleRebuild.md) passes.
- `Data/Vehicles/scout` is untouched: the game draws the rebuilt Scout as a second look
  (`/Game/Vehicles/Scout/SM_Scout_<partId>`, the Releases thread's importer and `ADITruck` look), part
  by part, falling back to the old mesh for any part not rebuilt.

    python3 Tools/vehicles/rebuild/blender/scout.py && python3 Tools/vehicles/rebuild/scout_roof.py

## What is rebuilt (round 1)

Roof (thin pressed panel, flat top with stiffening ribs, chamfered facets, drip rail, riveted skirt, the two
box-section hoops sitting on it on bolted feet, roof bows inside), body sides (faceted wheel arch with its
edge folded in, swage line, belt capping, sill channels, pillars and rails, two-pane side windows, rivet lines,
rear lamps on a bolted bracket), doors (box door, pressed ribs, trim card, folded window frame with two
sliding panes, knuckle hinges, handle and lock, inside pull), tail door (glass in beads, three strap hinges,
handle, spare wheel on a bolted carrier: tread blocks, rim, clamp), front wings and inner wings, bonnet
(ribs, skirts, brace frame, hinges, catches, buffers), grille panel (lamp apertures, bowls, flat bars, woven
mesh), headlamps (stepped bezel, fluted lens), scuttle (vent flaps propped open, mesh), windscreen frame and
glass (glazing beads, wiper motors and arms), bumper (C-channel, cut and welded ends, bolts where
vehicle.json has them), rectangular mirrors (the person, 2 Dec 2026), the cab shell (bulkhead, dash, wheel
boxes, louvred seat boxes, tunnel) and seats (pleated canvas on tube frames, ribbed rubber mats).

Carried over and changed: `fixed` (Dead Iron's flat seats and mats out, the new ones in) and `fixtures`
(lowered with the roof; the six bars that hung in the air over the roof taken off). Not yet rebuilt: the
chassis and underside, wheels, engine bay and running gear (the Blender-built engine pieces, plugs, hoses,
running gear and upgrades are kept as they are), dash instruments.

## The roof and the player

`raise_cab.py` (#271) had lifted the Scout's roof 18 cm so the player's head cleared it. The rebuilt Scout's
roof is back at Dead Iron's height, and instead (the person's choice): the player is smaller
(`Sim/Avatar` `BodyScale` 0.97 to 0.93: 1.68 m, the eye 1.56 m) and the seat lower (seat boxes 0.88 m, the
cushion's top 0.98 m, Dead Iron's 0.94 and 1.04). Its seat is `"scout"` in `Data/Avatar/seats.json` (was "scout@rebuild" until the swap)
(eye 14 cm over Dead Iron's, 6 cm forward); SimTest/Avatar checks it on the rebuilt model: head 11 cm under
the roof, sat on the cushion, heels on the floor, legs clear of the wheel. Every other kind's seat was
refitted for the smaller player in the same change. The hands keep their old size (`ToolsMadeFor` 0.97) so
every tool still sits in them as made, and the tool views scale with the body. The roof-top and screen-rail upgrades move down with
the roof; the roll cage's top comes under the roof bows.

## Not changed

Part names, pivots (the roof's too: its mesh comes down inside the same pivot), outlines within a few millimetres (`changes.json`
says where and why not), surface tags (each part uses only its own), bolts and fixing points, mass, axles.
UVs: box-projected in metres (TEXCOORD_0); Dead Iron's rust boxes per piece (TEXCOORD_1/2, Docs/Condition.md);
the surface colour (COLOR_0).

## Round 2

Pieces that hung in the air on the old Scout too are listed in `changes.json` `floating` (the front chassis
with the bumper, some running gear and engine pieces, upgrades with no bracket). Each comes off that list as
its part is rebuilt: chassis and underside, wheels and running gear, engine bay, upgrade brackets, dash
instruments.
