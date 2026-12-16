// A kind's driving seat: where her driver's eye is and where the cab's controls are to be clicked
// (Data/Vehicles/cabs.json, dumped from Dead Iron's CONFIG driverEye and src/view/truck/works.ts by
// Tools/fix/dump_works.ts). Plain C++17, no Unreal types: the truck (Vehicle/DITruck) reads it for
// the cab view and the clicks, and SimTest/Cab checks it against her models (Docs/CabView.md).
//
// Her design frame: metres, x right, y up from the ground, -z forward, origin midway between her axles.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronSim
{
struct Json;

struct CabControl
{
	std::string Id;     // master, starter, stop, lamps, workLights, gear, range, fourWD, diffLock, handbrake, handThrottle, winch, ctis
	std::string Label;  // what it is, as Dead Iron's cab names it
	V3 At;              // where it is clicked (a switch's face, a lever's knob mid-throw)
	double Reach = 0.05; // how far off it a look still takes it (m)
	// A lever as it stands now (Sim/Dash/Levers LiveLever): its shaft from Base (the pivot) to At (the
	// knob, where it is now), and a look within Reach of any of it takes it. Off: a point, as read.
	bool bShaft = false;
	V3 Base;
	// Worked by feel: down out of sight of an eye out of a hatch (a tracked machine's steering levers,
	// inside her hull under her driver's head; none in the game now), picked and reached as any other but not seen (SimTest/Cab).
	bool bByFeel = false;
};

// Her steering wheel as Dead Iron draws it (controls/Wheel.ts: a torus in its own x-y plane, turned
// Tilt radians about x): its face points back up at the driver along (0, -sin Tilt, cos Tilt), its
// twelve o'clock is (0, cos Tilt, sin Tilt) from the centre, three o'clock +x. None on a tracked vehicle.
struct CabWheel
{
	bool bHas = false;
	V3 Centre;
	double Tilt = 0.0;
	double Radius = 0.2;
	V3 Face() const;     // unit, towards the driver
	V3 Twelve() const;   // unit, in the wheel's plane
	V3 Rim(double Clock) const;   // a point of the rim, Clock radians round from twelve towards three
};

struct CabSeat
{
	V3 Eye;           // her driver's eye
	V3 PassengerEye;
	// Every passenger's eye, the front passenger's first (PassengerEye), then any back seats' (cabs.json
	// "rearSeats": the Scout and the Wayfarer carry the whole crew; the person, 3 Dec 2026: "We need to be
	// able to all ride in the Scout and the Kintail and have two players in all other trucks").
	std::vector<V3> Riders;
	// Her back doors' middle along her (design z; cabs.json "rearDoorZ"), 0 for a kind with none: the Wayfarer's
	// two back doors open on hinges and F beside one takes the back seat on that side (the person, 15 Dec 2026:
	// "The rear passenger doors should work and I should be able to sit in the back seats").
	double RearDoorZ = 0.0;
	CabWheel Wheel;   // (the player's hands hold it: Sim/Avatar/CabHands)
	std::vector<CabControl> Controls;
	const CabControl* Find(const std::string& Id) const;
};

// Every kind's seat in the file's text (a kind with none, a trailer, is left out). False if it doesn't parse.
bool ReadCabs(const Json& File, std::map<std::string, CabSeat>& Out);
bool ReadCabsFile(const std::string& Path, std::map<std::string, CabSeat>& Out, std::string* Error = nullptr);

// Her doors from a seat (the person, 1 Dec 2026: "In first person I should be able to L Click the door
// when I am in the driver seat to open or close it"; Docs/CabDoors.md): a look from the eye that meets
// one of her doors (a hinged part drawn as a door) first, no further than this (m), is a left click on
// it away from opening or shutting it. The truck (Vehicle/DITruck CabDoorFrame) picks it on her real
// meshes; SimTest/Doors checks every kind's doors are met so from her seats.
constexpr double CabDoorReach = 1.5;

// The control looked at along a ray from From in the unit direction Dir: the one whose point the
// ray passes nearest, within its reach, ahead and no further than MaxDist (m). Null for none.
const CabControl* PickCabControl(const CabSeat& Seat, const V3& From, const V3& Dir, double MaxDist = 1.6);
} // namespace DeadIronSim
