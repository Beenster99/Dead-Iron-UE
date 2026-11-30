# Oil changes and coolant flushes

The person's ask (2026-11-30): a removable sump plug and a radiator drain tap on every vehicle, a drain pan
bought in the shop and placed under the truck, draining that empties the sim's oil and coolant into it (a
puddle without it), and a purpose for oil changes and coolant flushes. Then: "We may need to add a tub to
catch oil/water in and a place to pour our waste". Help topic: `Data/Help/Topics/oil-change.md`.

## Why change them (Source/DeadIron/Sim/Fix/Drain)

`SystemsState::OilAge` (Dead Iron's own) and `CoolantAge` (new) go from 0 fresh to 1 spent. They wear only
while her engine runs, faster with revs (`StepFluidAge`): `Data/Fix/fix.json` `drain.oilLife` is 10,800 s of
idling for oil and `coolantLife` 36,000 s for coolant.

What worn ones do:

| | |
|---|---|
| Worn oil, in the truck sim already (Dead Iron) | lower oil pressure (`_world.json` `oilAge.sludge`), more friction and heat (`cooling.oldOilFriction`) |
| Worn oil, Dead Iron UE | her engine's wear rises with OilAge squared (`dirtyWear`); past `oilRingsFrom` (0.7) her `compression` fault grows (`dirtyRings`): blue smoke, oil burnt, less power |
| Worn coolant, Dead Iron UE | her radiator's wear rises with CoolantAge squared (`coolantFur`): its core passes less heat |

Topping up mixes: `Service.cpp` `Pour` sets the age to the volume-weighted mix, for oil (Dead Iron's) and
now for water too. The only way back to clean is to drain and fill. Dealt trucks (`Faults.cpp`) come with
coolant as worn as their oil.

The player reads the age off the dipstick and the radiator's neck (`OilWords`, `CoolantWords`; due past
`ChangeDue` 0.6).

## Draining

- **Sump plug**: a part, `sumpPlug`, on every kind with an engine (`Tools/vehicles/drains.py`, run after
  `plugs.py`; CI runs `--check`). Its model is a turned 22 mm hex plug with a copper washer, under the low
  back corner of her sump (the Thane's at her hull drain under her engine bay). `on: ["engine"]`, no bonnet,
  one fixing for the torque wrench, `swap: "sumpPlug"`. Undone (`TruckState::Loosened`) or out (`Gone`), her
  sump is open (`SumpOpen`). Sold in the parts book's engine group.
- **Radiator drain tap**: a service point, `EDIServicePoint::RadTap`, at the bottom of her radiator on her
  left (`Data/Fix/drains.json`, written by the same script from her radiator's bounds). Opened and shut by
  hand (`FixState::bRadTap`, `SetRadTap`). Drawn by `Fix/UDIDrainLook` as a brass plug-cock whose T bar turns
  a quarter.
- `StepDrain` runs each host tick: oil out at `sumpFlow` (0.35 l/s full) and coolant at `tapFlow` (0.3 l/s),
  each slowing with the square root of the level, and returns the litres for the game. A full Ranger sump
  (10.8 l) is dry in under two minutes.

## Catching it (Unreal side)

`UDIFixComponent::HostAfterTick` steps the ageing and the drains, and hands the litres to
`UDIDrainLook::HostCatch`: whatever `ADIDrainTub::UnderPoint` finds under the hole (a tub's open top, or the
waste drum's funnel) takes what it has room for; the rest is spilt as a puddle through the leaks' one puddle
system (`Leak/UDILeakSubsystem::HostSpill`, fluid Oil or Coolant, a few times a second). Both machines draw
a stream from the hole down to what it lands on, as thick as it runs, coloured by how worn it is
(`FDIFixView` `OilRun`, `WaterRun`, `OilDirt`, `WaterDirt`).

`ADIDrainTub` (Kit/) is a fluid can (`ADIFluidCan`, `Sim/Kit/Fluids` shapes `DrainTub` and `WasteDrum`)
that comes empty (`items.json` `empty: true`) and keeps the share of its waste that is oil (for its colour).
`drainTub`: 20 l, 51 cm across, 14 cm tall (slides under the lowest sump, the Wayfarer's at 40 cm).
`wasteDrum`: 60 l, a funnel in its top. Carrying the tub and looking at the drum, hold Left mouse
(`UDIFixHands::AtWasteDrum`, `ServerTipWaste`, 2.5 l/s): the tub tips over the funnel and pours.

The waste goes when the parts van calls: `UDIShopSubsystem::HostVanTakesWaste` empties every drum standing
by the delivery spot whenever the book's order is laid or the radio's order arrives.

## Tests

- SimTest `drain_test` (SimTest/Fix): ageing, what worn oil and coolant do, draining by plug and tap, mixing,
  every kind's plug and points. `fluids_test` section 4: the tub and drum shapes. `shop_test`: sump plug,
  tub and drum sold. `workshop_test`: the plug is one of the Ranger's places on her engine.
- In game: `Tools/drain_test.ps1` (`-DIDrainTest`, `Fix/ADIDrainTest`): a tub under the Ranger's sump, the
  plug undone, oil caught, the tub tipped into the drum, the van empties the drum, the radiator tap spills
  coolant with no tub.
