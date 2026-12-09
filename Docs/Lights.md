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
| `tripod` | Twin 30 W LED floods on a T-bar, on a yellow telescopic tripod; a rocker switch box on the mast, the cable off across the floor to a site plug | 12,000 lm (6,000 a lamp), 6000 K white, cones 26/70 degrees | 15 m |
| `under` | A 1 m LED bar in an aluminium extrusion with an opal diffuser, tilting between end brackets on a low tray on four swivel castors (12 cm tall at most) | 2,400 lm, 6000 K, cones 55/80, an 86 cm long source | 4.5 m |

The numbers live in `Data/Lights/lights.json` (hand-edited): lumens, colour temperature, cones, reach,
the source's size (soft shadows; the bar's length), the head's tilt range and start, how far in front of
you a pushed light goes, how far the under light slides, whether it goes under trucks and its height.

In a game they come with the shed's "Work lights" upgrade (Docs/Upgrades.md; a hands-off test run has them from the start). All three start switched off and unplugged, in the shed, on the free floor west of the truck bay (`Data/Lights/spots.json`).

They stand on the shed's **real floor**: `ADIWorkPower::ShedFloor` traces down at `placed.json`'s `floorAt`
(a place always clear: the players' starts) from 2 m over to 15 m under where it was planned, and the
lights wait (up to 10 s) for it. Each light is then traced down from 30 cm over the floor (never from over a
bench's top) and, if its body overlaps anything there (a bench or rack bought since, another light), it
stands at the nearest clear place in rings 25 cm apart, still in the shed (`UDIWorkLightSubsystem::
ClearSpot`). 0.5.2's ordered lights stood 1.3 to 1.5 m up by the back wall: the old trace started 1.5 m over
the planned floor and caught what had been bought there.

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

## Power: a 3-pin plug, the shed's wall sockets and the generator

The person (2026-11-29): "Can we use the generator in the game to plug a light into for working in the
field at night?"; (2026-11-30, from 0.5.2): "Lights that I have ordered are in the air. The lights shouldn't
switch on or off unless they have power. Please allow them to be plugged into the wall in the shed or the
generator with a 3 pin plug".

Each light has a **lead** (`cableCm`, 25 m) ending in a **3-pin plug** (a BS 1363 13 A plug, `SM_DIPlug`).
The plug is in one of four places (`DeadIronLights::EPlugAt`, replicated on the light):

- **coiled** at the light's foot (where every light starts, and where a let-go or pulled-out plug goes);
- **in someone's hand**, the lead paid out to it from where it leaves the light (the body's `LeadOut` socket);
- **in a wall socket**: double switched sockets (`SM_DIWallSocket`, `socketOutlets` 2) on the shed's walls,
  `spots.json`'s `sockets` (four in the yard shed: two on the back wall, one on each side), carried to each
  level by `make_spots.py` into `placed.json`; mains power;
- **in the generator**: one of its `outlets` (2 on the small one, 4 on the field one), on its panel; power while it runs.
  A box trailer's workshop fit-out has its own generator (`ADIFitGenerator`, tagged `DIGenerator`, known by
  its replicated Key through `ADIWorkPower::KeyOf`); it works the same, its tank starting empty
  and its oil in (Docs/VehicleUpgrades.md, V5 part C).

A light **switches only with power** (`ADIWorkLight::HostSwitch` refuses with none, and the player is told
"no power: plug it in"), and shines only while it has it (`IsLit`). Switched on and then unplugged (or the
generator stopped), it stays switched on but dark, and lights again with power. Pushed (or the generator
carried) further than its lead reaches, the plug is **pulled out** and lies coiled again (the pusher is
told). A plug in a hand is coiled if its holder walks out of the lead's reach. Lifted onto a truck, a light's
plug comes out. `Sim/Lights/Power.*` has the rules (`Feed`, `CanPlug`, `Reaches`; SimTest `lights_test`).

| With the plug (keyboard, pad) | What |
|---|---|
| Left mouse on the plug (A), hands empty | Take it in your hand: from by the light's foot, or out of a socket or the generator |
| Holding it: left mouse on a wall socket or the generator (A) | Plug it in (a free outlet, if the lead reaches) |
| Holding it: left mouse anywhere else, G or 1 | Let it go: it coils back by the light's foot |

A coiled plug lies on the floor just clear of the light's back (where you stand to push it), not under it
(0.6.0 tucked one under its frame). Looking anywhere within 22 cm of it (`UDIWorkLightHands::
PlugGrab`) takes the look, ahead of the light's own body. Taking a plug is the one-click rule (Docs/Gear.md, carrying.md): one click takes it, the next click puts it
in (or down). The kit counts your hands busy while you hold one (`PlugBusyName`). The prompt says how much
of the lead is out.

