# The job director, the CB radio and the paper map

Owner: the "CB radio and job director" thread (stage C1 of the contract plan). Folders: `Source/DeadIron/Sim/Director`,
`Sim/Radio`, `Sim/Chart` (plain C++), `Source/DeadIron/Director`, `Radio`, `Chart` (Unreal), `Data/Director`,
`Data/Radio`, `SimTest/Director`. Player help: `Data/Help/Topics/cb-radio.md`. The contracts themselves (the book,
the board's Contracts page, pay, the purse) are the contract core's: `Docs/Contracts.md`.

Ported from Dead Iron at 64766a9: `src/sim/rumours.ts` (wreckSites, dealSites, tipFor, compass, roughly) and
`src/view/paperMap.ts`.

## Where work is dealt

`Sim/Director/Sites.h` finds a pool of places from the estate's ground, the same on every machine. Only ways that
join the yard's (`Reachable`: ways within 10 m of each other join) are used, so a truck can reach every place.
Walking each way every 60 m, on each side:

| Spot | What it is | Her goal | Used by |
|---|---|---|---|
| `track` | Level (rise under 0.14), firm, clear of trunks, 7 to 13 m off the way | where she is | jumpStart, fuelDrop, fixOnSite, towHome |
| `soft` | Peat, mud, rushes or softness over 0.5, 7 to 16 m off the way | the way beside her | pullOut |
| `edge` | 10 to 20 m off the way and at least 4 m lower | upright where she is | rightHer |
| `slope` | A slope of 0.2 to 0.45 off the way, with a flat top 8 m or more higher within 90 m | the top | deadOnHill |
| `ford` | A ford on a way | 15 m on, over the ford | fordRescue |

| `wild` | (E5) Open country 120 to 1,500 m off the tracks, from the map's `episodes.json` ([Episodes.md](Episodes.md)): never in water or on a trunk | where it is | rumouredWreck (lies trees, buried, sections, fire) |

None is within 350 m of the yard, near the map's edge, or within 150 m of the three fixed estate jobs. On the
estate that is about 1,560 places by the tracks and 4,340 wild ones. A wild place carries its difficulty (1 easy
going, 2 an off-road episode with a way round, 3 a long way round) and where to leave the track for it; a job whose
tier is below the difficulty never gets it (tier 1 and 2 jobs: 1 and 2; tier 3 and up: any). Tuning: `Data/Director/director.json` "sites".

## Dealing

`Sim/Director/Director.h` deals from the game's seed (saved, or `-DISeed=`):

- **Board**: three cards up at the start, a new one about five minutes of play after one goes.
- **CB**: the first call-in about three minutes in, then one about every eight minutes, at most two live.
- **Despatch's call to a cab** (`Source::Chance`; the person, 2026-12-15: "The chance jobs should not appear as a
  truck on the side of the road they should be a CB radio into the cab with the dispatcher giving instructions for
  the find/wreck"): dealt only for someone in a truck's cab away from the yard (`UDIDirectorSubsystem::CabsAway`,
  `Director::Step`'s Cabs), 400 to 1,200 m from that cab, one at a time and about every 25 minutes of play (times
  0.6 to 1.4). It is posted at once like a call-in (goal `found` first, a wedge, the place kept off the map), but
  the wedge is **from the cab** (`Deal::bHeardAway`, `FromX/Z`) and the words are Despatch's (`Radio::First`,
  `Call::bDespatch`, `lines.json` "relay"): "Despatch to the truck, are you receiving? Donald from the forestry has
  been on, not far from you: ... By their reckoning that's about half a mile north-east of where you are now."
  Call backs, bearings and taking it work as for any call-in. Types dealt this way: jump starts, fuel, pull outs,
  tows, fixes on site, right-hers, ford rescues and rumoured wrecks. (Until then a chance deal was a truck stood by
  the way, posted when someone came within 80 m and taken by walking up to her; the person found them too common.)

Each type (`director.json` "types") says its tier, spots, sources, the caller's truck kinds, her condition
(`Sim/Fix` conditions) or recovery job (`bogged`, `edge`, `hill`), and her goals. A tier reaches only so far from
the yard (`tierFar`). Live deals are 300 m apart; a place isn't used again for twelve deals. Times are seconds of
play on the contracts' clock (`UDIContractSubsystem::Now`).

In the game (`Director/DIDirectorSubsystem`, host): each deal's truck is stood (`UDITruckSubsystem::Spawn`, her
condition through `UDIFixSubsystem::NextCondition`, one at a time; a job through `UDIRecoverySubsystem::MakeJob`),
tagged `dir-<n>` for the goals (`HostTagTruck`) and posted (`HostPost`, `Offer.Seed` `dir:<n>`). A CB offer has the
goal `found` first and a wedge instead of a place. When the contract is over, her truck goes once nobody is within
150 m and nobody is in her.

