// The fourth wall's two roller doors (Docs/Upgrades.md "Fourth wall and doors"; the person, 2026-12-01:
// "when I upgraded the shed with a fourth wall it put two very large roller doors in, are they usable?
// Can I close them?", and "make sure the two doors line up with the existing post (not the new centre
// line one you created for the doors)"). Plain C++17, no Unreal: the game (Upgrades/DIRollerDoor) and
// SimTest/Upgrades share it, and Tools/upgrades/make_upgrade_models.py draws the doors' channels, hoods
// and switches from the same numbers (its --check reads them from here).
//
// Frame: the fourth wall's own, which is the yard barn's (metres; x along the open front, + east; y up
// from the barn's floor; z across it, + into the barn, the open front at z -6.0). The barn's portal frame
// has one front column in the opening, at x -3.0 (Tools/shed/make_shed_models.py shed_frame_yard): the
// doors meet on it, the west door between the west pier and it, the east door between it and the east
// pier. Each door's slatted curtain runs in steel channels, one on the pier and one on the column, and
// rolls up into a hood under the header.
//
// A door is pressed (its switch, inside or out, or the curtain itself): open, it comes down; shut, it
// goes up; moving, it turns round. Coming down it never closes on anything: whatever stands in the
// doorway under it (a player, a truck, a part on the floor) sends it straight back up (Step's bBlocked).
// Nobody can be shut in or out: there's a switch on both faces, and a shut door opens from either side.
#pragma once

#include <vector>

namespace DeadIronRollerDoor
{
// The barn's front column the doors meet on (its flanges' half width) and the piers' inner faces.
constexpr double PostX = -3.0, PostHalf = 0.075;
constexpr double PierX = 10.56;
// The curtain's plane and thickness; the channels' width (x) and depth (z) round it.
constexpr double PlaneZ = -5.90, Thick = 0.016;
constexpr double ChannelW = 0.06, ChannelD = 0.08;
// How far a curtain's edge runs into its channel.
constexpr double Into = 0.03;
// The hood's underside: the doorway's clear height. Fully up, the bottom rail's underside hangs at OpenY.
constexpr double Clear = 4.20, OpenY = 4.10;
// One slat's height (the curtain is drawn as slats, each this tall, from the bottom rail up).
constexpr double Pitch = 0.10;
// A whole run, up or down (s).
constexpr double RunSeconds = 9.0;
// A truck goes under a door whose bottom is higher than this (m); lower, the door is solid to her.
constexpr double TruckClear = 3.2;
// The switches: on each pier, on its back (inside) and front (outside) faces, this far from the doorway
// (x, from the pier's inner face to the box's middle) and this high (the box's middle, m).
constexpr double SwitchIn = 0.40, SwitchY = 1.35;
// Each switch station's two buttons: UP this far above SwitchY, DOWN this far below (m).
constexpr double ButtonDY = 0.075;
// The round roller the curtain winds onto (the person, 2026-12-03: "make the roller round at the top and animate
// when the door goes up and down"): its axle's height and its place behind the curtain's plane (m, the frame's z),
// the bare barrel's radius, and the coil's radius fully wound (RollRadius at the top, kept under the header).
constexpr double RollY = 4.40, RollZ = -5.72, RollCore = 0.08, RollMax = 0.17;

// A door's curtain: from X0 to X1 (m, the fourth wall's frame), its edges in their channels.
struct Span
{
	double X0 = 0.0, X1 = 0.0;
	double Width() const { return X1 - X0; }
	double Mid() const { return 0.5 * (X0 + X1); }
};
// Door 0 is the west one (between the west pier and the column), 1 the east one.
constexpr int Doors = 2;
Span DoorSpan(int Door);
// Where a door's switches are (x; their y is SwitchY, their z the pier's back or front face).
double SwitchX(int Door);

enum class EEvent
{
	None,
	Started,    // set moving (from still)
	Turned,     // turned round by a press while moving
	Reversed,   // coming down, something under it: back up
	Refused,    // pressed to come down with something in the doorway: it stays up
	Shut,       // reached the floor
	Opened      // reached the top
};

struct State
{
	double Up = 1.0;   // 0 shut, 1 fully up
	int Dir = 0;       // +1 going up, -1 coming down, 0 still
	bool Moving() const { return Dir != 0; }
	bool IsShut() const { return Up <= 0.0 && Dir == 0; }
	bool IsOpen() const { return Up >= 1.0 && Dir == 0; }
};

// The bottom rail's underside above the floor (m).
double BottomY(const State& S);
// Whether a truck can pass under it now.
bool TruckCanPass(const State& S);
// A press: open → down, shut → up, stopped part way → up, moving → turned round. bBlocked: something is
// in the doorway now (a door never starts down on it).
EEvent Press(State& S, bool bBlocked);
// The UP and DOWN buttons of a switch station: UP sends it up (from shut, part way or coming down); DOWN sends it
// down (from open, part way or going up), unless something is in the doorway. A button that asks for what it's
// doing already, or where it is already, does nothing (None).
EEvent PressUp(State& S);
EEvent PressDown(State& S, bool bBlocked);
// One step of Dt s. bBlocked: something is under the curtain's bottom in the doorway this step; coming
// down, the door goes back up at once.
EEvent Step(State& S, double Dt, bool bBlocked);
// The slats drawn now: the height of each one's underside (m), from the bottom rail up, only those whose
// underside is below the hood (the rest are rolled up inside it).
void Slats(const State& S, std::vector<double>& Out);
// The roller: how much curtain is wound on (m: what has gone up past the hood's underside), the coil's
// radius then (m: the barrel and the curtain's turns on it, RollCore .. RollMax), and how far it has turned
// from shut (radians, + winding up): the length wound over the radius it was wound at, summed.
double Wound(const State& S);
double RollRadius(const State& S);
double RollAngle(const State& S);
// The truck sim's circles (x, z, r in the fourth wall's frame) along a door that's down far enough to stop
// a truck (none while she can pass under it). Appended to Out.
struct Circle
{
	double X = 0.0, Z = 0.0, R = 0.0;
};
void Circles(int Door, const State& S, std::vector<Circle>& Out);
} // namespace DeadIronRollerDoor
