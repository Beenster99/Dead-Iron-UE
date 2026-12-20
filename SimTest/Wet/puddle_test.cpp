// Water that gathers in ruts (Source/DeadIron/Sim/Wet/PuddleWater, Docs/Wet.md "Puddles that gather").

#include "Ground/DigMap.h"
#include "Ground/GroundSurvey.h"
#include "Wet/Puddle.h"
#include "Wet/PuddleWater.h"

#include "simtest.h"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <utility>
#include <vector>

using namespace DeadIronSim;

namespace
{
struct FSlope final : IGroundSurvey
{
	double Fall = 0.0;  // m per m, down toward +x
	double Soft = 0.3;
	double Height(double X, double) const override { return -Fall * X; }
	double Cell() const override { return 2.0; }
	double Softness(double, double) const override { return Soft; }
};

// A rut along x from X0 to X1 at z, pressed Depth(x) deep, two points wide.
template <typename F>
void Rut(FDigMap& Map, double X0, double X1, double Z, F&& Depth)
{
	for (double X = X0; X <= X1; X += 0.0625)
		for (double Dz : {-0.0625, 0.0625}) Map.Press(X, Z + Dz, Depth(X));
}

// The water's surface over the pool's points (depth over 1 mm): its lowest and highest.
void Surface(const FPuddleWater& W, const FDigMap& Map, const IGroundSurvey& S, double X0, double X1, double Z, double& Lo, double& Hi, double& Most)
{
	Lo = 1e9, Hi = -1e9, Most = 0;
	const double C = Map.Config().Cell;
	for (int I = Map.GridOf(X0); I <= Map.GridOf(X1); ++I)
		for (int J = Map.GridOf(Z - 0.2); J <= Map.GridOf(Z + 0.2); ++J)
		{
			const double D = W.DepthAt(I, J);
			Most = std::max(Most, D);
			if (D < 0.001) continue;
			const double X = (I + 0.5) * C, Zp = (J + 0.5) * C;
			const double H = S.Height(X, Zp) + Map.HeightAt(X, Zp) + D;
			Lo = std::min(Lo, H);
			Hi = std::max(Hi, H);
		}
}

void Run(FPuddleWater& W, double Hours, double Rain)
{
	// (Steps of 30 s of the weather's time, 4 passes each.)
	for (int K = 0; K < static_cast<int>(Hours * 120); ++K) W.Step(30.0, Rain, 4);
}
// Separate wet runs along a rut's middle (points over 5 mm deep), and the deepest.
int Runs(const FPuddleWater& W, const FDigMap& Map, double X0, double X1, double Z)
{
	int N = 0;
	bool In = false;
	for (int I = Map.GridOf(X0); I <= Map.GridOf(X1); ++I)
	{
		const bool Wet = W.DepthAt(I, Map.GridOf(Z)) > 0.005;
		N += Wet && !In;
		In = Wet;
	}
	return N;
}
} // namespace

