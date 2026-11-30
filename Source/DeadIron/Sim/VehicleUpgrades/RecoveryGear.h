// Vehicle upgrades stage V3, recovery gear (Docs/VehicleUpgrades.md "Recovery gear"), plain C++17.
//
// Most recovery gear changes her winch's numbers (Data/Sim/Vehicles/<kind>.json "winch", read by
// Sim/Recovery's RecoverySpec from her own tuning) or the kit she carries (Upgrade::Kit). What is here
// is the rest: guards. A bullbar, a sump guard or rock sliders take the knocks that land in their
// zone instead of her panels: the panels get what the guard doesn't take, the guard is bent by what
// it does (so it wears, and the repair tools straighten it).
#pragma once

#include <string>

#include "VehicleUpgrades.h"

namespace DeadIronVehicleUpgrades
{
// Her body's outline in her design frame (m: x right, y up, forward -z), from her kind's tuning
// ("body.rub": Dead Iron's rub box around her).
struct Outline
{
	double FrontZ = -3, RearZ = 3;   // her ends
	double Half = 1, Sides = 1.1;    // half her width at the rub line, and at her sides
	double RubY = 0.85;              // the rub line's height
	bool Read(const Json& Tuning);
};

// Whether a knock at At, pushed Into her (unit), lands in a guard's zone:
//  - "front": within 0.6 m of her front, below 0.9 m over her rub line, hit from ahead;
//  - "under": low (below her rub line) and pushed up into her from below;
//  - "sills": along her sides between her ends, below 0.4 m over her rub line, hit from the side;
//  - "roof" (V5, the roll cage): more than 0.7 m over her rub line, hit from above or the side.
bool InZone(const std::string& Zone, const Outline& O, const V3& At, const V3& Into);

// What the guards on her do with a knock: Taken, the share of its depth they take (0 none; the most of
// any guard whose zone it is in, times how much that guard still does), and By, that guard's id.
struct Guarded
{
	double Taken = 0;
	std::string By;
};
Guarded GuardKnock(const Book& B, const Fitted& On, const Outline& O, const V3& At, const V3& Into);

// How much a guard is bent by the depth of knock it took (m): a few hard knocks wear it out.
double GuardBend(double TakenDepth);
} // namespace DeadIronVehicleUpgrades
