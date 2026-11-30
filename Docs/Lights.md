# Portable work lights

Owner: the work lights thread ("Add portable work lights"). Folders: `Tools/lights/`, `Data/Lights/`,
`Source/DeadIron/Lights/`, `Source/DeadIron/Sim/Lights/`, `SimTest/Lights/`, `.github/workflows/lights.yml`.
Player side: help topic `work-lights`.

The person (2026-11-28): "a couple of portable working lights which can be moved about to help with
working late, also one which can be slid under the vehicle. These can be pushed about the shed and turned
on and off."

## The lights

| Kind | What | Light | Reach |
|---|---|---|---|
| `tripod` | Twin 30 W LED floods on a T-bar, on a yellow telescopic tripod; a rocker switch box on the mast, the cable off across the floor to a site plug | 5,000 lm, 5000 K, cones 32/58 degrees | 15 m |
| `trolley` | A 100 W LED flood in a yoke on a two-wheeled orange stand with rubber feet, a push handle and a red cable reel | 8,000 lm, 4800 K, cones 30/55 | 18 m |
| `under` | A 1 m LED bar in an aluminium extrusion with an opal diffuser, tilting between end brackets on a low tray on four swivel castors (12 cm tall at most) | 1,200 lm, 5500 K, cones 55/80, an 86 cm long source | 4.5 m |

The numbers live in `Data/Lights/lights.json` (hand-edited): lumens, colour temperature, cones, reach,
the source's size (soft shadows; the bar's length), the head's tilt range and start, how far in front of
you a pushed light goes, how far the under light slides, whether it goes under trucks and its height.

In a game they come with the shed's "Work lights" upgrade (Docs/Upgrades.md; a hands-off test run has them from the start). All three start switched off, in the shed, on the free floor west of the truck bay (`Data/Lights/spots.json`).

## Using them (in the game)

Look at a light (within 2.8 m) and the prompt above the hot bar says what you can do:

