// Spray and splash (Sim/Water/Spray, Docs/Water.md W3): a wheel in water throws more the faster and the
// deeper it goes and none out of the water; the drops fall back onto the water as splashes; a plunge
// bursts; a breaking bow wave throws sheets; drips fall straight down; the pool holds.
#include <cmath>
#include <cstdio>

#include "Water/Spray.h"
#include "simtest.h"

using namespace DeadIronSim;

static int Thrown(double Speed, double Depth, double Slip)
{
	FWaterSpray S;
	for (int I = 0; I < 60; ++I) S.Wheel(V3(0, 0, 0), V3(1, 0, 0), V3(Speed, 0, 0), Depth, Slip, 1.0 / 60.0);
	return S.Flying();
}

int main()
{
	const double Dt = 1.0 / 60.0;
	auto Flat = [](double, double, double& S) { S = 0.0; return true; };
	auto Dry = [](double, double, double&) { return false; };
	auto Ground = [](double, double) { return -0.5; };

	SIMTEST_SECTION("A wheel in water");
	{
		const int Slow = Thrown(1.0, 0.3, 0), Fast = Thrown(4.0, 0.3, 0), Shallow = Thrown(4.0, 0.05, 0), Spin = Thrown(1.0, 0.3, 3.0), None = Thrown(4.0, 0.0, 0);
		std::printf("  in 1 s: %d drops at 1 m/s, %d at 4 m/s, %d at 4 m/s in 5 cm, %d spinning, %d dry\n", Slow, Fast, Shallow, Spin, None);
		SIMTEST_CHECK(Fast > 3 * Slow, "faster, much more spray");
		SIMTEST_CHECK(Shallow < Fast / 3, "shallower, less");
		SIMTEST_CHECK(Spin > 2 * Slow, "spinning, more");
		SIMTEST_CHECK(None == 0, "none out of the water");
		SIMTEST_CHECK(Fast > 200 && Fast < 1200, "a few hundred drops a second at 4 m/s");
	}

	SIMTEST_SECTION("The drops fall back as splashes");
	{
		FWaterSpray S;
		int Landed = 0;
		double MaxUp = 0, MaxBack = 0;
		for (int I = 0; I < 30; ++I) S.Wheel(V3(0, 0, 0), V3(1, 0, 0), V3(3, 0, 0), 0.3, 0, Dt);
		const int Thrown0 = S.Flying();
		const int Mist0 = S.MistLive();
		for (int I = 0; I < 120; ++I)
		{
			S.Step(Dt, Flat, Ground, [&](double, double, double, double) { ++Landed; });
			for (const FWaterDrop& D : S.Drops())
				if (D.Life > 0) MaxUp = std::fmax(MaxUp, D.Pos.y);
		}
		std::printf("  %d thrown, %d landed on the water, highest %.2f m, %d still flying\n", Thrown0, Landed, MaxUp, S.Flying());
		SIMTEST_CHECK(Landed > Thrown0 * 8 / 10, "most fall back onto the water");
		SIMTEST_CHECK(MaxUp > 0.2 && MaxUp < 2.0, "thrown 20 cm to 2 m up at 3 m/s");
		SIMTEST_CHECK(S.Flying() == 0, "all down in 2 s");
		(void)MaxBack;
		SIMTEST_CHECK(Mist0 >= Thrown0 / 20, "mist puffs with them");
		// On dry land they land on the ground and are gone, no splash.
		FWaterSpray G;
		int Splashes = 0;
		for (int I = 0; I < 10; ++I) G.Wheel(V3(0, 0, 0), V3(1, 0, 0), V3(3, 0, 0), 0.3, 0, Dt);
		for (int I = 0; I < 180; ++I) G.Step(Dt, Dry, Ground, [&](double, double, double, double) { ++Splashes; });
		SIMTEST_CHECK(Splashes == 0 && G.Flying() == 0, "over dry ground: gone, no splash");
	}

	SIMTEST_SECTION("A plunge, a bow wave, drips");
	{
		FWaterSpray S;
		S.Plunge(V3(0, 0, 0), V3(2.5, -1.0, 0), 0.4);
		const int Burst = S.Flying();
		FWaterSpray Slow;
		Slow.Plunge(V3(0, 0, 0), V3(0.5, 0, 0), 0.4);
		std::printf("  plunge at 2.7 m/s: %d drops, %d mist; at 0.5 m/s: %d\n", Burst, S.MistLive(), Slow.Flying());
		SIMTEST_CHECK(Burst > 60 && Burst < 400, "a plunge bursts (60 to 400 drops)");
		SIMTEST_CHECK(S.MistLive() >= 3, "with a cloud of mist");
		SIMTEST_CHECK(Slow.Flying() == 0, "easing in, no plunge");

		FWaterSpray B, Low;
		for (int I = 0; I < 60; ++I)
		{
			B.Bow(V3(0, 0, 0), V3(1, 0, 0), 2.0, 0.3, 3.0, Dt);
			Low.Bow(V3(0, 0, 0), V3(1, 0, 0), 2.0, 0.08, 3.0, Dt);
		}
		std::printf("  bow wave 30 cm at 3 m/s: %d drops a second; 8 cm: %d\n", B.Flying(), Low.Flying());
		SIMTEST_CHECK(B.Flying() > 50, "a breaking bow wave throws sheets");
		SIMTEST_CHECK(Low.Flying() == 0, "a small one does not break");

		FWaterSpray D;
		for (int I = 0; I < 60; ++I) D.Drip(V3(0, 0.5, 0), V3(1, 0, 0), 1.8, 4.0, 1.0, Dt);
		bool Straight = true;
		for (const FWaterDrop& Q : D.Drops())
			if (Q.Life > 0 && (std::fabs(Q.Vel.x) > 1e-9 || std::fabs(Q.Vel.z) > 1e-9 || Q.Vel.y > 0)) Straight = false;
		std::printf("  dripping: %d drops a second\n", D.Flying());
		SIMTEST_CHECK(D.Flying() > 40, "a wet truck drips");
		SIMTEST_CHECK(Straight, "drips fall straight down");
	}

	SIMTEST_SECTION("The pool holds");
	{
		FWaterSpray S;
		for (int I = 0; I < 600; ++I)
		{
			for (int W = 0; W < 8; ++W) S.Wheel(V3(W, 0, 0), V3(1, 0, 0), V3(8, 0, 0), 1.0, 4.0, Dt);
			S.Step(Dt, Flat, Ground);
		}
		SIMTEST_CHECK(S.Flying() >= 0 && S.Flying() <= S.Config().Count, "never more than the pool");
		int Count = 0;
		for (const FWaterDrop& D : S.Drops()) Count += D.Life > 0;
		SIMTEST_CHECK(Count == S.Flying(), "the count is the pool's");
	}
	return SimTest::Finish("spray_test");
}
