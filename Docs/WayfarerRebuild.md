# The Kintail Wayfarer rebuilt (vehicle rebuild, stage B3)

Built the Scout pilot's way (Docs/ScoutRebuild.md, Docs/VehicleRebuild.md), to the bar the person raised on
2 Dec 2026 17:49 UK: more detail everywhere and clearly different materials, in the same raw industrial style
(flat plate, hard edges, round only where the real part is round, nothing hanging in the air, rectangular mirrors).

    python3 Tools/vehicles/rebuild/blender/wayfarer.py [--only a,b]   # pip bpy 5.3: Data/Vehicles/wayfarer/parts
    python3 Tools/vehicles/rebuild/wayfarer_roof.py [--check]         # roof upgrades, points, changes.json, vehicle.json
    python3 Tools/vehicles/rebuild/check_rebuild.py --kind wayfarer

`blender/wayfarer.py` uses the shared kits: `kit_shapes.py` (solids), `kit_vehicle.py` (truck helpers, #471),
`kit_running.py` (the round wheel, Carrier thread). New surface tags on rebuilt parts (chrome, rubber, black
metal, bare steel, amber and red lenses) come in through changes.json `addSurfaces` (#476).

## The roof and the driver

`raise_cab.py` (#271) had lifted everything over 1.50 m by 11 cm. The rebuilt Wayfarer is back at Dead Iron's
height: a pressed roof (top 1.82 m) with its four hoops and two rails (top 1.873 m, the roof fitting point) on
saddles bolted to the top and clamps over the gutters, with tie-down posts at every hoop. The roof upgrades come
down onto the hoops; the gauges and heater hang under the new roof's inside.

The player is the smaller one (BodyScale 0.93). The front seats are new: canvas pleated cushions on tube frames,
the cushion top at 0.95 m (Dead Iron's about 1.01), on seat boxes deep enough to carry the backs. Its seat is
`"wayfarer"` in `Data/Avatar/seats.json` (was "wayfarer@rebuild" until the swap) (eye 2 cm under Dead Iron's, 16 cm forward, cushion 67 cm and
floor 88 cm under the eye). SimTest/Avatar checks it on this model: hat 8.4 cm under the roof, sat on the
cushion, back 10 cm clear of the seat back, heels on the floor, legs clear of the wheel.

## What is rebuilt

Roof, sides (rear passenger door cut round the arch, arch flare, swage line, belt capping, sills, pillars, two-pane
rear quarter, rear lamp clusters in chrome rings), front doors (box doors, wind-down glass, hinges, chrome handle
with lock barrel and keyhole, inside lever, window winder, rubber seals), tail door and tail window (rubber seal,
rear wiper and washer jet), wings (bolted flares, side repeaters), inner wings (arch cut out), bonnet (ribs,
hinges, catches, chrome badge bar), front panel (deep grille with angled slats, mesh and shroud, chrome surround,
framed indicators), headlamps (chrome bezel, rubber seal, reflector bowl, fluted lens, bulb), scuttle (two flap
vents propped on stays, washer jets), windscreen (raked frame in two panes, rubber seals, wipers with rubber
blades), bumper (C-channel, brackets to the dumb irons, chrome over-riders, towing eyes), rectangular mirrors,
cab shell, seats and mats, side steps (chequer plate on outriggers bolted to the chassis), and the four wheels.

Carried over and changed: `fixed` (Dead Iron's seat blocks out; seats, mats and steps in; unraised) and
`fixtures` (unraised; the six loose bars over the roof taken off).

## Upgrades rebuilt (shared kit)

`build_upgrades()` in `blender/wayfarer.py` uses `kit_upgrades.py`, each upgrade standing on what it bolts to:
the roof rack clamped to the two middle hoops (raised frame, tie-down posts), the roof lamp bar clamped to the
front hoop, the front winches (wound drum, roller fairlead, hook) on a plate bolted to the bumper, the long
cable and the rope as a hank on a peg plate on the bumper's face, spot and flood lamps on bracket plates on the
bumper's top, the oil cooler on legs on the bumper, the bullbar on plates bolted to the bumper's face, the rear
winch on the chassis's rear crossmember, and the work lamps on stalks bolted to the rear cross-beam. The wireless set
(with its aerial) and the air horns stand on the roof, the jerry can rack and tow pack bolt to the rear cross-beam,
the sump guard hangs under the chassis rails and the rock sliders stand on outriggers from them.

## Carried-over parts refined

Every part the script does not model anew (axles, brakes, drive, engine parts, the other add-ons) has its old
mesh refined by `kit_refine.py`: round pieces turned truly round, plates chamfered, nothing moved.

## Nothing hangs in the air

`changes.json` `floating` is empty. The small pieces that stood a little off the truck (dampers, relief valve,
engine top pieces, the towing jaws, dash switches, pedal, grab handles, the engine bay add-ons) each have a
spacer or stay to what is nearest: `blender/wayfarer_brackets.json`, written by
`Tools/vehicles/rebuild/find_brackets.py wayfarer <parts>` and drawn by `stays()`. The winch bar is modelled
anew lying on the load floor (Dead Iron's sat 90 cm under it, below the ground).

## Kintail feedback (15 Dec 2026)

The person's list after 0.17.0, all in `blender/wayfarer.py` unless named:

- Rear doors `doorRL` / `doorRR` are parts of their own on hinges (`build_rear_door`), cut round the rear arch;
  the back seats are boarded at them (Docs/Passengers.md). The tail window lifts on a top hinge.
- Nothing crosses the rear arch (the seam strip, rubber and swage stop at its top or at the door).
- Tail lamps sit on a lamp plate bolted to a rear corner panel (`TAIL_X`, `LAMP_X`); the tailgate is narrower.
- The filler stands 6 cm out on a neck with a flange and stay (`filler_neck`); works.json `filler` moved with it.
- A quarter-light triangle fills the gap between the screen post and the door window (`quarter_light`).
- Mirrors on the scuttle's side by the sill (`MIRROR_C`), rectangular; tyres 25 cm wide (`TYRE_W`).
- Glow plugs lowered under the shut bonnet (Tools/vehicles/bonnet_clearance.py now checks plugs too).
- Side carriers lowered onto the body below the windows (`Tools/vehicles/rebuild/wayfarer_bars.py`: `fixtures`
  can't be made again, so it edits that mesh in place).
- The bumper's two small eyes sit under it, behind its face (`detail_bumper`). The big towing rings at the
  dumb irons stay as they were (the person: "don't change the tow rings").
- Tank gauze on the load bay's left side above the floor, reached standing at the open tailgate, its line
  down through the floor (Tools/vehicles/blender/engine_parts.py `GAUZE_AT`, `--only tankGauze,fuelLine`).

## Not yet

The upgrade tyres (road, all-terrain, mud, chains, twin rears) are still the old meshes, refined.
