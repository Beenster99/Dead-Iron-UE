# Her doors from the seat, and the Wayfarer's tail door

The person, 1 December 2026: "In first person I should be able to L Click the door when I am in the
driver seat to open or close it", and "is it possible to open the boot of the kintail and the scout?".

## Opening a door from the seat

In the cab view (`ADITruck::CabFrame`), when the dot is on none of her controls and not on her steering
wheel, `ADITruck::CabDoorFrame` asks her teardown which of her parts the look meets first
(`UDITeardownComponent::PartAt`, her real meshes as drawn now, so an open door is found where it has
swung to). If that part is a door (a hinged place drawn as `door` in `vehicle.json`) no further than
`DeadIronSim::CabDoorReach` (1.5 m, `Sim/Vehicle/Cab.h`), its name and "Left mouse: open it / shut it"
show in the prompts. The left button (or the controller's **A**, the same press as every cab control)
sends `ServerCabDoor` to the host, which swings it with `UDITeardownComponent::HostSetOpen`. The open
doors are replicated (`Opened`), so every player sees it swing, and the same rule works from the walker's
side of the door (`UDIWorkshopHands`). Nothing new is held; a door can't be opened from the seat while her
cab is tipped, the same refusal as on foot.

Only the driver sits in a truck today (one player possesses her). Her passenger's eye is in
`Data/Vehicles/cabs.json` (`passengerEye`), and the checks below already prove her passenger's door is
clicked from it, so a passenger seat, when it comes, gets the same click without new rules.

## Tail doors and tailgates

Every part named a door, tail door or tailgate swings. The Ranger's tailgate and the Scout's tail door
came hinged from Dead Iron; the Wayfarer's tail door didn't (Dead Iron drew it as a drop door under
the tail window but never let it open). It is now hinged along its bottom edge, dropping out and down
to level (`hinge`: axis (-1, 0, 0), 90 degrees), and the tail window above it stays in its frame
(it is one of her roof pillars).

Its mesh's pivot is at its middle, not on its hinge, so the hinge carries its point in the part's frame:
`"hinge": {"axis": [-1, 0, 0], "openDeg": 90, "at": [0, -0.53, 0]}`. `DeadIronWorkshop::Place::HingeAt`
reads it, and `UDITeardownComponent::ShowHinges` turns the mesh about that line (moving it as it turns,
so the line stays put). Every part the exporter hinged has its pivot on its hinge, so "at" is left out.
`Tools/vehicles/ue_import_vehicles.py` puts the mesh's `Hinge` socket at "at".

## Checks

- `SimTest/Doors` (CI, every kind, real models): every door, tail door and tailgate has a hinge; swung
  open each goes out from her (out behind her, round her side, or out to her side); a hinge "at" lies
  on its mesh's edge; from her driver's eye a look meets her driver's door first within reach, and
  from her passenger's eye her passenger's door.
- `-DIDashTest` (`Tools/dash/dash_test.ps1`), step `dash:door`: in a Ranger's seat, the look on her
  driver's door, a click opens it and the next shuts it (picture `Saved/DashTest/door_open.png`).
