// Puddles on the estate's own worn ways (Sim/Wet/PuddleWater on Sim/Map/WornWays, Docs/Wet.md "Puddles that
// gather"): a couple of hours of heavy rain leave separate puddles along the wheel tracks; a long downpour on
// soaked ground joins them into strips; as it soaks away they part again. Run from the repository root (ctest does).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Ground/DigMap.h"
#include "Map/EstateGround.h"
#include "Wet/Puddle.h"
#include "Wet/PuddleWater.h"
#include "simtest.h"

using namespace DeadIronSim;

namespace
{
double Ch(const FDigMap& Map, int I, int J) { float V; Map.SampleChange(I, J, 1, 1, &V); return V; }
// Along a straight stretch of way: the wheel tracks' trough points (pressed over 2 cm), and of them how many
// stand under over 1 cm of water, and the separate wet runs along the deepest track's line.
struct FLook
{
	int Trough = 0, Under = 0, Runs = 0;
	double Longest = 0;
};

// (Water reads as water on screen from about this deep: MF_GroundRuts' puddle, half way up its smoothstep.)
constexpr double Seen = 0.01;

FLook Look(const FPuddleWater& W, const FDigMap& Map, double X, double Z, double Hx, double Hz, double Off, double Len)
{
	FLook L;
	const double C = Map.Config().Cell;
	bool In = false;
	double RunLen = 0;
	for (double S = -Len / 2; S <= Len / 2; S += C)
	{
		const double Px = X + Hx * S - Hz * Off, Pz = Z + Hz * S + Hx * Off;
		const int I = Map.GridOf(Px), J = Map.GridOf(Pz);
		if (Ch(Map, I, J) > -0.02) { In = false; continue; }
		++L.Trough;
		const bool Wet = W.DepthAt(I, J) > Seen;
		L.Under += Wet;
		if (Wet && !In) ++L.Runs, RunLen = 0;
		if (Wet) RunLen += C, L.Longest = std::max(L.Longest, RunLen);
		In = Wet;
	}
	return L;
}
} // namespace

