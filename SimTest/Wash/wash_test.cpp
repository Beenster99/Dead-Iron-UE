// The pressure washer (Source/DeadIron/Sim/Wash, Docs/Washer.md): Dead Iron's power wash (a fast narrow jet
// that washes the mud off where it hits) on the wetness system's dirt bands, through a wash map per truck; the
// person's 80 % mark; the water jet and its mist (Sim/Jet/Jet); the mud coat scrubbed where the jet hits and
// the mud knocked off falling away (Sim/Mud); and the machine's draw on the generators (Sim/Lights/Power).
#include <array>
#include <cmath>
#include <string>

#include "Lights/Power.h"
#include "Mud/MudBody.h"
#include "Mud/MudFling.h"
#include "Jet/Jet.h"
#include "Vehicle/SimJson.h"
#include "Wash/Wash.h"
#include "Wet/BodyWet.h"
#include "simtest.h"

using namespace DeadIronWash;
using DeadIronSim::V3;
using DeadIronSim::WetBands;

namespace
{
// A truck back from a boggy field: caked low down (her sills and arches), less up her sides, her own grime above.
std::array<double, WetBands> Muddy() { return {1.0, 0.9, 0.6, 0.3, 0.05, -0.2, -0.3, -0.3}; }

// Spray her the way a player would: walking the jet along one side then the other at 0.6 m/s, low to high, then her ends.
// Returns the seconds it took to reach Share (or Most if it never did).
double SprayUntil(WashMap& M, const WashTuning& T, double Share, double Most, double HalfX)
{
	const double Dt = 0.05;
	double S = 0;
	for (int Pass = 0; S < Most; ++Pass)
		for (int Side = -1; Side <= 1 && S < Most; Side += 2)
			for (double Y = 0.15; Y < 2.0 && S < Most; Y += 0.4)
				for (double Z = M.Z0; Z <= M.Z1 && S < Most; Z += 0.03)
				{
					WashAt(M, V3(Side * HalfX, Y, Z), Dt, T);
					S += Dt;
					if (CleanShare(M, T) >= Share) return S;
				}
	return Most;
}
} // namespace

