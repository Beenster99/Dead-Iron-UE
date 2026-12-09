# Physics: loose things, ropes, cloth and breakage

The quality plan's stage Q5 (the person, 2026-12-08: photoreal, AAA, using Unreal's own systems; "Default is
best"). The trucks' own bodies, wheels and handling moving onto Chaos are the thread "Move all trucks onto
Unreal physics"; this page is everything else that moves: loose things, cargo, ropes and cables, cloth,
breakage.

## What things are made of

`Data/Physics/materials.json`: a material's sliding and static friction and its bounce (restitution), the
usual engineering figures for dry surfaces. `Physics/DIPhysics` makes each an Unreal physical material the
first time one is asked for, and `DIPhysics::MakeBody` gives a primitive its weight, its material, its damping
(air, and a little give at the contacts so it settles), and continuous collision for small or thin things.

- Shed gear: `Data/Gear/gear.json` `kg` and `mat` (a 200 l drum part full 48 kg steel, a stack of tyres 170 kg
  rubber, the ladder `physics: false`: it stands where it is put for the roof).
- Kit items: `Data/Kit/items.json` `mat` (default steel; planks wood, ropes rope, batteries plastic...). Their
  weight is already the kit's own (`MassOf`: a can with what is in it).
- Workshop parts off a truck: their recorded mass; material by part name (`ADILoosePart::MaterialOf`: wheels
  rubber, glass glass, seats and tilts canvas, the rest steel).

`SimTest/Physics/physics_data_test` checks the tables and that every gear kind and kit item names a material
that exists.

## Loose things as Chaos bodies

- **Shed gear** (`Gear/DIGearSubsystem`): lying on the floor, on the host it is a Chaos body of its weight and
  material, so it can be knocked over, rolled, pushed by a person walking into it, stacked against. Its pose is
  written to `ADIGearState` (location, yaw, and now pitch and roll) up to ten times a second while it moves;
  the others ease it there. Held, pushed, on a shelf's board, riding on a truck, or an axle stand wound up or
  with a truck on it: still, as before. Props the level stood are asleep until something touches them. Saved
  with the game: a tipped-over piece's pitch and roll after its line (`p= r=`). Needs simple collision:
  `Tools/shed/ue_shed.py` gives the gear meshes up to 12 convex hulls each (the drums and tyres roll, a bin
  tips); a mesh that only has its triangles stays still, said once in the log.
- **Kit items and workshop parts**: a Chaos body when lying, on every machine; the host's state is steered onto
  the others' by Unreal's physics replication, `EPhysicsReplicationMode::PredictiveInterpolation` (until
  2026-12-08 the others didn't simulate and were teleported to the host's place each update). The trucks use
  the same mode on guests (agreed with the truck physics thread: one mode for things that touch); that thread
  turns on `bEnablePhysicsPrediction` in `[/Script/Engine.PhysicsSettings]`. A kit item at rest on a shelf
  (`bRest`, replicated) is still on every machine.

### Cargo on beds, decks and roofs

