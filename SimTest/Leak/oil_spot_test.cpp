// Oil you spray (Source/DeadIron/Sim/Leak/OilSpots.h, Docs/OilLeaks.md "Oil you spray"): the penetrating oil
// can's oil wets a part where it lands, as a spot that grows with the oil, runs down a steep face, joins up
// when sprayed again close by, soaks in (the gloss first, the darkening far later) and goes; and the wet look
// reads against rust: far darker, deeper in colour and glossy (the person, 16 Dec 2026: "oil is hard to see
// against rust").
#include <cmath>

#include "Leak/OilSpots.h"
#include "simtest.h"

using namespace DeadIronLeak;
using T = OilSpotTuning;

int main()
{
	SIMTEST_SECTION("A spot grows with the oil");
	{
		OilSpotSet Set;
		// A flat top (normal up, down -z): it only spreads.
		Set.Add(0, 0, 0, 0, 0, -1, 0, 0, 1, 0.5);
		SIMTEST_CHECK(Set.Count() == 1, "half a millilitre makes one spot");
		const double R1 = Set.Spots()[0].Radius;
		SIMTEST_NEAR(R1, std::sqrt(0.5 * T::SpreadCm2PerMl / 3.14159265), 0.01, "its area is ml x spread");
		for (int i = 0; i < 60; ++i) Set.Add(0.3, 0.2, 0, 0, 0, -1, 0, 0, 1, 0.025);   // a second of the can
		SIMTEST_CHECK(Set.Count() == 1, "sprayed again where it is, it joins the same spot");
		SIMTEST_CHECK(Set.Spots()[0].Radius > R1, "and grows");
		SIMTEST_CHECK(Set.Spots()[0].Radius <= T::MaxRadiusCm + 1e-9, "never wider than MaxRadius");
		const OilSpot& P = Set.Spots()[0];
		SIMTEST_CHECK(std::fabs(P.Bx - P.Ax) + std::fabs(P.By - P.Ay) + std::fabs(P.Bz - P.Az) < 1e-9, "on a flat top it doesn't run");
		SIMTEST_CHECK(P.Wet > 0.99 && P.Dark > 0.99, "fresh: fully wet and dark");
	}
	SIMTEST_SECTION("On a wall it runs down");
	{
		OilSpotSet Set;
		// A wall facing +x, down -z: 4 ml is more than a disc holds.
		Set.Add(0, 0, 50, 0, 0, -1, 1, 0, 0, 4.0);
		const OilSpot& P = Set.Spots()[0];
		SIMTEST_CHECK(P.Bz < P.Az - 3.0, "the foot of its run is below where it landed");
		SIMTEST_CHECK(std::fabs(P.Bx - P.Ax) < 1e-6 && std::fabs(P.By - P.Ay) < 1e-6, "straight down the face, not off it");
		SIMTEST_CHECK(P.Az - P.Bz <= T::MaxRunCm + 1e-9, "never further than MaxRun");
		Set.Add(0, 0, 50 - (P.Az - P.Bz) * 0.8, 0, 0, -1, 1, 0, 0, 0.1);
		SIMTEST_CHECK(Set.Count() == 1, "a hit on its run joins it");
	}
	SIMTEST_SECTION("Spots apart, and the driest makes way");
	{
		OilSpotSet Set;
		for (int i = 0; i < T::MaxSpots; ++i)
		{
			Set.Add(i * 40.0, 0, 0, 0, 0, -1, 0, 0, 1, 0.5);
			Set.Step(100.0);
		}
		SIMTEST_CHECK(Set.Count() == T::MaxSpots, "each far from the others is its own spot");
		Set.Add(500, 0, 0, 0, 0, -1, 0, 0, 1, 0.5);
		bool bFirstGone = true, bNew = false;
		for (const OilSpot& P : Set.Spots())
		{
			if (P.Used() && P.Ax == 0) bFirstGone = false;
			if (P.Used() && P.Ax == 500) bNew = true;
		}
		SIMTEST_CHECK(bNew && bFirstGone, "a fifth replaces the oldest (driest)");
	}
	SIMTEST_SECTION("It soaks in");
	{
		OilSpotSet Set;
		Set.Add(0, 0, 0, 0, 0, -1, 0, 0, 1, 1.0);
		Set.Step(T::WetHalfLifeS);
		SIMTEST_NEAR(Set.Spots()[0].Wet, 0.5, 0.01, "the gloss halves in WetHalfLife");
		SIMTEST_CHECK(Set.Spots()[0].Dark > 0.9, "the rust is still dark then");
		Set.Add(0, 0, 0, 0, 0, -1, 0, 0, 1, 0.5);
		SIMTEST_CHECK(Set.Spots()[0].Wet > 0.99, "fresh oil on it shines again");
		for (int i = 0; i < 200 && Set.Step(60.0); ++i) {}
		SIMTEST_CHECK(!Set.Any(), "in time it's gone");
	}
	SIMTEST_SECTION("It reads against rust");
	{
		auto Lum = [](double R, double G, double B) { return 0.2126 * R + 0.7152 * G + 0.0722 * B; };
		// Rust as the surface library draws it (Data/Surfaces rust_heavy, linear) and as the workfx check does.
		const double Rusts[2][4] = {{0.32, 0.16, 0.07, 0.88}, {0.21, 0.09, 0.04, 0.92}};
		for (const auto& Ru : Rusts)
		{
			const OilWetLook W = WetLook(Ru[0], Ru[1], Ru[2], Ru[3], 0.0, 1.0, 1.0);
			const double Before = Lum(Ru[0], Ru[1], Ru[2]), After = Lum(W.R, W.G, W.B);
			SIMTEST_CHECK(After < Before * 0.45, "fresh oil on rust: less than half as bright (wet)");
			SIMTEST_CHECK(After > Before * 0.2, "but the rust still shows through (not painted black)");
			SIMTEST_CHECK((W.R / std::max(W.G, 1e-6)) > (Ru[0] / Ru[1]), "its colour deepens (more saturated)");
			SIMTEST_CHECK(W.Rough <= 0.13, "fresh: glossy (0.12)");
			const OilWetLook S = WetLook(Ru[0], Ru[1], Ru[2], Ru[3], 0.0, 0.1, 0.8);
			SIMTEST_CHECK(S.Rough > 0.25 && S.Rough < Ru[3] - 0.3, "soaked in: satin, still smoother than dry rust");
			SIMTEST_CHECK(Lum(S.R, S.G, S.B) < Before * 0.6, "soaked in: still dark");
		}
		const OilWetLook Bare = WetLook(0.55, 0.55, 0.56, 0.3, 1.0, 1.0, 1.0);
		SIMTEST_CHECK(Bare.Metal < 0.5 && Bare.Rough <= 0.13, "on bare steel: a glossy dielectric film");
		const OilWetLook Gloss = WetLook(0.2, 0.05, 0.04, 0.25, 0.0, 1.0, 1.0);
		SIMTEST_CHECK(Lum(Gloss.R, Gloss.G, Gloss.B) > Lum(0.2, 0.05, 0.04) * 0.8, "on gloss paint it lies on top: hardly darker");
		const OilWetLook Dry = WetLook(0.32, 0.16, 0.07, 0.88, 0.0, 0.0, 0.0);
		SIMTEST_NEAR(Dry.Rough, 0.88, 1e-9, "no oil, no change in gloss");
	}
	return SimTest::Finish("oil_spot_test");
}