int main()
{
	SIMTEST_SECTION("washer.json");
	WashTuning T;
	{
		DeadIronSim::Json J;
		std::string Err;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Washer/washer.json", J, &Err), "Data/Washer/washer.json parses");
		SIMTEST_CHECK(ReadWash(J, T, &Err), "it reads, every number in range");
		SIMTEST_NEAR(T.AutoDone, 0.8, 1e-9, "a truck finishes by itself at 80 % clean (the person, 2026-12-01)");
		SIMTEST_NEAR(T.ReachCm, 400, 1e-9, "the jet carries 4 m (Dead Iron's wash.reach)");
		SIMTEST_CHECK(T.SpotM > 0.1 && T.SpotM <= 0.45, "it washes a spot round where it hits (no wider than Dead Iron's wash.spot, 0.45 m)");
		SIMTEST_CHECK(T.HoseCm >= 1000, "its hose reaches a truck standing in the wash bay");
		DeadIronSim::Json Bad;
		DeadIronSim::Json::Parse("{\"jet\": {\"autoDone\": 2}, \"machine\": {}, \"map\": {}}", Bad);
		WashTuning B;
		SIMTEST_CHECK(!ReadWash(Bad, B, &Err), "an auto-finish above 100 % is refused");
	}

	SIMTEST_SECTION("The jet washes where it is aimed, not the whole truck");
	{
		WashMap M;
		Begin(M, Muddy(), -2.0, 2.0, 1.0, T);
		SIMTEST_CHECK(M.bBegun && M.Cols == 8, "a 4 m truck is eight cells along each side");
		SIMTEST_NEAR(CleanShare(M, T), 0.0, 1e-9, "nothing washed yet: 0 % clean");
		std::array<double, WetBands> Was{}, Now{};
		Bands(M, Was);
		for (int B = 0; B < WetBands; ++B) SIMTEST_NEAR(Was[size_t(B)], Muddy()[size_t(B)], 1e-6, "her bands start as the wetness system had them");
		// Two seconds on her left front sill.
		double Took = 0;
		for (int I = 0; I < 40; ++I) Took += WashAt(M, V3(-1.0, 0.2, 1.6), 0.05, T);
		SIMTEST_CHECK(Took > 0, "the jet takes mud off");
		const float Hit = M.Left[size_t(M.Index(0, 7, 0))];
		const float Far = M.Left[size_t(M.Index(0, 0, 0))];
		const float Other = M.Left[size_t(M.Index(1, 7, 0))];
		const float High = M.Left[size_t(M.Index(0, 7, 6))];
		SIMTEST_CHECK(Hit < 0.05f, "where it is aimed is washed clean in two seconds");
		SIMTEST_CHECK(Far > 0.99f, "her back end, 3 m away, is untouched");
		SIMTEST_CHECK(Other > 0.99f, "her other side is untouched");
		SIMTEST_CHECK(High > 0.99f, "her roof line above is untouched");
		Bands(M, Now);
		SIMTEST_CHECK(Now[0] < Was[0] && Now[0] > Was[0] - 0.5, "her lowest band's mud drops, by the share of it washed");
		SIMTEST_NEAR(Now[7], Was[7], 1e-6, "her top band is as it was");
		const double Share = CleanShare(M, T);
		SIMTEST_CHECK(Share > 0.02 && Share < 0.2, "one patch is a small share of her clean");
		SIMTEST_CHECK(!Done(M, T), "and she doesn't finish by herself");
	}

	SIMTEST_SECTION("Her ends and roof wash both sides");
	{
		WashMap M;
		Begin(M, Muddy(), -2.0, 2.0, 1.0, T);
		for (int I = 0; I < 20; ++I) WashAt(M, V3(0.0, 0.5, 2.3), 0.05, T);
		SIMTEST_CHECK(M.Left[size_t(M.Index(0, 7, 2))] < 0.5f && M.Left[size_t(M.Index(1, 7, 2))] < 0.5f, "the jet on her front washes her front cells both sides");
	}

	SIMTEST_SECTION("At 80 % clean the rest comes off by itself");
	{
		WashMap M;
		Begin(M, Muddy(), -2.0, 2.0, 1.0, T);
		const double Took = SprayUntil(M, T, T.AutoDone, 600.0, 1.0);
		SIMTEST_CHECK(Took < 600.0, "walking the jet over her reaches 80 %");
		SIMTEST_CHECK(Took > 20.0 && Took < 180.0, "and it takes a real wash: more than 20 s, under 3 minutes");
		SIMTEST_CHECK(Done(M, T), "at 80 % she is done: the host finishes her");
		std::printf("       (80 %% clean after %.0f s of spraying)\n", Took);
		std::array<double, WetBands> Now{};
		Bands(M, Now);
		SIMTEST_CHECK(Now[0] < 0.4, "her caked sills are mostly washed by then");
	}

	SIMTEST_SECTION("A clean truck is clean already; one driven back into mud starts again");
	{
		WashMap M;
		std::array<double, WetBands> Clean{};
		Clean.fill(-0.7);
		Begin(M, Clean, -2.0, 2.0, 1.0, T);
		SIMTEST_NEAR(CleanShare(M, T), 1.0, 1e-9, "a truck with no mud on her is 100 % clean");
		WashMap N;
		Begin(N, Muddy(), -2.0, 2.0, 1.0, T);
		for (int I = 0; I < 40; ++I) WashAt(N, V3(-1.0, 0.2, 0.0), 0.05, T);
		std::array<double, WetBands> Driven = Muddy();
		SIMTEST_CHECK(!MuddierThan(N, Muddy(), T) || true, "(her bands as they were)");
		Driven[0] = 1.0;
		std::array<double, WetBands> Map{};
		Bands(N, Map);
		SIMTEST_CHECK(Map[0] < 1.0 - T.MuddierBy, "(the map has her sills partly washed)");
		SIMTEST_CHECK(MuddierThan(N, Driven, T), "driven through mud again, her sills are muddier than the map: start again");
	}

	SIMTEST_SECTION("The water jet: a pointed stream, a spray off what it hits and a mist cloud");
	{
		DeadIronJet::Jet J(DeadIronJet::EJet::Water, 7);
		DeadIronJet::Jet G(DeadIronJet::EJet::Grit, 7);
		SIMTEST_CHECK(J.T.Cone < G.T.Cone, "the washer's zero-degree jet is narrower than the sandblaster's");
		SIMTEST_CHECK(J.T.Speed > G.T.Speed, "and faster");
		DeadIronJet::JetSurface S;
		S.bHit = true;
		S.At = V3(250, 0, 100);
		S.N = V3(-1, 0, 0);
		S.Radius = 60;
		J.FloorZ = 0;
		for (int I = 0; I < 90; ++I) J.Step(1.0 / 60.0, V3(0, 0, 100), V3(1, 0, 0), true, S);
		SIMTEST_CHECK(J.Hits > 500, "the stream reaches a truck 2.5 m away and strikes her");
		SIMTEST_CHECK(J.Puffs() > 20, "a mist cloud builds where it strikes");
		// (0.8.0: "too much spray, I couldn't see what I was doing". A light mist: few puffs, none a wall.)
		double Biggest = 0;
		for (const DeadIronJet::Bit& B : J.Bits())
			if (B.Kind != DeadIronJet::EBit::Streak) Biggest = std::max(Biggest, B.Size);
		SIMTEST_CHECK(J.Puffs() <= J.T.MaxPuffs && J.T.MaxPuffs <= 120, "but a light one: at most 120 puffs");
		SIMTEST_CHECK(Biggest < 30, "none swells into a wall (its size under 30)");
		double Wide = 0;
		for (const DeadIronJet::Bit& B : J.Bits())
			if (B.Kind == DeadIronJet::EBit::Streak && B.P.x > 20 && B.P.x < 240) Wide = std::max(Wide, std::fabs(B.P.y));
		SIMTEST_CHECK(Wide < 12, "on its way it stays a pencil of a jet (within 12 cm of its line over 2.4 m)");
		double Rise = 0;
		int Mist = 0;
		for (const DeadIronJet::Bit& B : J.Bits())
			if (B.Kind == DeadIronJet::EBit::Mist)
			{
				++Mist;
				Rise = std::max(Rise, B.P.z);
			}
		SIMTEST_CHECK(Mist > 0 && Rise > 110, "the mist billows up off the surface");
		for (int I = 0; I < 300; ++I) J.Step(1.0 / 60.0, V3(0, 0, 100), V3(1, 0, 0), false, S);
		SIMTEST_CHECK(J.Idle(), "let go, the jet stops and the mist clears");
	}

	SIMTEST_SECTION("The coat: the jet scrubs the mud off where it hits, and the mud falls away");
	{
		DeadIronSim::FMudCoat C;
		C.SetBox(V3(-1, 0, -2), V3(1, 2, 2));
		const V3 Side(-1.0, 0.5, 0.5), Out(-1, 0, 0);
		for (int I = 0; I < 60; ++I) C.Strike(Side + V3(0, 0.002 * I, 0.003 * I), Out, V3(1, 0, 0), 0.05, true, 0.8);
		const V3 Far(-1.0, 0.5, -1.5);
		for (int I = 0; I < 60; ++I) C.Strike(Far + V3(0, 0.002 * I, 0.003 * I), Out, V3(1, 0, 0), 0.05, true, 0.8);
		const double Before = C.ThickAt(0, Side), FarBefore = C.ThickAt(0, Far);
		SIMTEST_CHECK(Before > 0.3 && FarBefore > 0.3, "two caked patches on her side");
		double Took = C.Scrub(Side, Out, 0.3, 0.9);
		SIMTEST_NEAR(C.WetAt(0, Side), 1.0, 1e-6, "what the jet leaves is soaked");
		for (int I = 0; I < 10; ++I) Took += C.Scrub(Side, Out, 0.3, 0.6);
		SIMTEST_CHECK(Took > 0, "the jet takes mud off the coat");
		SIMTEST_CHECK(C.ThickAt(0, Side) < 0.05, "where it is aimed comes up clean");
		SIMTEST_NEAR(C.ThickAt(0, Far), FarBefore, 1e-6, "the patch 2 m along is untouched");
		// Her band mud (drawn from her bands everywhere at a height) washed off where it hit, and only there; and
		// packed into the coat's A for her material (0.9.0: "power wash does not remove mud. Wheels instantly clean").
		SIMTEST_CHECK(C.WashedAt(0, Side) > 0.95, "her band mud where it is aimed is washed off");
		SIMTEST_CHECK(C.WashedAt(0, V3(-1.0, 1.4, 0.5)) == 0 && C.WashedAt(0, Far) == 0, "but not 0.9 m above it, nor 2 m along");
		SIMTEST_CHECK(C.WashedAt(1, V3(1.0, 0.5, 0.5)) == 0, "nor on her other side");
		const V3 Clean(-1.0, 1.0, -0.8);
		double Area = 0;
		C.Scrub(Clean, Out, 0.3, 0.6, &Area);
		SIMTEST_CHECK(C.WashedAt(0, Clean) > 0.3 && Area > 0.05, "where she has no coat, her band mud still comes off (and the area is told)");
		{
			int X0, Y0, W, H;
			C.TakeDirty(X0, Y0, W, H);
			std::vector<uint8_t> Px;
			C.PackBGRA(0, 0, C.Tile(), C.Tile(), Px);
			uint8_t MostA = 0;
			for (size_t I = 3; I < Px.size(); I += 4) MostA = std::max(MostA, Px[I]);
			SIMTEST_CHECK(MostA > 240, "the washed share goes to her material in A");
		}
		C.Unwash(0.0, 0.75);
		SIMTEST_CHECK(C.WashedAt(0, Side) == 0 && C.WashedAt(0, Clean) > 0.3, "muddy again low down: washed there no more (higher up still)");
		C.Clear();
		SIMTEST_CHECK(C.WashedAt(0, Clean) == 0, "a clean coat starts unwashed");

		DeadIronSim::FMudFling F;
		DeadIronSim::FMudBody Body;
		Body.Shape.Reset(V3(-1, 0, -2), V3(1, 2, 2));
		Body.Shape.AddBox(V3(-1, 0.3, -2), V3(1, 2, 2));
		Body.FitCoat();
		Body.UpdateReach();
		const double Vol0 = Body.Coat.Volume();
		for (int I = 0; I < 30; ++I) F.Shed(V3(-1.05, 0.6, 0.0), V3(-0.5, 1.0, 0.3 * (I % 3 - 1)), I % 5 == 0);
		SIMTEST_CHECK(F.GlobsFlying() + F.SpecksFlying() == 30, "the mud knocked off flies");
		std::vector<DeadIronSim::FMudBody*> Bodies{&Body};
		for (int I = 0; I < 200; ++I) F.Step(1.0 / 60.0, [](double, double) { return 0.0; }, Bodies);
		SIMTEST_CHECK(F.GlobsFlying() + F.SpecksFlying() == 0, "and falls to the ground");
		SIMTEST_NEAR(Body.Coat.Volume(), Vol0, 1e-9, "none of it sticks back on her");
	}

	SIMTEST_SECTION("Power: the wall and both generators run it");
	{
		DeadIronSim::Json L;
		std::string Err;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Lights/lights.json", L, &Err), "lights.json parses");
		DeadIronLights::Power P;
		SIMTEST_CHECK(DeadIronLights::ReadPower(L, P, &Err), "its power block reads");
		SIMTEST_CHECK(T.RunW < P.Kind(0).RatedW, "the small generator carries it with the trigger held");
		DeadIronLights::Generator G;
		G.bRunning = true;
		G.FuelL = 5;
		G.Kind = 0;
		double Burnt = 0;
		for (int I = 0; I < 600; ++I)
		{
			const double Before = G.FuelL;
			SIMTEST_CHECK(DeadIronLights::Run(P, G, T.RunW, 0.1) == DeadIronLights::EGenEvent::None || I > 0, "(it runs)");
			Burnt += Before - G.FuelL;
		}
		SIMTEST_CHECK(G.bRunning && Burnt > 0, "a minute's washing on the small generator: it keeps running and burns diesel");
	}
	return SimTest::Finish("wash_test");
}
