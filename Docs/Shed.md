# The shed and its props

Owner: the shed thread ("Fit out the shed interior"). Folders: `Tools/shed/`, `Data/Shed/`,
`Source/DeadIron/Props/`, `.github/workflows/shed.yml`. Player side: help topic `shed`.

The players start in a shed (the Yard map's barn; on the estate, the yard's open Dutch barn). Stage 0 built
it as grey boxes and build 0.1.0 shipped it bare. This area fills it with real, detailed models and
gives its walls, roof, floor and the yard real surfaces, and checks the packaged game for anything
still a placeholder.

## Where the models come from

| Set | What | Where |
|---|---|---|
| torque-shed-ue's props | The workbench and its pegboard of hand tools, the blast cabinet, engine stand, parts trolley, creeper, pressure washer, tyre stack, metal bin, marker posts | `Data/Env/TorqueShed/Props/Blender` (committed, from torque-shed-ue) |
| Poly Haven scans (CC0) | Tool chest, toolbox, vice, pillar drill, tool cart, steel shelving, compressor, welding cart and gas, generator, lamps, oil drums, tyres, wheel rim, jerry cans, oil tins and cans, sprays, boxes and crates, sack truck, ladder, broom, cement, clock, fuse box, hose reel, wellies, bins, road barriers, sledgehammer, spade, crowbar | `Data/Shed/polyhaven.json`; fetched on the PC into `build/shed` (not committed) |
| Ours | The barn's steel portal frame, purlins and the hoist's runway beam; a chain hoist; axle stands | `Tools/shed/make_shed_models.py` → `Data/Shed/Models` (committed) |
| Surfaces (Poly Haven, CC0) | Box-profile sheeting over a blockwork dado, a corrugated roof, worn concrete, grass | `Data/Shed/skins.json` |

torque-shed-ue's props wear its own scanned materials (tint x a scanned surface: painted metal,
brushed metal, steel plate, worn wood, rubber...), built exactly as torque-shed-ue builds them on the
same PC. The scans keep their own. Nothing is a flat colour, nothing is an engine shape.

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

The estate's start barn (`estate` in `layout.json`) is FredDibnah's Dutch barn without its bales
(`context.farm.dutch_barn_empty`, written by `Tools/shed/make_empty_barn.py`, which
`Tools/env/convert_housebuilder.py` reruns). It's laid out in the barn's own frame (cm: x along it,
y across, +y the yard side; z up from its origin, the levelled yard 10.4 cm up) and placed at the
barn's spot and yaw in `Data/Maps/Estate/sites.json`, so it works whether or not World Partition has
the barn loaded. The workshop keeps to the far half: the bench, tool chest, drill, shelves, compressor,
welder and blast cabinet along the far side, five lamps under its eaves beam. The yard half, where the
map's starts are and the way to the truck bay goes, is a clear box, and so is every post's pad. The
shed's actors are always loaded (not spatially), so a rerun finds and replaces them.

## On the PC

After the level builders (`Tools/ue_build_yard.py`, the estate's) and before packaging:

```
UnrealEditor-Cmd.exe G:\Dev\Dead-Iron-UE\DeadIron.uproject -ExecutePythonScript="G:\Dev\Dead-Iron-UE\Tools\shed\ue_shed.py" -unattended
```

It fetches the Poly Haven scans it needs (about 430 MB the first time, cached in `build/shed`),
imports every prop to `/Game/Shed/Props/<id>/SM_<id>` (Nanite for every opaque one; the few
torque-shed props with glass stay plain meshes), builds the materials in `/Game/Shed/Materials`,
opens each shed's level, takes out the grey boxes `layout.json` names (the Stage 0 bench, crates,
drums and posts), puts the skins on the barn's walls and roof, the pad, ramp, bank and field, places
every prop (tagged `DIShed`, static, box collision unless it's small or hangs overhead; the frame
collides by its own shape) and six warm spot lights under the lamps, and saves. It ends with
`[DeadIron] shed: PASS ...` or `[DeadIron] shed: FAILED: ...` (each problem logged above it). Run
again at will: it takes out what it placed last time first. `ue_shed.py all` re-imports every prop.

Cooking: the levels use every prop, and `Config/DefaultGame.ini` cooks `/Game/Shed` as well.

## 60 fps and z-fighting

- Small things are culled beyond 30 m (under 0.5 m) or 80 m (under 1.5 m); the scans are Nanite.
- The six shed lights are movable spots (Lumen), 1,100 cm reach, shadows on.
- The frame's columns stand 1 cm off the walls; its purlins and lips, beams and webs are kept apart
  by whole millimetres; `make_shed_models.py` proves no coplanar faces.

## The placeholder check

`Source/DeadIron/Props/DIPropCheck`: with `-DIPropCheck[=seconds]` the game waits for the level to
settle (15 s), looks at every visible static mesh and logs `DI TEST PASS props:<map>: ...` or
`DI TEST FAILED props:<map>: ...`, then quits. A mesh fails when it has no mesh, when a slot shows
the checker (no material or the engine's default), or when it's an engine basic shape still in
grey-box clothes (the basic shape material, an engine material or the Stage 0 `M_GreyBox`). Your own
body (owner-no-see) and hidden things are skipped.

`Data/Shed/placeholder_allow.json` lists the actor classes whose placeholders are known and being
replaced, with the thread that owns each (the hand tools, the engine crane, the recovery kit, the
co-op body). Those are counted and named in the PASS line, not failed. Take a class out as soon as
its real model lands. The trucks, the shed and the yard are never on it.

`Tools/shed/props_test.ps1 -Exe <exe>` opens each cooked map (Yard, Estate, Proving) in the packaged
game with the check and ends `PROPS TEST: PASS` or `PROPS TEST: FAILED: <maps>`;
`Tools/release/package.ps1` runs it after every package and fails the release on a placeholder.

## Credits

Poly Haven models and textures are CC0 (polyhaven.com); torque-shed-ue's props are the person's own.
