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

1. **Ramps down.** One click of the Work key on the red DOWN button of her ramps' control box (a yellow
   box on her right side ahead of her tail, deck `control` [x, y, z]; its green UP button folds them up)
   lets them down in `rampTime` s. Not while a truck is on them. They are drawn as Dead Iron's slatted
   ramps (two rails, a slat every 20 cm, `Haul/DITruckRamps`), standing up behind her tail when raised;
   Dead Iron's own stowed pair, baked into the Carrier's model, is taken out by
   `Tools/vehicles/baked_parts.py` (0.8.0: two sets showed and the wrong ones moved).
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
| Lashing points `lashingPoints` | `lashed`: a carried truck stays put whatever the lorry leans. Standard on the Carrier (row `standard`: its place is on her as she comes, `addon` false); the kit replaces a worn set. Her deck also has `lashRings` 14 for ratchet straps by hand, as the car transporter's |

## Towing (the underlift, the winch bar and the drawbar kits)

A truck towed on another's underlift or winch bar is coupled as a trailer is (`Source/DeadIron/Sim/Vehicle/Hitch.*`,
Docs/Trailer.md), with a coupling made for her (`TowSpecFor`): her coupling head is the middle of her front
tow points, held in `HitchState::Towed` while `IsTowed`. Never by nearness: by hand (`TowToggle`), one
click of the Work key at her front with a tow truck backed up to it (`UDIHaulHands`,
`UDITruckSubsystem::ToggleTow`). Let down, she is a plain truck again, her handbrake on.

- **Underlift** (`underlift` in the tug's tuning: `on`, its cradle `at` behind her tail, `lift`, `capacity`):
  a ball coupling to the cradle raised `lift` m, which slides home slowly and so lifts her front off the
  ground; she is towed on her back wheels. Refused if her front axle carries more than `capacity` kg
  ("Too heavy for her underlift (7.8 t on her front; it lifts 6.0 t).").
- **Winch bar** (`winchBar`: `on`, `bar` m): Dead Iron's rod coupling, from the tug's tow hook to her
  front, pushing and pulling; her front wheels steer where the bar points. On all her wheels.
- **Drawbar rating** (`tow.rating`, kg; none: any): a trailer or towed truck heavier is refused, by
  nearness and by hand ("Too heavy for her drawbar (7.0 t; it's rated for 4.0 t).").
- **Trailer brakes** (`tow.trailerBrake`, 1 as she comes): her trailer's brakes for her pedal, times this
  (an air line bites harder), never past full.
- **Ballast** (an upgrade row's `ballast`): its mass is its work: weight on her driven wheels. It doesn't
  count against her allowance (`Register::UpgradeMass`, `Place::Ballast`).

| Kit | Kind | What it changes |
|---|---|---|
| Underlift `underlift` | Drover | `underlift.on`: cradle 0.6 m up, 6 t on a front axle |
| Tow pack `towPack` | Wayfarer | `tow.rating` +1.5 t (2.5 to 4 t), `tow.trailerBrake` 1.3 |
| Winch bar `winchBar` | Wayfarer | `winchBar.on`: a 2 m bar; tows a Scout or a car (a Ranger is too heavy) |
| Ballast blocks `ballastBlocks` | Colossus | 6 t on her bed: drags 110 kN on wet grass in low range that stops her without; climbs slower |
| Heavy drawbar `heavyDrawbar` | Colossus | `tow.rating` 40 to 80 t |
| Trailer air brakes `trailerAirBrakes` | Colossus | `tow.trailerBrake` 1.6 |

The underlift, tow pack and heavy drawbar share the slot `towHitch` at her chassis rear.

## The low trailer (the Cromarty Sixty and her kits)

Dead Iron's Sixty (`Data/Sim/Vehicles/sixty.json`, from its `config.ts` `vehicles.sixty` at 64766a9): a
sixty-tonne drawbar low trailer, 14 t empty, a flat steel deck 1.15 m up on a steering front axle and a
two-axle bogie, folding ramps at her tail, a winch at her deck's head. She is a trailer with no engine
(`trailer`, `ball: false`): a 2.4 m drawbar pinned to her front axle, a stiff rod to the towing truck's
rear hook; her front wheels steer where the bar points (Sim/Vehicle/Hitch.h). She couples herself when a
hook comes within 0.9 m of her bar's eye, as Dead Iron's trailers do. Her deck is the Carrier's model with
her own rails (`deck`: foot 8.2 m behind her middle, hinge and crest 5.0 m back and 1.15 m up, headboard
`stop` -1.5, 60 t). Her ramps stand 1.2 m either side of her centre line, 0.8 m wide (`rampX`,
`rampWidth`: drawn only). Too long for the shed's truck bay (her nose would stand over the pit's steps),
she is stood beside it when ordered (`shedBay.on` false: `UDIShedSubsystem::HostOrder`, Tools/shed/bays.py).

**Her winch** is wound off the truck towing her (`winch.drive: "tug"`; Dead Iron copies the towing truck's
engine to her each tick): its drum turns at `speed` (0.14 m/s) at 1000 of her tug's revs, nothing standing
alone or with the tug's engine stopped (`WinchSpec::Tug`, `RecoveryWorld::SetDrive`, set each tick by
`UDIRecoverySubsystem::BeginTick` from her `HitchState::Tug`). Its pull is 260 kN. The tug's crank isn't
loaded by it (a known simplification). Everything else about her winch, hook and deck is the Carrier's.

