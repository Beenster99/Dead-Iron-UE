// Cab lights, wipers and screen rain (Source/DeadIron/Sim/Vehicle/CabKit, Docs/CabLightsWipers.md).
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

#include "simtest.h"
#include "Vehicle/Cab.h"
#include "Vehicle/CabKit.h"
#include "Vehicle/SimJson.h"

using namespace DeadIronSim;

int main()
{
	char What[256];
	std::map<std::string, CabSeat> Cabs;
	SIMTEST_SECTION("Every cab has a light and its switch; every windscreen its wipers and their switch");
	if (!SIMTEST_CHECK(ReadCabsFile("Data/Vehicles/cabs.json", Cabs), "cabs.json reads")) return SimTest::Finish("cab_lights_test");
	std::map<std::string, std::vector<WiperDef>> Wipers;
	SIMTEST_CHECK(ReadWipersFile("Data/Vehicles/_wipers/wipers.json", Wipers), "Data/Vehicles/_wipers/wipers.json reads");
	std::map<std::string, V3> Today;
	SIMTEST_CHECK(ReadCabLightsFile("Data/Vehicles/cab_lights.json", Today), "Data/Vehicles/cab_lights.json reads");
	for (const auto& [Kind, Seat] : Cabs)
	{
		std::snprintf(What, sizeof What, "%s: a cab light switch in her cab", Kind.c_str());
		SIMTEST_CHECK(Seat.Find("cabLight") != nullptr, What);
		std::snprintf(What, sizeof What, "%s: a cab light hung over the seats", Kind.c_str());
		SIMTEST_CHECK(Today.count(Kind) > 0, What);
		if (Today.count(Kind))
		{
			std::snprintf(What, sizeof What, "%s: her cab light (%.2f m up) is over her eyes (%.2f)", Kind.c_str(), Today[Kind].y, Seat.Eye.y);
			SIMTEST_CHECK(Today[Kind].y > Seat.Eye.y - 0.7, What);
		}
		const bool bScreen = Kind != "thane";
		std::snprintf(What, sizeof What, "%s: %s", Kind.c_str(), bScreen ? "two wipers and their switch" : "no windscreen: no wipers, no switch");
		SIMTEST_CHECK(bScreen ? (Wipers[Kind].size() == 2 && Seat.Find("wipers")) : (Wipers[Kind].empty() && !Seat.Find("wipers")), What);
		for (const WiperDef& W : Wipers[Kind])
		{
			std::snprintf(What, sizeof What, "%s %s: swings %.0f degrees, %.2f m long, square to its spindle", Kind.c_str(), W.Part.c_str(), W.SweepDeg, W.Reach);
			SIMTEST_CHECK(std::fabs(W.SweepDeg) >= 30.0 && std::fabs(W.SweepDeg) <= 95.0 && W.Reach > 0.25 && std::fabs(W.Park.Dot(W.Axis)) < 0.05, What);
			// Swung, it stays on the glass's plane and goes up (or in, hung from the top rail) from parked.
			const V3 Top = W.At(W.SweepDeg);
			std::snprintf(What, sizeof What, "%s %s: at the top of its swing it lies along the glass", Kind.c_str(), W.Part.c_str());
			SIMTEST_CHECK(std::fabs(Top.Dot(W.Axis)) < 0.05 && std::fabs(Top.Length() - 1.0) < 1e-6, What);
		}
	}

	SIMTEST_SECTION("The wiper's stroke and when it last went over the glass");
	const double T = 1.4;
	SIMTEST_NEAR(CabKit::Swing(0.0, T), 0.0, 1e-9, "parked at the start of a stroke");
	SIMTEST_NEAR(CabKit::Swing(T / 2, T), 1.0, 1e-9, "at the top half way through");
	bool bAgree = true;
	for (double F = 0.05; F < 1.0; F += 0.1)
		for (double Ph = 0.0; Ph < T; Ph += 0.013)
		{
			const double Ago = CabKit::SinceWiped(F, Ph, T);
			// Ago seconds back the blade was at F (the stroke is periodic).
			const double Back = std::fmod(Ph - Ago + 10.0 * T, T);
			if (Ago < 0.0 || Ago > T || std::fabs(CabKit::Swing(Back, T) - F) > 1e-6) bAgree = false;
			// And nowhere since: what it went over in between, it went over less than Ago ago.
		}
	SIMTEST_CHECK(bAgree, "the blade was at every spot of its swing as long ago as SinceWiped says, within one stroke");

	SIMTEST_SECTION("The motor parks itself");
	CabKit::Motor M;
	M.Step(false, 1.0, T);
	SIMTEST_CHECK(!M.bRunning && M.SinceStop > 1e4, "never switched on: still, the glass never wiped");
	M.Step(true, 0.5, T);
	SIMTEST_CHECK(M.bRunning && std::fabs(M.Phase - 0.5) < 1e-9, "switched on: it runs");
	M.Step(false, 0.5, T);
	SIMTEST_CHECK(M.bRunning, "switched off mid-stroke: it finishes the stroke");
	M.Step(false, 0.5, T);
	SIMTEST_CHECK(!M.bRunning && M.Phase == 0.0 && M.SinceStop == 0.0, "then parks, the glass just wiped");
	M.Step(false, 3.0, T);
	SIMTEST_NEAR(M.SinceStop, 3.0, 1e-9, "and counts the time since");

	SIMTEST_SECTION("Rain on the screen");
	double Wet = 0.0;
	for (int i = 0; i < 100; i++) Wet = CabKit::StepScreenWet(Wet, 0.8, false, 0.1);
	SIMTEST_NEAR(Wet, 0.8, 1e-9, "out in the rain it is wet in seconds");
	double Under = Wet;
	for (int i = 0; i < 300; i++) Under = CabKit::StepScreenWet(Under, 0.8, true, 0.1);
	SIMTEST_CHECK(Under < Wet && Under > 0.0, "under a roof it dries, slowly");
	SIMTEST_CHECK(CabKit::RefillSeconds(1.0, 0.0) < CabKit::RefillSeconds(0.2, 0.0) && CabKit::RefillSeconds(0.5, 15.0) < CabKit::RefillSeconds(0.5, 0.0),
		"drops come back faster in harder rain and at speed");

	SIMTEST_SECTION("Mist and snow on the glass");
	double Mist = 0.0;
	for (int i = 0; i < 3000; i++) Mist = CabKit::StepScreenMist(Mist, -2.0, 1.0, CabKit::ScreenWarmth(false, 0.0), 0.1);
	SIMTEST_CHECK(Mist > 0.9, "a cold wet morning mists the glass");
	double Cleared = Mist;
	for (int i = 0; i < 600; i++) Cleared = CabKit::StepScreenMist(Cleared, -2.0, 1.0, CabKit::ScreenWarmth(true, 1.0), 0.1);
	SIMTEST_CHECK(Cleared < 0.05, "the heater clears it within a minute");
	double Slow = Mist;
	for (int i = 0; i < 600; i++) Slow = CabKit::StepScreenMist(Slow, -2.0, 1.0, CabKit::ScreenWarmth(false, 1.0), 0.1);
	SIMTEST_CHECK(Slow > Cleared && Slow < Mist, "a warm engine alone clears it slowly");
	double Warm = 0.0;
	for (int i = 0; i < 3000; i++) Warm = CabKit::StepScreenMist(Warm, 15.0, 1.0, 0.0, 0.1);
	SIMTEST_CHECK(Warm == 0.0, "never on a mild day");
	double Snowed = 0.0;
	for (int i = 0; i < 1200; i++) Snowed = CabKit::StepScreenSnow(Snowed, 1.0, false, -3.0, CabKit::ScreenWarmth(false, 0.0), 0.1);
	SIMTEST_CHECK(Snowed > 0.99, "snow settles on a cold screen");
	double Under2 = 0.0;
	for (int i = 0; i < 1200; i++) Under2 = CabKit::StepScreenSnow(Under2, 1.0, true, -3.0, 0.0, 0.1);
	SIMTEST_CHECK(Under2 == 0.0, "none under a roof");
	for (int i = 0; i < 700; i++) Snowed = CabKit::StepScreenSnow(Snowed, 0.0, false, -3.0, CabKit::ScreenWarmth(true, 1.0), 0.1);
	SIMTEST_CHECK(Snowed == 0.0, "the heater melts it off");
	return SimTest::Finish("cab_lights_test");
}
