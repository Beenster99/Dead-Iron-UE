// The water contract on the estate (Sim/Water, Docs/Water.md): depth and flow at each of the six fords,
// dry and in spate; the current runs downstream and quickens in spate; dry land is dry; the sea and
// the lochs are water; and asking is quick. Run from the repository root (ctest does).
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>

#include "Map/EstateGround.h"
#include "Water/EstateWater.h"
#include "simtest.h"

using namespace DeadIronSim;

static const char* Dir = "Data/Maps/Estate";

int main()
{
	std::string Err;
	SIMTEST_SECTION("Loads");
	FEstateGround G;
	SIMTEST_CHECK(G.Load(Dir, &Err), ("the estate's ground loads " + Err).c_str());
	FEstateWater W;
	SIMTEST_CHECK(W.Load(Dir, G, &Err), ("the estate's water loads " + Err).c_str());
	if (!W.IsLoaded()) return SimTest::Finish("water_test");
	std::printf("  %zu burns, %zu lochs, %zu fords, sea at %.2f m\n", W.Streams.size(), W.Lochs.size(), W.Fords.size(), W.SeaLevel);
	SIMTEST_CHECK(W.Streams.size() > 100, "the burns are there");
	SIMTEST_CHECK(W.Fords.size() == 6, "six fords");
	SIMTEST_CHECK(W.bHasSea, "the sea is there");

	SIMTEST_SECTION("The fords, as designed and in spate");
	int Wet = 0, Flowing = 0, Deeper = 0, Faster = 0, Downstream = 0, Linked = 0;
	for (const FWaterFord& F : W.Fords)
	{
		W.SetFlood(0.0);
		WaterHere A, B;
		const bool bA = W.At(F.X, F.Z, A);
		W.SetFlood(1.0);
		const bool bB = W.At(F.X, F.Z, B);
		const double Va = std::hypot(A.CurrentX, A.CurrentZ), Vb = std::hypot(B.CurrentX, B.CurrentZ);
		std::printf("  %-18s %-6s (%8.1f, %8.1f) depth %.2f m at %.2f m/s, in spate %.2f m at %.2f m/s\n", F.Stream.c_str(),
			F.StreamKind.c_str(), F.X, F.Z, bA ? A.Depth : -1.0, Va, bB ? B.Depth : -1.0, Vb);
		Linked += F.StreamIndex >= 0;
		Wet += bA && A.Depth > 0.08 && A.Depth < 1.2;
		Flowing += bA && Va > 0.1 && Va <= W.Config.MaxCurrent;
		Deeper += bA && bB && B.Depth > A.Depth + 0.45;
		Faster += bA && bB && Vb > Va * 1.6 && Vb <= W.Config.MaxSpateCurrent + 1e-9;
		// Downstream: a step along the current finds the surface no higher.
		if (bA && Va > 0)
		{
			WaterHere C;
			W.SetFlood(0.0);
			const double S = 6.0 / Va;
			if (W.At(F.X + A.CurrentX * S, F.Z + A.CurrentZ * S, C) && C.Surface <= A.Surface + 0.005) ++Downstream;
		}
	}
	W.SetFlood(0.0);
	SIMTEST_CHECK(Linked == 6, "each ford knows its burn");
	SIMTEST_CHECK(Wet == 6, "each ford has wadable water over it (8 cm to 1.2 m)");
	SIMTEST_CHECK(Flowing == 6, "each ford's water runs (0.1 to 1.6 m/s)");
	SIMTEST_CHECK(Deeper == 6, "in spate each ford is half a metre deeper");
	SIMTEST_CHECK(Faster == 6, "in spate each ford runs much faster, within the spate's cap");
	SIMTEST_CHECK(Downstream == 6, "the current runs downhill");

	SIMTEST_SECTION("One burn in flood, the rest as designed");
	{
		const FWaterFord& F = W.Fords[0];
		const uint32_t V0 = W.FloodVersion();
		WaterHere A, B, C;
		W.At(F.X, F.Z, A);
		W.SetStreamFlood(F.StreamIndex, 1.0);
		W.At(F.X, F.Z, B);
		const FWaterFord& O = W.Fords[4];   // Saddell Water by the yard
		W.At(O.X, O.Z, C);
		SIMTEST_CHECK(W.FloodVersion() != V0, "a flood bumps the version");
		SIMTEST_NEAR(B.Surface - A.Surface, W.Config.Rise, 1e-9, "the flooded burn stands Rise higher");
		SIMTEST_NEAR(C.Surface, O.Water, 0.3, "another burn's ford stays at its designed level");
		WaterHere D;
		W.SetStreamFlood(O.StreamIndex, 1.0, 1.2);
		W.At(O.X, O.Z, D);
		SIMTEST_NEAR(D.Surface - C.Surface, 1.2, 1e-9, "a river can be given its own most rise (1.2 m)");
		SIMTEST_NEAR(W.StreamRise(O.StreamIndex), 1.2, 1e-12, "and says so");
		W.SetFlood(0.0);
	}

	SIMTEST_SECTION("Dry land, the sea, the lochs");
	{
		WaterHere H;
		SIMTEST_CHECK(!W.At(3060.0, -1870.0, H), "the yard is dry");
		SIMTEST_CHECK(!W.At(-436.0, 1565.0, H), "the quarry is dry");
		int Sea = 0;
		for (int I = 0; I < 50; ++I)
		{
			const double X = 4990.0, Z = -4900.0 + I * 200.0;
			if (G.SurveyHeight(X, Z) < W.SeaLevel - 1.0 && W.At(X, Z, H) && std::fabs(H.Surface - W.SeaLevel) < 1e-9) ++Sea;
		}
		std::printf("  %d sea points on the east edge\n", Sea);
		SIMTEST_CHECK(Sea > 0, "the sea is water at sea level");
		int Lochs = 0;
		for (const FWaterLoch& L : W.Lochs)
			if (G.SurveyHeight(L.X, L.Z) < L.Level && W.At(L.X, L.Z, H)) ++Lochs;
		std::printf("  %d of %zu lochs wet at their middle\n", Lochs, W.Lochs.size());
		SIMTEST_CHECK(Lochs >= (int)W.Lochs.size() / 2, "the lochs are water");
		// Off the water's reach, the answer is no.
		int Dry = 0, Asked = 0;
		for (double X = -4000; X <= 4000; X += 400)
			for (double Z = -4000; Z <= 4000; Z += 400)
			{
				++Asked;
				if (!W.At(X, Z, H)) ++Dry;
				else SIMTEST_CHECK(H.Depth >= 0.0 && H.Depth < 5.0 && std::isfinite(H.CurrentX), "wet answers are sane");
			}
		std::printf("  %d of %d sample points dry\n", Dry, Asked);
		SIMTEST_CHECK(Dry > Asked * 9 / 10, "most of the estate is dry land");
	}

	SIMTEST_SECTION("Quick to ask");
	{
		const FWaterFord& F = W.Fords[4];
		WaterHere H;
		double Sum = 0;
		const int N = 400000;
		const auto T0 = std::chrono::steady_clock::now();
		for (int I = 0; I < N; ++I)
			if (W.At(F.X + (I % 200) * 0.1 - 10.0, F.Z + (I / 200 % 200) * 0.1 - 10.0, H)) Sum += H.Depth;
		const double Us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - T0).count() / N;
		std::printf("  %.3f us a question at a ford (%.0f)\n", Us, Sum);
		SIMTEST_CHECK(Us < 5.0, "under 5 us a question");
	}
	return SimTest::Finish("water_test");
}
