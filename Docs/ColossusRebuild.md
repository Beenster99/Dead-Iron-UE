# The Strathmore Colossus rebuilt (vehicle rebuild stage B3)

The Colossus is the 20-tonne six-wheeled ballast tractor: a long flat bonnet between flat-topped wings with the
headlamps on stands, a square cab with a roof visor, and the ballast box behind. It is rebuilt to the bar the
person set on 2 Dec 2026 after the Scout pilot ("more detailed, but not so much different") and raised at
17:49 the same day ("more details in everything and a more noticeable difference in materials"). See
Docs/VehicleRebuild.md for the recipe and the checks, and project files `vehicle-rebuild/truck-brief.md`.

    python3 Tools/vehicles/rebuild/blender/colossus.py [--only id,id] [--render DIR]
    python3 Tools/vehicles/rebuild/colossus_finish.py        (changes.json, then finish_vehicle.py colossus)
    python3 Tools/vehicles/rebuild/check_rebuild.py --kind colossus

`blender/colossus.py` uses the shared helpers in `blender/kit_vehicle.py` and the shapes in
`blender/kit_shapes.py`. `colossus_finish.py` writes `Data/VehiclesRebuild/colossus/changes.json`: every
difference from the old truck with its reason (`--check` fails if the file is out of date).

## What is rebuilt

- **Cab:** the roof (pressed panel, ribs, chamfered facets, drip rail, the visor with three amber clearance
  lamps in chrome bezels, the headlining inside, and the two rear work lamps on bolted yokes with guards). The
  cab sides (framed rear quarter, side repeater lamp, sill channel, full-height hinge post, and a box-section
  mirror bracket). The doors (box door, window frame with rubber seals, weather strip, strap hinges on the
  vehicle.json bolts, chromed pull handle with lock barrel, keyhole, push button and screws, inside lever). The
  cab back (stiffeners, rear window in rubber, and the side posts Dead Iron left open). The windscreen
  (frame, glass in rubber seals, parked wipers with spindle, arm, spring and blade, and washer jets).
- **Front:** the bonnet (ribs, louvres open to the back, brace frame, hinges, catches). The wings (beads,
  folded edges, marker lamps, rubber beading). The inner wings. The grille (heavy flat bars, chrome trim,
  black mesh, maker's plate). The headlamps (painted bowl, chrome bezel, fluted glass lens, stone guard, and a
  trunnion stand bolted to the wing). The bumper (heavy C-channel, capped ends, gussets, tread on top).
- **Mirrors:** rectangular heads on tube arms with clamp blocks, following the fleet rule.
- **Wheels:** round tyres with 128 facets and smooth shading, staggered chevron lugs that wrap the shoulders,
  a rim guard and sidewall marks. A split rim with its lock ring, a pressed disc with five hand holes, four
  studs on a raised centre at the wheel's vehicle.json bolts (the game draws the M22 nuts on them), a hub cap
  and a brass valve.
- **Shell:** the bulkhead, two fresh-air vent flaps propped open under the screen (mesh behind, piano hinge,
  stay), and the dash (a closed box, as before, so its switches still sit in it). The ballast box has channel
  stiffeners, angle corner posts, a rub rail, amber side markers, a lid with two hinged hatches, and hollow
  bearer rails with bolted cleats.
- **Fixed:** modelled seats in place of Dead Iron's solid blocks (louvred boxes, pleated canvas, tube frames,
  with the cushion top unchanged at 1.92 m so the avatar seat stays), grip-tread steps, the steering column
  from the wheel to the bulkhead (the wheel used to float 19 cm off the dash), and the exhaust stack's clamps.
- **Upgrades:** the roof rack sits raised on clamped, bolted feet, with upright stakes and lashing eyes. The
  winches (uprated, heavy, electric with its motor, twin, and rear) have rope wound on the drum, a roller
  fairlead, end frames, a gear case, a free-spool lever, and a mounting plate on the bumper (the rear winch
  has brackets to the chassis rails).

## New surfaces

`changes.json` `addSurfaces` (from #476) gives parts the tags they need for the detail: `lamp_lens` and
`chrome` on the headlamps; `rubber`, `chrome` and `black_metal` on the doors; `rubber`, `black_metal` and
`raw_steel` on the screen; `lamp_amber` on the roof, cab sides, wings and shell; and so on. The exact list
is `ADD` in both scripts.

## Round 2: nothing hangs in the air

Every other part keeps its old shape with its round pieces turned true (`blender/refine_rest.py colossus`,
listed in `refined.json`). Each piece that hung in the air is joined to the truck by a round stay with a hex
flange at each end, or a spacer boss where the gap is under 35 mm: 41 parts, among them the front and middle
spring shackles (to the chassis), the radiator, fan, starter, air and fuel filters, the dash fittings and the
add-ons. `find_brackets.py colossus <parts>` found the shortest stay for each (on the truck built without
stays); they are kept in `blender/colossus_brackets.json`. The air horns and the roof lamp bar are the shared
kit's (`kit_upgrades.py`), standing on the roof on their own feet. `changes.json` `floating` is empty.

After `colossus.py` rebuilds the truck from nothing, run `refine_rest.py colossus` before `colossus_finish.py`.
