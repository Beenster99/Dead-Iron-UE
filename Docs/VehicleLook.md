# The trucks' looks: bare surfaces and tyre squash

Owner: the "Add vehicle materials and tyre squash" thread. Folders: `Tools/vehicle_look/` (the shaders),
`Tools/ue_build_vehicle_materials.py` (builds the materials in the editor), `Source/DeadIron/Sim/VehicleLook/`
(plain C++: how far a tyre squashes), `SimTest/VehicleLook/`. The truck draws the squash in
`Source/DeadIron/Vehicle/DITruck.cpp` (truck sim's area); the paint's own normal detail is in
`Tools/ue_build_workshop.py` (the workshop's).

## What it does

Dead Iron's trucks are built from code, so their parts come with no textures: each part's `.glb` has one
material slot per surface tag (`Docs/VEHICLES.md`) with a flat colour, metalness and roughness, and UVs
that are a plain box projection. The painted slots (`paint`, `paint_frame`, `paint_engine`, `paint_trim`)
are drawn by the workshop's procedural `M_DIVehiclePaint` (rust, grime, blasted steel, primer, patchy coats;
`Docs/Workshop.md`). This area does the rest:

- **Bare surfaces.** One procedural PBR material per kind of surface, `/Game/Vehicles/Materials/M_DIVehicle_<Kind>`,
  all from one shader, `Tools/vehicle_look/bare.hlsl`. No texture data at all: everything is noise laid in
  the part's own frame (LocalPosition, cm), so it needs no UVs, stays put on a part that moves, and a loose
  part looks the same as when it was on her. Each has a bent normal for its detail (worked out in the part's
  frame and sent to the world; the materials use a world-space normal), and detail finer than a couple of
  pixels fades out so nothing shimmers at a distance. Dust settles on what faces up.

  | Kind | Tags | Look |
  |---|---|---|
  | Steel | `raw_steel` | mill scale's cloudy tint, fine scratches breaking up the sheen, casting pits, a bloom of surface rust |
  | BlackMetal | `black_metal` | blacked or enamelled iron: orange-peel skin, uneven sheen, a little chalky with weather |
  | Brass | `brass` | tarnished brown-green in patches, bright where rubbed |
  | Rubber | `rubber` | never quite black, a brownish perished bloom, matt, a fine bumpy skin; **and the tyre squash** |
  | Canvas | `canvas` | a plain weave (3.2 mm threads) on whichever face of the part's box it faces most, soft creases, stains |
  | Wood | `wood` | planks along her length with warped grain, weathered silver-grey, dark seams every 14 cm |
  | Glass | `glass` | translucent (surface lighting, two sided), clear: a dark smooth body (a tenth of its tint), opacity the .glb's 0.35 x `GLASS_ALPHA` 0.3 (about 0.1 a face), a few thin patches of road film (at most 0.4), the old glass's faint waviness. The shed's and estate's glass masters (`M_PropGlass`, `M_EnvGlass`) likewise darken their tint by `GLASS_BODY` 0.25 and thin their opacity by `GLASS_SEE` 0.45 |
  | Lens | `lamp_lens`, `lamp_red`, `lamp_amber` | pressed block-pattern glass (vertical flutes, cross bars), deep and glossy; `Lit` makes it glow its colour |

  Each part keeps Dead Iron's own shade: the script makes an instance,
  `/Game/Vehicles/Materials/Bare/MI_DIBare_<tag>_<hash>`, for each colour, metalness and roughness a tag has on
  some part's `.glb` (about 150 in all, sharing eight shaders), and puts it on that slot of each part mesh.
  Parameters on every instance: `Color`, `Metallic`, `Roughness`, `Dust` (0..1), `Lit` (lenses), `Opacity` (glass).

  The paint slots get an instance too, `/Game/Vehicles/Materials/Bare/MI_DIPaint_<tag>_<hash>`, of the workshop's
  `M_DIVehiclePaint` in the part's own colour (the workshop swaps in its own per part as it paints). Interchange's
  per-part paint materials don't survive the import moving the meshes, and a mesh left pointing at them was a load
  error in the game (181 of them on the first PC run). So run `ue_build_workshop.py` before this script; both now
  rebuild their materials in place, so either can be run again on its own.

- **Tyre squash.** The truck sim already knows each tyre's pressure (`WheelState.Pressure`: leaks, the foot
  pump, the central tyre inflation) and the load on it (`WheelState.Load`), and already stands a soft tyre
  lower on its rim by `Tyre.FlatDrop * (1 - Pressure)`. Until now the wheel was drawn as a rigid model, so a
  soft tyre's tread sank that far into the ground. Now:
  - `DeadIronLook::Squash` (`Sim/VehicleLook/TyreSquash.h`) turns pressure and load into **Flat** (the sim's own
    drop, already in its hub height), **Sag** (the rest of its real deflection; only the drawing lowers the hub
    by it, the sim's spring is untouched) and **Bulge** (each lower sidewall's push outward).
  - The deflection is a real tyre's (15 Dec 2026, the foot pump thread): load over stiffness, the stiffness
    the air's (in proportion to its pressure) plus the casing's own (12% of it at road pressure, there with no
    air). It is set so that at road pressure under her own share of her weight a tyre gives 13% of its section
    height (the tyre makers' design point), twice the load gives twice as much, let down to 30% it gives about
    2.9 times as much, and it never goes further than onto its rim (90% of the section height). The sim's own
    drop is always drawn in full (16 Dec 2026: an old 30%-of-radius limit drew the small trucks' flat tyres
    3 cm into the ground). The section height is `SectionOf`: 0.9 of the width, at most 45% of the radius.
    The bulge each side is the width times (0.122 x + 0.08 x^2) times (1 + 1.6 (1 - pressure share)), x the
    deflection's share of the section height, at most 22% of the width: a few % wider at the design point, and
    the softer the air the slacker the wall balloons (16 Dec 2026, the person: more bulge half down). Half down
    the Scout's walls stand out about 3 cm, flat about 5.7. `ADITruck` reads the pressure back from the drawn
    Flat (`PressureOf`).
  - The host puts Flat and Sag in her replicated snapshot, as whole millimetres a byte each per wheel, so every
    player draws the same squash (a client interpolates them like the springs).
  - `ADITruck` lowers each drawn hub by Sag and hands the tyre's shader, through the wheel mesh's **custom
    primitive data**, her down and the wheel's axle (world, unit), the radius, half the width, the deflection
    (Flat + Sag) and the bulge. Her `Wheels()` feet are now where the squashed tread meets the ground.
  - The rubber material's World Position Offset (`Tools/vehicle_look/tyre_squash.hlsl`) gives the tyre the way a
    real one gives (16 Dec 2026, the person: a let-down tyre "just sinks into the ground"): the tread band is
    pushed up towards the hub along each spoke, keeping its lugs and thickness, so its face lies on the ground
    over the patch; the sidewall between band and bead is shortened by as much and folds outward, most at mid
    wall; only near the rim does the band itself crush. The bead (inner 55% of the radius) and everything above
    the hub stay put. Every spoke's map is increasing, so nothing folds and no two faces meet in the depth buffer. Any other rubber (a hose, a pedal, a loose
    wheel) has no data set, so it doesn't move. It costs a few dozen instructions on the tyre's vertices only,
    and nothing per pixel.

  (Custom primitive data 10-24 on every part mesh are the wetness thread's: the wet line, washing and mud, `Docs/Wet.md`.)
  The custom primitive data, per wheel mesh: 0-3 `TyreDown` (xyz her down, w radius cm), 4-7 `TyreAxle` (xyz the
  axle, w half width cm), 8 `TyreDefl` (cm), 9 `TyreBulge` (cm).

| Case | Flat | Sag | Bulge | Contact patch |
|---|---|---|---|---|
| Ranger (0.61 m), road pressure, at rest | 0 | 36 mm | 6 mm | about 40 cm |
| Ranger, road pressure, heavy (2.2 x its share) | 0 | 79 mm | 15 mm | about 55 cm |
| Ranger, let down for mud (40%) | 90 mm | 0 | 33 mm | about 56 cm |
| Ranger, flat on the rim | 150 mm | 97 mm | 79 mm | about 79 cm |
| Scout (0.4 m), road pressure, at rest | 0 | 23 mm | 5 mm | about 24 cm |
| Scout, half down | 75 mm | 0 | 30 mm | about 39 cm |
| Scout, flat on the rim | 150 mm | 12 mm | 57 mm | about 51 cm |

- **The paint's surface.** `M_DIVehiclePaint` (the workshop's, `Tools/ue_build_workshop.py`) now also bends its
  normal (world space, from a third run of its custom node): pressed steel's long ripple (about 30 cm waves, a
  millimetre deep), the paint's orange peel (less on primer, none on bare steel), blasted steel's tooth, and
  rust's pitted scale where it has rusted; grime fills the fine detail in. Only the normal changes: the paint's
  colours, rust, primer and the spray coat over it are as before, still one surface.