## On the CB

`Sim/Radio/CallIn.h`. A call-in is a wedge from the yard: the caller's bearing ±20 degrees, their distance ±17.5%,
their words up to 12 degrees and 15% off (always inside the wedge). Each **call back** narrows the wedge (times 0.6,
down to ±4 degrees and ±3%), gives the next clue and takes 10% of the pay (`HostAmend`), at most three times, 20
seconds apart. A **bearing** from a cab more than 300 m from the yard is a ±8 degree line, up to 5 degrees off; a new
one must be 250 m from the last. Clues are what she can see within 900 m (fords, bridges, named burns, the road,
the quarry, the shieling, lochans, `Data/Director/landmarks.json`), the trees or open ground round her, the track's
direction and her height. Words: `Data/Radio/lines.json`. Numbers: `Data/Radio/radio.json`.

`Radio/ADIRadioState` replicates the calls (the last 60), the live jobs and the team's pencil marks.
`Radio/UDIRadioHands` (on every player controller) opens the map on **Map** (`EDIKey::Map`: M, D-pad down on foot, no pad button in the seat)
and sends Call back, Take a bearing, take it, and pencil marks to the host.

## The paper map and compass

`Sim/Chart/PaperMap.h` prints the ground once on every machine (2048 px, 5 m a pixel, about 0.3 s): height tint,
hill shading lit from the north-west, contours every 10 m (every fifth heavier), plantations, wet ground, the sea and
the lochs. `Sim/Chart/MapLayers.h` draws its **top layers** over it as lines, the way an Ordnance Survey or
OpenStreetMap sheet does, sharp at every zoom (widths in screen pixels that grow as you zoom in), from the pack's own
files, so every baked map gets the same picture:

| Layer | From | Drawn |
| --- | --- | --- |
| Roads | `features.json` ways (OpenStreetMap) | B roads orange, minor roads yellow, service roads white, all edged in ink |
| Tracks | the same | a pale track between two ink edges (one ink line zoomed right out) |
| Burns, rivers | `features.json` streams | blue, as wide as they are |
| Trails | `Trails/trails.json` (Docs/Trails.md) | footpaths red-brown dashes, bridleways long dashes, cycle tracks blue, sheep trails fine brown dots (grey where rocky); a faint hair zoomed out |
| Walls, fences | `Barriers/barriers.json` lines | a solid ink line, a dashed one; from about 3 km across |
| Marks | ways' bridges and fords, trails' footbridges and built jumps, barriers' gates and stiles | bridges as the OS's two brackets, fords two blue bars, gates white squares, stiles black, built jumps a red arrowhead pointing the way you take off |

The chart panel draws the bare sheet and the layers for its view (`Layers::Draw`, redone only when the view moves:
about 3 ms for the whole map), then a **Key** in the bottom-right corner (`Key`: each row drawn by the same code;
the **Key** button hides it). The shed's wall map gets the sheet with the layers inked in (`Ink`). `Chart/SDIChart`
draws over them the kilometre grid, named places, the wedges, bearings, found trucks, board places, pencil marks and
the players. The compass (the way you face in degrees) is in the panel's side. SimTest `director_test` writes
`build/simtest/paper_map*.ppm` to look at (the whole sheet, four close views, the key's samples).

A wall gap or a gateway is whatever `barriers.json` has: a gap in a line's points shows as a gap on the map.

### Grid references and the ruler

The map is drawn on the Ordnance Survey's **National Grid** (`Sim/Chart/Grid`, SimTest `chart_grid_test`). Every
pack's `estate_ground.json` names its `origin` (National Grid metres of sim 0, 0); a place's easting is `e + x` and
its northing `n - z`, in the game's metres (so on a shortened baked map the squares are the kilometres you drive,
not the real ones). The estate is square NR: the field's middle is NR 740 320, the yard NR 770 338. A pack with
no origin gets a plain grid from 0, 0 and no letters.

- Kilometre lines are numbered on all four edges with their two figures, as on an OS sheet (69 to 79 across the
  estate, 27 to 37 up it); zoomed in to under about 2 km across, the 100 m lines show faintly between them
  (`LineStep`). The 100 km square's letters sit in the bottom-left corner.
