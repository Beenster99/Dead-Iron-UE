// The ripples (Sim/Water/RippleField, Docs/Water.md W2): still water stays still; a drop makes a ring
// that runs at the water's speed and dies away; banks reflect; a moving wheel throws a bow wave ahead
// and a wake behind; the current carries ripples downstream; moving the field keeps them in place;
// a step is quick enough for 60 fps.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include "Water/RippleField.h"
#include "simtest.h"

using namespace DeadIronSim;

// Test water: flat, Depth m deep, running (Ux, Uz); dry where x > Wall.
struct FTestWater final : IWater
{
	double Depth = 0.5, Ux = 0, Uz = 0, Wall = 1e9;
	bool At(double X, double Z, WaterHere& Out) const override
	{
		(void)Z;
		if (X > Wall) return false;
		Out.Surface = 0;
		Out.Depth = Depth;
		Out.CurrentX = Ux;
		Out.CurrentZ = Uz;
		return true;
	}
};

// The distance from (Cx, Cz) at which the ring stands highest, along +z.
static double RingRadius(const FRippleField& F, double Cx, double Cz)
{
	double Best = -1, R = 0;
	for (double D = 0.25; D < F.Size() * 0.45; D += F.Config().Cell)
	{
		const double H = F.HeightAt(Cx, Cz + D);
		if (H > Best) Best = H, R = D;
	}
	return R;
}

