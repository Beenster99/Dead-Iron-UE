# Hand tools

The nine tools on the hot bar (`Data/Kit/items.json`) have real models: the torque wrench (kit id `spanner`), screwdriver, trolley
jack, multimeter, penetrating oil, foot pump, sandblaster, primer gun and spray gun; so does the body
filler, kept in the backpack (filling rust holes: `Docs/Condition.md`), and the body hammer and portable
ram, kept there too (dent and bend repair: `Docs/Repair.md`). They are made in
Blender from a script, the way the box trailer is (`Docs/Trailer.md`), so they can be changed and made
again without hand modelling.

| Tool | Model | LOD0 triangles | Texture |
|---|---|---|---|
| `spanner` | Digital torque wrench (since 30 Nov 2026, from the person's pictures; no maker's name): satin ratchet head with an orange direction dial and a 1/2" square drive, chrome shaft and black O-ring, red housing with a black panel (blank backlit LCD, two strips of four LEDs, red C / U / M / up / down buttons, a speaker grille), black rubber handle with red sides and end cap, 543 mm. Its `Lcd`, `LedL` and `LedR` sockets are where the game draws its reading and lights (Docs/Workshop.md "Torque") | see `tools.json` | 2048 |
| `screwdriver` | 6 mm flat blade, 150 mm shaft with a forged tip, fluted red handle with a black rubber grip | | 1024 |
| `jack` | 2-tonne trolley jack: pressed side plates, lifting arm and saddle, pump and ram, steel wheels, swivel casters, carry handle, pump handle | | 2048 |
| `multimeter` | Digital meter in a yellow rubber holster, an "Lcd" socket on its glass where the game draws the live reading (Fix/UDIFixHands; "12.6" was baked in until 1 Dec 2026), leads in COM and VΩ, probes clipped down its sides | | 1024 |
| `oilcan` | 400 ml aerosol of penetrating oil with a printed label (an invented maker, "Kintyre"), red actuator and straw | | 1024 |
| `pump` | Single-barrel foot pump: pressed base, ribbed rubber pedal, return springs, dial gauge (PSI), hose and brass chuck | | 2048 |
| `blaster` | Gravity sandblast gun: blue cast body, ribbed grit hopper with a red cap, long steel nozzle with a ceramic tip | | 1024 |
| `primerGun` | Suction-feed gun: bare cast aluminium body, a litre pot under it on a clamp yoke, primer run down its side | | 1024 |
| `sprayGun` | HVLP gravity gun: chrome body, 600 ml cup on top, blue flow knob | | 1024 |
| `filler` | 1 litre tin of two-part body filler, open, the paste level inside, a white plastic spreader across the rim; printed label | see `tools.json` | 1024 |
| `hammer` | Body hammer: a polished round crowned face and a long pick, forged steel head wedged on a hickory shaft with a rubber grip sleeve | | 1024 |
| `ram` | Portable hydraulic ram kit: an orange hand pump with its lever and release knob, a black hose with brass ferrules, the orange ram and its chrome plunger | | 2048 |
| `dispersant` | 300 ml aerosol of water dispersant (the oil can's can, in blue, with its own printed label and straw) | | 1024 |
| `torch` | Rubber-armoured inspection torch, 21 cm: ribbed grip, flared head, chrome bezel and lens, rubber switch, lanyard | | 1024 |
| `booster` | 12/24 V jump-start pack, 9 kg: yellow case on a rubber base, carry handle, printed front panel with a charge gauge and switch, heavy leads wound on end hooks with red and black clamps | | 2048 |
| `batteries` | A pair of 12 V heavy-duty truck batteries side by side: black cases and lids, cell caps, lead posts (the plus under a red cover), printed labels, rope carry handles | | 2048 |
| `plate` | 30 cm square of 1.5 mm steel sheet in mill scale, bright sheared edges, chalk marks, and a welder's magnetic sheet handle stuck on it to hold it by (welding over rust holes, Docs/Weld.md) | | 1024 |

The last five were engine boxes until 2026-11-30 (supplies and equipment the parts book delivers or the
backpack holds). Since then every kind in `Data/Kit/items.json` has a model here, or an actor that draws
it (the fluid cans and filler caps, Sim/Kit/Fluids; the hoist remote, Data/Shed/Models): `Tools/ci/check_models.py`
fails a pull request otherwise.

## Making them

`Tools/tools/blender_hand_tools.py` (with `Tools/tools/toolkit.py`) runs in Blender 4.2 or later, or with
the `bpy` module from pip on Python 3.11 (Blender doesn't need installing; that is how the cloud makes them):

    python3.11 -m venv .bpy && .bpy/bin/pip install bpy
    .bpy/bin/python Tools/tools/blender_hand_tools.py [ids...] [--quick] [--no-render]

Each tool is built at its real size in metres from turned (lathe), extruded and bevelled pieces, with
procedural materials: worn paint (bare metal through on the edges, grime in the corners), chrome and
satin steel, cast aluminium and iron, rubber, plastics, and printed labels (the oil can's label, the
meter's face and the pump's gauge, drawn by rendering text in `label_image` into `Data/Tools/Labels/`).
The pieces are joined, cleaned of slivers, triangulated and unwrapped, and every material is baked into
one texture set (base colour; roughness in G and metallic in B; a tangent-space normal map that carries
the bevels, cast pitting, knurls and orange peel). So a tool is one mesh and one material.

It writes, per tool, `Data/Tools/<id>/<id>_LOD0.glb` (textures inside, JPEG), `<id>_LOD1.glb` (half the
triangles) and `<id>_LOD2.glb` (a fifth), and `Data/Tools/tools.json` (sizes, triangles, kg). Previews
go to `Data/Tools/Previews/<id>.png` (previews and label art are remade on every run, not kept in Git). `--quick` renders the procedural look without baking or writing.

The frame: the origin is where a hand holds the tool (the grip), the working end points +x and the top
is +z (Blender's frame). No z-fighting: before the pieces are joined, `z_fighting()` looks for faces of
different pieces that share a plane and overlap, and the script stops if it finds one. Labels and
digits stand proud by at least 0.15 mm, and pieces that meet overlap in volume rather than touching face
to face.

## Into Unreal

On the PC, after the editor has the project open once:

    UnrealEditor-Cmd G:\Dev\Dead-Iron-UE\DeadIron.uproject -ExecutePythonScript="G:\Dev\Dead-Iron-UE\Tools\tools\ue_import_tools.py"

It imports each tool to `/Game/Tools/SM_<Id>` (`SM_Spanner`, `SM_Screwdriver`, `SM_Jack`, `SM_Multimeter`,
`SM_Oilcan`, `SM_Pump`, `SM_Blaster`, `SM_PrimerGun`, `SM_SprayGun`) wearing our own material on every
slot of every LOD: `MI_<Id>`, a child of `/Game/Tools/M_DITool` (colour; roughness from the ORM map's G,
metallic from its B; normal, green flipped for Unreal), with the three maps taken straight out of the
.glb into `/Game/Tools/Textures/T_<Id>_Colour`, `_ORM` and `_Normal`. (In 0.2.0 the tools used the glTF
importer's own materials and all came out white in the game.) It checks every slot wears `MI_<Id>` and
logs `<id> wears MI_<Id> on N slots`, or fails. It also adds LOD1 and LOD2 (screen sizes 0.3 and 0.1), Nanite off, simple collision (a
box for the small tools, convex hulls for the jack, pump and guns) and a `Grip` socket. It first
imports `Data/Tools/axis_probe.glb` (1 x 2 x 3 cm) to measure how the importer lays glTF's axes, and
sets the Grip socket's rotation from that, so the game never depends on the importer's frame. It ends
with `[DeadIron] tools PASS: 9 meshes`. A tool whose `tools.json` record has `sockets` (the torque wrench)
gets those too: "at" in Blender metres, "x" and "z" Blender directions, through the same measured frame.

`/Game/Tools` is in `DirectoriesToAlwaysCook` (`Config/DefaultGame.ini`), since the game loads the
meshes by path.

Checks: `Tools/tools/check_tool_textures.py` (CI, `.github/workflows/tools.yml`) makes sure every
tool's .glb carries its three maps and the colour isn't blank (the meter yellow, the screwdriver red).
On the PC the light test (`Tools/help/help_shots.ps1`, Docs/Weather.md "Light check") holds the
tools in turn and checks each one's paint shows in the picture: the sandblaster and spray gun blue,
the jack, oil can, primer gun, screwdriver and torque wrench red, the meter yellow (the foot pump is
bare metal and black, so only the import's check covers it). In 0.2.0 only the spray gun, the last
one imported, drew properly; the import now also fails if two tools share a material or colour map.

## In the game

`ADIKitItem::ModelOf(kind)` (`Source/DeadIron/Kit/DIKitItem.cpp`) loads `/Game/Tools/SM_<Kind>`; a kind
with no model keeps its placeholder shape (`ShapeOf`), so the jerry can, booster and the rest are
unchanged until they get models. A tool in hand (`UDIKitComponent::ShowHands`) puts the model's Grip
socket at `ADIKitItem::ViewOf(kind)`: low and right in your own view, pointing ahead (the jack and the
pump hang at your side); the other players see it at your hip. A tool lying in the world uses the same
mesh at its real size, with its collision, and falls and settles under physics on the host.

The shed's props (`Tools/shed`) lay one of each on the bench and the pegboard as dressing.

## Fittings

The small working parts the game used to draw from the engine's basic shapes (they were stand-ins in
`Data/Quality/standins.json`) are modelled the same way as the hand tools: real size, bevelled, period
detail, procedural materials baked to one colour / ORM / normal set on `MI_<Id>` (a child of
`M_DITool`), LOD0 to LOD2 at screen sizes 1.0 / 0.3 / 0.1, Nanite off, no collision.

| Piece (`/Game/Fittings/SM_...`) | Drawn by |
|---|---|
| `CabLamp`, `CabLampLens` (the lens keeps the game's glowing lens material) | `Vehicle/DITruckCab` |
| `PrimerLever`, `StopLever`, `WinchBox`, `WinchBoxLever` | `Fix/DIHandLevers` |
| `RampRail`, `RampHinge`, `RampToe`, `RampToePlate`, `RampSlat`, `TiltBedSection`, `RampControl` | `Haul/DITruckRamps` |
| `JackRam`, `JackSaddle` | `Workshop/DITeardownComponent` |
| `StandPin` | `Gear/DIGearSubsystem` |
| `MigTorch` | `Weld/DIWelder` |
| `AirlinePlug` | `Bench/DIAirCompressor` |
| `ClockHourHand`, `ClockMinuteHand` | `Upgrades/DIUpgradeSubsystem` |
| `ChargerClampRed`, `ChargerClampBlack` | `Charger/DIBatteryCharger` |

- **Making them:** `python3.11 Tools/fittings/blender_fittings.py [ids...] [--quick] [--previews DIR]`
  (the `bpy` wheel, about a minute a piece for the bake). It writes `Data/Fittings/<id>/<id>_LOD0..2.glb`,
  `Data/Fittings/fittings.json` (bounds, sockets, stretch axis, triangles) and a preview PNG per piece.
  It refuses a piece with z-fighting faces. Each builder's notes give its origin and axes.
- **Into Unreal (on the PC, after the hand tools' import):**
  `UnrealEditor-Cmd <full path>/DeadIron.uproject -ExecutePythonScript="<full path>/Tools/fittings/ue_import_fittings.py"`
  (the `fittings` builder in `Tools/release/builders.json` does this in a release). It adds a `Frame`
  socket on each model's origin and the record's other sockets, checks each mesh's size against its
  record, and ends `[DeadIron] fittings PASS: 22 pieces`. `/Game/Fittings` is cooked
  (`Config/DefaultGame.ini`).
- **In the game:** `Look/DIFittings` loads `SM_<Name>` by path and places a model by its `Frame` socket
  (`Put`, with an optional stretch along the model's own axes for the ramp rails, slats, toe plates and
  jack ram), so the glTF importer's axes never matter. A fitting that isn't imported is not drawn, and
  the log says once which one and which script imports it. There is no basic-shape fallback.
- **Checks:** `Tools/fittings/check_fittings.py` (CI, `tools.yml`): every LOD is there, the maps are
  baked and not blank, each .glb is the size its record says, and every fitting the code loads (and
  every socket it asks for) exists.
