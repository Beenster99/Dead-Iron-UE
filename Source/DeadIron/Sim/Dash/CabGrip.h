// Working the cab's controls with the mouse, as Dead Iron's desktop hand does (controls/Control.ts,
// NotchLever.ts, Wheel.ts; player/desktopController.ts): a click on a switch throws it, the starter is
// held while the button is, a lever or the gear knob is taken by holding the button and moved by
// dragging the mouse (forward pushes it, back pulls it), and the steering wheel is held and turned by
// dragging the mouse across. Plain C++17, no Unreal types: the truck (Vehicle/DITruck) reads it, and
// SimTest/Dash checks it. Docs/Dash.md.
//
// The person (30 Nov 2026): "Lclick for start, ignition, off, lights and hold for all knobs, gear knob,
// high ration, 4WD, Diff, winch controls. Holding on to the steering wheel is the same - hold LClick and
// drag mouse."
//
// A lever's places are its notches, counted from forward (0) to back, as Dead Iron's NotchLever lays them
// (truckView.ts): range forward HIGH, front axle forward 2WD, diff lock forward open, handbrake back ON,
// hand throttle back for more revs, AIR forward to let the tyres down, the winch back to wind in (sprung
// to its middle). The gear knob: forward is a higher gear.
#pragma once

#include <string>

#include "Vehicle/VecMath.h"

namespace DeadIronSim
{
struct CabSeat;
}

namespace DeadIronDash
{
using DeadIronSim::V3;

enum class EGrip : unsigned char
{
	None,   // not a control the mouse works
	Click,  // thrown by a click (the master switch, the stop knob, the lamps, the work lights)
	Held,   // on while the button is held (the starter)
	Lever,  // taken and dragged (the gear knob, range, front axle, diff lock, handbrake, hand throttle, winch, AIR, a tank's steering levers)
	Wheel,  // the steering wheel, turned by dragging across
};

EGrip GripOf(const std::string& Id);

// How far a drag goes (the mouse's units, as Unreal's mouse look hands them over, scaled by the look speed).
struct GripTuning
{
	double Notch = 45.0;      // a lever moves a notch for this much drag
	double Steer = 0.0032;    // the wheel turns this share of full lock per unit of drag across (Dead Iron: 0.012 rad/px)
	double Still = 6.0;       // less drag than this and a press and let go is a click
};

// A lever in hand: where it was taken, and the drag since. Back is positive (pulled toward you).
struct LeverGrip
{
	int Start = 0;       // its notch when taken
	int Last = 0;        // its last notch: the highest place it can go
	int Home = -1;       // a sprung lever's notch to go back to when let go (-1: it stays)
	double Pulled = 0.0; // drag back since taken
	bool bMoved = false; // dragged further than Still at some point
};

LeverGrip TakeLever(int Notch, int Last, int Home = -1);
// Dragged by Back (mouse back, toward you, positive): the notch it is in now.
int DragLever(LeverGrip& G, double Back, const GripTuning& T);
// Let go: the notch it rests in. Not dragged (a click), it moves one notch: back with bBackClick, else forward,
// so a quick click still works a lever as the keys do; a sprung lever goes home.
int LetGoLever(const LeverGrip& G, bool bBackClick, const GripTuning& T);

// The wheel: the steering after a drag of Across (mouse right positive), from Steer (-1..1, right positive).
double SteerDrag(double Steer, double Across, const GripTuning& T);

// Whether a look along Dir from From (her design frame, unit Dir) falls on her steering wheel (its rim or
// spokes, within a hand of its rim), and how far along. False for a seat with none, or a look missing it.
bool PickWheel(const DeadIronSim::CabSeat& Seat, const V3& From, const V3& Dir, double& Along);

// ---- The view from behind her ----
// The person (30 Nov 2026): "Third person is behind the vehicle and we need to add a zoom in and zoom out on
// this view (up and down on the Dpad). When we turn the third person camera around it should return to
// centre gently after a few seconds (unless the view is held by the user)."
// The person (15 Dec 2026), replacing the return to centre: "when in 3rd person and driving the right joystick
// should move the camera around (as it does now) but it should stay in the place where it is left and not
// return to centre". So the look keeps its angle round her: it turns with her, and never eases back.
struct ChaseTuning
{
	double Near = 0.5;        // the arm's length can be this share of her own...
	double Far = 2.2;         // ...to this
	double Step = 1.15;       // a notch of the mouse wheel changes it by this factor
	double HeldRate = 1.0;    // a D-pad held changes it by e^(this) a second
};

// The zoom (a factor on her arm's length) after Notches of the wheel (positive: further away).
double ChaseZoom(double Zoom, double Notches, const ChaseTuning& T);
// The zoom after Dt s with the D-pad held (Dir +1 further, -1 nearer).
double ChaseZoomHeld(double Zoom, int Dir, double Dt, const ChaseTuning& T);
// The view's yaw (degrees) once she has turned from WasYaw to NowYaw: it keeps its angle round her, the
// short way (so a look left at her side stays at her side however she turns).
double TurnWith(double LookYaw, double WasYaw, double NowYaw);
} // namespace DeadIronDash
