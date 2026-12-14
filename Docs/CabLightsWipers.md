# Cab lights, windscreen wipers and rain on the screen

The person, 7 Dec 2026: "Please add internal cabin lights and a switch for each vehicle. Add rain effects on the
windscreen and working windscreen wipers (add them as a new part to the catalog for each vehicle)."

## What the player gets

- **Cab light**: every truck with a seat (the Thane too) has a small square lamp under its cab roof over the
  seats, and a **CAB LIGHT** switch on its dash. Left click the switch; with the battery master switch on, the
  lamp lights the cab dimly, a little warm, and its lens glows.
- **Wipers**: every truck with a windscreen (all but the Thane) has two wipers, `wiperL` and `wiperR`, and a
  **WIPERS** switch on its dash. With the master switch on they swing to and fro (about 43 strokes a minute);
  switched off, they finish their stroke and park. A long lorry blade sweeps less far than a short one (its tip
  never goes up through the frame's top rail): 35 to 40 degrees on the Ranger, Carrier and Surveyor, 55 to 66 on
  the Scout, Drover and Colossus, 95 on the Wayfarer. The Wayfarer's pair are mirror images, each on its own side
  of her screen's centre post (until 14 Dec 2026 the right one swung through the post and looked to be inside
  the cab). Wipers are no part of her solid Chaos body (`ADITruck::IsBodyPart`): welded, each rebuilt the whole
  body's shape every frame it swung.
- **Wipers are parts**: each is held on its spindle by one nut (the torque wrench), comes off and goes back like
  any part, and is in the parts book under **Doors and glass** as "Wiper arm and blade" (short up to 45 cm, long
  over). The screen pane a wiper lies on comes out only with its wiper off ("Remove ... wiper first").
- **Rain on the screen**: out in the rain the windscreen gets wet in seconds and drops land on it (big and small);
  under a roof (the shed, a bridge) it dries off in a couple of minutes. Each wiper sweeps a clean fan that fills
  with drops again, faster the harder it rains and the faster the truck goes. A wiper taken off clears nothing.

## How it works

| Piece | Where |
|---|---|
| Wiper models and data | `Tools/vehicles/wipers.py` (CI `--check`). It takes each wiper the rebuilt trucks' Blender scripts parked on the screen out of the screen frame's mesh (`Data/Vehicles/<kind>/parts/screenFrame.glb`, the Colossus's `screen.glb`) and makes it a part of its own, its origin at the spindle: `Data/Vehicles/_wipers/wiper_<kind>_<L|R>.glb`, copied to `parts/wiperL.glb` / `wiperR.glb` in both looks. Today's look (Dead Iron's export) drew boxes for wipers in its screen frame: those come out too. `Data/Vehicles/_wipers/wipers.json`: each wiper's spindle, axis, parked way, reach, where its blade starts, how far it swings and its stroke time. It also writes the places in both vehicle.json files and the parts book's family and slots. If a truck's Blender script is run again it bakes its wipers back into the frame: run `wipers.py` again. |
| Rebuild check | `Data/Vehicles/fleet_changes.json` allows the new parts and the frames' smaller outline and box. |
| Cab light place | `Tools/vehicles/cab_lights.py` (CI `--check`) looks straight up from between the two eyes (`cabs.json`) through every part of each look and hangs the lamp under what it meets: `Data/Vehicles/cab_lights.json` (the Thane's under the hull's plate over the driver's knees). |
| Switches | `Data/Vehicles/cabs.json` controls `cabLight` (every cab) and `wipers` (cabs with a windscreen), on the dash's switch row. `FDITruckControls::bCabLight`, `bWipers` (replicated with the rest); `ADITruck::PressCabControl` throws them; `Sim/Dash/CabGrip` makes them click switches. They are drawn by the trucks' own levers `lever_cabLight` and `lever_wipers` (`vehicle.json`, `ADITruck::DrawLevers`): the moving switch in each cab's interior, a pull knob for the Ranger's wipers. `DITruckCab` used to draw a second plate and toggle there from basic shapes; that copy is gone. |
| In the game | `Source/DeadIron/Vehicle/DITruckCab` (on every truck, every machine): the lamp (the modelled `SM_CabLamp` and its lens `SM_CabLampLens`, Docs/Tools.md "Fittings"; a point light, 10 lumens at 4,000 K, with shadows: a 5 W bulb as the eye sees it) and its lens's `Lit`, the wipers' swing (each part turned about its spindle from parked), and the rain parameters on each screen pane's glass instance. |
| Plain C++ | `Source/DeadIron/Sim/Vehicle/CabKit` (reading the files, the stroke, the motor that parks itself, how wet the screen is, how fast drops come back). Tested by `SimTest/CabLights`. |
| The look | `Tools/vehicle_look/screen_rain.hlsl`, a custom node in `M_DIVehicle_Glass` (`Tools/ue_build_vehicle_materials.py`): drops on the glass's plane, each landing a while after a blade last went over its spot, tilting the glass's normal and a little more opaque (`SCREEN_DROP_OPACITY` 0.12). Parameters per pane instance: `ScreenRain`, `ScreenFill`, `Wipe0P/D/S/C`, `Wipe1P/D/S/C` (see the file's header). With `ScreenRain` 0 the glass is as before. |

## On the PC

Run the vehicle imports (both looks: new `wiperL`/`wiperR` meshes, smaller screen frames) and
`Tools/ue_build_vehicle_materials.py` (the glass material's new node). The builders do this when their inputs
change (`Tools/release/builders.json`).

## Not checked without the game

How the drops look in Unreal's lighting, the lamp's brightness in a dark cab, and the wipers' swing on each
truck (worked out from the models; CI checks the data, not the picture).
