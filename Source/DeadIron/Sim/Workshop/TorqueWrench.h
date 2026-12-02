// The digital torque wrench (the hot bar's "spanner" since 30 Nov 2026, Docs/Workshop.md "Torque"):
// a target torque set up or down in steps, a reading that climbs as a bolt is pulled up, a beep and its
// LEDs when the reading reaches the target. Plain C++ (SimTest/Workshop): the Unreal hands
// (Workshop/DIWorkshopHands) keep one on the owner's machine and draw it on the wrench's LCD
// (Workshop/DITorqueWrenchLook).
#pragma once

#include <algorithm>
#include <cstdio>
#include <string>

namespace DeadIronWorkshop
{
struct TorqueWrench
{
	static constexpr double Least = 10.0, Most = 650.0;   // Nm, the wrench's range
	static constexpr double Start = 50.0;
	static constexpr int Leds = 4;                       // per strip: three green as it nears, the fourth red

	double Target = Start;   // Nm, what it beeps at
	double Applied = 0.0;    // Nm, the reading now
	bool bBeeped = false;    // this pull has reached the target

	// A notch on the wheel: 5 Nm up to 100, 10 above (so a middling truck's wheel nuts, 450, are 45 notches from the start).
	static double StepFrom(double Nm, bool bUp) { return (bUp ? Nm >= 100.0 : Nm > 100.0) ? 10.0 : 5.0; }
	void Up(int Notches = 1)
	{
		for (int I = 0; I < Notches; ++I) Target = std::min(Most, Target + StepFrom(Target, true));
	}
	void Down(int Notches = 1)
	{
		for (int I = 0; I < Notches; ++I) Target = std::max(Least, Target - StepFrom(Target, false));
	}
	void Set(double Nm) { Target = std::clamp(Nm, Least, Most); }

	// A pull on a bolt, Frac of the way through its time (0..1): the reading climbs slowly while it runs
	// down and sharply as it bites. True on the one call it reaches the target: beep then.
	bool Pull(double Frac)
	{
		const double F = std::clamp(Frac, 0.0, 1.0);
		Applied = Target * F * F;
		if (F >= 1.0 && !bBeeped)
		{
			bBeeped = true;
			return true;
		}
		return false;
	}
	// Let go: the reading back to nothing.
	void Release()
	{
		Applied = 0.0;
		bBeeped = false;
	}
	// LEDs lit on each strip: one at a quarter of the target, two at half, three at three quarters (green),
	// all four at the target (the fourth red).
	int Lit() const
	{
		if (Target <= 0.0) return 0;
		const double S = Applied / Target;
		return S >= 1.0 ? 4 : (S >= 0.75 ? 3 : (S >= 0.5 ? 2 : (S >= 0.25 ? 1 : 0)));
	}
	// What the LCD shows: the reading while pulling, else the target.
	std::string Display() const
	{
		char B[16];
		std::snprintf(B, sizeof(B), "%.0f", Applied > 0.0 ? Applied : Target);
		return B;
	}
};
} // namespace DeadIronWorkshop
