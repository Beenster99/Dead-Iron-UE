# Shed upgrades

Owner: the shed upgrades thread ("Build shed upgrades"). Folders: `Source/DeadIron/Sim/Upgrades`,
`Source/DeadIron/Upgrades`, `Data/Upgrades`, `SimTest/Upgrades`, `Tools/upgrades`. Player side: help
topic `upgrades`. Plan: the contract plan's "Shed upgrades: what the money is for".

The person's ask (2026-11-28): "Please also add upgrades for our shed which is why we are earning money.
There can be a lot of simple upgrades for us." Contracts pay into the team's purse (the contract core,
`Source/DeadIron/Contracts`), and the purse buys upgrades at the noticeboard's **Upgrades** page. Each
upgrade is shared by the whole team, stands in the shed as a real object once bought, does something,
and is saved with the game.

## The catalogue

`Data/Upgrades/upgrades.json`: 40 upgrades in seven groups (comfort and light, tools and bench,
lifting, stores, finding work, fleet, rooms behind). Each has a price (whole pounds), a stage of the
contract plan (`c0` now, `c1`..`c5` later), `built` (on sale now) and `needs` (upgrades owned first).
The ones not built yet are listed on the page as coming, with when. Further vehicles aren't upgrades:
the core's Vehicles page sells them.

On sale now (stage C0), with what each does in the game:

| Upgrade | Price | Needs | What it gives |
|---|---|---|---|
| Better lamps | £180 | | Four fluorescent fittings under the roof with their own light, on the shed's switch |
| Yard floodlight | £150 | | Two floodlights over the open front lighting the yard, on the shed's switch |
| Stove and kettle | £220 | | A barrel stove's glow; with every player at the stove at night, Interact waits for 7 in the morning |
| Workbench and vice | £250 | | The bench, vice, toolbox and pillar drill (the charger and tool board go on it) |
| Tool board | £120 | Workbench | The pegboard of hand tools over the bench |
| Battery charger | £200 | Workbench | A charged pair of batteries always ready by the bench |
| Trolley jack | £300 | | Jacking within 15 m of it goes twice as fast |
| More axle stands | £150 | | Two more axle stands |
| Compressor and air line | £600 | | The tyre pump fills four times as fast within 18 m of it |
| Shelving | £160 | | The shelves and what's on them; a shovel, a tree strap and block and a kinetic rope always to hand in front of the left-hand shelves |
| Oil and grease drums | £140 | | The three drums; a can of engine oil always to hand on one |
| Roof gutters and water butt | £120 | | A gutter along the front, a downpipe and a butt at the corner; a can of water always under its tap |
| Fuel tank and hand pump | £450 | | A bunded diesel tank; a full jerry can always to hand on it |
| Timber stack | £100 | | Planks and blocks; a plank always to hand on the stack |
| Weather glass and wireless | £180 | | A barometer and a wireless on the left wall; Interact at the wireless reads the forecast |

"Always to hand" (`taps`): the host keeps one of that kit laid at the upgrade's spot; when it's taken
away (more than 1.5 m), another is laid 5 s later. Nothing piles up: a spot with one already there is
left alone.

## In the shed

`Data/Upgrades/layout_upgrades.json`, merged into the sheds' layout by `Tools/shed/make_layout.py`
(`with_upgrades`) and checked with it (clear boxes, walls, overlaps, tops, z-fighting):

- `tag`: props already in the shed that belong to an upgrade (the bench and its things, the shelves and
  what's on them, the drums, the compressor). They get the actor tag `DIUpgrade_<id>`.
- `items`: each upgrade's new props, tagged the same, and its spots (`DIUpgradeTap_<id>` markers) where
  its kit is laid.

The estate's shed is the yard's, so it takes the same. Every prop of an upgrade the team doesn't own is
hidden with no collision; buying it shows them on every machine.

New props: Poly Haven scans (CC0: `mounted_fluorescent_lights`, `security_light`, `barrel_stove`,
`vintage_electric_kettle`, in `Data/Shed/polyhaven.json`), torque-shed-ue's `shed_radio`, and our own
(`Tools/upgrades/make_upgrade_models.py` → `Data/Upgrades/Models`: the gutter and butt, the fuel tank and
pump, the battery charger, the trolley jack, the timber stack, the weather glass, the stove's flue). Ours
are built like the shed's own models, real sizes with slots named by torque-shed's material keys, so
`Tools/shed/ue_shed.py` gives them the same scanned surfaces as every other prop; the generator proves
no two faces z-fight, and CI checks the committed models are what it makes.

## Code

| Code | What |
|---|---|
| `Sim/Upgrades/Upgrades` (plain C++, `SimTest/Upgrades`) | The catalogue (reads and checks `upgrades.json`: ids, prices, needs, stages, no circles), the team's owned set, `CanBuy` with the reason in words, boosts, taps, the save's bytes |

## Checks

- `SimTest/Upgrades`: the real catalogue holds together, every upgrade on sale stands in the shed, the
  kit it keeps to hand is real kit, buying follows the rules, the save round-trips.
- The **Shed** workflow: `make_upgrade_models.py --check` and the merged layout's check.
