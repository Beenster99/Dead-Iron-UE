// Where a trolley jack goes under a truck (Dead Iron UE; the person, 0.2.1: "it should be possible to
// jack the vehicle up from a number of mounting points, not just the front and rear axle"). Worked out
// from her description, the same for every kind:
//   each axle end, just inboard of the wheel (Dead Iron's own: the jack is WheelState::Jack, as before),
//   each axle's middle (a beam axle: both its wheels come up),
//   each sill, behind the front wheel and ahead of the back one (that side comes up),
//   her front crossmember under her engine and her back crossmember behind her back axle (that end comes up).
// The axle ends keep their wheel's number, so the workshop's places 0..wheels-1 are the wheels' own.
#pragma once

#include "Truck.h"

#include <string>
#include <vector>

namespace DeadIronSim
{
struct JackPlace
{
	std::string Name;     // "her front axle's left end"
	V3 P;                 // where the saddle meets her: her design frame about her centre of mass
	int Wheel = -1;       // an axle end: its wheel (the jack is that WheelState's); else -1 (a FrameJack)
	unsigned Lifts = 0;   // the wheels it can lift clear (bit i: wheel i), for the workshop's rule
	V3 Along;             // the way its working end points, from its back to its saddle (level, her design frame)
};

std::vector<JackPlace> JackPlaces(const VehicleSpec& S, const TruckKit& K);

// What a jack has to lift at a place (the person, 2026-12-03: "remove the speed of jacking (as an upgrade)
// but have it based on a weight capacity"): her weight shared over her wheels, the share on the wheels the
// place lifts clear (one wheel at an axle end, both at an axle's middle, a whole side at a sill). Tonnes.
double JackLoadTonnes(double MassKg, unsigned Lifts, int Wheels);
// The jacks: the kit's hand trolley jack takes HandJackTonnes at a place; the shed's heavy lift trolley jack
// (the "trolley_jack" upgrade, its boost "jackTonnes") its own rating near it.
constexpr double HandJackTonnes = 4.0;
inline bool JackTakes(double RatedTonnes, double LoadTonnes) { return LoadTonnes <= RatedTonnes + 1e-6; }
} // namespace DeadIronSim
