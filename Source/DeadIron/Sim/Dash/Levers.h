// Her cab's levers drawn as they are set (the person, 30 Nov 2026: "the levers that I click on should move"):
// the gear stick in its gate, the notched levers (range, front axle, diff lock, handbrake, hand throttle,
// winch, AIR), the Scout's car handbrake and a tank's steering levers, each turned about its own pivot as
// Dead Iron turns it (controls/NotchLever.ts, GearStick.ts, CarHandbrake.ts, SteerLever.ts). Plain C++17,
// no Unreal types: the truck (Vehicle/DITruck) draws them, SimTest/Dash checks them. Docs/Dash.md.
//
// Each lever is a mesh of its own (Data/Vehicles/<kind>/parts/lever_<id>.glb), exported upright (Dead Iron's
// angle 0) about its pivot by Tools/vehicles/exporter; vehicle.json's `levers` say where it pivots, about
// which axes, and its notches. Her design frame: metres, x right, y up, -z forward.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronSim
{
struct Json;
struct CabControl;
}

namespace DeadIronDash
{
using DeadIronSim::Quat;
using DeadIronSim::V3;

enum class ELever : unsigned char
{
	Notch,        // turns about its X axis to a notch's angle (positive leans it back, toward her driver)
	Stick,        // the gear stick: a ball joint, leaned across the gate a plane at a time and fore and aft
	CarHandbrake, // the Scout's: lies along the tunnel, lifted about its X axis from Rest (off) to Top (on)
	Steer,        // a tank's steering lever: from Rest (forward) to Back as it is pulled
	Pull,         // a dash knob or button (Docs/CabInteriors.md): slides along its Y axis by Travel times its value
	              // (an engine stop pulled out, a starter button pressed in: Travel < 0)
};

struct CabLever
{
	std::string Id;   // the control's id: gear, range, fourWD, diffLock, handbrake, handThrottle, winch, ctis, leverL, leverR
	std::string Mesh; // lever_<id>
	ELever Control = ELever::Notch;
	V3 Pivot;                                   // design frame
	V3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};       // its axes (design frame)
	std::vector<std::pair<double, double>> Notches; // (value, angle rad), forward to back as Dead Iron lists them
	int Home = -1;                              // a sprung lever's notch (the winch)
	double PlaneAngle = 0.2, DepthAngle = 0.24; // the stick's lean a plane across and a slot fore or aft (rad)
	int Forward = 4;                            // her forward gears
	double Rest = 0.0, Top = 0.0;               // a car handbrake's angles off and on; a steering lever's forward...
	double Back = 0.0;                          // ...and pulled right back
	int Side = 0;                               // a steering lever's side (0 left, 1 right)
	double Travel = 0.0;                        // a pull knob's slide out of the dash at value 1 (m; < 0 presses in)
	bool bSwitch = false;                       // a dash switch, knob or button (clicked, not dragged: its pick stays cabs.json's)
};

// Her levers from her vehicle.json (its `levers`; none for a kind without). False if there is no list.
bool ReadLevers(const DeadIronSim::Json& Vehicle, std::vector<CabLever>& Out);
bool ReadLeversFile(const std::string& Path, std::vector<CabLever>& Out, std::string* Error = nullptr);
const CabLever* FindLever(const std::vector<CabLever>& Levers, const std::string& Id);

// How a lever stands: a notched lever's (or handbrake's, steering lever's) angle; the stick's place in its gate.
struct LeverPose
{
	double Angle = 0.0;
	double Plane = 0.0, Depth = 0.0; // the stick: planes across (R's is -1), and -1 back .. 1 forward
	double Slide = 0.0;              // a pull knob: metres out along its Y axis
	bool operator==(const LeverPose& O) const { return Angle == O.Angle && Plane == O.Plane && Depth == O.Depth && Slide == O.Slide; }
};

// Where a lever stands for a value: a notched lever's value (range 1 HIGH, front axle / diff lock / handbrake
// 1 in, hand throttle 0..1, winch and AIR -1..1; between notches it stands between their angles); the stick's
// gear (-1 R, 0 neutral, 1..); a car handbrake's 0 off .. 1 on; a steering lever's pull 0..1.
LeverPose PoseFor(const CabLever& L, double Value);
// The stick's place for a gear in a box of Forward gears (Dead Iron's gearSlots).
void GearSlot(int Forward, int Gear, double& Plane, double& Depth);

// How fast a drawn lever goes to where it is set: rad/s for an angle, planes (or slots) a second for the stick.
struct LeverTuning
{
	double Turn = 7.0;
	double Gate = 9.0;
	double Slide = 0.25; // m/s, a pull knob
};
// A lever's pose Dt s on toward Want. The stick goes through the gate: back to the crossway before it goes across.
LeverPose StepPose(const CabLever& L, const LeverPose& Now, const LeverPose& Want, double Dt, const LeverTuning& T = LeverTuning());

// The turn (design frame, about its pivot) that stands the upright lever as Pose has it.
Quat LeverTurn(const CabLever& L, const LeverPose& Pose);
// How far (design frame) a pull knob stands out of its rest place as Pose has it (zero for the rest).
V3 LeverSlide(const CabLever& L, const LeverPose& Pose);
// How far (rad) a lever stands from upright as Pose has it.
double TurnAngle(const Quat& Q);

// A lever's control for the pick as the lever stands now (the person, 30 Nov 2026: "When trying to move the
// blue lever it always seems to move the red"): cabs.json puts a lever's click point at its knob stood
// upright with a reach covering its whole throw, so three levers 11 cm apart overlapped; here its knob is
// where it stands (RestAt, the upright knob, turned by Pose about its pivot), its shaft runs from its
// pivot, and the reach is its knob's own size. Only notched levers and the stick (a car handbrake's and a
// steering lever's points are not upright knobs).
constexpr double KnobReach = 0.05; // m round the knob and shaft
void LiveLever(DeadIronSim::CabControl& C, const V3& RestAt, const CabLever& L, const LeverPose& Pose);
} // namespace DeadIronDash
