// The shed's air compressor (the person, 3 Dec 2026: "Better air compressor model - then add startup switches,
// needs to be plugged in"; "The impact wrench needs to be plugged in to the air compressor and then the speed is
// 4x for bolt removal"). Plain C++17, tested in SimTest/Bench.
//
// Plugged in (a wall socket or a generator: Lights/DIWorkPower) and switched on at its red switch, its motor
// pumps the tank up to CutOut bar and stops; the tank leaks down (and the tools take air) until CutIn, when the
// motor starts again. The air tools work while the tank has Works bar or more: the tyre pump fills four times as
// fast, and the impact wrench, its hose in one of the couplers, undoes bolts four times as fast.
#pragma once

#include <algorithm>

namespace DeadIronBench
{
namespace Air
{
constexpr double CutOut = 8.0;       // bar: the pressure switch stops the motor
constexpr double CutIn = 6.0;        // bar: and starts it again
constexpr double Works = 4.0;        // bar: the air tools work at this or more
constexpr double Fill = 0.2;         // bar a second the motor pumps (empty to full in 40 s)
constexpr double Leak = 0.02;        // bar a second it leaks down with nothing using it
constexpr double ToolUse = 0.15;     // bar a second an air tool takes while it's working
constexpr double MotorW = 1500.0;    // W while the motor runs (a 2 kW generator can run it)
constexpr int Couplers = 2;          // quick-release couplers on its manifold
}

struct AirTank
{
	double Bar = 0.0;
	bool bMotor = false;   // the motor running now

	// Dt seconds: switched on (bOn) with power (bPowered), Using air tools working.
	void Step(double Dt, bool bOn, bool bPowered, int Using)
	{
		if (Dt <= 0.0) return;
		const bool bCan = bOn && bPowered;
		if (!bCan) bMotor = false;
		else if (Bar >= Air::CutOut) bMotor = false;
		else if (Bar <= Air::CutIn) bMotor = true;
		if (bMotor) Bar += Air::Fill * Dt;
		Bar -= (Air::Leak + Air::ToolUse * std::max(0, Using)) * Dt;
		Bar = std::clamp(Bar, 0.0, Air::CutOut);
	}
	bool HasAir() const { return Bar >= Air::Works; }
	double DrawW() const { return bMotor ? Air::MotorW : 0.0; }
};
} // namespace DeadIronBench