int main()
{
	const double Dt = 1.0 / 60.0;
	SIMTEST_SECTION("Still water stays still");
	{
		FTestWater W;
		FRippleField F;
		F.Place(0, 0);
		F.SetWater(&W);
		for (int I = 0; I < 120; ++I) F.Step(Dt);
		SIMTEST_CHECK(F.Energy() == 0.0, "nothing moves");
		SIMTEST_CHECK(F.Wet(10, 10), "the water is wet");
	}

	SIMTEST_SECTION("A drop: a ring at the water's speed, dying away");
	{
		FTestWater W;
		FRippleField F;
		F.Place(0, 0);
		F.SetWater(&W);
		F.Drop(0, 0, 0.3, 0.05);
		const double E0 = F.Energy();
		for (int I = 0; I < 60; ++I) F.Step(Dt);
		const double R1 = RingRadius(F, 0, 0);
		const double C = F.Config().MaxCelerity;   // sqrt(9.81 x 0.5) = 2.2, capped at 1.6
		std::printf("  ring at %.2f m after 1 s (celerity %.2f m/s)\n", R1, C);
		SIMTEST_CHECK(R1 > 0.75 * C && R1 < 1.25 * C + 0.4, "the ring runs at the water's celerity");
		double Sym = 0;
		for (double D = 0.5; D < 3; D += 0.25) Sym = std::max(Sym, std::fabs(F.HeightAt(D, 0) - F.HeightAt(0, D)));
		SIMTEST_CHECK(Sym < 0.004, "and is round");
		for (int I = 0; I < 600; ++I) F.Step(Dt);
		const double E1 = F.Energy();
		std::printf("  energy %.3g at first, %.3g after 11 s\n", E0, E1);
		SIMTEST_CHECK(std::isfinite(E1) && E1 < E0 * 0.05, "it dies away (and never blows up)");
	}

	SIMTEST_SECTION("Shallow water: rings run slower");
	{
		FTestWater W;
		W.Depth = 0.03;   // sqrt(9.81 x 0.03) = 0.54
		FRippleField F;
		F.Place(0, 0);
		F.SetWater(&W);
		F.Drop(0, 0, 0.3, 0.03);
		for (int I = 0; I < 60; ++I) F.Step(Dt);
		const double R = RingRadius(F, 0, 0);
		std::printf("  ring at %.2f m after 1 s in 3 cm\n", R);
		SIMTEST_CHECK(R < 0.9, "slower in the shallows");
	}

	SIMTEST_SECTION("A bank reflects");
	{
		FTestWater Open, Banked;
		Banked.Wall = 1.5;   // dry ground from 1.5 m east
		double Back[2] = {0, 0};
		for (int Case = 0; Case < 2; ++Case)
		{
			FRippleField F;
			F.Place(0, 0);
			F.SetWater(Case ? &Banked : &Open);
			F.Drop(0, 0, 0.3, 0.05);
			// After 3 s the ring is 5 m out: how much wave is on this side of where the bank would be?
			for (int I = 0; I < 180; ++I) F.Step(Dt);
			for (double X = -12.0; X < 1.4; X += 0.125)
				for (double Z = -12.0; Z < 12.0; Z += 0.125) Back[Case] += F.HeightAt(X, Z) * F.HeightAt(X, Z);
			if (Case) SIMTEST_CHECK(F.HeightAt(4.0, 0) == 0.0, "the bank stays dry");
		}
		std::printf("  wave this side of 1.5 m east: %.4g open, %.4g with a bank there\n", Back[0], Back[1]);
		SIMTEST_CHECK(Back[1] > 1.3 * Back[0], "the wave comes back off the bank");
	}

	SIMTEST_SECTION("A wheel through the water: bow wave and wake");
	{
		FTestWater W;
		FRippleField F;
		F.Place(0, 0);
		F.SetWater(&W);
		const double U = 2.0;   // m/s, about 4.5 mph
		double X = -10.0;
		for (int I = 0; I < 300; ++I)   // 5 s: 10 m east
		{
			F.Mover(X, 0, U, 0, 0.35, 0.4, Dt);
			F.Step(Dt);
			X += U * Dt;
		}
		double Bow = -1;
		for (double A = 0.0; A < 1.2; A += 0.05) Bow = std::max(Bow, F.HeightAt(X + A, 0));
		// The wake: the rough water behind her, against the still water out to one side ahead of her.
		double Wake = 0, Side = 0;
		int Nw = 0, Ns = 0;
		for (double A = 1.0; A < 6.0; A += 0.25)
			for (double C = -2.0; C <= 2.0; C += 0.25) Wake += std::fabs(F.HeightAt(X - A, C)), ++Nw;
		for (double A = 2.0; A < 6.0; A += 0.25)
			for (double C = 4.0; C <= 8.0; C += 0.25) Side += std::fabs(F.HeightAt(X + A, C)), ++Ns;
		Wake /= Nw;
		Side /= Ns;
		std::printf("  bow wave %.3f m; wake %.4f m against %.4f m ahead to the side\n", Bow, Wake, Side);
		SIMTEST_CHECK(Bow > 0.03 && Bow < 0.15, "a bow wave stands ahead (3 to 15 cm at 2 m/s)");
		SIMTEST_CHECK(Wake > 5.0 * Side, "a wake trails behind");
		SIMTEST_CHECK(F.FoamAt(X + 0.2, 0) > 0.05, "foam at the bow");
		// Faster: a bigger bow wave.
		FRippleField G;
		G.Place(0, 0);
		G.SetWater(&W);
		double Gx = -10.0, GBow = -1;
		for (int I = 0; I < 150; ++I)
		{
			G.Mover(Gx, 0, 4.0, 0, 0.35, 0.4, Dt);
			G.Step(Dt);
			Gx += 4.0 * Dt;
		}
		for (double A = 0.0; A < 1.2; A += 0.05) GBow = std::max(GBow, G.HeightAt(Gx + A, 0));
		std::printf("  at 4 m/s the bow wave is %.3f m\n", GBow);
		SIMTEST_CHECK(GBow > Bow * 1.3, "faster, a bigger bow wave");
	}

	SIMTEST_SECTION("The current carries ripples downstream");
	{
		FTestWater W;
		W.Uz = 1.0;   // 1 m/s south
		FRippleField F;
		F.Place(0, 0);
		F.SetWater(&W);
		F.Drop(0, 0, 0.3, 0.05);
		for (int I = 0; I < 120; ++I) F.Step(Dt);   // 2 s
		// The ring's middle: where north and south of it balance.
		double Best = 0, Mid = 0;
		for (double Z = -1.0; Z < 4.0; Z += 0.125)
		{
			const double S = std::fabs(F.HeightAt(1.5, Z) - F.HeightAt(-1.5, Z));
			(void)S;
			const double Hn = RingRadius(F, 0, Z);
			(void)Hn;
		}
		// Downstream ring edge against upstream ring edge.
		double Down = 0, Up = 0;
		for (double D = 0.5; D < 8; D += 0.125)
		{
			if (F.HeightAt(0, D) > Best) Best = F.HeightAt(0, D), Down = D;
		}
		Best = 0;
		for (double D = 0.5; D < 8; D += 0.125)
			if (F.HeightAt(0, -D) > Best) Best = F.HeightAt(0, -D), Up = D;
		Mid = 0.5 * (Down - Up);
		std::printf("  after 2 s the ring's middle is %.2f m downstream\n", Mid);
		SIMTEST_CHECK(Mid > 1.4 && Mid < 2.6, "carried about 2 m in 2 s at 1 m/s");
	}

	SIMTEST_SECTION("Moving the field keeps the ripples where they are");
	{
		FTestWater W;
		FRippleField F;
		F.Place(0, 0);
		F.SetWater(&W);
		F.Drop(1.0, 1.0, 0.3, 0.05);
		for (int I = 0; I < 20; ++I) F.Step(Dt);
		const double Before = F.HeightAt(1.5, 1.0);
		F.Place(3.0, -2.0);
		SIMTEST_NEAR(F.HeightAt(1.5, 1.0), Before, 1e-6, "the same height at the same place");
		SIMTEST_CHECK(F.Wet(F.N() - 1, 0), "the new water is wet");
	}

	SIMTEST_SECTION("Quick enough for 60 fps");
	{
		FTestWater W;
		W.Ux = 0.7;
		W.Wall = 8.0;
		FRippleField F;
		F.Place(0, 0);
		F.SetWater(&W);
		std::vector<float> Out;
		// (The fastest of five batches of 30 frames: a busy machine running other tests at the same time
		// slows a single batch, which says nothing about the field's own cost.)
		const int Frames = 30;
		double Ms = 1e9;
		for (int Batch = 0; Batch < 5; ++Batch)
		{
			const auto T0 = std::chrono::steady_clock::now();
			for (int I = 0; I < Frames; ++I)
			{
				for (int K = 0; K < 8; ++K) F.Mover(-4.0 + K, (K % 2) * 2.0 - 1.0, 2.0, 0.3, 0.35, 0.4, Dt);
				F.Step(Dt);
				F.Pack(Out);
			}
			Ms = std::min(Ms, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count() / Frames);
		}
		std::printf("  %.2f ms a frame (256 x 256, eight wheels, a current, packed)\n", Ms);
		SIMTEST_CHECK(Ms < 4.0, "under 4 ms a frame (the game runs it off the game thread)");
		SIMTEST_CHECK(Out.size() == (size_t)F.N() * F.N() * 4, "packed four floats a cell");
	}
	return SimTest::Finish("ripple_test");
}
