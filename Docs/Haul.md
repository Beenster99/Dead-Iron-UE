# Hauling: the Carrier's deck

A lorry carries a dead truck on her deck (vehicle upgrades stage V5 part B, Docs/VehicleUpgrades.md
"Hauling and towing"). Ported from Dead Iron's transporter in its first form (`src/sim/deck.ts` at
64766a9, change set 42), with Dead Iron UE's own hauling kits on top.

| What | Where |
|---|---|
| The rules, plain C++ | `Source/DeadIron/Sim/Haul/Deck.*`, tested in `SimTest/Haul` (`deck_test`) |
| A kind's deck | the `deck` block of `Data/Sim/Vehicles/<kind>.json` (the Carrier's only, so far) |
| The game side | `Source/DeadIron/Haul/`: `UDIHaulSubsystem`, `UDITruckRamps`, `UDIHaulHands`, `ADIHaulTest`; `Tools/haul_test.ps1` |
| The kits | rows `deckWinch`, `hydraulicRamps`, `tiltBed`, `deckExtensions`, `lashingPoints` in `Data/VehicleUpgrades/upgrades.json`; models in `Tools/vehicle_upgrades/haul_models.py` |

## How it works

The truck sim is one rigid body on sprung wheels over the ground: it can't stand one truck on another
that moves. So a lorry has **rails**: a fixed line in her own frame from her ramps' foot on the ground, up
the ramps and her sloping tail, along her deck to the headboard (`DeckSpec::Rail`). Her ramps hinge at her
tail (`hinge`), the tail slopes up to the flat deck at `crest`, and the ramps' length (`rampLength`) puts
their foot on the ground behind her (`FootZ`).

1. **Ramps down.** One click of the Work key at her tail's right corner (the crank) lets them down in
   `rampTime` s (12 s wound by hand). Not while a truck is on them.
2. **Taken.** Her winch hook (her own recovery winch: its fairlead is behind her cab, at the headboard) on
   a truck's front (or rear) tow point, wound in, with that truck's leading axle within `catch` m of the
   foot, within `side` m of her centre line, square to `alignDeg` and on her wheels: the rails take her.
3. **Up.** Each tick she is placed on the rails with her leading axle `S` m up them and her trailing axle
   her wheelbase behind (a six-wheeler's bogie bears at its middle), so she tips onto the ramps and
   levels onto the deck. The winch moves `S` at its drum's speed while it can hold her weight on the
   slope (`m g (sin + rolling)` against its pull; a heavy truck on steep ramps stalls a light winch). She
   is brought square over her first `settle` s.
4. **Home** at the headboard (`stop`). Fold the ramps up and drive. Her weight presses on the lorry where
   her axles stand on the deck (`DeckLoads`; an axle still on the ramps presses on the ground).
5. **Held on** by straps on rated lashing points (the kit: any lean), or her own handbrake while the lorry
   leans less than `holdDeg`. Loose (neither) she is let go if the lorry goes faster than `slide` m/s or
   leans past `holdDeg`.
6. **Off.** Paid out to `off` m past the foot she is set down and let go: a truck again. Or driven off: her
   driver in the gear away from the headboard, handbrake off, throttle open, ramps down, and she runs back
   down the rails at `driveOff` m/s.

**Refused**: heavier than `capacity` ("Too heavy for her deck (9.8 t; she takes 8.0 t)."), longer than her
deck and its `overhang` past her tail ("Too long for her deck"), or tracked. The rails never take her.

Carried, a truck is still stepped by her own sim (her engine runs, her switches work), but her place is
put back on the rails after each tick, so nothing else moves her. She and her lorry are no posts to each
other (`IDITruckAfterTick::Apart`). Her winch's cable goes slack while the rails move her
(`WinchState::Slack`): the cable only follows.

## The kits

| Kit | What it changes |
|---|---|
| Deck winch `deckWinch` | `winch.pull` and `winch.speed` x1.6: winds a truck up faster and holds a heavier one |
| Hydraulic ramps `hydraulicRamps` | `rampLength` +1.2 m (a shallower slope: less pull), `rampTime` 2.5 s, `powered` |
| Tilt bed `tiltBed` | `tilt`: let down, her whole deck is one straight slope from the foot to the headboard; raised, level |
| Deck extensions `deckExtensions` | `overhang` +1 m, `capacity` +2 t: the Surveyor goes on |
| Lashing points `lashingPoints` | `lashed`: a carried truck stays put whatever the lorry leans |

## In the game

- `UDIHaulSubsystem` (host) gives every truck whose kind has a deck her `UDITruckRamps`, every player
  their `UDIHaulHands`, and steps the deck in `UDITruckSubsystem::StepAll`: `AddPulls` (the weight on her
  deck before each of her small steps), then after every truck and Recovery's `EndTick`, `AfterTick`
  (`DeckTick`). Each truck's own numbers come from `UDIVehicleUpgradeSubsystem::HaulOf` (her own tuning
  with her kits on) or her kind's.
- `UDITruckRamps` is replicated (how far down, length, tilt, powered, loaded, the deck's last line) and
  draws two steel ramps and a tilt bed's plate on every machine.
- What the deck says (taken, home, too heavy, the winch stalled, slid off) is told to every player within
  20 m of her.

Known gaps: the Carrier's own model doesn't tip, so with the tilt bed let down a plate is drawn on the
slope over her deck. The ramps are worked from her tail only (not her cab yet). A carried truck isn't
saved on her deck.

## Checks

- SimTest `deck_test`: the Carrier's deck numbers; a dead Ranger winched up her ramps and home (about
  33 s), standing on the deck, the ramps folding, the Carrier driven 25 m with her on, paid out and set
  down on her wheels; a Surveyor refused (too heavy); the deck winch faster; the hydraulic ramps down in
  2.5 s against 12 s, their foot further out and less pull; a 20 kN winch stalling on her ramps where the
  tilt bed takes her home, level once the bed is raised; deck extensions taking the Surveyor; at 18 deg
  of lean a loose truck slides off, a lashed one stays.
- `Tools/haul_test.ps1` on the PC (solo): a Carrier with a dead Ranger behind her, hydraulic ramps on,
  ramps down, winch hook on, wound in, taken, home on the deck, ramps up, a picture (`haul_home.png`).