int main()
{
	SIMTEST_SECTION("Rain gathers in a rut's low place and stands level");
	{
		FDigMap Map;
		FSlope S;
		// 6 m of rut, 6 cm deep at the ends, 14 cm in the middle.
		Rut(Map, 1.0, 7.0, 4.0, [](double X) { return 0.06 + 0.08 * std::exp(-(X - 4.0) * (X - 4.0)); });
		FPuddleWater W;
		W.Follow(4, 4, Map, S, 0.0);
		SIMTEST_CHECK(W.TileCount() >= 1, "the rut's tile is worked");
		SIMTEST_CHECK(W.Volume() == 0.0, "no water to start with in dry weather");
		Run(W, 0.5, 1.0);
		const double Half = W.Volume();
		Run(W, 2.5, 1.0);
		const double Three = W.Volume();
		double Lo, Hi, Most;
		Surface(W, Map, S, 1.0, 7.0, 4.0, Lo, Hi, Most);
		std::printf("       after 30 min of rain %.1f l, 3 h %.1f l; deepest %.1f cm, surface within %.1f mm\n", Half * 1000, Three * 1000, Most * 100, (Hi - Lo) * 1000);
		SIMTEST_CHECK(Half > 0 && Three > Half * 1.5, "it builds up as the rain goes on");
		SIMTEST_CHECK(Most > 0.04, "the low middle holds a real puddle (over 4 cm)");
		// (Not dead level while heavy rain falls on it and the deeper water soaks away faster: within 6 mm over 6 m.)
		SIMTEST_CHECK(Hi - Lo < 0.006, "standing level across the puddle (within 6 mm)");
		SIMTEST_CHECK(W.DepthAt(Map.GridOf(4.0), Map.GridOf(4.0)) > W.DepthAt(Map.GridOf(1.3), Map.GridOf(4.0)) + 0.02, "deepest at the rut's deepest");
		// Brim full, it spills over its lowest lip: the level stops rising, and never stands above the rut's lips.
		Run(W, 12.0, 1.0);
		const double Brim = W.Volume();
		Run(W, 3.0, 1.0);
		Surface(W, Map, S, 1.0, 7.0, 4.0, Lo, Hi, Most);
		double Lip = 0;
		for (int I = Map.GridOf(0.5); I <= Map.GridOf(7.5); ++I)
			for (int J = Map.GridOf(3.5); J <= Map.GridOf(4.5); ++J) Lip = std::max(Lip, Map.HeightAt((I + 0.5) * 0.125, (J + 0.5) * 0.125));
		std::printf("       brim full %.1f l (3 h more rain: %.1f l), surface %.1f mm, highest lip %.1f mm\n", Brim * 1000, W.Volume() * 1000, Hi * 1000, Lip * 1000);
		SIMTEST_NEAR(W.Volume(), Brim, Brim * 0.01, "brim full it runs off: 3 h more rain add nothing");
		SIMTEST_CHECK(Hi <= Lip + 0.001, "never above the rut's lips");
		// Then dry weather: firm ground (softness 0.3) soaks it away in hours.
		const double Full = W.Volume();
		Run(W, 3.0, 0.0);
		const double After3 = W.Volume();
		Run(W, 12.0, 0.0);
		std::printf("       full %.1f l, 3 h dry %.1f l, 15 h dry %.1f l\n", Full * 1000, After3 * 1000, W.Volume() * 1000);
		SIMTEST_CHECK(After3 < Full && After3 > 0, "dry weather: going down, still there after 3 h");
		Run(W, 24.0, 0.0);
		SIMTEST_CHECK(W.Volume() < 0.05 * Full, "and gone from firm ground in under two days");
	}

	SIMTEST_SECTION("Bog keeps its water; water runs downhill along a rut");
	{
		FDigMap Map;
		FSlope S;
		S.Soft = 0.9;
		Rut(Map, 1.0, 7.0, 4.0, [](double) { return 0.08; });
		FPuddleWater W;
		W.Follow(4, 4, Map, S, 0.0);
		Run(W, 3.0, 1.0);
		const double Wet = W.Volume();
		Run(W, 12.0, 0.0);
		SIMTEST_CHECK(W.Volume() > 0.9 * Wet, "bog: still nearly all there after 12 h dry (drying only)");
		// The ground firms up (as it dries): asked again, it soaks the water away.
		S.Soft = 0.2;
		W.Soak(S);
		const double Before = W.Volume();
		Run(W, 6.0, 0.0);
		SIMTEST_CHECK(W.Volume() < 0.8 * Before, "the ground's softness asked again: firmer ground soaks it away");

		FDigMap Map2;
		FSlope Hill;
		Hill.Fall = 0.02; // 2 %, down toward +x
		Rut(Map2, 1.0, 7.0, 4.0, [](double) { return 0.08; });
		FPuddleWater W2;
		W2.Follow(4, 4, Map2, Hill, 0.0);
		Run(W2, 1.0, 1.0);
		const double Up = W2.DepthAt(Map2.GridOf(2.0), Map2.GridOf(4.0)), Down = W2.DepthAt(Map2.GridOf(6.8), Map2.GridOf(4.0));
		std::printf("       on a 2%% fall: %.1f cm at the top, %.1f cm at the bottom\n", Up * 100, Down * 100);
		SIMTEST_CHECK(Down > Up + 0.02, "on a slope it gathers at the rut's lower end");
	}

	SIMTEST_SECTION("Humps along a rut part its water: separate puddles, one strip only in a long downpour");
	{
		FDigMap Map;
		FSlope S;
		// 10 m of rut, 9 cm deep on average, humps 4 cm high every 2.5 m (as a worn way's ruts go).
		Rut(Map, 1.0, 11.0, 4.0, [](double X) { return 0.09 + 0.04 * std::cos((X - 1.0) * 2.0 * 3.14159265 / 2.5); });
		FPuddleWater W;
		W.Follow(6, 4, Map, S, 0.0);
		// Two hours of heavy rain on ground still taking water.
		for (int K = 0; K < 240; ++K) W.Step(30.0, 1.0, 4, 0.0);
		const int Short = Runs(W, Map, 1.0, 11.0, 4.0);
		// Then a long downpour on soaked ground.
		for (int K = 0; K < 8 * 120; ++K) W.Step(30.0, 1.0, 4, 1.0);
		const int Long = Runs(W, Map, 1.0, 11.0, 4.0);
		// Then it stops: a day of dry weather.
		for (int K = 0; K < 24 * 120; ++K) W.Step(30.0, 0.0, 4, 1.0);
		const int After = Runs(W, Map, 1.0, 11.0, 4.0);
		std::printf("       wet runs along the rut: 2 h of rain %d, 8 h more soaked %d, a day dry after %d\n", Short, Long, After);
		SIMTEST_CHECK(Short >= 3, "a couple of hours of heavy rain: separate puddles between the humps");
		SIMTEST_CHECK(Long == 1, "a long downpour on soaked ground: one strip of water");
		SIMTEST_CHECK(After >= 3, "and when it stops, back to separate puddles as it soaks away");
	}

	SIMTEST_SECTION("Flow keeps the water it moves; a new tile starts as Puddle.h has it");
	{
		FDigMap Map;
		FSlope S;
		Rut(Map, 1.0, 7.0, 4.0, [](double X) { return 0.06 + 0.08 * std::exp(-(X - 4.0) * (X - 4.0)); });
		FPuddleConfig C;
		C.DrainMmH = C.DryMmH = 0.0;
		FPuddleWater W(C);
		W.Follow(4, 4, Map, S, 1.0);
		const double Seeded = W.Volume();
		SIMTEST_CHECK(Seeded > 0, "after long rain a tile coming into range has water at once");
		W.Step(1.0, 0.0, 200);
		SIMTEST_NEAR(W.Volume(), Seeded, Seeded * 1e-4, "200 passes of flow in a closed hollow: the same water");
		// Dug again under it: water kept where the ground still holds it.
		Map.Press(4.0, 4.0, 0.2);
		W.Follow(4, 4, Map, S, 1.0);
		SIMTEST_CHECK(W.Volume() > 0.5 * Seeded, "a fresh press under a puddle keeps its water");
		std::vector<std::pair<int, int>> Changed;
		W.TakeChanged(Changed);
		SIMTEST_CHECK(!Changed.empty(), "changed tiles are given out to redraw");
		Changed.clear();
		W.TakeChanged(Changed);
		SIMTEST_CHECK(Changed.empty(), "once");
	}

	SIMTEST_SECTION("Cheap: a wet road's worth of ruts");
	{
		FDigMap Map;
		FSlope S;
		for (double Z = 0; Z < 96; Z += 4) Rut(Map, -40, 40, Z, [](double X) { return 0.05 + 0.04 * std::fabs(std::sin(X)); });
		FPuddleWater W;
		W.Follow(0, 48, Map, S, 0.6);
		const auto T0 = std::chrono::steady_clock::now();
		for (int K = 0; K < 20; ++K) W.Step(30.0, 1.0, 4);
		const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count() / 20;
		std::printf("       %d tiles, a step of 4 passes in rain: %.2f ms\n", W.TileCount(), Ms);
		SIMTEST_CHECK(Ms < 15.0, "a step of 4 passes under 15 ms (off the game thread, twice a second)");
	}
	return SimTest::Finish("puddle_test");
}