The small generator is the shed's `small_generator` prop (our own model, `Tools/upgrades/make_upgrade_models.py`),
the **Generator** upgrade (`Data/Upgrades/upgrades.json`, £240; tagged in `layout_upgrades.json`, so a new shed
doesn't have it until it's bought, as the person's empty-shed rule wants). A bigger **field generator**
(`field_generator`, 6 kW, on two wheels, the **Field generator** upgrade, £900) carries the welder too; each
generator is a kind of `lights.json`'s `power` (the flat numbers are the small one's, `generators` the rest). The
welder plugs in as a light does, and its arc (3.5 kW) trips the small one (Docs/Weld.md). It is shed equipment
(`Data/Gear/gear.json`: carried), so it is picked up and put down as everything else (Docs/Gear.md).

They work as real ones (the person, 2026-12-03: "they need oil and petrol. They have a power button and an
electric starter button. They tend to vibrate when they are running, sometimes don't like to start first time.
They have a couple of plugs on them which can be plugged in to"):

- **Petrol and oil.** Petrol (the kit's `petrol` can) goes in its tank, engine oil (`engineOil`) in its sump;
  diesel is refused. A new one is delivered dry (tank and sump empty, switched off). It burns petrol by its load
  (small: 0.35 to 1.0 l an hour, a 6 l tank; field: 0.8 to 2.6, 25 l) and a little oil; under `oilMinL` its
  low-oil cut-out stops it, and it won't turn over until the sump is topped up.
- **Engine switch and start button.** Points on its model (`power` `points`, which the model generator reads, so
  they can't drift apart): left mouse on the switch turns it on or off (off stops it); on the start button the
  starter turns it over for `startSeconds`, and it catches with `catchCold` (cold) to `catchWarm` (warm: run in the
  last `coolSeconds`) chance, plus `catchTry` for each try before that didn't, so it always goes in a few. Dry, it
  turns over and never catches.
- **Sockets.** Its 3-pin outlets are on the panel by the switch (two on the small one, four on the field one);
  a plug goes into the next free one, at its face (`ADIWorkPower::GenOutlet`).
- **It shakes** on its feet while it runs (`ADIWorkPower::Shake`, every machine, a fraction of a millimetre and a
  degree, harder while the starter turns it over or a load comes on; what it gave last frame is taken off first,
  so it never walks), and its engine **bogs** (dips in pitch) for a moment when a load comes on.
- **Sounds**, in layers (`Data/Sounds/Workshop/gen_*.wav`, `Tools/lights/make_generator_sounds.py`): its engine's
  run (the small one's and the field one's), the frame's rattle over it, louder under load, the electric starter,
  and one-shots when it catches, doesn't, runs down and when its switch turns. Before they are imported it plays
  Dead Iron's engine loop and starter, pitched up.

| At the generator (keyboard, pad) | What |
|---|---|
| Left mouse (A) on its engine switch | Turn it on or off |
| Left mouse (A) on its start button | Turn it over: it catches, or doesn't |
| Left mouse (A) at its petrol or oil filler cap, hands empty | Take the cap off (it unscrews a turn and a half and is set down on the tank beside the petrol filler) or screw it back on (0.13.0 playtest: "caps removable for both"; `ADIWorkPower::HostCap`, drawn by `DrawCaps`, radii in lights.json `caps`; the models have only the necks) |
| Left mouse (A) held with a can of petrol or engine oil in hand | With that filler's cap off: the can tips over the neck and pours (`ADIFluidCan::HostPourAt`, as at a truck), `pourLps` a second, until full or the can is empty. Cap on: nothing goes in and the prompt says to take it off |
| Left mouse (A), empty hands, on its frame | Pick it up (the carry hands, Docs/Gear.md) |

A trailer fit-out's generator (no model of its own) starts or stops with a left click anywhere on it. Everyone
within 12 m is told when it catches, doesn't, runs dry, cuts out for low oil or trips. Its prompt says whether
it's switched on and running, its petrol, whether its oil is OK, and what it powers.

### Taking them out on a truck

- **The generator**: carried to a truck and put down at the orange square on her bed or deck. Put down
  on a truck, it rides with her (Docs/Gear.md "Riding on a truck").
- **A light**: held (one click), look into her: the orange square shows on her load floor (her bed, her
  deck, the boot of the Scout or the Wayfarer) or on her roof, and a click lifts it on there
  (`UDIWorkLightHands::ServerLoadAt`, Docs/Gear.md "In a truck and on her roof"; the person, 2026-12-01).
  Pack (Q; the pad's B; or J) still lifts it onto the floor it is pushed up against (within 1.6 m of her
  floor's outline: `ADIWorkLight::LoadSpot`, now on `FDILoadSpace`). Attached to her (not welded into her
  physics), and only looked at while it rides (her body is the physics). Taken hold of there (one click),
  it comes off and down onto the ground in front of you; the push ignores her for a moment while it does.
- **Taking hold** (0.7.1: the under light "can't be picked up, it only says it has no power", twice): the
  lamp head switches a light only when it has power; unplugged, a click anywhere on it takes hold. The
  under light is all lamp, so a click anywhere on it takes hold and E switches it.

Saved with the game (section `worklights`): each light's kind, place, yaw, tilt, whether it's on,
whether it rides on a truck (put back on her if she is under it) and where its plug is (wall socket and
outlet, or the generator by name; one in a hand is saved coiled), and each generator's tank, sump, engine switch and whether
it runs. Older saves load with the plugs coiled (and older generator lines with their sumps full).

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

## Seeing it lit

The person (0.6.0): "the light lights but we dont see a beam nor do we see the actual LED light on". Two causes,
both fixed:

- **The lens**: `M_DIWorkLens` glowed at a plain 24 emissive units, which the shed's exposure (up to 13.5 EV,
  Docs/Weather.md) shows as black. It now multiplies by `EyeAdaptationInverse`, so `Glow` is in times the
  screen's white whatever the exposure (`ADIWorkLight::GlowOn`, 4: a bright white panel with a little bloom).
- **The beam**: a spot light only shows in the air through volumetric fog, which is thin in the shed (and off on
  low settings). Each light now has a beam cone, `/Engine/BasicShapes/Cone` wearing `M_DIWorkBeam` (made by
  `ue_import_lights.py`): unlit, additive, two-sided, `Strength` (`BeamOn`, 0.09 of the screen's white, also
  exposure-independent) at the lamp, fading to nothing along its length (35% of the light's reach, at most
  `BeamMostCm` 5.2 m) and towards its edges. Shown only while lit. The spot's volumetric scattering is also
  raised to 1, so in fog the real beam shows as well.

The worklight test's `switch` step checks the lens glows and the beam shows (wearing `M_DIWorkBeam`) when on,
and both go when off.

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
    .bpy/bin/python Tools/lights/blender_work_lights.py [tripod under] [--quick] [--no-render]

Each light is three meshes in one frame (Blender's, metres; z up, the floor at 0, the beam along +x at
tilt 0): the body (baked to one texture set), the head (baked to its own; origin on the tilt pivot) and
the lens (origin on the pivot too; one plain material). It writes
`Data/Lights/<id>/<id>_{body,head}_LOD{0,1,2}.glb`, `<id>_lens.glb`, and `Data/Lights/models.json`
(pivot, beam, lead, footprint, bounds, triangles). The fittings, `plug` (a BS 1363 plug: origin on its pin
face, pins along +x, `cord_m` where the lead goes in) and `wall_socket` (a metal-clad double switched socket:
origin at its back, face +x, `outlets_m`), go to `Data/Lights/fittings/` and models.json's `fittings`. Previews go to `Data/Lights/Previews/` (not kept in Git).

## On the PC

After the hand tools' import (it reuses their `M_DITool` and axis probe):

    UnrealEditor-Cmd G:\Dev\Dead-Iron-UE\DeadIron.uproject -ExecutePythonScript="G:\Dev\Dead-Iron-UE\Tools\lights\ue_import_lights.py" -unattended

It ends `[DeadIron] lights PASS: 3 lights (...), plug and wall socket` (or FAILED). It makes `/Game/Lights/SM_<Id>Body` (convex hulls,
a `Pivot` socket and a `LeadOut` socket where its lead leaves it), `SM_DIPlug` (a `Cord` socket, no collision),
`SM_DIWallSocket` (a box, `Outlet0` and `Outlet1` sockets), `SM_<Id>Head` (a box to be looked at, a `Beam` socket), `SM_<Id>Lens` and
`M_DIWorkLens`, and `M_DILead` (the leads). `Config/DefaultGame.ini` cooks `/Game/Lights`. The generator
upgrade's tag is in `Data/Upgrades/layout_upgrades.json`: `Tools/shed/ue_shed.py` must be run again (and
the estate re-baked) for the shed's generator to be tagged `DIUpgrade_generator`.

Then, on the built levels (editor) or the packaged game:

    powershell -ExecutionPolicy Bypass -File Tools\lights\worklight_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
    powershell -ExecutionPolicy Bypass -File Tools\lights\worklight_test.ps1 -Game "<packaged exe>"

It runs `-DIWorkLightTest` (`Lights/DIWorkLightTest.h`) on the Yard and the estate and ends
`WORKLIGHT TEST: PASS` or `FAILED`. Steps: `stood` (three lights with real meshes, off, upright on the
floor, plugs coiled, the wall sockets up), `floor` (each within 5 cm of the shed's own floor), `no power`
(unplugged, a switch does nothing), `plug` (a click on the tripod's plug takes it, a click on a wall socket
plugs it in and it has power; the other two plugged in too), `switch` (on and off through the player's hands: the lamp and the lens's glow), `tilt` (a notch,
and its stop), `push` (the tripod taken hold of and walked 3 m), `under` (the under light pushed at the
truck's side and slid under her to beside the bay's inspection pit, then lit), `fps` (all on, 60 fps or better), `power` (the generator
upgrade granted; in the shed the tripod has wall power; 40 m out on open ground its plug pulls out and
it is dark and won't switch; the generator stood 6 m off and started, its plug put in: it draws its lead and
shines, and the generator burns diesel), `generator` (stopped: dark and won't switch; it runs dry and stops; it won't start dry; a jerry can pours in litre
for litre) and `truck` (the tripod pushed to the truck's bed and lifted on rides with her, unplugged; the
generator put down on her bed rides with her; the light taken hold of again comes down upright on the ground).

## Checks without Unreal (CI)

- **SimTest** `lights_test`: `lights.json` and `placed.json` read, the budget, pushing, tilting, sliding,
  fitting under the Ranger, each level's shed walls and wall sockets (inside, at hand height, every light's
  lead reaching one from where it starts), and power: the generator's burn, start, pour, running dry,
  tripping; plugs in wall sockets and the generator, two to a double socket, the generator's outlets, the
  lead's reach, pulled out past it.
- **Lights** workflow: `Tools/lights/check_lights.py` (each body and head carries its three baked maps, not
  blank; the tripod reads yellow; the heads and lenses sit on their pivot; the
  bodies stand on the floor; each lead leaves its body; the plug and wall socket are there, their size right) and `Tools/lights/make_spots.py --check` (no light in the truck bay, the
  starts or the way out, inside the walls, 5 cm clear of every prop on the floor, as `Data/Shed/layout.json`
  stands now; and `placed.json` up to date). A shed change that crowds the lights fails here.

## The tall tripod, 0.12.0 (the person's 0.11.0 list)

The wheeled flood (`trolley`) is gone: the tripod does its job. The tripod became a *mast light* (`lights.json`
`mastMinCm`..`knobCm`, `Sim/Lights/WorkLights.h` `Mast`, `Drag`, `ZoneAt`):

- **Where you look decides** (`UDIWorkLightHands::ZoneOf`): the red switch (within 10 cm of the look) switches it by a
  click; the lamps are aimed by holding left mouse on them and moving the mouse (`ADICharacter::HoldLook` gives the
  look to the hands while it is held; `ServerAim`, pan to 160 degrees each way, tilt as before); the wheel on the
  column (70 cm up and over) winds the lamps up and down (`ServerMast`, 5 cm notches, 45 cm each way); the clamp knob
  folds it (`ServerPack`); the legs, or the column, pick it up. A click on the lamps no longer switches it. E on its
  own still switches any light.
- **Two lamps**: each LED panel has its own spot light and beam cone (`lamps`, cm from the pivot), sharing the
  lumens; cones 8/64 for a soft edge, and `M_DIWorkBeam` fades its sides sooner.
- **The plug** is kept in a dummy socket on the mast (`hookCm`, the model's `hook_m`); the lead leaves the bottom
  of the switch box (`lead_m`, a metre up). Every light's lead now collides with the still world (the cable
  component's own collision, WorldStatic only), so it lies on the floor.
- **Folded** (`bPacked`): the body mesh is swapped for `SM_TripodPacked` (one piece, 1.1 x 0.46 x 0.17 m), the mast,
  head, lens, plug and lead hidden; off and unplugged. Held, it is carried `PackedCarryCm` over the floor and set
  down on what is under it; the truck square and Pack put it in a truck as any light. E stands it up (not on a truck).
- **Meshes**: `SM_TripodMast` (inner mast, knuckle, lamp cable: moved up and down with the pivot) and
  `SM_TripodPacked`, from `blender_work_lights.py` (`info["mast"]`, `info["packed"]`), imported by
  `ue_import_lights.py`. `check_lights.py` checks lights.json's lamps and hook against the model's.
- **Save**: each light's line gains `pan mast packed` (older lines still load).
- **PC**: re-run `Tools/lights/ue_import_lights.py` (new meshes, changed tripod body, softer beam material), then
  `Tools/lights/worklight_test.ps1` (new steps `mast`, `fold`; `click` is now on the red switch).
