// The yard's scrap skip and Mr Hughes's skip lorry (Docs/Scrap.md), plain C++17 with no Unreal types.
//
// The person's design (2026-12-16): the skip stands north of the shed from the start of a game. Right click a loose
// part and choose Scrap: it leaves you and lands in the skip as a real thing. Walk up to the skip and ask for it to
// be collected at any time. Here:
//
//   - WHAT IT FETCHES: scrap is paid by weight only, at the price list's scrap rate (Data/Shop/prices.json
//     trade.scrapPerKg, pounds a kilo), worked in pence and paid in whole pounds when the lorry takes the skip.
//   - WHAT IT TAKES: no more than mostKg in all, and only while there's room (a part lands with its top no more
//     than `heap` over the rim): Room.
//   - THE LORRY'S RUN: one function of the time since the call (Run::At), the same on every machine, so the
//     lorry, its arms, its legs, its wheels and the skip on its chains are where the host has them without
//     sending them: it comes in from the way out, reverses up to the skip, puts its legs down, swings its arms
//     back, hooks on, lifts the skip over onto its bed and drives off; `away` seconds later it brings the skip
//     back empty and sets it down where it was.
//
// Frames: the SKIP's (its home on the ground, cm: +y along it, z up; the lorry picks it from its -y end) and the
// LORRY's (the middle of its rear axle on the ground, cm: +x forward, z up). Yaw in degrees, Unreal's sense (+x
// toward +y).
#pragma once

