// A game controller (an Xbox pad), as Dead Iron plays it (reference/dead-iron-64766a9: player/gamepad.ts,
// app/App.ts PAD_SEAT and driveFromSeat, app/promptBar.ts PAD_FOOT and PAD_SEAT, config.ts `gamepad`).
// Plain C++17, no Unreal: the sticks' and triggers' shaping, and Dead Iron's whole button layout as a
// table, so SimTest can hold the game's defaults (Game/DIKeys) and the F1 topic (controller.md) to it.
//
// The buttons themselves are rebindable in Settings > Controls > Key bindings (Game/DIKeys, the pad
// column). The sticks and triggers are not, as in Dead Iron. Docs/Controller.md.
#pragma once

#include <vector>

namespace DeadIronPad
{
// Dead Iron's CONFIG.gamepad, as it was at 64766a9.
struct FTuning
{
	static constexpr float DeadZone = 0.15f;      // slack round a stick's middle that is ignored
	static constexpr float LookRate = 2.2f;       // rad/s, the right stick pushed right over
	static constexpr float SteerCurve = 1.7f;     // the left stick's steering is its push to this power
	static constexpr float TriggerDead = 0.06f;   // a trigger pulled less than this is let go
	static constexpr float RunStick = 0.9f;       // on foot, the left stick pushed this far (past the dead zone) runs
	static constexpr float Tap = 0.35f;           // LB let go within this (s), with no combo meanwhile, is its own press
	static constexpr float RecoverHold = 2.0f;    // View + Menu held this long: stuck, back to the yard
};

constexpr float Pi = 3.14159265358979f;
// The look rate in degrees a second (Unreal's control rotation is in degrees).
constexpr float LookRateDegrees() { return FTuning::LookRate * 180.f / Pi; }

// A stick's axis with the slack round its middle taken out, -1..1 (gamepad.ts `stick`).
float Shape(float V, float Dead = FTuning::DeadZone);
// The wheel from the left stick's x: shaped, then raised to the curve, so small pushes are fine ones.
float Steer(float X, float Dead = FTuning::DeadZone, float Curve = FTuning::SteerCurve);
// A trigger as a pedal, 0..1 (pulled less than TriggerDead is let go; Dead Iron does not rescale it).
float Trigger(float V);
// On foot: the left stick (shaped, each axis) pushed right over runs.
bool Runs(float X, float Y);

// Dead Iron's buttons.
enum class EButton : unsigned char { None, A, B, X, Y, LB, RB, LT, RT, View, Menu, LS, RS, Up, Down, Left, Right };
const char* ButtonName(EButton B);   // as the prompts and the help write it: "A", "LB", "View", "D-pad up"

enum EPlace : unsigned char { Foot = 1, Seat = 2, Both = 3 };

struct FBinding
{
	const char* Id;        // the action, as Game/DIKeys names it ("Jump"); Dead Iron's own name when the port has none yet
	EPlace Where;
	EButton Button;
	bool bWithLB;          // LB held: the second set (gamepad.ts `combo`)
	bool bHold;            // works while held (the starter, the horn, the winch)
	bool bPorted;          // the port has this action now; false: kept free for when it comes
	const char* What;      // what it does, for the help
};

// The whole layout, on foot then in the seat. The analogue controls (sticks, triggers) are FTuning's.
const std::vector<FBinding>& Layout();

// Two bindings in the same place on the same button (and LB state). The table must have none, bar the
// pairs Dead Iron meant (A is both "use" and "work" on foot, as E and the left click were one there).
bool Clashes(const FBinding& P, const FBinding& Q);
} // namespace DeadIronPad
