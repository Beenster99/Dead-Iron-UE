# Spark plugs and glow plugs

Owner: the thread "Add removable spark plugs" (2026-11-30). The person asked for spark plugs on every petrol
engine, removable, seen as 3D models, sold in the shop and installable. At the time every kind was a diesel,
so the person chose (decision card): **the Scout becomes a petrol four, and every diesel gets a glow plug
per cylinder**. Help topic: `spark-plugs`.

## The Scout's petrol four

`Data/Sim/Vehicles/scout.json` has Dead Iron's `CONFIG.engines.petrolFour` (3.4 litre, 230 N m at 1400,
`fuel: "petrol"`) and its slots (carburettor, plugs, distributor, coil; no injection pump). Her drawn injection
pump is her carburettor (`Tools/vehicles/plugs.py` renames the fitting). The truck sim ports Dead Iron's
`sim/ignition.ts` into `Sim/Vehicle/Engine.cpp`: `SparkAtLead` (ignition = master switch, volts, coil, points),
`SparkShare`, `PlugFires(cyl)`, the choke (`ChokeWanted`, `TooRich`: the stop knob is her choke), the
carburettor's bowl filled by the engine-driven pump. The Scout's recorded Dead Iron traces were made with her
diesel, so `SimTest/Vehicle` runs them on `SimTest/Vehicle/data/scout_diesel.json`.

## The plugs as parts

`python3 Tools/vehicles/plugs.py` (CI runs `--check`) writes for every kind whose engine is a part:

- `parts/plug<n>.glb` (petrol) or `parts/glow<n>.glb` (diesel), one per cylinder: a turned model, origin at
  its seat on the head, +Y up, thread below. Spark plug: steel shell and hex, white ribbed porcelain
  (`ceramic` surface, drawn with the bare rubber material in its colour), terminal nut. Glow plug: all steel.
- an entry per plug in `vehicle.json`: `on: ["engine"]`, `open` (bonnet), one fixing (the plug's hex: the
  torque wrench), `swap: "plug"` or `"glow"`, along the top of the head (a vee: a row each bank).

`swap` (Sim/Workshop/PartsRegister `Place::Swap`): a loose plug goes into whichever of her holes for one is
empty and nearest where the player looks (`UDITeardownComponent::FitPlace`), and from any kind. The hands send
the chosen hole with `ServerFit(Truck, Into)`; the host checks it again.

The Workshop writes `TruckState.Loosened` (places with a fixing out) with `Gone`; the sim reads it: a plug out
or screwed out leaves its cylinder open (it can't fire). Any plug out lets a drowned engine blow its water.
Glow plugs: a burnt-out or missing one makes its cylinder miss `engine.glow.coldMiss` more while cold; with
all dead she must turn `coldFire` (2.2) times faster to catch, which her starter can't (starting spray can).

## Faults travel with the part

`TruckState::TakePart` / `PutPart`: when a part comes off, her record for that slot (its wear and faults)
goes onto the loose part (`ADILoosePart::HostSetRecord`, replicated so its name can say "fouled"), and when a
loose part goes on, its record replaces the slot's. A part new from the parts book has none. So a new plug
mends a fouled one, and a seized starter swapped for a new one is mended too.

- `fouledPlugs` (condition `plugs`; a petrol engine's `seizedStop` stands in as it): every plug, or all but
  one, fouled 1. `burntGlowPlugs` (condition `glow`): every glow plug burnt 1. Both are diagnosed in
  `diagnose-electrics`.

## The shop

`Data/Shop/prices.json` families `plug` (petrol, 0.06 kg) and `glow` (diesel, 0.04 kg), `carburettor`, and
petrol lift pump and filter. The catalogue lists a kind's plugs as one line with a place per cylinder, like
her wheels.

## Not done

- A loose part's record isn't saved with the game: a fouled plug lying loose comes back clean after a load.
- The engine must have its plugs out before the crane lifts it (they hang on it, like its fittings).
- The Scout's coil, distributor and gummed carburettor are in the sim but not dealt (no parts or fixes yet).
- The Scout still sounds like her diesel (Dead Iron's petrol loops are not imported).

## Checks

SimTest: Vehicle `plugs_test`, Fix "Plugs" (dealt, and mended by new plugs), Workshop "Spark and glow plugs" (on her engine,
any hole), Shop (sold). In game: `-DIPlugTest` / `Tools/plug_test.ps1` (Workshop/DIPlugTest) in the stage-end run.