#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronScrap
{
struct P2
{
	double X = 0.0, Y = 0.0;
};

struct Pose
{
	double X = 0.0, Y = 0.0, Yaw = 0.0;
};

struct SkipShape
{
	double Length = 366, Width = 168, BaseLength = 260, BaseWidth = 152, Height = 130, Floor = 11, Skids = 10;
	double LugAlong = 100, LugUp = 85, LugOut = 95;
	double MostKg = 4000, Heap = 30, Out = 70;
};

struct LorryShape
{
	double PivotX = -120, PivotZ = 170, Arm = 340, ArmSide = 112, ChainDrop = 254.5;
	double Theta0 = 29.9, Theta1 = 125, RestTheta = 125;
	double BedTop = 109, BedRear = -60, CabBack = 300, Front = 490, Rear = -140;
	double FrontAxle = 360, WheelR = 50, Track = 196, Width = 240;
	double LegX = -130, LegDrop = 45;
	double RamAnchorX = -10, RamAnchorZ = 95, RamOnArm = 140;
	double Drive = 600, Turn = 280, Back = 120, Ramp = 2.5;
	double LegsTime = 2.5, SwingTime = 7, HookTime = 4, LiftTime = 10, SettleTime = 1.5;
};

struct Tuning
{
	SkipShape Skip;
	LorryShape Lorry;
	double Wait = 20, Away = 240;
	std::vector<Pose> In = {{-11600, -750, 0}, {-800, -750, 0}, {0, -1550, -90}};
	std::vector<Pose> Out = {{0, -1550, -90}, {-800, -2350, 180}, {-11600, -2350, 180}};
	// Data/Scrap/skip.json (missing values keep these). False, and why, if it can't be read.
	bool Read(const DeadIronSim::Json& J, std::string* Why = nullptr);
};

// ---- what scrap fetches -------------------------------------------------------------------------------------

// Pence for Kg at PerKg pounds a kilo (never under 0).
int Pence(double Kg, double PerKg);
// "45p", "£4.12".
std::string Money(int Pence);
// The whole pounds paid for that much (the pence over are Mr Hughes's).
int PoundsPaid(int Pence);

// ---- what it takes --------------------------------------------------------------------------------------

enum class ERoom
{
	Fits,
	TooHeavy,   // over mostKg with it in
	NoSpace,    // it would stand over the heap line
	Away,       // the skip is on Mr Hughes's lorry, or about to be
};
// Whether a part of Kg fits on top of InKg already in it, its top landing at TopZ (cm over the skip's bottom; < 0:
// no spot found, as good as no space).
ERoom Room(const Tuning& T, double InKg, double Kg, double TopZ, bool bAway);
// The words for a refusal ("The skip is full: 4,000 kg is all it takes").
std::string RoomWords(const Tuning& T, ERoom R);

// The skip's inside: whether a point (the skip's frame, cm, z over its bottom) is in it (over its floor, within its
// tapering sides and ends, under its rim plus the heap).
bool Inside(const Tuning& T, double X, double Y, double Z);
// Its inner half-length and half-width (cm) at height Z over its bottom.
void InnerHalf(const Tuning& T, double Z, double& HalfY, double& HalfX);

// ---- the lorry --------------------------------------------------------------------------------------------

// The arms at Theta: their tips in the lorry's frame (x forward, z up; cm).
P2 Tip(const LorryShape& L, double Theta);
// Where the skip's middle and bottom are when it hangs on its chains with the arms at Theta (lorry frame, cm).
P2 SkipHung(const LorryShape& L, double Theta);
// The pick spot: the lorry's pose in the skip's frame when its arms at Theta0 have the skip's lugs under its tips.
Pose PickPose(const LorryShape& L);
// The lorry's lowest clearance over the skip while it lifts it (cm: the skip's bottom over the bed or the arm
// towers where the skip is over the lorry; < 0 means they meet), sampled from Theta0 to Theta1.
double LiftClearance(const LorryShape& L, const SkipShape& S, int Samples = 200);

enum class EPhase
{
	Waiting,    // called; the lorry not yet set off
	Coming,     // driving in
	Reversing,  // backing up to the skip
	LegsDown,
	Swing,      // the arms over to the skip (or back over the bed with none)
	Hook,       // the chains on (or off)
	Lift,       // the skip up onto the bed (or down off it)
	LegsUp,
	Leaving,    // pulling out and away
	Gone,       // out of the yard with it (or done, bringing it back)
	Done,
};
const char* PhaseName(EPhase P);

enum class ESkipAt
{
	Ground,     // at home on the ground
	Hung,       // on its chains under the arms
	Bed,        // on the lorry's bed
	Away,       // gone with the lorry
};

struct RunState
{
	EPhase Phase = EPhase::Waiting;
	bool bReturning = false;   // the second trip, bringing it back
	bool bLorry = false;       // the lorry is to be seen
	Pose Lorry;                // in the skip's frame
	double Travelled = 0.0;    // cm along its path (the wheels' turn)
	double Steer = 0.0;        // the front wheels' angle (degrees, + to the left of its +x)
	double Speed = 0.0;        // cm/s, + forward
	double Theta = 125;        // the arms
	double Legs = 0.0;         // 0 up .. 1 down
	ESkipAt Skip = ESkipAt::Ground;
	bool bChains = false;      // the chains on the skip
	double Load = 0.0;         // 0..1: how hard its engine works (idle .. pulling / the pump)
};

// The whole run, both trips, as one timeline from the call (t = 0).
class Run
{
public:
	explicit Run(const Tuning& T);
	RunState At(double T) const;
	// When the skip is hooked on (its contents are the lorry's from then), when the lorry has it up on its bed
	// (Mr Hughes pays), when it is out of sight with it (its contents go), when it is set down again (empty: the
	// skip takes scrap again) and when the lorry has left the second time (the run is over).
	double HookedAt() const { return THook; }
	double PaidAt() const { return TPaid; }
	double GoneAt() const { return TGone; }
	double BackAt() const { return TBack; }
	double DoneAt() const { return TDone; }
	// The path's length in, out (cm) and the reversing leg's.
	double InLength() const { return InPath.Length(); }
	double OutLength() const { return OutPath.Length(); }
	double BackLength() const { return BackPath.Length(); }
	// A pose on a leg by distance along it (for tests: the paths' smoothness and what they pass).
	Pose OnIn(double D) const { return InPath.At(D); }
	Pose OnOut(double D) const { return OutPath.At(D); }

	struct Path
	{
		// Cubic Bezier pieces between poses, sampled by arc length.
		struct Piece
		{
			P2 A, B, C, D;
			std::vector<double> Lengths;   // cumulative at each sample
		};
		std::vector<Piece> Pieces;
		bool bReverse = false;
		void Make(const std::vector<Pose>& Poses, bool bReverse);
		double Length() const;
		Pose At(double D) const;   // the lorry's heading (its +x), whichever way it moves
	};

private:
	Tuning Tune;
	Path InPath, BackPath, OutPath;
	// One trip's step times from its start (s).
	struct Trip
	{
		double Come = 0, Back = 0, LegsDown = 0, Swing = 0, Hook = 0, Lift = 0, LegsUp = 0, Leave = 0;
		double End() const { return Come + Back + LegsDown + Swing + Hook + Lift + LegsUp + Leave; }
	} Times;
	double TTrip1 = 0, TTrip2 = 0;
	double THook = 0, TPaid = 0, TGone = 0, TBack = 0, TDone = 0;
	// Distance along a leg of length L after t of a run at speed V that starts and ends at rest (ramp seconds
	// each end); its speed then in Speed.
	double Along(double L, double V, double t, double* Speed) const;
	double LegTime(double L, double V) const;
	void TripAt(double t, bool bSecond, RunState& S) const;
};
} // namespace DeadIronScrap
