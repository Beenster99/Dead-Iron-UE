// What people on foot bump into round a truck (Vehicle/DITruck, Docs/VehicleSim.md "What you bump
// into"). Plain C++17.
//
// She used to be one box round her whole body for people on foot, from her front bumper to her tail and a
// cab's height up, so nobody could lean in over her engine, even with her wings off (the person, 30 Nov
// 2026). Now each of her parts that comes off is its own box, on her as long as the part is (a wing off,
// its box goes with it), and her frame and fittings that never come off (shell, fixed, fixtures: drawn as
// one piece each, long as she is) keep the old box only BEHIND her engine bay: CutBodyAtBay.
#pragma once

#include <string>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronSim
{
// A box in her design frame (m; x right, y up, -z forward).
struct ReachBox
{
	std::string Part;
	V3 Lo, Hi;
	bool Contains(const V3& P) const { return P.x >= Lo.x && P.x <= Hi.x && P.y >= Lo.y && P.y <= Hi.y && P.z >= Lo.z && P.z <= Hi.z; }
};

// Her pieces that stay on her and run her whole length: they are not boxes of their own (their one box
// would be her whole body again), they are the cut body box.
bool IsWholeBodyPart(const std::string& Id);

// Her body box (design frame) cut back to start behind her engine: from the engine's rear face to her
// tail, when her engine is in her front half (a bonnet, or a cab over it). bCut false: no engine part,
// or an engine at her back, and the body box is as it was.
struct BodyCut
{
	V3 Lo, Hi;
	bool bCut = false;
};
BodyCut CutBodyAtBay(const V3& BodyLo, const V3& BodyHi, const std::vector<ReachBox>& Parts);

// Whether a person standing at (X, Z) on her ground line (a capsule Radius round, Height tall) is clear of
// every box (the cut body and the parts that are on her). For the tests and the hands-off checks.
bool StandsClear(double X, double Z, double Radius, double Height, const BodyCut& Body, const std::vector<ReachBox>& Parts);

// The same, standing on Floor (m up her design frame) instead of her ground line: up on a wing or a tyre.
bool StandsClearAt(double X, double Floor, double Z, double Radius, double Height, const BodyCut& Body, const std::vector<ReachBox>& Parts);

// Climbing up her side (Game/DICharacter, the Jump key at her): onto the top of a part (a wing, a tyre, a
// bumper, a step) between MinRise and MostRise above the feet, Reach or less ahead of where you stand,
// with room for you on top (0.5.0, the person: "a clip box ... stopping me from climbing up the side of a
// vehicle to access the engine from a different place").
struct FClimb
{
	static constexpr double MinRise = 0.35;   // m: lower is a step (walked up)
	static constexpr double MostRise = 1.6;   // m: a tyre or a wing top, not her roof
	static constexpr double Reach = 0.8;      // m ahead of you to the ledge
};
struct ClimbSpot
{
	V3 Feet;          // standing there (design frame, on the part's top)
	std::string On;   // the part
};
// Every place a person (Radius, Height) can climb up onto from her ground line round her, Step m apart.
std::vector<ClimbSpot> ClimbSpots(const BodyCut& Body, const std::vector<ReachBox>& Parts, double Radius, double Height, double Step = 0.05);

// Leaning in (Game/DICharacter): looking down past FromPitch degrees INTO A TRUCK within LookFor (her
// engine bay, over a wheel), the eyes go forward ALONG THE LOOK (so what is looked at stays under the
// dot), Reach at FullPitch, as far as nothing a person bumps into is in the way (a wing still on, her
// engine itself), kept HeadRadius clear of it. Looking anywhere else, nobody leans.
struct FLean
{
	static constexpr double Reach = 0.55;       // m along the look
	static constexpr double FromPitch = 8.0;    // degrees below level
	static constexpr double FullPitch = 20.0;
	static constexpr double LookFor = 2.5;      // m: how near the truck looked into
	static constexpr double HeadRadius = 0.1;   // m
	// How far into the lean (0..1) for a look this many degrees below level.
	static double Amount(double PitchDown)
	{
		const double A = (PitchDown - FromPitch) / (FullPitch - FromPitch);
		return A < 0.0 ? 0.0 : (A > 1.0 ? 1.0 : A);
	}
};
} // namespace DeadIronSim
