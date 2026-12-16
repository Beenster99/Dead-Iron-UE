# The scrap skip

The person, 16 Dec 2026: the skip stands "off to the North of our shed, somewhere in the flat ground and away from
the lean to"; "right click on the object we wish to scrap and say scrap", then "the item disappears from us and goes
into the skip as a real 3D object"; "walk up to the skip and ask for the contents to be picked up at any time"; "it
should be there from the start" (not a shed upgrade).

## Where it is

`Data/Shed/layout.json` has a marker, `scrap skip` (`DIScrapSkip`), in the yard's items at shed (2600, 450): on the
estate the shed's +y faces about 110 degrees, so true north is the lean-to's side; the spot is about 27 m north of
the shed's middle, 8.75 m clear of the lean-to, on the levelled yard (`Tools/map` survey: flat there and along the
lorry's way in). `Tools/shed/ue_shed.py` places the marker (a TargetPoint) on every shed map; at the start of each
game the host's `UDIScrapSubsystem` stands `ADIScrapSkip` on it, level, on the ground under it.

## Scrapping (`UDIScrapHands`)

- Empty hands, looking at a loose part (lying anywhere, even one too heavy to lift), or carrying one: the workshop's
  prompt adds **Right mouse: scrap it (45p)**. The first right click asks ("Scrap the door? 35 kg at Mr Hughes's
  price: 35p. Right mouse again to scrap it"), a second within 8 s scraps it. (A tool in hand keeps the right
  mouse for its own job: undoing with the spanner, letting the jack down.)
- The host (`ADIScrapSkip::HostScrap`) takes it out of whoever's hands, finds where it lands (box sweeps down into the
  skip on a 3 x 5 grid, its longest side along the skip, the lowest landing wins) and puts it down just above there:
  it falls in and settles as a Chaos body on what is already in the skip. Refused (and said why): too big to go in,
  no room (piled above the rim plus `heap`), over `mostKg` (4 t), on a hook, held by someone else, or the skip is
  called for or away.
- A part in the skip offers **Right mouse: take it out of the skip** (it is put on the ground beside the skip on your
  side), or can be picked up with a left click as any part, until the lorry hooks the skip.
- What is in it: every loose part whose box middle is inside its walls (`Sim/Scrap/Skip.h Inside`), not held or hooked.

## Collecting

- Looking at the skip with empty hands: its prompt says what's in it ("3 parts, 410 of 4000 kg, £4.10 of scrap").
  A left click lists it; a second left click within 8 s calls Mr Hughes.
- His skip lorry (a 1970s flat-front skip loader: green cab, black chassis, yellow arms; models by
  `Tools/scrap/blender_scrap.py`) comes in along the south of the yard, backs up to the skip, puts its legs down,
  swings its arms over, hooks the four chains on, lifts the skip onto its bed, legs up and drives off. The whole run
  is `Sim/Scrap/Skip.h Run`, a function of time since the call (`skip.json` lorry/path/call), so every machine draws
  the same lorry from the replicated call time; only the time it stood waiting for someone in its way is sent.
- From the hook the parts ride with it (stowed on the skip: still, attached; they can't be picked up). Mr Hughes pays
  when it is on the bed: the skip's weight at the price list's `trade.scrapPerKg` (1p a kilo, as for parts sold for
  scrap at the delivery spot). The purse holds whole pounds; the odd pence are on his slate for the next skip (not
  saved). The parts are destroyed once the lorry is out of the yard; after `away` (4 minutes) it brings the skip back
  empty and sets it down on its spot.
- Something in its way (a person, a truck, a part over 60 kg) stops it, and the driver says so every 20 s.
- Co-op: one skip and one purse for everyone; anyone can scrap or call.
- A collection under way isn't saved: load a game and the skip is home, empty or as it was.

## Files

- `Data/Scrap/skip.json`: sizes, the lift geometry, timings, the lorry's way in and out (in the skip's frame).
- `Source/DeadIron/Sim/Scrap/Skip.*`: the rules (room, money), the lift geometry and the run; `SimTest/Scrap` checks
  them, the paths, that the lorry clears every yard prop and that `Data/Scrap/Models/models.json` agrees.
- `Source/DeadIron/Scrap/`: `ADIScrapSkip` (the skip and lorry), `UDIScrapHands`, `UDIScrapSubsystem`, `ADIScrapTest`.
- `Data/Scrap/Models/*.glb`: `Tools/scrap/blender_scrap.py` (Blender's Python, `bpy`), imported by `ue_shed.py` into
  `/Game/Shed/Props/<id>`; the skip and lorry body use their own shapes for collision. CI:
  `Tools/scrap/check_scrap_models.py` (models.json, shed materials, UVs, no coplanar faces).
- Sounds: the lorry's engine is the person's diesel six recordings (`/Game/Fix/Sounds/diesel6_idle`, `diesel6_rev2`);
  the clangs are the sound bank's `heavy_clunk`, `crunch`, `drop`, `hook` and `jack_lower`. No new sound files.

## On the PC

Run `Tools/shed/ue_shed.py` (imports the eight models, places the marker) and compile. The hands-off check:
`Tools/scrap/scrap_test.ps1` (`-DIScrapTest`), about four minutes a map.
