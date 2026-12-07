# The box trailer

Owner: the "Build box trailer for the cars" thread. Folders: `Tools/vehicles/blender/`, `Data/Vehicles/boxtrailer/`,
`Data/Sim/Vehicles/boxtrailer.json`, `Source/DeadIron/Sim/Vehicle/Hitch.*`, `SimTest/Trailer/`, `Source/DeadIron/Trailer/`.

The Kilbrannan box trailer: a small two-axle box trailer for the cars (and any truck with a tow hook), to
carry the kit across the map. An olive steel box with pressed ribs on a black ladder chassis, barn doors
at the back, an A-frame drawbar with a ball coupling and a jockey wheel, tandem 10-inch wheels on leaf
springs, and her mudguards and lamps. 600 kg empty, takes 1200 kg.

## The model

`Tools/vehicles/blender/box_trailer.py` builds her in Blender (Python's `bpy` module, no Blender needed)
in Dead Iron's own style: flat boxy panels, flush faces 2 mm apart, box UVs at 1 m a unit, the darker
inner panels in vertex colours. It writes what the other kinds have (Docs/VEHICLES.md):
`Data/Vehicles/boxtrailer/vehicle.json`, `parts/<part>.glb` (one mesh per part, its origin at its pivot)
and `boxtrailer_assembled.glb`, and lists her in `Data/Vehicles/index.json`. It checks her for z-fighting
as the exporter does (same-facing faces of different pieces on one plane overlapping 1 cm² or more) and
fails if any is found. 25 pieces, 13,784 triangles.

```
python3 -m venv <env> && <env>/bin/pip install bpy==5.0.1    (Python 3.11)
<env>/bin/python Tools/vehicles/blender/box_trailer.py [--render <png>]
```

`--render` also draws her from behind, with her doors open, and from the front (Cycles, `_rear`, `_open`,
`_front`).

| Part | What | Fixing |
|---|---|---|
| `shell` | Her chassis rails, cross members, corner posts, headers, sill and light bar (never comes off) | |
| `floor` | Her plywood floor on a steel frame | bolts |
| `sideL`, `sideR`, `front`, `roof` | The box's ribbed panels | bolts |
| `doorL`, `doorR` | The barn doors, hinged at her corners, open 250° flat against her sides | bolts |
| `wingL`, `wingR` | Mudguards over each pair of wheels | bolts |
| `lampL`, `lampR` | Rear lamp clusters | screws |
| `drawbar` | The A-frame | bolts |
| `hitch` | The coupling head | bolts |
| `jockey` | The jockey wheel on its clamp | one bolt (the clamp; it was by hand until 0.5.0, when a hand at her drawbar took it off) |
| `wheel0..3`, `axle0/1`, `spring0..3` | Running gear | |

The slots are the vehicles' surface tags (`paint`, `paint_frame`, `paint_trim`, `raw_steel`,
`black_metal`, `rubber`, `wood`, `lamp_red`, `lamp_amber`), so the vehicle paint material, blasting,
priming and spraying act on her as on every truck, and the teardown strips her part by part.

The rebuilt look (Docs/VehicleRebuild.md) is in `Data/VehiclesRebuild/boxtrailer`, made by `Tools/vehicles/rebuild/blender/boxtrailer.py` from these meshes: same parts, pivots and fixings, with round wheels, lamp lenses with chrome rims, marker lamps, rivets and mud flaps.

## Towing (the sim)

`Sim/Vehicle/Hitch.h` is Dead Iron's drawbar trailer (vehicle.ts `DRAWBAR`, simulation.ts's `TRAILERS`
loop) ported, with a ball coupling added for her: a stiff spring and damper holding her coupling head on
the towing truck's ball (her `towPoints.rear`) in all three directions, free to turn any way. Her tuning is
the `trailer` block of `Data/Sim/Vehicles/boxtrailer.json`.

- **Coupling by nearness**, as Dead Iron's: back a truck's tow hook to within 0.5 m of her head (and
  0.75 m of its height) at a walk (1 m/s or less) and she couples; the head slides home at 0.5 m/s, so
  there is no jolt. By hand (J at the coupling) she couples to the hook in reach or lets go.
