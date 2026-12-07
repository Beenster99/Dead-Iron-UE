# Passengers

The person, 3 Dec 2026: "We need to be able to all ride in the Scout and the Kintail and have two players in
all other trucks. This means properly modelling the seats and allowing a passenger option for shortcut - or
change seat option when inside."

- Seats: `Data/Vehicles/cabs.json`. Each kind's `passengerEye` is its front passenger seat; the Scout and the
  Wayfarer (Kintail) also have `rearSeats` (two each), so they carry four. `DeadIronSim::CabSeat::Riders` lists
  them, the front passenger's first. Avatar `eyeUp` raises them as it raises the driver's eye.
  (Tools/fix/dump_works.ts writes cabs.json from Dead Iron and does not know `rearSeats`: put them back if it is
  ever run again.)
- Getting in: **F** at the driver's door takes the driver's seat, or a passenger seat if someone drives. **F** at
  the passenger's door (the driver's door's place on her other side) takes a passenger seat, or the driver's if
  they are all taken. **F** again gets a passenger out at the door on their side.
- Change seat: **X** (`EDIKey::ChangeSeat`, rebindable). Driving, it moves you to a free passenger seat. Riding,
  it moves you to the driver's seat when that is free, else to the next free passenger seat.
- How: `ADITruck::Riders` (replicated, a slot a seat), `HostRide` / `HostUnride` / `HostDriverToPassenger`.
  A passenger keeps their own walker (`ADICharacter::RideTruck` / `RideSeat`, replicated): its walking and
  collision are off, it is attached to the truck with its eye at the seat's eye, and they look about freely.
  Their body sits as the driver's does, hands in the lap (`UDIAvatarComponent::GatherSeated`'s seat).
- Sending a truck away, and its end, stand its passengers down at its door first.
- Checks: `SimTest/Cab` (`cab_test`): the seat count per kind, each eye clear of every surface, the back seats
  under the roof. Not checked in the game yet (first PC build): the seated pose, the view, two machines.