| Kit | What it changes |
|---|---|
| Extra bogie axle `extraAxle` | `deck.capacity` +15 t (75 t), `tyre.rearSpread` x1.5 (her bogie's tyres settle less into soft ground), `suspension.rear.stiffness` x1.3 |
| Steering dolly `steeringDolly` | `steering.rear` 0.6: her last axle turns against her front by 0.6 of its angle (`VehicleSpec::Steering.Rear`, Truck.cpp) |
| Loading winch `loadingWinch` | `winch.pony` 0.16: a small engine of her own on the winch, so it winds at 0.16 m/s with no tug |

All three are `home` the Sixty. Known gaps: the extra axle is drawn on its air bags just clear of the
ground (her model's wheels are her own six; its share of the load is modelled as her bogie's tyres spread
wider); a tank (the Thane) isn't taken on rails (tracks: Deck.h refuses her), so the heaviest she carries
in play is a laden Colossus.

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

- SimTest `tow_test`: a dead Ranger on a Drover's underlift, her front lifted, towed 24 m and set down
  again, and a Colossus refused; a Scout towed 47 m on a Wayfarer's winch bar, steered by it into a bend,
  the bar keeping its length, and a Ranger refused by her drawbar; the tow pack's, heavy drawbar's and air
  brakes' numbers and a trailer's brakes at 0.4 of pedal; the ballast blocks dragging 110 kN on wet grass
  that stops her without them, climbing 15 in 100 slower, and going on past her allowance.

- SimTest `sixty_test`: the Sixty's numbers (14 t, a 2.4 m bar, her ramps' foot 8.2 m back, 60 t); coupled
  to a Colossus and towed 15 m on her bar; her winch still standing alone and 0.14 m/s off a tug at
  1000 rpm; a dead Ranger up her ramps and home on the loading winch with no tug (about 81 s); a 68 t truck
  refused, taken with the extra axle, and her bogie's tyres settling 0.085 m into soft ground under 20 t
  against 0.124 m; towed round at full lock her last axle runs 2.6 m inside the hook's track as she comes
  and 1.5 m with the steering dolly.
- Tools/haul_test.ps1 (PC): after the Carrier's run, a Sixty stood near by: a drawbar trailer with a deck,
  ramps and a still winch; her ramps let down by hand, and a picture (haul_sixty.png).

- SimTest `deck_test`: the Carrier's deck numbers; a dead Ranger winched up her ramps and home (about
  33 s), standing on the deck, the ramps folding, the Carrier driven 25 m with her on, paid out and set
  down on her wheels; a Surveyor refused (too heavy); the deck winch faster; the hydraulic ramps down in
  2.5 s against 12 s, their foot further out and less pull; a 20 kN winch stalling on her ramps where the
  tilt bed takes her home, level once the bed is raised; deck extensions taking the Surveyor; at 18 deg
  of lean a loose truck slides off, a lashed one stays.
- `Tools/haul_test.ps1` on the PC (solo): a Carrier with a dead Ranger behind her, hydraulic ramps on,
  ramps down, winch hook on, wound in, taken, home on the deck, ramps up, a picture (`haul_home.png`).
