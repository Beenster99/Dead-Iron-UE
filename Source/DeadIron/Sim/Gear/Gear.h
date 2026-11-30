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
};

struct Table
{
	std::vector<Kind> Kinds;
	const Kind* Find(const std::string& Prop) const;
};

// Reads {"kinds": {"<prop>": {"name", "move": "carry" | "push"}}}; false (and why) otherwise.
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