- **Let go**, she stands on her jockey wheel with her handbrake on, and won't couple again until the
  truck has drawn 0.8 m off. Coupled, her jockey wheel is wound up 15 cm.
- **Her brakes** are the towing truck's (pedal and handbrake), her overrun brakes.
- **Her drawbar or coupling off** (the teardown) and she can't couple, and lets go if she was.
- **Stepping**: a truck and the trailer she tows step together, small step by small step, both forces
  worked out from where both are before either moves (`HitchStepOrder`). Worked out each in her own turn,
  the second sees the first a step further on, the gap reads as a pull, and the pair speed each other up
  without end.

Any kind with `towPoints.rear` tows her: the Scout and the Wayfarer (the cars), and the trucks. The
Ranger's hook is higher than her ball, so she rides a little nose up behind it.

`SimTest/Trailer` checks it: she stands on her jockey wheel; a Scout backs up and she couples; she follows
at 17 km/h with her head on the ball; round a tight bend; up through the gears to 65 km/h; a lane change;
braking; let go and coupled again; no coupling with her drawbar off; behind the Ranger; and every part off
and on again.

## In Unreal

- `UDITruckSubsystem` steps the hitches with the trucks on the host (`HitchTick`, `HitchForces`), so it
  works the same in co-op. A trailer has no seat (`ADITruck::Board` refuses).
- `UDITrailerSubsystem` gives every trailer a `UDITrailerComponent` and every player a `UDITrailerHands`,
  The box trailer is ordered at the shed's noticeboard (Docs/Shed.md "The noticeboard"): the yard starts
  empty. `StandBehind` (1.5 m behind a truck, or 4 m beside it when a wall is behind it) is still there for
  `DI.SpawnTrailer [kind]`, which stands one behind the truck you drive or look at.
- `UDITrailerComponent` (replicated): which truck tows her, her jockey wheel drawn wound up, and her load.
- **Her load**: things of the kit (jerry cans, the booster, the batteries, planks, the shovel...) carried
  to her open rear doors go in with **J**, each in the next free place on her floor from the front and her
  middle out, fitted to her (they ride with her). **J** with empty hands takes out the one nearest the
  doors. Their weight is on her where they lie (`TruckState.Cargo`, `CargoAt`), so a laden trailer is
  heavier to pull, stop and turn. She takes 1200 kg. Her doors open as any truck's panels do (the
  workshop's hands).
- **Workshop parts** (a wheel, a door, a starter off a truck) go in with **J** at her open doors too, laid
  where they fit and stacked once her floor is full (Docs/Cargo.md); taken out by picking them up. Kit and
  parts share her floor and her 1200 kg.

- **By hand at her drawbar** (0.5.0, the person: "i wanted to push the trailer"): standing alone, the
  Work key clicked at her coupling with empty hands (clicked again to let go, as everything carried is) (`UDITrailerHands`, claiming the click ahead of the
  workshop) takes her (`UDITrailerComponent::HostHold`, replicated `Holder`). The host sets
  `HitchState.Hand` and `HandAt` (90 cm ahead of the holder) each tick; `HitchForces` draws her head
  across the ground to it with a soft spring and damper capped at `handMost` (900 N), and holds her
  nose up (up to `handLift`) if her jockey wheel is off. Her handbrake is off while held and goes back
  on when let go (`HitchTick`). `SimTest/Trailer` "Pushed and pulled about by hand"; the hands-off
  `-DIBayTest` steps `bay:trailer` and `bay:trailer-let`.

## Into Unreal (on the PC)

With the other kinds: `ue_import_vehicles.py boxtrailer` imports her parts to `/Game/Vehicles/Boxtrailer/`
(it reads `Data/Vehicles/index.json`). Until then she is drawn as a box on four wheels.

## Not done yet

- Her lamps follow the towing truck's (Vehicle/DITruckLamps); there is no plug to fit by hand.
- No sounds of her own yet (the coupling's clunk is the sim's `EvClunk`, for the sound thread to use).
