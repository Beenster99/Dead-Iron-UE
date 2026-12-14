# A part's condition: rust, rust-through, dents and chips

Owner: the "Add rust, dents and holes" thread. Folders: `Source/DeadIron/Sim/Condition/`,
`Source/DeadIron/Condition/`, `SimTest/Condition/`, `Tools/vehicle_look/rust.hlsl`.

## Why

Dead Iron's trucks are each in their own state: one door sound, the other rotten along its bottom; rust
along the edges and seams, in the footwells, the bottom of the doors, the truck bed and the base of the
tailgate, where water lies; rusted right through where it is worst; dents from knocks with the paint
cracked off round them, rusting; bumpers, doors, the grille, bonnet and bed sides bent (the person, 28 Nov
2026). This ports Dead Iron's rules for that (reference/dead-iron-64766a9: `src/sim/rustField.ts`,
`src/sim/damage.ts`, `src/sim/restore.ts`, `src/view/truck/wreckage.ts`) and lays them onto the workshop's
part finish, so the sandblaster, primer and paint work on the same numbers.

## The rules (Sim/Condition, plain C++17, tested in SimTest/Condition)

- **The rust field** (`RustField.h`): Dead Iron's own, bit for bit: value noise (coarse and fine) plus
  how prone each point is, from its **rust box** (each surface's span across and up its panel, exported
  from Dead Iron's `rustBox` attribute as UV1 and UV2) and its height on her. Lowest at panel edges and
  seams, the lower lip of an upright panel, low on her. Dead Iron UE adds one thing: floors that hold
  water (a lying piece facing up: footwells, the bed, a tailgate's base) are prone all over and more at
  their edges. A part's **Rust** (0..1) is a cut through that field: surface rust below `BloomCut`, thick
  scale below `ThickCut`. Its **Holes** (0..1) cuts deeper: below `HoleCut` sheet metal is gone.
- **Each part its own** (`Condition.h` `Starting`): a truck's age, give or take 30 % by the part (and her
  seed), sets each part's rust and, from age 0.45, its rust-through. Only a body panel's "paint" surface
  rusts through; her frame, engine and wheels pit instead.
- **Knocks** (`Damage.h` `StepDamage`): her damage skin (Dead Iron's outline stations for each kind) is
  checked each 60 Hz host tick against the ground, trees and rocks. A point closing faster than 4 m/s is
  a hit; its share of her energy above that, less on soft ground, sets the dent's depth (Dead Iron's
  energy rule). The skin only finds hits: her handling is unchanged.
- **Dents on parts** (`DentOn`, `AddDent`): each knock is put onto the parts it reaches, in each part's own
  frame, so a door keeps its dents when it comes off. Dents close together merge; a part keeps its
  deepest 8. Each knock cracks paint off round it (**chips**: bare steel that rusts as blasted steel does,
  from 20 minutes, all rust after 4 hours).
- **An old wreck's dents** (`DealWreck`): up to 9 at age 1, dealt over outward faces, mostly bumpers and
  doors, then wings, bed sides and tailgate, then grille, bonnet and lids. Their chips long rusted.
- **Drawn dents** (`DrawnDents`, `Press`): each crumpled into a few smaller hollows and bulges, a wide one
  crushed flat-floored, and pressed into the part's triangles, cut finer where a dent reaches so even a
  big flat panel dents.
- **A dent's crease** (`CreaseOf`): every dent pushed in is folded sharp along a line, two straight runs
  with a kink (1.2 to 1.6 of its radius long, the fold 8% of its radius either side, 1.2 to 4 cm, half as
  deep again as the dent at its kink, fading to its ends), cut fine along it so it shows sharp. The paint
  cracks open along it (`CreaseAt` in Tools/vehicle_look/rust.hlsl, as wide as the chip is deep, up to
  about 2.5 cm), bare steel that flash-rusts with the chip and bleeds rust into the paint round it. Its line
  comes from the dent's place, radius and seed, not its depth, so tapping the dent out flattens the fold
  but leaves the cracked paint where it was, until it is painted over.
- **The workshop** (`Sim/Workshop/Finish.h`): `PartFinish` carries `Holes` and `Dents`. Blasting takes rust
  off and bares the chips with it; primer and paint cover the chips. Neither closes a hole nor takes out
  a dent: holes are closed by body filler (`Sim/Condition/Filler.h`) or steel plates welded over them
  (`Sim/Weld`, Docs/Weld.md), or a new panel; dents by the hammer and dolly (Docs/Repair.md).

## Her frame and load bed

Her frame ("fixed": chassis, cab floor, load bed) is worked like her shell: it has a finish, rusts and
can be blasted and painted in place (`Register::Shells`, `bFrame`; pointed at only when no part or panel
is in the way). Its painted floors are sheet metal and rust through. Dead Iron drew the Ranger's bed floor,
bed sides and tailgate as planks; the exporter makes them painted steel (the person, 28 Nov 2026: a bed
floor rusts and holes when old). The load she carries stays wood.

## The Unreal side (Source/DeadIron/Condition)

- `UDIConditionSubsystem` (host): deals each truck's condition as her teardown starts her finishes
  (`DealStart`, called from `UDITeardownComponent::HostStart`), watches every truck's `OnSimTicked` for
  knocks and puts them on her parts (`HostFinishFor`, `HostFinishChanged`). The finishes replicate as
  before, so every machine draws the same.
- `DIConditionLook::Apply` (every machine; called last by `DIWorkshopLook::Apply`): on each paint slot's
  `M_DIVehiclePaint` instance sets the part's pivot and axis swap (the field runs in her design frame, on
  across a door's edge onto her side), the rust field's cuts, `Holey`, and its four worst chips. A part
  with dents is drawn by a **dented twin**: a procedural mesh from its .glb, pressed, with the same
  materials, attached under the part's mesh, which is hidden in game. Made again only when the dents
  change; `SyncTwins` keeps its materials, overlay and custom data (mud, water) in step each frame.
- The paint material (`Tools/ue_build_workshop.py`) has `Tools/vehicle_look/rust.hlsl` pasted ahead of
  its body, reads the rust boxes from UV1 and UV2, and is **Masked**: where a hole is, nothing is drawn.
  (`Holey` is set from the slot's tag in lower case: a packaged game spells every FName the way it was first
  made, and 0.15.2 named the `paint` slots `Paint`, so no wreck showed its holes.)
  Rust and scale show only where the old paint is (the work map's `bareHere`/`primedHere`/`paintedHere`).

## Filling rust holes (Sim/Condition/Filler.h)

The person's way (28 Nov 2026): fill the hole with a mix, smooth it down, then prime with the rest of the
panel. Kept simple and hard to get wrong: the **body filler** (a tool, `filler` in Data/Kit/items.json, kept
in the backpack) held at a holed panel fills its holes (`PartFinish::Filled` 0..1, the holes closing from
their edges as the material's `OpenCut` drops below `HoleCut`), then, still held, sands the filler smooth
(`Sanded` 0..1). About 12 s and 8 s on an old wreck's worst panel. It needs clean metal (blast first) and
holes to fill; primer and paint wait until it's sanded (`FillerBeforePrimer`), then go over it with the rest
of the panel. Blasting leaves the filler in. The hands (`UDIWorkshopHands::UseFiller`) send what's held to the
host five times a second (`ServerFill`), which steps it on her finish or the loose part's, so it replicates.
The material draws the filler pale and lumpy, smooth once sanded, and hidden under primer and paint.

## Frames

Design frame: m, x right, y up, forward -z. glTF: (-x, y, -z) of it. A part's .glb is glTF less its pivot.
The imported mesh is glTF laid on Unreal's (x, z, y) in cm (or another of four swaps the workshop finds:
`DIPartShapes`, passed to the material as `GltfMap`). A lying piece's rust box is stored as `-1 - loB`
(Unreal's 16-bit UVs couldn't hold Dead Iron's `loB + 100`).

## On the PC

The parts' meshes need their three UV channels at full precision: `Tools/vehicles/ue_import_vehicles.py`
re-imports any mesh that lacks them. Then `Tools/ue_build_workshop.py` builds the new paint material.
Both ride along with the map thread's stage-end run.

## Performance

The rust field is a few dozen ALU ops a pixel on the paint slots only. A dented twin is built once per
change (at most 120 000 corners, async cooking off: it has no collision). Knocks: about 300 skin points a
truck a tick against the ground, well under a tenth of a millisecond.

## Still to come

Hammer and dolly to take dents out (thread "Build dent and bend repair"); the crunch sound of a
knock (StepDamage already returns each hit's strength); stress cracks.