int main()
{
	FEstateGround G;
	std::string Err;
	SIMTEST_CHECK(G.Load("Data/Maps/Estate", &Err), ("the estate's ground loads " + Err).c_str());
	if (G.Worn.Empty()) return SimTest::Finish("puddle_road_test");
	FEstateSurvey Survey(G);

	// Spots on ways round the yard (sim 3060, -1870): the first few points found 150 m apart on a way's middle.
	struct FSpot { double X, Z, Hx, Hz; };
	std::vector<FSpot> Spots;
	for (double R = 120; R < 900 && Spots.size() < 4; R += 37)
		for (double A = 0; A < 6.283 && Spots.size() < 4; A += 0.05)
		{
			const double X = 3060 + R * std::cos(A), Z = -1870 + R * std::sin(A);
			double Along, Across, Half;
			if (!G.Worn.Locate(X, Z, Along, Across, Half) || std::fabs(Across) > 0.2 || Half < 1.0) continue;
			bool Far = true;
			for (const FSpot& S : Spots) Far &= std::hypot(S.X - X, S.Z - Z) > 150;
			if (!Far) continue;
			// The way's heading: where Along grows.
			double A2, C2, H2;
			double Hx = 1, Hz = 0;
			for (double T = 0; T < 3.1416; T += 0.05)
				if (G.Worn.Locate(X + std::cos(T), Z + std::sin(T), A2, C2, H2) && std::fabs(std::fabs(A2 - Along) - 1.0) < 0.02 && std::fabs(C2 - Across) < 0.05)
				{
					Hx = std::cos(T), Hz = std::sin(T);
					break;
				}
			Spots.push_back({X, Z, Hx, Hz});
		}
	SIMTEST_CHECK(Spots.size() >= 3, "found ways to rain on");

	double Short = 0, Long = 0, After = 0, AfterRuns = 0, ShortRun = 0;
	int Counted = 0;
	for (const FSpot& S : Spots)
	{
		FDigMap Map;
		Map.SetWorn(&G.Worn);
		FPuddleConfig Cfg;
		Cfg.Radius = 16.0;
		FPuddleWater W(Cfg);
		W.Follow(S.X, S.Z, Map, Survey, 0.0);
		// The deepest track across the way, from its middle out to 1.5 m either side.
		double Off = 0, Deep = 0;
		for (double O = -1.5; O <= 1.5; O += 0.0625)
		{
			double Sum = 0;
			for (double T = -10; T <= 10; T += 0.5) Sum += Ch(Map, Map.GridOf(S.X + S.Hx * T - S.Hz * O), Map.GridOf(S.Z + S.Hz * T + S.Hx * O));
			if (Sum < Deep) Deep = Sum, Off = O;
		}
		// The track's floor along 20 m: its depth's spread.
		double Lo = 0, Hi = -1;
		for (double T = -10; T <= 10; T += 0.125)
		{
			const double D = Ch(Map, Map.GridOf(S.X + S.Hx * T - S.Hz * Off), Map.GridOf(S.Z + S.Hz * T + S.Hx * Off));
			Lo = std::min(Lo, D), Hi = std::max(Hi, D);
		}
		// The weather's wetness in the open as heavy rain falls from the usual 0.35 (EstateWeather: Soak 0.4 an hour
		// toward 1), and dries after (DryOpen 0.07 an hour toward 0.08, Drying taken as 1).
		double Open = 0.35;
		auto Rain = [&](double Hours, double R) {
			for (int K = 0; K < int(Hours * 120); ++K)
			{
				Open += (R * 0.4 * (1.0 - Open) - (R > 0 ? 0.0 : 0.07 * (Open - 0.08))) / 120.0;
				W.Step(30.0, R, 4, Puddle::Soaked(Open));
			}
		};
		Rain(2.0, 1.0);
		const double Open2 = Open;
		const FLook A = Look(W, Map, S.X, S.Z, S.Hx, S.Hz, Off, 20.0);
		Rain(8.0, 1.0);
		const FLook B = Look(W, Map, S.X, S.Z, S.Hx, S.Hz, Off, 20.0);
		Rain(8.0, 0.0);
		const FLook C = Look(W, Map, S.X, S.Z, S.Hx, S.Hz, Off, 20.0);
		std::printf("       open %.2f soaked %.2f at 2 h; way at (%.0f, %.0f), track %.2f m off, floor %.1f..%.1f cm: 2 h %d/%d under, %d runs (longest %.1f m); 10 h %d/%d, %d runs; 8 h dry %d/%d, %d runs\n",
			Open2, Puddle::Soaked(Open2), S.X, S.Z, Off, Lo * 100, Hi * 100, A.Under, A.Trough, A.Runs, A.Longest, B.Under, B.Trough, B.Runs, C.Under, C.Trough, C.Runs);
		if (A.Trough < 20) continue;
		++Counted;
		Short += double(A.Under) / A.Trough;
		ShortRun += A.Longest;
		Long += double(B.Under) / B.Trough;
		After += double(C.Under) / C.Trough;
		AfterRuns += C.Runs;
	}
	if (Counted)
	{
		Short /= Counted, Long /= Counted, After /= Counted, AfterRuns /= Counted, ShortRun /= Counted;
		std::printf("       share of the tracks under water: 2 h of rain %.0f%% (longest puddle %.1f m), 10 h soaked %.0f%%, 8 h after %.0f%% in %.1f puddles a 20 m\n", Short * 100, ShortRun, Long * 100, After * 100, AfterRuns);
	}
	SIMTEST_CHECK(Counted >= 3, "the ways have wheel tracks to fill");
	SIMTEST_CHECK(Short > 0.1 && Short < 0.75 && ShortRun < 5.0, "two hours of heavy rain: separate puddles (a few metres at most), not strips");
	SIMTEST_CHECK(Long > 0.8, "a long downpour on soaked ground: strips");
	SIMTEST_CHECK(After > 0.05 && After < 0.6 && AfterRuns >= 2, "eight hours after: separate puddles again");
	return SimTest::Finish("puddle_road_test");
}