- **Interact** (E; the pad's A tapped): switch it on or off.
- **Left mouse held** (the pad's A held a third of a second, as A is Interact too): push it; let go of the
  button (or G, or 1) and it stays. Your hands must be empty (the kit counts them busy while you push: no
  tool can be taken). As all the shed's equipment (Docs/Gear.md; the person, 2026-11-29).
- **Mouse wheel** (the pad's D-pad right or left): tilt the lamp a notch (5 degrees; the under light 10). While pushing,
  the wheel pushes it further out or nearer instead (20 cm a notch: the stands 0.6 to 2.5 m from you, the under light 0.5 to 2.6 m).

A pushed light rolls to stay in front of you, turned your way, on the floor (traced each frame), and its
body's box is swept against walls, props and trucks lifted 4 cm off the floor (0.3.0 swept the body along
the floor it touched, so it turned but never moved); it lets go by itself if it's held back more than 1.6 m
for over a second (you walked on past something it caught on), or if you get in a truck. The under light
passes under trucks and over feet. One person pushes a light at a time. Nothing here is a console
command or a switch: it's all on the Interact key and the wheel, rebindable in Settings.

The shed's own wall switch (Docs/Shed.md) works the shed's lamps only; each work light has its own.

## How it's built

- `Sim/Lights/WorkLights.*` (plain C++, tested in `SimTest/Lights`): reads `lights.json` and `placed.json`,
  the 60 fps budget, and the rules of pushing (`HeldAt`, `Follow`), tilting and sliding, and fitting under a truck.
- `Lights/DIWorkLight`: one light (host-owned, replicated: on, tilt, who pushes, how far out). Its body
  mesh is the root (it collides and is what a push sweeps); the head hangs on a `Pivot` scene component
  placed at the body mesh's `Pivot` socket, and tilts in a `Tilter` under it; the lens and the spot light
  ride on the head. The lens wears a dynamic instance of `M_DIWorkLens` whose `Glow` goes to 24 when on.
- `Lights/DIWorkLightHands`: each player's hands at the lights (owner's machine: what you look at, the
  prompt, the tap and hold; host: checks you're within 4.5 m and does it). It claims the look through the
  kit's `ClaimAim` as `worklight`, so the nearer of a light, the noticeboard, the wall switch, a truck's
  part or a thing of the kit wins.
- `Lights/DIWorkLightSubsystem`: the host stands each level's lights from `placed.json` on the first tick
  and gives every character the hands. Hands-off checks other than this one don't get the lights (they
  walk players across that floor); the help's pictures (`-DIHelpShots`) get them switched on, and the
  packaged game's prop check (`-DIPropCheck`) gets them too, so a release without their meshes fails.

## Keeping 60 fps

Each light is a movable spot light lit by Lumen, casting shadows. That is the cost to watch, so:

- at most three lights cast shadows, none reaches further than 20 m, none is over 12,000 lm
  (`DeadIronLights::Budget`, checked in SimTest against `lights.json`);
- each lamp's reach is its attenuation radius (15, 18 and 4.5 m), which bounds its shadow pass;
  volumetric fog scattering is low (0.25) and casts no volumetric shadow; it doesn't light translucency;
  it fades out beyond 60 m;
- the meshes are a few thousand triangles with two LODs each (no Nanite; held close); the lens is 12 to
  24 triangles.

The hands-off check measures the frame rate with all three on, looking at the truck, and fails under
60 fps; it logs the cost against all three off.

## No z-fighting

The Blender script refuses to write a light whose pieces have two faces in one plane (`toolkit.z_fighting`,
as the hand tools). The lens sits half a millimetre in front of the reflector behind it and a few
millimetres behind the bezel's front. Cables lying on the floor are flattened 0.3 mm above it, and the
light stands 5 mm over the floor in the game (`ADIWorkLight::FloorLift`), so nothing shares the floor's plane.

## Models

`Tools/lights/blender_work_lights.py` (with the hand tools' `Tools/tools/toolkit.py`) runs in Blender 4.2
or later, or with the `bpy` module from pip on Python 3.11, as the hand tools do:

    python3.11 -m venv .bpy && .bpy/bin/pip install bpy
    .bpy/bin/python Tools/lights/blender_work_lights.py [tripod trolley under] [--quick] [--no-render]

Each light is three meshes in one frame (Blender's, metres; z up, the floor at 0, the beam along +x at
tilt 0): the body (baked to one texture set), the head (baked to its own; origin on the tilt pivot) and
the lens (origin on the pivot too; one plain material). It writes
`Data/Lights/<id>/<id>_{body,head}_LOD{0,1,2}.glb`, `<id>_lens.glb`, and `Data/Lights/models.json`
(pivot, beam, footprint, bounds, triangles). Previews go to `Data/Lights/Previews/` (not kept in Git).

## On the PC

After the hand tools' import (it reuses their `M_DITool` and axis probe):

    UnrealEditor-Cmd G:\Dev\Dead-Iron-UE\DeadIron.uproject -ExecutePythonScript="G:\Dev\Dead-Iron-UE\Tools\lights\ue_import_lights.py" -unattended

It ends `[DeadIron] lights PASS: 3 lights` (or FAILED). It makes `/Game/Lights/SM_<Id>Body` (convex hulls,
a `Pivot` socket), `SM_<Id>Head` (a box to be looked at, a `Beam` socket), `SM_<Id>Lens` and
`M_DIWorkLens`. `Config/DefaultGame.ini` cooks `/Game/Lights`.

Then, on the built levels (editor) or the packaged game:

    powershell -ExecutionPolicy Bypass -File Tools\lights\worklight_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
    powershell -ExecutionPolicy Bypass -File Tools\lights\worklight_test.ps1 -Game "<packaged exe>"

It runs `-DIWorkLightTest` (`Lights/DIWorkLightTest.h`) on the Yard and the estate and ends
`WORKLIGHT TEST: PASS` or `FAILED`. Steps: `stood` (three lights with real meshes, off, upright on the
floor), `switch` (on and off through the player's hands: the lamp and the lens's glow), `tilt` (a notch,
and its stop), `push` (the trolley taken hold of and walked 3 m), `under` (the under light pushed at the
truck's side and slid under her, then lit), `fps` (all on, 60 fps or better).

## Checks without Unreal (CI)

- **SimTest** `lights_test`: `lights.json` and `placed.json` read, the budget, pushing, tilting, sliding,
  fitting under the Ranger.
- **Lights** workflow: `Tools/lights/check_lights.py` (each body and head carries its three baked maps, not
  blank; the tripod reads yellow and the trolley orange; the heads and lenses sit on their pivot; the
  bodies stand on the floor) and `Tools/lights/make_spots.py --check` (no light in the truck bay, the
  starts or the way out, inside the walls, 5 cm clear of every prop on the floor, as `Data/Shed/layout.json`
  stands now; and `placed.json` up to date). A shed change that crowds the lights fails here.
