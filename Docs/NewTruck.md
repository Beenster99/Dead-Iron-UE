# A new truck, whole

New games start with a healthy, complete truck. 0.3.0-b5's Wayfarer came with no roof and milk-white
windows; this page says why, and what now checks it.

## Why the roof was missing

The exporter (`Tools/vehicles/exporter/export.test.ts`, `surfaceOf`) tells a lamp lens by its colour.
The Wayfarer's red (`0x8c3b2e`) is within a shade of Dead Iron's tail-lamp red (`0x8e2b22`), and the
Scout's pale roof (`0xe2ddcb`) of the headlamp cream (`0xe9e3c9`), so her roof, doors, wings, sides and
shell (and the Scout's roof, sides, tail door and wheel centres) were exported as `lamp_*` surfaces and
drawn in Unreal with the lamp-lens material instead of paint.

Now:

* a triangle drawn with Dead Iron's body paint tile (`army`) is `paint` before any colour test;
* `lampsTold` looks at each lamp-coloured shape again: longer than 0.6 m, or bigger than a dash knob
  (0.05 m²) and not in the lamp's own colour (within 0.03), it is a painted panel and becomes `paint`.
  `export_vehicles.py` prints each one it changes.

## Why the windows were white

`M_DIVehicle_Glass` (`Tools/vehicle_look/bare.hlsl`) drew clean glass in its full pale tint as diffuse
colour; translucent and lit by the sun it read as milk. Clean glass now keeps a tenth of its tint, so
its look is the sky reflected in it and what's behind it. The road film is unchanged.

## The checks

* **SimTest `new_truck_test`** (CI, every kind in `Data/Vehicles/index.json`): as she comes
  (`Teardown::Start`) nothing is off her but her add-ons and what Dead Iron leaves off; every part on
  her has a mesh with triangles in the surfaces `vehicle.json` lists; no part carries more than
  0.4 m² of lamp glass; the Wayfarer's and Scout's roofs are painted metal; her roof sits on her
  cab (the windscreen frame, sides and tail window she has reach its underside, within 1 cm).
* **SimTest `vehicle_look_test`**: clean glass is dark of itself, not milky.
* **`-DISpawnTest`, step `spawn:whole-truck`** (PC): the truck ordered at the noticeboard draws every
  part she comes with (`ADITruck::PartsNotShown`: none with no mesh, none hidden).
* **`-DISpawnTest`, step `spawn:roof-meets`** (PC): the same roof check on the meshes as imported and
  drawn (`ADITruck::RoofGaps`), so a mesh left over from before a reshape shows.

## On the PC after this change

The changed Wayfarer and Scout parts have new material slots, so `ue_import_vehicles.py` re-imports
them by itself (its slot check), then `ue_build_vehicle_materials.py` dresses them and rebuilds glass.

## Dented panels vanished (0.4.0)

0.4.0's `spawn:whole-truck` failed on the Ranger with four panels "hidden": the ones a new truck's
condition had dented. A dented part is drawn by its twin (`DIConditionLook`, a procedural mesh), and
the part itself is hidden in game. But `USceneComponent::IsVisible()` is also false in a game world
for a part hidden in game, and `SyncTwins` copied `IsVisible()` onto the twin every frame. So each
dented panel's twin was hidden too, and the panel vanished. Any dented roof would have gone the same way.

Now the twin follows the part's own visible flag (`GetVisibleFlag()`), and so does everything else that
asks whether a part is on her (`ADITruck::PartShown`: aiming bolts, picking a part, repair, the
starter). `spawn:whole-truck` checks that a dented part's twin is there and drawn.

## Raised roofs floated (0.7.1)

PR #271 raised the Scout's and Wayfarer's cab roofs (18 and 11 cm, `Tools/vehicles/raise_cab.py`) so the
driver's head fits: the roof moved up and the windscreen frame, sides, doors, tail window and fixtures
were stretched up to meet it. The data was whole, but in 0.7.1 the roof floated over the windscreen and
side windows. `ue_import_vehicles.py` only imports a part again when its triangles or material slots
change, and a stretched part keeps both, so the PC kept the old short windows while the roof's new
height (its pivot in `vehicle.json`) was read by the game.

Now the importer also compares each mesh's box with the part's `bounds` in `vehicle.json` (`same_box`,
1 cm) and imports any part whose shape has changed. `new_truck_test` and `spawn:roof-meets` check the
roof meets its pillars, in the data and in the game.
