# Cab interiors (1970s military)

The person, 7 Dec 2026: "I would like the interiors to be more realistic to this 1970s era of military vehicles. The
switchgear, dials, handles, gearknob and general materials and textures are a bit anonymous", then "allow for some
variety ... the inside of a Land Rover is very different from the inside of a Bedford or US vehicle or Ural", "make
the instruments and switches interactive where they can be", and "switches that do something that our game doesn't
support can have an 'inop' sticker under it".

## A style per cab

`Data/Vehicles/interiors.json` gives each cab the style of a real kind of 1970s military vehicle. Photographs and
manuals were reference only: every shape is made in `Tools/vehicles/rebuild/blender/kit_cab.py`, and plates carry
the game's own short words (no real makers' marks, unit markings or data plates).

| Truck | Style | Like | What sets it apart |
|---|---|---|---|
| Scout | landrover | British light utility 4x4 (Land Rover Series III military) | thin four-spoke wheel, black dial panel, chrome toggles, square warning lamps, red key master switch, rotary bar light switch, CONVOY/PANEL INOP switches |
| Ranger | bedford | British 4-ton lorry (Bedford MK/RL) | rod-spoked wheel, chrome dial rims, push-pull light and wiper knobs, T-handle stop, SLAVE plate |
| Wayfarer | us_light | US light wagon (Dodge M880 style) | two-spoke dished wheel, black rims, pull-out lights, HAZARD INOP |
| Surveyor | us | US 2.5-ton 6x6 (M35A2 family) | three-rod wheel, square screwed dial flanges, rotary light switch with lock lever, guarded work-light toggle, mushroom knobs, an AIR gauge (not driven yet: the V3 pilot's M7 will drive it; its place is in interiors.json `_placed.surveyor`) |
| Carrier | soviet | Soviet 6x6 lorry (Ural-375/ZIL-131) | deep dial pots with chrome rings, long black tumbler switches, pear knobs, PREHEAT/FAN INOP |
| Colossus | soviet_heavy | Soviet heavy tractor (MAZ-537) | three flat spokes, rows of tumblers, rotary wiper switch, more lamps |
| Drover | british_heavy | British heavy recovery (Scammell/Foden 6x6) | guarded toggles throughout, crane plate, EXH BRAKE/BEACON INOP |
| (Thane: removed 14 Dec 2026) | afv | British tracked carrier (FV432) | no wheel, tiller bars with rubber grips, guarded toggles, BILGE PUMP/NBC FAN INOP |

## What it builds

`python3 Tools/vehicles/rebuild/blender/interiors.py <kind>` (pip `bpy`, about a minute a truck), then
`finish_vehicle.py <kind>` and `Tools/vehicles/wipers.py` (finish_vehicle re-measures the wipers' boxes a hair
differently; wipers.py puts them back):

- `fixtures.glb`: Dead Iron's flat steering wheel, switch blocks and dial rims are taken out (found by place: the
  wheel's disc from cabs.json `steering`, small pieces round each switch's `at`, rims round works.json's dials),
  then the style's wheel, dial bezels (round the game's own dial faces and needles, Data/Dash), warning lamps, a
  steel switch panel behind each switch (Dead Iron's switches stood free in front of the dash), a label under each
  switch, the INOP switches (a sticker under each), the shift plate and data plates go in. Free places are found by
  rays from the driver's eye, clear of every control, dial and the wheel.
- `lever_<id>.glb`: each lever's knob in the style, keeping its own colour (players know the levers by it); a ratchet
  handbrake; the Thane's tiller bars.
- A moving mesh of its own for each dash switch (`master`, `lamps`, `cabLight`, `wipers`, `workLights`, `stop`,
  `starter`): vehicle.json `levers` with `"switch": true`. Toggles and rotaries are `notch` levers (a toggle turns
  about the dash's across, a rotary about its own spindle); knobs and buttons are `pull` (Sim/Dash/Levers:
  `ELever::Pull`, `travel` metres along the lever's Y; a starter button presses in, travel < 0). ADITruck::LeverValue
  sets them from the controls; a switch keeps cabs.json's click point (LiveLever leaves it alone).
- Running it again finds its own fittings by `_placed` in interiors.json and replaces them.

Wear and tear (the person, 7 Dec: "wear and tear?"): on top of the surface library's rust, paint wear and grime
by condition, each cab has hand wear in its geometry and surfaces: the wheel rim polished brown-grey where hands
hold it (`bakelite_worn`, ten to two and quarter to three), bakelite knob tops polished by the palm, the switch
panels' paint rubbed to bare steel round each working switch and chipped on their edges, and the INOP stickers
yellowed (`label_faded`), a little skew and lifting at a corner. Seeded by kind and switch, so a run again gives
the same wear.

New surfaces (Data/Vehicles/index.json): `bakelite`, `bakelite_worn`, `knob_red`, `label_white`, `label_faded` (the rubber's material in their own
colours) and `alu_plate` (the steel's), in finish_vehicle.py NEW_LOOKS and ue_build_vehicle_materials.py.

Checks: check_rebuild.py (fleet_changes.json allows fixtures' outline/bounds/tags and the new levers), SimTest Dash
(every switch turns or slides as set; levers' picks unchanged), Cab (every control seen and picked), Avatar;
on the PC, `-DIDashTest` `dash:levers` also flicks the lights, cab light, wipers and work lights switches.

PC after merge: re-import the vehicles (`Tools/vehicles/ue_import_vehicles.py`, for the new `lever_*` meshes) and run
`Tools/ue_build_vehicle_materials.py`.
