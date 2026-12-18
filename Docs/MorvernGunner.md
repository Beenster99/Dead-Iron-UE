# Morvern Gunner GS

The GS exterior uses the Gunner's existing forward-control layout. The two flat panes lean back
14° from vertical, about 114 mm over their height. This is an estimate from the reference views.
The hard cab roof retains the roof kit seats. Both wipers are separate service parts. Their arms
follow the glass while the mounting nuts keep their original positions and removal directions.

The four square frames, canvas, window lights and curtains belong to the existing `hoops` part.
It keeps `leftOff`, so the truck still appears with its open bed in normal play. The tilt test
places it against the bed sides, headboard and tailgate without changing the catalogue.
The front mesh guard comes off with the grille. There is no shovel on it: kit is bought and loaded per job.

## Rebuild in a checkout with Git LFS

Start with the current Gunner data. The N3a layout has already been applied. Use Blender 5.2
and the Python dependencies in [VehicleRebuild](VehicleRebuild.md) and the wear baker.
Run from the repository root. This PowerShell example refreshes all the GS exterior parts.
For a small edit, restrict `$parts` to the part IDs you changed. Include the panes, frame and
both wipers together when adjusting the rake.

```powershell
$parts = 'scuttle grille bumper shell roof screenFrame screenL screenR wiperL wiperR cabSideL cabSideR doorL doorR wingL wingR hoops bedSideL bedSideR tailgate fixed wheel0 wheel1 wheel2 wheel3 cabBack'.Split(' ')
$ids = $parts -join ','
blender -b --factory-startup --python-exit-code 1 -P Tools/vehicles/rebuild/blender/gunner.py -- --only $ids
python Tools/vehicles/rebuild/finish_vehicle.py gunner
python Tools/vehicles/wipers.py
python Tools/vehicles/kit/swap_assembled.py gunner @parts
python Tools/vehicles/part_collision.py gunner
python Tools/vehicles/wear/bake_wear.py gunner --only $ids
```

The five meshes under `Data/Vehicles/gunner/source/parts` are the pre-GS fixed frame, shell,
bed sides and tailgate. They retain the underlying chassis and fittings. The builder always
reads these originals so that stays and trim are added once. Keep them separate from the
generated meshes in `parts`. The builder also saves the two unbaked wipers under `_wipers`
for the fleet tool. The assembled GLB is for inspection. The game uses the individual GLBs.

## Check before review

```powershell
python Tools/vehicles/rebuild/test_gunner.py
python Tools/vehicles/rebuild/check_rebuild.py --kind gunner
python Tools/vehicles/wipers.py --check
python Tools/vehicles/roof_kit.py --check
python Tools/vehicles/part_collision.py --check gunner
python Tools/vehicles/wear/bake_wear.py --check gunner
```

Check the part and triangle totals in `Data/Vehicles/index.json` against the final `vehicle.json`.
Inspect both door swings, tailgate, visibility in rain, roof lamps and optional equipment in Unreal.
Keep the original rebuild lock. Outline and material changes are recorded in the Gunner's
`changes.json`.
