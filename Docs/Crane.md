# The engine crane

A folding two-tonne workshop engine crane, painted orange, on four swivel castors: two splayed legs
pinned to the base, a mast, a boom with a black extension and a bracing frame on top, a pale orange
hydraulic ram worked by a pump handle (a red release button on its grip), and a tackle hanging from
the boom's tip: swivel, chain, hook and a load-levelling bar with its crank and two lifting chains.
It replaces the engine-shape crane the workshop had (`Docs/Workshop.md`). The person's reference
pictures (watermarked renders) were only a guide to its shape; it is modelled from scratch.

## How it works in the game

| | |
|---|---|
| **Left mouse** or **E** at the crane | Take its push handle (empty hands). Walk to push it: it follows you on its castors, which swivel round to trail the way it rolls while their wheels turn. With a load it follows more slowly. |
| **Mouse wheel** up | Pump the ram's handle (a notch, a stroke). Each push down drives 20 mm of oil into the ram (about 7 cm at the hook); a stroke takes 0.8 s. About 26 strokes, 21 s, from right down to right up. |
| **Mouse wheel** down, or **Right mouse** (hold) | The release button. The ram lets back 20 mm/s empty, plus 20 mm/s a tonne (at most 35): about 26 s from the top to the bottom empty, 17 s with a 560 kg engine. The hook never drops faster than 15 cm/s. |
| **Left mouse** looking at the hook (or what hangs on it), or **H** | Hook a part's lifting eye (unbolted and clear), or unhook it: into a truck's engine bay if it's over its place, otherwise set down where it hangs. |
| **Left mouse** anywhere else, **E**, **G** or **1** | Let go (the person, 2026-11-30: one click takes, the next lets go; "make that LM Click when I am looking at it"). |

Over its rating (1000 kg with the extension out) the pump's relief valve opens: the handle goes but
nothing lifts. Every engine and gearbox is lighter. The hook goes from 24 cm (an engine on the floor)
to 2.22 m (the Colossus's engine eye is at 2.0 m); SimTest checks it reaches every truck's engine and
gearbox eye.

## The pieces

| Where | What |
|---|---|
| `Tools/crane/blender_engine_crane.py` | The model, in Blender from a script (the hand tools' toolkit, `Tools/tools/toolkit.py`). `python3.11 Tools/crane/blender_engine_crane.py [--quick] [--no-render]` with the pip `bpy` (Python 3.11). Square tubes with rounded corners and open ends, pins with heads and nuts, R-clips, a hollow extension with adjusting holes, a turned ram with a hex gland, real chain links, a forged hook with a latch, a lead-screw levelling bar, swivel castors with moulded tyres. Worn paint, chrome, zinc plate and rubber baked to one texture set a part. Stops on any z-fighting between pieces. About 40 000 triangles in all at LOD0. |
| `Data/Crane/<part>/crane_<part>_LOD0..2.glb` | The parts: `frame`, `boom`, `ramBody`, `ramRod`, `pump`, `tackle`, `castor`, `wheel`. Each with its origin on its pivot, modelled in the crane's own frame at rest (x towards the tip, z up, floor z = 0). |
| `Data/Crane/crane.json` | The pivots, the boom's travel (-15 to +60 degrees from level), the pump's stroke, castors, sizes, triangles. |
| `Source/DeadIron/Sim/Workshop/CraneRig.*` | The linkage and hydraulics in plain C++: ram length to boom angle and back, a stroke at a time, the release, the hook's place. |
| `SimTest/Crane` | Checks `crane.json` and `CraneRig` agree; the linkage (one ram length, one boom angle; the rod stays in its cylinder); pumping (strokes, time, a stroke lifts 3 to 12 cm, letting go mid-stroke, overload); releasing (slow, quicker with a load, the button wins); the hook reaches every truck's engine and gearbox. |
| `Tools/crane/ue_import_crane.py` | On the PC, imports the parts to `/Game/Workshop/Crane/SM_Crane<Part>` with their own materials (`MI_Crane<Part>`, children of the hand tools' `M_DITool`), LODs, collision (hulls for the frame; aim-only shapes for the boom, ram and pump handle) and `AxisX/Y/Z` sockets on the frame that say where the importer put Blender's axes. Ends `[DeadIron] crane PASS: 8 meshes`. |
| `Source/DeadIron/Workshop/DIEngineCrane.*` | The actor: loads the parts, turns each about its pin from the rig (on every machine, from the replicated ram length and whether the handle is pumped or the button held), rolls and swivels the castors, follows its pusher. Without the imported meshes it draws engine shapes and logs a warning (the release's prop check catches that). |
| `Source/DeadIron/Workshop/DIWorkshopHands.cpp` | The keys while pushing it (`UseCrane`), the pump's clunk each stroke. |
| `Source/DeadIron/Workshop/DICraneTest.*`, `Tools/crane_test.ps1` | The hands-off check below. |

## Checks

- CI: `SimTest/Crane` (the SimTest workflow) and `Tools/crane/check_crane.py` (the Crane workflow:
  every part's .glb carries its three maps, the paint is orange and the ram paler).
- On the PC, after the import: `powershell -ExecutionPolicy Bypass -File Tools\crane_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"`
  (or `-Game <packaged exe>`). It stands a crane on the Yard, checks it wears its model, pumps it from
  right down to right up (handle rocking, every part on its pin, hook rising 1.5 m or more), lets it down with the
  release (12 s or more), rolls it sideways (castors swivel to trail, wheels turn) and takes
  `Saved/CraneTest/crane_down.png` and `crane_up.png`. Ends `CRANE TEST: PASS` or `CRANE TEST: FAILED`.
