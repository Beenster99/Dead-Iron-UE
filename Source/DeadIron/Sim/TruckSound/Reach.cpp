#include "TruckSound/Reach.h"

#include <cmath>

namespace DeadIronSim
{
namespace
{
// Metres. A cab's lever is a click across a yard, not across a field; an engine carries further than her tools.
const FReach Table[int(EReach::Count)] = {
	{1.5, 13.5},  // Cab: silent by 15 m
	{1.5, 18.5},  // Hand: 20 m
	{2.0, 33.0},  // Tool: 35 m
	{1.5, 35.0},  // Machine: 36.5 m
	{3.0, 47.0},  // Ground: 50 m
	{3.0, 57.0},  // Loud: 60 m
	{4.0, 60.0},  // Engine: 64 m
};
const char* Names[int(EReach::Count)] = {"cab", "hand", "tool", "machine", "ground", "loud", "engine"};
} // namespace

const FReach& ReachOf(EReach R)
{
	const int I = int(R);
	return Table[I >= 0 && I < int(EReach::Count) ? I : 0];
}

const char* ReachName(EReach R)
{
	const int I = int(R);
	return I >= 0 && I < int(EReach::Count) ? Names[I] : "?";
}

double HeardAt(EReach R, double Metres)
{
	const FReach& F = ReachOf(R);
	if (Metres <= F.Inner) return 1.0;
	if (Metres >= F.Silent() || F.Falloff <= 0) return 0.0;
	const double T = (Metres - F.Inner) / F.Falloff;
	return std::pow(10.0, -60.0 * T / 20.0);
}
} // namespace DeadIronSim
