// What people on foot bump into round a truck (Vehicle/DITruck, Docs/VehicleSim.md "What you bump
// into"). Plain C++17.
//
// She used to be one box round her whole body for people on foot, from her front bumper to her tail and a
// cab's height up, so nobody could lean in over her engine, even with her wings off (the person, 30 Nov
// 2026). Now each of her parts that comes off is its own box, on her as long as the part is (a wing off,
// its box goes with it), and her frame and fittings that never come off (shell, fixed, fixtures: drawn as
// one piece each, long as she is) keep the old box only BEHIND her engine bay: CutBodyAtBay.
#pragma once

#include <functional>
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
	bool bFloor = false;   // its top is her open load floor (CutBodyAtFloor): pulled up onto from MostOntoFloor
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
	bool bFloor = false;   // brought down to her load floor (a deck from her front on): its top is the floor
};
BodyCut CutBodyAtBay(const V3& BodyLo, const V3& BodyHi, const std::vector<ReachBox>& Parts);

// Her open load floor (a bed or a deck: Data/Sim/Vehicles/<kind>.json loadFloor, X half across, Z0..Z1
// along, its top at Y, design frame), stood on (the person, 0.18.0: "I should be able to jump onto the bed
// of the ranger"). Her body box ran a cab's height over it, a wall behind her; now it stops at the
// floor's front, and Under (her frame under the floor, Under.Part "underFloor") holds up the floor from there
// to her tail, its top the floor's. Her bed's sides, headboard and tailgate are boxes of their own (parts).
// False, nothing changed: no floor, a floor under her roof (behind a car's seats: a "roof" part over its
// middle), or one not over her body box. A floor from her body's front on: the body box is Under itself.
bool CutBodyAtFloor(BodyCut& Body, double X, double Z0, double Z1, double Y, const std::vector<ReachBox>& Parts, ReachBox& Under, bool& bWhole);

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
	static constexpr double MostRise = 1.85;  // m: a tyre or a wing top (the Colossus's, 1.8 m, a foot on her tyre), not a cab roof
	static constexpr double Reach = 0.8;      // m ahead of you to the ledge
	// One press scrambles on up from that ledge to what is above and beyond it, a step at a time (a tyre,
	// her wing, then her bonnet: the person, 0.5.2, "I cant jump onto the bonnet"), while each step rises
	// at least MinStep (less is walked) and at most MostStepUp from a ledge there is room to stand on (a
	// knee up: not on from her bonnet onto her cab roof) or MostFromFoothold from one there is not (a
	// bumper or a tyre under her wing: a foothold), at most MostSteps steps, and the top no more than
	// MostScramble above the feet.
	static constexpr double MinStep = 0.1;          // m
	static constexpr double MostStepUp = 0.6;       // m
	static constexpr double MostFromFoothold = 1.1; // m (the Colossus's bonnet over her bumper)
	static constexpr double MostScramble = 2.3; // m: a lorry's bonnet, not her cab roof
	static constexpr int MostSteps = 3;
	// Her open bed or deck's edge (a top that is her load floor) is pulled up onto from the ground up to this
	// high, straight up, no foothold (the person, 0.18.0: "I should be able to jump up, like i do on the
	// bonnet", the Colossus's bed 2.42 m up): hands on the edge, a knee over. Not a roof: only her floor.
	static constexpr double MostOntoFloor = 2.5; // m
	// Where the side of what is ahead is looked for (m above the feet) and how far past its face its top.
	static constexpr double SideAt[6] = {0.5, 0.9, 0.2, 1.3, 0.35, 0.12};
	static constexpr double InAt[6] = {0.25, 0.4, 0.12, 0.55, 0.7, 0.05};
};

// What a ray met (a frame with y up, metres): where, its face's normal, whether it is a truck's, and
// whether the ray started inside it.
struct ClimbHit
{
	V3 At, Normal;
	bool bTruck = false;
	bool bStartInside = false;
	bool bFloor = false;   // a truck's open load floor (FClimb::MostOntoFloor)
};
using ClimbRay = std::function<bool(const V3& From, const V3& To, ClimbHit& Hit)>;
// Whether a person standing with their feet at Feet fits there.
using ClimbRoom = std::function<bool(const V3& Feet)>;
struct ClimbPath
{
	V3 Feet;      // where they end up standing
	int Steps = 0; // ledges climbed on the way
};
// The climb from Feet facing Fwd (level, unit): up onto a truck's ledge ahead (MinRise..MostRise) and on
// up from there (FClimb above), ending on the highest top with room. Radius is the person's. The same
// rule in the game (Game/DICharacter, Unreal's traces) and the tests (boxes).
bool FindClimbPath(const V3& Feet, const V3& Fwd, double Radius, const ClimbRay& Ray, const ClimbRoom& Room, ClimbPath& Out);
// A ray against her boxes (design frame), for the tests.
bool RayBoxes(const V3& From, const V3& To, const BodyCut& Body, const std::vector<ReachBox>& Parts, ClimbHit& Hit);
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