## Building it (on the PC)

After `Tools/vehicles/ue_import_vehicles.py` (and after any re-import), in the editor or with
`UnrealEditor-Cmd.exe <full path>\DeadIron.uproject -ExecutePythonScript="<full path>\Tools\ue_build_vehicle_materials.py" -unattended`.
It rebuilds the eight materials in place (so what uses them keeps pointing at them), makes the instances, and
dresses the part meshes. Its last log line is `[DeadIron] vehicle look: DI LOOK DONE: 8 materials, N instances,
N slots on N part meshes`. Shader errors show as `LogMaterial` / `LogShaderCompilers` errors naming
`M_DIVehicle_<Kind>`.

## Tests (no Unreal)

`SimTest/VehicleLook` (`vehicle_look_test`) compiles both shaders as C++ (`hlsl_shim.h`: so keep to one-component
swizzles and the intrinsics the shim has) and runs them:

- the squash rules: round when unloaded, the sim's FlatDrop when flat, more squash with less air and more load,
  the limits, millimetres in a byte;
- the tyre shader on the Ranger's and the Scout's real tyres (`Data/Vehicles/<kind>/parts/wheel0.glb`) in five
  cases, rolled to different angles: the tread reaches the ground within a millimetre and never goes through it,
  the top half and the bead don't move, the bulge is what was asked (flat: all 15 cm drawn, walls out by cm), **no face turns over** (no folds, nothing to fight in depth), and
  the contact patch is about the tyre's chord on the ground; with nothing set, nothing moves;
- the bare shader, every kind, over 400 points, normals and pixel sizes: all outputs finite and in range, the
  bent normal a unit facing out, roughness that varies over the part, and a lens that glows only when lit.

## Still to check on the PC

- The eight materials and the paint compile in UE 5.8 (custom nodes, the world-space normal, the custom primitive data).
- The tyres flatten at the bottom on the ground, not sideways: if they squash the wrong way, the down or axle
  vectors are off (they are set in `ADITruck::Draw` from her rotation and the steer).
- Frame rate stays at 60 or better with a few trucks in view.
