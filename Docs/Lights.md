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

- **Left mouse on the lamp head** (the pad's A), or **E** anywhere on it: switch it on or off. The head is
  its head and lens meshes' box, 4 cm grown (`UDIWorkLightHands::OnHead`; the person's pick, 2026-11-30).
- **Left mouse on its stand or base** (the pad's A): take hold and push it; the next click (or G, or 1) lets
  go and it stays. E switches it while you push. Your hands must be empty (the kit counts them busy while you push: no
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

## Power: the shed's sockets and the generator

The person (2026-11-29): "Can we use the generator in the game to plug a light into for working in the
field at night?"

A light shines only with power (`ADIWorkLight::IsLit`: switched on *and* powered; switched on with none,
it waits dark). Inside the shed's walls it is on the shed's sockets: `placed.json`'s `sheds` gives each
level's shed frame and inside box (`make_spots.py` writes it from `Data/Shed/layout.json`; the estate's is
the yard's shed, anchored at its barn). Anywhere else it needs a running **generator** whose lead reaches
it: `cableCm` (25 m) from the generator, at most `outlets` (4) lights a generator, the nearest running one
in reach (`DeadIronLights::Feed`). A plugged-in light draws its lead, an orange rubber `UCableComponent`
(`M_DILead`) from its foot to the generator, lying slack on the ground.

The generator is the shed's `portable_generator` prop (a Poly Haven scan), now the **Generator** upgrade
(`Data/Upgrades/upgrades.json`, £240; tagged in `layout_upgrades.json`, so a new shed doesn't have it until
it's bought, as the person's empty-shed rule wants). It is shed equipment (`Data/Gear/gear.json`: carried),
so it is picked up and put down as everything else (Docs/Gear.md). The numbers are `lights.json`'s
`power` block: 2,000 W, a 6 litre diesel tank (the jerry cans are diesel), 0.3 litres an hour idling to 0.9
at its full load, so all three lights (175 W) run about 17 hours on a tank. `Sim/Lights/Power.*` has the
rules (tested in SimTest `lights_test`).

| At the generator (keyboard, pad) | What |
|---|---|
| Interact (E; A tapped) | Start it: it is pulled over (`startSeconds`, the engine's starter sound) and then runs; again, stop it |
| Left mouse held with a jerry can in hand (A held) | Pour diesel in, `pourLps` a second, until the tank is full or the can is empty |
| Left mouse (A held), empty hands | Pick it up (the carry hands, Docs/Gear.md) |

On the pad, A is Work and Interact both: tapped at the generator it starts or stops it, held a third of
a second it picks it up. It won't start dry; it splutters and stops when the tank runs dry, and trips if
more is plugged in than it gives; everyone within 12 m is told. While it runs every machine plays Dead
Iron's engine loop on it, pitched up to a small engine's (heard to about 35 m). Its prompt says how full it
is and what it powers.

### Taking them out on a truck

- **The generator**: carried to a truck and put down at the orange square on her bed or deck. Put down
  on a truck, it rides with her (Docs/Gear.md "Riding on a truck").
- **A light**: pushed up to her bed or deck (within 1.6 m of her floor's outline, `UDICargoComponent::
  LoadPoint`, as loose parts are loaded), Pack (Q; the pad's B; or J, the loose parts' key) lifts it on:
  set on her floor in from the edge by its own size, attached to her (not welded into her physics), and
  only looked at while it rides (her body is the physics). Taken hold of there (left mouse held), it
  comes off and down onto the ground in front of you; the push ignores her for a moment while it does.

Saved with the game (section `worklights`): each light's kind, place, yaw, tilt, whether it's on and
whether it rides on a truck (put back on her if she is under it), and each generator's tank and whether
it runs.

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
- `Lights/DIWorkPower`: one per level (host-spawned, replicated): each generator's state by its actor's
  name (running, starting, tank, load), and the host's step five times a second: it plugs each light in
  (`ADIWorkLight::HostFeed`) and runs the generators. Every machine plays their engines.
- `Lights/DIWorkLightSubsystem`: the host stands each level's lights from `placed.json` on the first tick,
  spawns the level's `ADIWorkPower`, saves them, and gives every character the hands. Hands-off checks other than this one don't get the lights (they
  walk players across that floor); the help's pictures (`-DIHelpShots`) get them switched on, and the
  packaged game's prop check (`-DIPropCheck`) gets them too, so a release without their meshes fails.
- Baked maps (the map baker's): their level holds the estate's shed round the estate's yard, which
  `ADIBakedGround` carries to the map's own yard at load. `placed.json` has the same lights and shed walls for
  `/Game/Maps/Baked` (`make_spots.py` follows the shed layout's `like`), and `ADIWorkPower::CarryToYard` carries
  each light's spot and the shed's walls the same way (`Sim/Map/YardRig.h`), so they stand in the carried shed and
  its sockets work there.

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
`M_DIWorkLens`, and `M_DILead` (the leads). `Config/DefaultGame.ini` cooks `/Game/Lights`. The generator
upgrade's tag is in `Data/Upgrades/layout_upgrades.json`: `Tools/shed/ue_shed.py` must be run again (and
the estate re-baked) for the shed's generator to be tagged `DIUpgrade_generator`.

Then, on the built levels (editor) or the packaged game:

    powershell -ExecutionPolicy Bypass -File Tools\lights\worklight_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
    powershell -ExecutionPolicy Bypass -File Tools\lights\worklight_test.ps1 -Game "<packaged exe>"

It runs `-DIWorkLightTest` (`Lights/DIWorkLightTest.h`) on the Yard and the estate and ends
`WORKLIGHT TEST: PASS` or `FAILED`. Steps: `stood` (three lights with real meshes, off, upright on the
floor), `switch` (on and off through the player's hands: the lamp and the lens's glow), `tilt` (a notch,
and its stop), `push` (the trolley taken hold of and walked 3 m), `under` (the under light pushed at the
truck's side and slid under her, then lit), `fps` (all on, 60 fps or better), `power` (the generator
upgrade granted; in the shed the trolley light is on its sockets; 25 m out on open ground it is dark; the
generator stood 6 m off and started: the light plugs in, draws its lead and shines, and the generator burns
diesel), `generator` (stopped: dark; it runs dry and stops; it won't start dry; a jerry can pours in litre
for litre) and `truck` (the trolley light pushed to the truck's bed and lifted on rides with her; the
generator put down on her bed rides with her; the light taken hold of again comes down upright on the ground).

## Checks without Unreal (CI)

- **SimTest** `lights_test`: `lights.json` and `placed.json` read, the budget, pushing, tilting, sliding,
  fitting under the Ranger, each level's shed walls (every light starts on its sockets), and power: the
  generator's burn, start, pour, running dry, tripping, and which light plugs into which generator.
- **Lights** workflow: `Tools/lights/check_lights.py` (each body and head carries its three baked maps, not
  blank; the tripod reads yellow and the trolley orange; the heads and lenses sit on their pivot; the
  bodies stand on the floor) and `Tools/lights/make_spots.py --check` (no light in the truck bay, the
  starts or the way out, inside the walls, 5 cm clear of every prop on the floor, as `Data/Shed/layout.json`
  stands now; and `placed.json` up to date). A shed change that crowds the lights fails here.
