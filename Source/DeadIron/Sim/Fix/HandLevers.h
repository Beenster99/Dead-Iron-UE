// Her levers worked by hand outside the cab, as they are drawn turning: the lift pump's priming lever and
// the injection pump's stop lever on the side of her engine (Dead Iron src/controls/HandLever.ts and
// src/view/truck/liveParts.ts at 64766a9), and the lever on her winch's own control box at her front
// (works.ts winchBox; Dead Iron had two buttons there, here one lever: back winds in, forward pays out).
// Plain C++ so SimTest can check that each one turns when it is worked (SimTest/Fix/hand_levers_test.cpp).
// The game draws them in Fix/DIHandLevers. Docs/Fix.md.
#pragma once

#include "Vehicle/VecMath.h"

namespace DeadIronFix
{
// An engine hand lever's shape: the arm's length to its knob (m), its full swing (rad), and how it is
// turned about its pivot's z (design frame) before it swings: the arm lies along -x turned by Base, and
// swings down by up to Max.
struct HandLeverShape
{
	double Length = 0.15;
	double Max = 0.95;
	double Base = 0;
	double Knob = 0.024; // the knob's radius (m)
};
HandLeverShape PrimerShape();
HandLeverShape StopShape();

// The primer's swing (0 up .. 1 down) Since seconds after a stroke began, a stroke taking Beat seconds:
// pressed down over the first 40%, let back up over the rest. At rest (Since < 0 or past the beat): 0.
double PrimerSwing(double Since, double Beat);

// The stop lever's swing: where it lies (her StopLever: 0 run .. 1 stop). Worked by hand it rocks: seized,
// a little at stop (Dead Iron's travel [1 - 0.04 - 0.1 * free, 1], a little more); free, well over and
// back. Phase is how far into the rocking it is (s), negative when nobody is working it.
double StopSwing(double Lies, bool Seized, double Free, double Phase);

// The arm's direction from its pivot (design frame, unit) at a swing (0..1).
DeadIronSim::V3 ArmDir(const HandLeverShape& S, double Swing);

// The winch box's lever (rad, about the box's own sideways axis): back for wind in (+1), forward to pay out
// (-1), upright at rest.
constexpr double WinchBoxThrow = 0.45;
double WinchBoxTilt(int Lever);

// Eased toward To at Rate (1/s) over Dt (frame-rate free).
double EaseTo(double From, double To, double Rate, double Dt);

// The winch box's faces: the way the box looks out (design frame, unit), from works.json's "face".
enum class EBoxFace : unsigned char { None, Fore, Aft, Left, Right };
EBoxFace BoxFaceOf(const char* Name);
DeadIronSim::V3 BoxOutward(EBoxFace F);
// The way the box's lever leans to wind in (design frame, unit): toward her cab, along her length. A box at
// her front or tail faces along her, so that is straight back into her (-BoxOutward); a box on her side
// (the Carrier's, by her tail) swings fore and aft along her side, not in and out (0.8.0, the person: "when
// pulling the cable in the handle should move to the driver's cab. when putting slack on the cable it
// should move to the back of the vehicle"). BoxZ: the box's z; CabZ: her driver's eye's z (a trailer: far ahead, where her tow truck is).
DeadIronSim::V3 WinchBoxWindIn(EBoxFace F, double BoxZ, double CabZ);
} // namespace DeadIronFix
