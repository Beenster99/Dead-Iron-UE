// Moving things about by hand, plain C++ (Docs/Gear.md): the one rule every held thing in the game
// follows (the person, 2026-11-29: "if I want to put something down it should be left click, with the
// wheel mouse for move away and towards and the highlight box for where it will be; this should be the
// same for all held objects"), and the shed's equipment that can be carried or pushed (Data/Gear/gear.json).
//
// Left mouse picks a thing up; what you carry shows an orange square on the floor where it will go down,
// arm's length plus a reach the mouse wheel moves (ReachStep a notch, ReachMin..ReachMax); left mouse
// (or G) puts it down there. Things on wheels are pushed instead: hold left mouse and it rolls in front
// of you, let go of the button and it stays; the wheel moves it nearer or further.
//
// The Unreal side is Source/DeadIron/Gear (FDICarryPlace for the square, UDIGearSubsystem, ADIGearState,
// UDICarryHands); SimTest/Gear tests this.
#pragma once

#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronGear
{
enum class EMove
{
	Carry,
	Push
};

struct Kind
{
	std::string Prop;   // the shed prop it is (layout.json's "prop"), or a DIGearKind_<id> tag's id
	std::string Name;   // "axle stand"
	EMove Move = EMove::Carry;
	// Its real weight (kg) and what it is made of (a Data/Physics/materials.json name): lying down it is a
	// Chaos body of that mass and that surface (Docs/Physics.md).
	double Kg = 20;
	std::string Mat = "steel";
	// False: it stays exactly where it is put, never a physics body (the ladder: it stands leaning where you
	// put it for the roof, Gear/DILoadSpace).
	bool bPhysics = true;
};

struct Table
{
	std::vector<Kind> Kinds;
	const Kind* Find(const std::string& Prop) const;
};

// Reads {"kinds": {"<prop>": {"name", "move": "carry" | "push", "kg", "mat"}}}; false (and why) otherwise.
bool ReadTable(const DeadIronSim::Json& J, Table& Out, std::string* Why = nullptr);

// ---- the square: where a carried thing goes down ----
// The wheel's notch (cm), and how far it can move the square from arm's length (cm).
constexpr double ReachStep = 25.0;
constexpr double ReachMin = -15.0;
constexpr double ReachMax = 300.0;
// Arm's length: from the middle of you to the near edge of what you carry (cm).
constexpr double ArmCm = 55.0;
// The wheel's notches (up: further) on a reach.
double StepReach(double Now, int NotchesFurther);
// How far ahead of you the square's middle is: arm's length, half the thing's depth, the reach.
double SquareAhead(double HalfDepth, double Reach);
// Whether a put-down the host is asked for is one the square could have shown: within the wheel's
// furthest reach of the one putting it down (plus slack for lag), and about the floor they stand on.
bool HostCanPutDown(double Dx, double Dy, double Dz, double HalfDepth);
// A shelf's board you look at takes what you carry (the person, 2026-11-30: "Items should be placeable on
// these shelves"): within ShelfReach of your feet across the floor and no higher than ShelfTop above them
// (cm from your feet to the spot on the board).
constexpr double ShelfReach = 220.0;
constexpr double ShelfTop = 200.0;
bool CanReachShelf(double Dx, double Dy, double Dz);
// On the board it lies square to the rack and wholly on it (0.10.0's gate: a can put down 10 cm off the
// middle of a board, turned as she stood, overlapped an upright and was thrown out onto the floor as it
// settled). Along, Deep: where the look landed, cm from the board's middle along the rack and from back to
// front. HalfWide, HalfDeep: the rack's own half sizes. HalfX, HalfY: the thing's, and YawToRack how it
// would be turned from the rack's length (degrees). It is turned to the nearest quarter turn (the other
// way round if only that fits between the uprights), moved in from the uprights and the edges, and may
// hang over the front and back by ShelfOverhang each if it is deeper than the board. bFits false: too
// big for this rack either way round.
constexpr double ShelfUpright = 5.0;
constexpr double ShelfOverhang = 6.0;
struct ShelfSpot
{
	double Along = 0.0, Deep = 0.0, YawToRack = 0.0;
	bool bFits = false;
};
ShelfSpot OnBoard(double Along, double Deep, double HalfWide, double HalfDeep, double HalfX, double HalfY, double YawToRack);

// ---- on rough ground (the person, 19 Dec 2026: "I should be able to put objects down in the field, I always
// get a red box") ----
// Out on the estate the ground under a thing's footprint is never flat: its box, tested from the one spot
// under its middle, went into the grass bank beside it and the square was red everywhere off the shed's floor.
// Heights: the ground's height (cm) at points across its footprint, the middle's first. It is laid resting on
// the highest of them (the ground itself is then left out of the room test; Chaos settles it down onto the
// rest), unless the ground falls away more than RoughMostCm under it: too steep or broken to lay it there.
constexpr double RoughMostCm = 45.0;
struct GroundRest
{
	double Z = 0.0;      // where its bottom rests
	double Spread = 0.0; // highest less lowest under it
	bool bOk = false;
};
GroundRest RestOnGround(const std::vector<double>& Heights);

// ---- pushing ----
struct Pose
{
	double X = 0, Y = 0, Yaw = 0;   // cm, degrees
};
// Where a pushed thing wants to be: its near edge arm's length plus Reach ahead of whoever pushes it,
// turned the way it was relative to them when they took hold (KeepYaw: its yaw minus theirs then).
Pose PushedAt(const Pose& Pusher, double HalfDepth, double Reach, double KeepYaw);
// One step of rolling after them: from Now towards Want over Dt seconds.
Pose Follow(const Pose& Now, const Pose& Want, double Dt);
// The reach a push may have (cm), nearer or further with the wheel.
constexpr double PushReachMin = 0.0;
constexpr double PushReachMax = 200.0;
double StepPushReach(double Now, int NotchesFurther);
// A pushed thing held back this far (cm) from where it wants to be for this long (s) is let go of
// (it caught on something while its pusher walked on).
constexpr double StuckCm = 160.0;
constexpr double StuckSeconds = 1.0;
// How far from a thing a player may take hold of it (cm, from their middle to its nearest side), and
// how near the host wants them.
constexpr double ReachToTake = 260.0;
constexpr double HostNear = 450.0;

// ---- the axle stands (the person, 2026-11-30: "put the axle stands underneath a jacked up or hoisted
// vehicle so that I can set it down on the axle stands", "The axle stands should have adjustable heights") ----
// Its pin is wound up from the stand's lowest (its model as made) in notches, up to StandRaiseMax (cm).
constexpr double StandRaiseStep = 2.5;
constexpr double StandRaiseMax = 32.5;
// The pin's raise a notch up or down from Now (cm, 0 .. StandRaiseMax).
double StepStandRaise(double Now, int NotchesUp);
// Put down under a point of hers Gap cm over the stand's lowest head: the highest notch that fits under it
// (she comes down at most a notch onto it); below 0 if even its lowest doesn't fit.
double StandRaiseUnder(double Gap);
// How far (cm, across the floor) a stand's middle may be from one of her jacking points to hold her there.
constexpr double StandHoldsCm = 20.0;

// Degrees into -180..180.
double Wrap(double Deg);
} // namespace DeadIronGear
