// TYRES THAT WEAR, AND THE TYRE CHANGER (the person, 3 Dec 2026: "a proper industrial wheel tool like Torque
// Shed's"; 7 Dec, asked what it is for: "Both": tyres wear with the miles and the changer puts new ones on, and
// tyre upgrades need it). Plain C++17.
//
// TREAD. Each wheel's tyre carries a "tread" fault on her wheel's slot (wheel0, wheel1..): 0 new, 1 bald. It wears
// with the ground it rolls over (BaldKm to bald) and faster with wheelspin (SpinWear a metre of slip). Past a
// quarter worn (GripFrom) it grips less: a little on tarmac (HardLoss), much more in mud (SoftLoss: a bald tyre clogs and slides).
// The fault goes with the wheel when it comes off (a loose wheel's faults), so a worn wheel is a worn wheel.
//
// THE CHANGER (Bench/ADITyreChanger on the "tyre_changer" upgrade's prop). A wheel off a truck is laid on its
// turntable, then, at the control column's four buttons in order:
//   Clamp    a click: the jaws grip the rim;
//   Bead     held BeadSeconds: the bead breaker pushes both beads off the rim;
//   Turn     held OffSeconds: the turntable turns the old tyre off over the mount head; held again OnSeconds:
//            a new tyre on (NewTyre pounds from the team's money, charged as it starts);
//   Inflate  held InflateSeconds: the bead seats with a bang and it's blown up to road pressure.
// Then Clamp again lets it go, a good wheel: its tread, perished and noTyre faults cleared. A broken (cracked)
// rim can't be saved here: it wants a new wheel from the parts book.
#pragma once

#include <algorithm>
#include <string>

namespace DeadIronBench
{
namespace Tyres
{
constexpr double BaldKm = 160.0;       // km of rolling from new to bald
constexpr double SpinWear = 1.0 / 20000.0;   // tread lost a metre of wheelspin (a burnout's 200 m: 1 %)
constexpr double HardLoss = 0.15;      // grip lost on tarmac, bald
constexpr double SoftLoss = 0.9;       // how much more grip mud takes, bald
constexpr double WornFrom = 0.6;       // "worn" in words from here; "bald" from BaldFrom
constexpr double BaldFrom = 0.9;

// The tread lost rolling Rolled m with Slipped m of wheelspin.
inline double Wear(double Rolled, double Slipped)
{
	return std::max(0.0, Rolled) / (BaldKm * 1000.0) + std::max(0.0, Slipped) * SpinWear;
}
constexpr double GripFrom = 0.25;      // a tyre grips as new until a quarter worn (so a short run is Dead Iron's own)
inline double Lost(double Tread) { return std::clamp((Tread - GripFrom) / (1.0 - GripFrom), 0.0, 1.0); }
inline double HardGrip(double Tread) { return 1.0 - HardLoss * Lost(Tread); }
inline double SoftLossMul(double Tread) { return 1.0 + SoftLoss * Lost(Tread); }
inline const char* Words(double Tread)
{
	return Tread >= BaldFrom ? "bald" : Tread >= WornFrom ? "worn" : Tread >= 0.25 ? "part worn" : "good";
}

enum class EStep : int
{
	Empty = 0,  // nothing on the turntable
	Laid,       // a wheel on it, not clamped
	Clamped,    // jaws on the rim
	BeadOff,    // both beads broken off the rim
	OldOff,     // the old tyre off: a bare rim
	NewOn,      // a new tyre on, flat
	Done        // blown up: a good wheel, still clamped
};
enum class EButton : int
{
	Clamp = 0,
	Bead,
	Turn,
	Inflate
};
constexpr double BeadSeconds = 3.0, OffSeconds = 4.0, OnSeconds = 4.0, InflateSeconds = 3.0;
constexpr int NewTyre = 60;

// How long a button is held to finish the step it does now (0: a click; -1: it does nothing now).
inline double HoldFor(EStep S, EButton B)
{
	switch (B)
	{
	case EButton::Clamp: return S == EStep::Laid || S == EStep::Done ? 0.0 : -1.0;
	case EButton::Bead: return S == EStep::Clamped ? BeadSeconds : -1.0;
	case EButton::Turn: return S == EStep::BeadOff ? OffSeconds : S == EStep::OldOff ? OnSeconds : -1.0;
	case EButton::Inflate: return S == EStep::NewOn ? InflateSeconds : -1.0;
	}
	return -1.0;
}
// The step after a button's work is done (Clamp at Done: unclamped, back to Laid, a good wheel to take off).
inline EStep After(EStep S, EButton B)
{
	if (HoldFor(S, B) < 0) return S;
	switch (B)
	{
	case EButton::Clamp: return S == EStep::Laid ? EStep::Clamped : EStep::Laid;
	case EButton::Bead: return EStep::BeadOff;
	case EButton::Turn: return S == EStep::BeadOff ? EStep::OldOff : EStep::NewOn;
	case EButton::Inflate: return EStep::Done;
	}
	return S;
}
// Whether starting this button's work now buys a new tyre (charged as it starts).
inline bool Buys(EStep S, EButton B) { return B == EButton::Turn && S == EStep::OldOff; }
// What to do next, in words.
inline const char* Next(EStep S)
{
	switch (S)
	{
	case EStep::Empty: return "Lay a wheel off a truck on the turntable";
	case EStep::Laid: return "Press Clamp to grip the rim";
	case EStep::Clamped: return "Hold Bead to break the beads off the rim";
	case EStep::BeadOff: return "Hold Turn to turn the old tyre off";
	case EStep::OldOff: return "Hold Turn to turn a new tyre on";
	case EStep::NewOn: return "Hold Inflate to seat the beads and blow it up";
	case EStep::Done: return "Press Clamp to let the wheel go";
	}
	return "";
}
// The faults a new tyre clears off a wheel (a cracked rim, "broken", stays: a new wheel for that).
inline bool NewTyreClears(const std::string& Fault) { return Fault == "tread" || Fault == "perished" || Fault == "noTyre"; }
} // namespace Tyres
} // namespace DeadIronBench