- Under the map: the 8-figure reference under the pointer. In the side panel: where you stand.
- **Measure** turns clicks on the map into a ruler (each player's own, not shared like pencil marks): each click
  adds a point, each leg is labelled with its length and grid bearing, the whole line with its total; right click
  takes the last point off, **Measure from me** starts a new line where you stand, **Clear ruler** rubs it out.
  While measuring, a faint line runs on to the pointer and the readout gives the length to there. Drag and wheel
  still move and zoom the map. Lengths read in metres, kilometres past 1 km, and miles in brackets past 400 m.

## Other channels

Other areas put a page of their own on the CB through `Radio/DIRadioPages.h` (as the noticeboard's pages go through
`Shed/DIBoardPages.h`): `DIRadioPages::Register({Id, Title, Order, Make})` from a world subsystem's
OnWorldBeginPlay on every machine. While the player is at a set, the map and CB panel shows a button for each page
above the jobs; pressing it opens the page in the jobs' place, with "Back to the CB" over it. Leaving the set closes
it. What the page picks goes to the host through the area's own server call, which checks
`UDIDirectorSubsystem::AtSet(Pawn)` there (in any truck's seat, or by the shed's set). The Shed Shop's parts order
by radio is one (Docs/Shop.md "Second-hand vehicles and ordering by radio"): paid for at once, and at the
shed's delivery spot ten minutes of the contract book's clock later.

## The sets

Both are real models, made in Blender by `Tools/radio/blender_cb_sets.py` (with the hand tools' toolkit: real size,
baked to one texture set each, LODs at a half and a fifth, a z-fighting check) and imported to `/Game/Radio` by
`Tools/radio/ue_import_radio.py` (SM_CBShed, SM_CBCab, each with a "Mount" socket at its origin):

- **The shed's set**: a 40-channel base station in a woodgrain case, its 13.8 V power supply and a desk microphone,
  standing on the office desk under the noticeboard (Docs/Shed.md "The office corner", 2026-12-09), the coax clipped
  up the wall. It stands at the marker `DICBSetSpot` (`Data/Shed/layout.json`: on the desk's top at the wall, its +y
  out into the room). A level with no such spot hangs it by the noticeboard as before the desk: `set.along` m to the
  right of the board as you face it and `set.down` m below its middle (`Data/Radio/radio.json`), though the model
  has no shelf now. Looked at (its own shape, `Game/DIAim`), the left mouse or E opens the map and the CB
  (`UDIRadioHands`); the map's key works anywhere.
- **A cab's set**: a mobile set on a zinc U-bracket screwed up under the dash, its palm mic in a clip beside it on a
  curly cord, the power lead and coax up behind the dash. `Tools/radio/place_cab_sets.py` finds where it hangs in each
  kind's real model (`Data/Radio/cab_sets.json`): touching none of her, something of hers over the bracket to screw it
  to, clear of every cab control's reach and of the driver's view of them, on the passenger's side of the wheel and
  turned toward the driver. The Scout and the Wayfarer have no room under their dashes (their controls run all along
  them), so theirs hangs overhead from the screen's top rail, out of the driver's view ahead. Every machine hangs one
  in each truck as she comes: every truck has a working CB (the person, 2026-12-15; it was the "CB set for each
  truck" shed upgrade until then).

If a model is missing the game says so in its log ("[DeadIron] radio: ... is missing") and puts up nothing in its
place (nothing ships as a placeholder); the director's check fails at `director:cb-sets`, saying which need is
missing (the model, her kind in `Data/Radio/cab_sets.json`, or her cab seat). A dealt truck's set is hung as she is
stood (not on the next second's round), and the check gives it 10 s before failing.

## Checks

- `SimTest/Director` on the real estate: the pool (reachable, dry, clear, goals that fit), dealing (same seed, same
  work; tiers and reach; refills; a save restores exactly), Despatch's calls to a cab (only for a cab away, rare,
  near it, the wedge from it), every wedge holding the truck, call
  backs narrowing, cab bearings crossing, the printed map.
- `-DIDirectorTest=host|guest` (`Tools/director_test.ps1`, `Director/DIDirectorTest.h`), on the estate: the
  paper map is printed and the shed has its set; a CB jump start is dealt, her truck stood inside her own wedge and
  her place kept off the map; the shed's set and her cab's set are up with their models; the guest, stood by the shed's set, hears it, calls back from its own machine (the
  wedge narrows and still holds her, the pay drops) and takes it over the air; the host walks out to her and she is
  found (her place goes on everyone's map); the guest pencils a cross and the host has it; Despatch calls a job to
  the team (`director:cab-call`: a wedge, its place kept off the map, her call heard by the guest); the director
  saves and loads the same. The director deals
  nothing by itself while the check runs. If the host quits early the guest quits too (`director:guest-lost-host`),
and the script gives the guest 90 s after the host has gone, so a failed run ends in minutes. Not yet in it: a bearing from a cab (the Sim checks cover the crossing).
