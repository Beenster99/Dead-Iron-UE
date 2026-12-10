# The car transporter trailer

The person (9 Dec 2026): "We need to add a car trailer to the game to be able to deliver vehicles when we don't
have a carrier" (reference: a two-axle tilt-bed car transporter, about 5 m by 2 m, 2.6-3.5 t gross), and "I was
thinking of the scout and kin tail using this trailer, please add towbars to both vehicles".

The **Carradale car transporter** (kind `cartrailer`) is an original design in the game's raw 1970s style: flat
steel, no curves, no maker's marks. Two axles on leaf springs, a ball coupling on an A-frame drawbar with a
jockey wheel, a steel tilt bed 5 m by 2 m with eight lashing rings, two loading skids that slide out of
sleeves under its tail, a hand pump and valve lever, and a hand winch on a braced post at the front.

| Thing | Where |
|---|---|
| Model (first form) | `Tools/vehicles/blender/car_trailer.py` (box trailer helpers), lock `Data/Vehicles/_lock/cartrailer.json` |
| Detail | `Tools/vehicles/rebuild/blender/cartrailer.py` (round wheels, lamps, markers, rivets), `changes.json` |
| Sim | `Data/Sim/Vehicles/cartrailer.json`: 780 kg, ball hitch, `deck` with `tiltPivot`, `skids`, `driveOn`, `lashRings`; hand winch (`winch.hand`) |
| Deck | `Source/DeadIron/Sim/Haul/Deck`: tilt bed on a pivot, drive-on take, wheel straps (`DeckStrap`) |
| Bed drawn | `Workshop/DITeardownComponent` `ShowBed` turns `bed: true` parts about the pivot; `Haul/DITruckRamps` slides the skids and welds a solid box on the bed's top while it stands still |
| Straps | `Cargo/DIStrapHands` (a strap in hand on a carried truck's wheel), `UDIHaulSubsystem::HostStrap`, drawn by `DITruckRamps` with `DIStrapLook` |
| Hand winch | `UDIRecoverySubsystem` sets `RecoveryWorld::SetHand` while a player holds its lever |
| Towbars | `Tools/vehicles/towbars.py`: a `towbar` part on the Scout and the Wayfarer, `hiddenBy` the rear winch (and the Wayfarer's tow pack); `towPoints.rear` on the ball |
| Tests | `SimTest/Haul/cartrailer_test.cpp`; `Tools/haul_test.ps1` steps `haul:car-*` |
| Price | `Data/Contracts/prices.json` £1,100 (Claude's estimate at 1980 prices: the box trailer is £450) |

## How the bed works

The deck's rail (`DeckSpec::Rail`) with a pivot is one straight line through the bed's top at the pivot
(`tiltPivot`, 0.62 m ahead of its middle) down to the skids' foot on the ground. `TiltDeg(Open)` is the plate's
angle (12.9 degrees tipped right down: its tail 24 cm off the ground, its front up at 1.39 m). The bed can tip or
come level with a truck wholly on it.

A truck driven up under Chaos and stopped on the bed (handbrake on or engine off, under 0.3 m/s against it,
square within 15 degrees, both axles on the plate) is taken by the deck (`Taken`, "driven on") and from then on
placed on the rails like a winched one. Four straps (`strapsToLash`) lash it: it rides whatever the lean, and the
bed comes level with it on.

## Left to check on Si-Beast

Compile; import the trailer's and the towbars' meshes; the haul test's `car-*` steps; on screen: the skids
sliding out, the bed turning with its lamps, the wheel straps' look, and the Scout and Wayfarer towbars.