Built 2026-12-08 (the person: cargo is fully physical, it slides and can fall off unless strapped; "Yes, add
ratchet straps to buy"). Details in Docs/Cargo.md "Loose on her" and "Ratchet straps". On a Chaos truck, a part,
a thing of the kit or a piece of the shed's equipment put on her bed, deck or roof lies there loose, a Chaos
body that rides by friction on her body, slides when she brakes, corners, is shunted or tips, and falls off
when nothing holds it. A ratchet strap is a Chaos joint between the load and her body (2 cm and 4 degrees of
give, snapping at the strap's breaking load), drawn as webbing over the load with its buckle. (The strap's
webbing is drawn along the load's box, not simulated: it holds nothing itself; the joint does.) Work lights
put on a truck are still fastened to her (they aren't Chaos bodies anywhere yet).

### Hung loads

Built 2026-12-08 (not yet compiled or seen on Si-Beast). A part on the engine crane's, her crane's or the overhead
hoist's hook (`ADILoosePart::HostHook`) is a Chaos body on a joint (`UDIRopeComponent::Hang`) at the hook point:
with the eye snapped to the hook (engine crane, truck crane) it is a ball joint there, so it hangs plumb under its
eye, twists and tilts; on the hoist's sling it swings on a sling as long as the hook and eye were apart. The joint's
world end is moved to the hook point each frame before physics (the crane pushed, the boom pumped up, the hoist's
trolley run, her crane's truck driving), so the load lags and swings behind. Taken off a truck it starts inside
her, so it passes through trucks until it is clear of them, then knocks against them like anything else. On the
other machines a hung part is not simulated: it follows the host's place. Not yet: the engine crane's tackle and
the hoist's chain drawn leaning toward a swinging load (they hang plumb), and a load's weight pulling on the crane
or hoist as a body.

### Still to come
- **Truck winching and towing** pull through a Chaos constraint whose length the drum reels (`Hang`'s length
  limit, between the truck's `Fairlead` and what the hook is on), the drum loading the engine through
  `ADITruck::SetPtoLoadNm`. Until then the recovery sim pulls, and the rope only shows the line.

## Ropes, cables, chains, leads, hoses

`Physics/DIRope` (`UDIRopeComponent`): a chain of Chaos beads (spheres the rope's thickness, at least 1 cm for
collision) each linked to the next by a physics constraint with a distance limit (a rope pulls, never pushes),
angles free. It sags under its own weight, lies on the ground, drapes over a bumper or a log, piles up slack
and runs straight when pulled. Its ends are kinematic beads moved each frame to where it is fastened (Chaos
carries them there with a velocity, the beads behind follow); a freed end (a line that snapped, a lead pulled
out) falls. Beads ignore people, looks and each other. Each machine runs its own beads: a rope is only seen,
what it pulls is the host's.

`Data/Physics/ropes.json`: each kind's thickness, weight a metre, bead spacing, most beads, stretch at its
breaking load, breaking load, model and look. `Sim/Physics/PhysicsData` does the sums (beads for a length, link
length, bead mass never under 0.1 kg so the solver is never asked to hold a feather against a truck, stiffness,
stretch, breaking).

Drawn as its model laid along the beads as spline meshes (`Tools/physics/make_rope_models.py`: 6x19 wire rope,
a kinetic rope's double braid, strap webbing, grade 80 chain, a mains lead, a braided hose; one bead length
each, the pattern repeating a whole number of times so lengths run on without a seam). `Tools/physics/
ue_import_ropes.py` imports them to `/Game/Physics/Ropes` with two engine LODs. Until imported they are drawn as
the engine's cylinder. A rope lying still costs nothing a frame (drawn again only while a bead is awake or an
end moves).

Users: the winch cable (both lines through a snatch block) and the kinetic rope (`Recovery/DIRecoveryState`),
the work lights', welder's, washer's and compressor's mains leads, the welder's torch lead, the washer's hose,
the compressor's air line, the battery charger's red and black leads.

## Cloth

Canvas is Chaos Cloth (the engine's ChaosClothAsset plugin: a `UChaosClothComponent` playing a cloth asset
built from a Dataflow graph), made by hand in the editor on Si-Beast and kept in `Content/Authored/Cloth`
(Docs/Authoring.md). Code: `Cloth/DICloth`.

- **Which parts:** `DICloth::IsCloth` (today the Ranger's canvas tilt, `upg_canvasTilt`). Each gets its cloth as a
  child of the part's mesh, in its frame, shown and hidden with it, from `/Game/Authored/Cloth/CA_DI_<part>_<kind>`.
  A missing asset is an error in the log, not a quiet stand-in.
- **The split:** the tilt's own model (Tools/vehicle_upgrades/role_models.py `canvas_tilt`) keeps the steel hoops,
  the straps, the front panel and the rolled-up back flap. The sheet over the hoops, its top and both sides, is the
  cloth.
- **The sheet:** one U of canvas, 5 cm squares, made in the tilt part's frame from its mesh's box
  (Docs/Authoring/cloth_canvas_tilt.py). Pinned (max distance 0) on each of the 5 hoops, at both ends and along
  its lashed bottom edges; free to belly up to 16 cm from 12 cm off each hoop and 15 cm above the lashing. Its
  rest shape hangs 6 cm on top and 4.5 cm at the sides between hoops, measured into its sim pattern, so it has
  real slack to sag and billow.
- **Its stuff:** heavy cotton duck, about 0.6 kg/m2; stretches next to nothing along the weave (stiff stretch),
  soft enough in bending to belly between hoops, a little damping, drag 0.25 and lift 0.1 (Chaos aerodynamics) so the wind and her speed through the
  air move it.
- **Wind:** `UDIClothWind` keeps one wind source in the level, turned and strengthened as the weather's wind
  (MPC_Weather Wind/WindX/WindY, 0 to 12 m/s with gusts). Chaos Cloth reads the scene's wind itself.
- **Its stuff to look at:** `M_DI_canvas` (Content/Authored/Cloth, made by the authoring script): the surface library's scanned canvas weave (`T_canvas_weave_*`, Docs/Surfaces.md, a 27 cm tile), dyed by `Color`, matte (rough at least 0.85, low specular), dirtied by `Grime`, two-sided. `DICloth::Wear` gives it her paint's colour (a touch lighter) and grime from the part's `paint` slot when fitted and every half second while shown, so a repaint follows.
- **Her motion:** the cloth reads its part's movement every frame; only a jump of 3 m or 60 degrees (a teleport,
  a righting) resets it.
- **Authoring:** Docs/Authoring/cloth_canvas_tilt.py, run in the editor (headless with `-ExecutePythonScript="...
  quit"`): the sheet by Geometry Script (UVs in metres, scaled x100 into the sim patterns), the graph a copy of the
  engine's `DF_StaticMeshClothTemplate` set through `DataflowEditorBlueprintLibrary.set_dataflow_node_property`,
  the asset pointed at it and built with the editor hooks in `UDIClothTools` (SetGraph, Rebuild, SimPoints,
  SetWeightMap, Describe). The max distance map is worked out from the built cloth's own sim points and kept as
  the WeightMap_MaxDistance node's weight list; the script stops if it comes out all zero (the canvas held fast).
- **Tests:** the cloth test (Tools/cloth/cloth_test.ps1, `-DIClothTest`): a Ranger stood with the tilt put on
  her as an upgrade she arrives with (her teardown keeps it shown) has a cloth component with its asset, shown;
  calm, its points stay within 20 cm of the sheet; a held 12 m/s wind across her moves the canvas; shoved, it
  comes along with her. Its simulation can hand over a frame with no points while it works out the next: the
  test reads the next frame that has them.
- **Judged on screen** against photos of canvas-tilted Land Rover and Bedford beds in wind.

## Breakage

Built 2026-12-09 (the person: "Start this plan", plan doc "Plan: diesel job pay, breakage and floating"). Not yet
compiled or seen on Si-Beast. Every loose workshop part and piece of kit lying as a Chaos body is watched by
`Physics/DILooseFate` (`UDILooseFateSubsystem::Watch` from `ADILoosePart` / `ADIKitItem::SetLying`, `Unwatch` when it
is picked up, hung, fitted, at rest on a shelf, or gone). On the host each hard contact (`OnComponentHit`) is
judged by `Sim/Physics/Breakage` against `Data/Physics/breakage.json`: the knock's strength is the change of speed
it gave the thing (impulse over weight), so a pump and an engine dropped from the same height are judged alike.

| Thing (first class that fits) | From | What happens |
|---|---|---|
| Glass: lamps, bulbs, mirrors, screens (by place, or material glass) | 3.2 m/s (a 0.5 m drop) | Smashed (`smashed` fault, label "(smashed)"); `HostFit` refuses it: a new one from the parts book |
| A pair of batteries | 5 m/s (1.3 m) | Case cracked: half its charge gone |
| Cans: jerry, petrol, water, oil, fluids | 8 m/s (3.3 m) | Seam split: runs out at 0.15 l/s till empty (stops while held) |
| Cast parts: engine, gearbox, pumps, starter, dynamo, head, sump, radiator... | dent 5 m/s, crack 6.5 m/s (2.2 m) | Dented; cracked: wear +0.25, label "(cracked)", and on places that have one the oil `leak` fault the truck sim and fault board already know |
| Steel, cast iron, aluminium | 4 m/s (0.8 m) | A dent where it hit (Sim/Condition `AddDent`, its paint chipped, bent by `BendFromKnock`), kept when it goes back on |
| Rubber, wood, plastic, canvas, rope | | Nothing |

Under 2.2 m/s nothing counts (sliding about on a bed, being put down); for 0.3 s after it starts lying loose (a part
freed inside a truck is kicked out of her) and within 0.25 s of its last knock nothing counts either. Straps
protect a load by keeping it still on her: a loose one on a rough track takes the knocks. Sounds: glass_smash,
plastic_crack, can_split (ElevenLabs, Tools/physics/make_loose_sounds.py) and the workshop's metal_drop.

Still to do: planks, crates and pallets as Chaos geometry collections that split for real (fractured in the editor on
Si-Beast, Content/Authored); shed gear (drums, bins) isn't watched yet; tools and meters don't break; a broken part
isn't yet worth less to Mr Hughes.

## Floating

Built 2026-12-09 with breakage (not yet compiled). A watched thing at or in the game's water (`UDIWaterSubsystem`'s
`IWater`, the same water the trucks wade in, floods folded in) is pushed by `Sim/Physics/Float` inside Chaos's own
step, before every substep, like the trucks (`FDILooseFloatCallback`), on every machine (the others simulate their
copy too). Eight points over its box ask how deep they are; each lifts with its share of the water the thing pushes
aside (Archimedes), and drag pulls it toward the water's speed, so it bobs, tips upright, drifts downstream with the
current and washes up where the burn runs shallow. `Data/Physics/floating.json`: densities by material (batteries by
their lead), hollow parts (a wheel's tyre), a can's room (its capacity and head room). A plank floats 55% under, an
empty jerry can 17%, a full can of diesel 87% (as a real one does), a wheel with its tyre floats; batteries,
engines, gearboxes and tools sink and stay put. Going in makes a ring on the water (`ADIWaterRipples::AddDrop`) and a
splash (loose_splash). The Water plugin's Buoyancy Component was the cheaper option (it only sees drawn water bodies,
not the game's floods and currents). To fish something out, wade in and pick it up.

## Checks

`SimTest/Physics/breakage_float_test` (the thresholds against drops, what floats, drifts and sinks). In game:
`Tools/physics/loose_fate_test.ps1` (`-DILooseFateTest`, Physics/DILooseFateTest.h): drops beside the player, then a
plank, an empty can, a wheel and a gearbox into the yard's ford.
