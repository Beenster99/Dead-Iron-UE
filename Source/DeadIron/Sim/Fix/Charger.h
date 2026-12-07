// The battery charger on the bench (Docs/Fix.md "Battery charger"; the person, 0.11.0: "we need to be able to pick
// up the cable ends and plug them onto the battery and have a switch to switch it on - have the display on the
// charger actually show the state of charge"). Plain C++17, no Unreal types; Source/DeadIron/Charger draws and
// works it, SimTest/Fix/locker_test checks it.
//
// A pair of batteries (the kit thing "batteries") carries how flat it is as its amount: 0 a charged pair (what a
// bought or a laid-out pair is), 100 a dead flat one. The pair that comes out of a truck when a charged pair goes
// in is as flat as she left it; the charger's two clamps on it and its switch on bring it back.
#pragma once

#include <algorithm>
#include <cstdio>
#include <string>

namespace DeadIronFix
{
// Seconds from dead flat to full, how far its leads reach from the charger (cm), and how charged a pair must be
// to be worth fitting (per cent).
constexpr double ChargerFullSeconds = 120.0;
constexpr double ChargerLeadCm = 250.0;
constexpr double FitChargeMin = 80.0;

// A pair's charge (per cent) from its kit amount, and back.
inline double PairCharge(double KitAmount) { return std::clamp(100.0 - KitAmount, 0.0, 100.0); }
inline double PairAmount(double ChargePct) { return std::clamp(100.0 - ChargePct, 0.0, 100.0); }

// A pair's charge after Dt seconds: it rises only with the charger switched on and its clamps on the pair.
inline double Charged(double Pct, bool bOn, bool bClamped, double Dt)
{
	if (!bOn || !bClamped || Dt <= 0) return std::clamp(Pct, 0.0, 100.0);
	return std::clamp(Pct + 100.0 / ChargerFullSeconds * Dt, 0.0, 100.0);
}

// What its display reads: "OFF" switched off; "- -" on with its clamps on nothing; else the pair's state of
// charge ("37%"), "FULL" at the top.
inline std::string ChargerLcd(bool bOn, bool bClamped, double Pct)
{
	if (!bOn) return "OFF";
	if (!bClamped) return "- -";
	if (Pct >= 99.5) return "FULL";
	char B[16];
	std::snprintf(B, sizeof B, "%d%%", int(Pct + 0.5));
	return B;
}

// What a pair is called by its charge.
inline std::string PairName(double Pct)
{
	if (Pct >= 99.5) return "Charged batteries";
	if (Pct < 15.0) return "Flat batteries";
	char B[48];
	std::snprintf(B, sizeof B, "Batteries (%d%% charged)", int(Pct + 0.5));
	return B;
}
} // namespace DeadIronFix
