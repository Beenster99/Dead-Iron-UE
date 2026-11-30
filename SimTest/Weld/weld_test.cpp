// Welding steel plates over rust holes (Source/DeadIron/Sim/Weld/Plate.h, Docs/Weld.md) against the real
// data: Data/Weld/weld.json, a real door's .glb and its rust field, and the generators' power
// (Data/Lights/lights.json): the welder's arc trips the small generator and the field generator carries it.
#include "simtest.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "Condition/Filler.h"
#include "Lights/Power.h"
#include "Vehicle/SimJson.h"
#include "Weld/Plate.h"
#include "Workshop/Finish.h"
#include "Workshop/Glb.h"

using namespace DeadIronWeld;
using DeadIronSim::V3;

namespace
{
// A part as found old and rusted through, blasted back to bare metal.
DeadIronWorkshop::PartFinish Rotten(double Holes)
{
	DeadIronWorkshop::PartFinish F;
	F.Holes = Holes;
	F.bBlasted = true;
	F.BlastQ = 0.95;
	F.Rust = 0;
	return F;
}

} // namespace

int main()
{
	SIMTEST_SECTION("Data/Weld/weld.json");
	DeadIronSim::Json J;
	std::string Err;
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Weld/weld.json", J, &Err), "weld.json parses");
	WeldTuning T;
	SIMTEST_CHECK(ReadWeld(J, T, &Err), "weld.json reads (every number in range)");
	if (!Err.empty()) std::printf("       %s\n", Err.c_str());
	SIMTEST_NEAR(T.PlateCm, 30, 1e-9, "a plate as bought is 30 cm square (the person's size)");
	SIMTEST_CHECK(4 * EdgeSegs <= 32, "every run of a plate's four edges fits its 32 bits");
	{
		DeadIronSim::Json Bad;
		SIMTEST_CHECK(DeadIronSim::Json::Parse("{\"plate\": {\"plateCm\": 2}, \"welder\": {}}", Bad), "a bad weld.json parses");
		WeldTuning B;
		SIMTEST_CHECK(!ReadWeld(Bad, B, &Err), "and is refused");
	}

	SIMTEST_SECTION("Power: the mains and the field generator carry the welder, the small generator trips");
	{
		DeadIronSim::Json L;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Lights/lights.json", L, &Err), "lights.json parses");
		DeadIronLights::Power P;
		SIMTEST_CHECK(DeadIronLights::ReadPower(L, P, &Err), "its power block reads");
		const int Field = P.KindById("field");
		SIMTEST_CHECK(Field > 0, "there is a field generator");
		DeadIronLights::Generator Small{0, 0, 0, true, 5, 0};
		SIMTEST_CHECK(DeadIronLights::Run(P, Small, T.IdleW, 1.0) == DeadIronLights::EGenEvent::None, "the welder plugged into the small generator idles");
		SIMTEST_CHECK(DeadIronLights::Run(P, Small, T.ArcW, 0.2) == DeadIronLights::EGenEvent::Overloaded && !Small.bRunning,
			"its arc struck, the small generator trips (it shorts it out)");
		DeadIronLights::Generator Big{0, 0, 0, true, 15, Field};
		SIMTEST_CHECK(DeadIronLights::Run(P, Big, T.ArcW + 3 * 100, 60.0) == DeadIronLights::EGenEvent::None && Big.bRunning,
			"the field generator runs the welder's arc and three work lights with it");
		const double Hours = P.Kind(Field).TankL / DeadIronLights::BurnLph(P.Kind(Field), T.ArcW);
		std::printf("       a full tank welds for %.1f hours\n", Hours);
		SIMTEST_CHECK(Hours >= 4 && Hours <= 24, "a tank of the field generator's sees a day's welding through");
	}

	SIMTEST_SECTION("Where a real door is rusted through (the ranger's doorL, as the paint material draws it)");
	std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
	SIMTEST_CHECK(DeadIronWorkshop::ReadGlb("Data/Vehicles/ranger/parts/doorL.glb", Prims, &Err), "her door's .glb reads");
	const V3 Pivot(0.8, 1.1, -0.4);
	const double Step = T.SampleCm / 100.0;
	DeadIronWorkshop::PartFinish F = Rotten(0.9);
	std::vector<Spot> Open = OpenSpots(Prims, "doorL", Pivot, OpenCutOf(F), Step);
	std::printf("       %zu open spots at %.0f cm\n", Open.size(), T.SampleCm);
	SIMTEST_CHECK(Open.size() > 20, "an old wreck's door has holes in it");
	{
		DeadIronWorkshop::PartFinish Sound = Rotten(0);
		SIMTEST_CHECK(OpenSpots(Prims, "doorL", Pivot, OpenCutOf(Sound), Step).empty(), "a sound door has none");
		DeadIronWorkshop::PartFinish Filled = Rotten(0.9);
		Filled.Filled = 1;
		SIMTEST_CHECK(OpenSpots(Prims, "doorL", Pivot, OpenCutOf(Filled), Step).empty(), "nor one whose holes are filled");
		const std::vector<Spot> Less = OpenSpots(Prims, "doorL", Pivot, OpenCutOf(Rotten(0.5)), Step);
		SIMTEST_CHECK(Less.size() < Open.size(), "a tired door has fewer holes than a rotten one");
		SIMTEST_CHECK(OpenSpots(Prims, "engine", Pivot, OpenCutOf(F), Step).empty(), "an engine pits; it never rusts through");
	}
	if (Open.size() < 20) return SimTest::Finish("weld_test");

	SIMTEST_SECTION("What a plate can go on");
	{
		DeadIronWorkshop::PartFinish Raw = F;
		Raw.bBlasted = false;
		Raw.Rust = 0.6;
		SIMTEST_CHECK(StickCheck("doorL", Raw, T).find("Blast") != std::string::npos, "not on rust or old paint: blast it first");
		SIMTEST_CHECK(StickCheck("doorL", F, T).empty(), "on a blasted panel with holes, yes");
		SIMTEST_CHECK(StickCheck("doorL", Rotten(0), T).find("No holes") != std::string::npos, "not on a sound panel");
		DeadIronWorkshop::PartFinish Full = F;
		Full.Plates.resize(size_t(T.MostPlates));
		SIMTEST_CHECK(!StickCheck("doorL", Full, T).empty(), "not more than a panel takes");
	}

	SIMTEST_SECTION("The plate in hand shapes itself to the hole pointed at");
	PartPlate First;
	{
		const Spot& S = Open[Open.size() / 2];
		std::string Why;
		SIMTEST_CHECK(Fit(Open, {}, S.P, S.N, T, First, &Why), "pointed at a hole, it fits a plate to it");
		SIMTEST_CHECK(Covers(First, S.P), "and the plate covers where you pointed");
		SIMTEST_CHECK(First.N.Dot(S.N) > 0.5, "its face looks out toward you");
		SIMTEST_CHECK(4 * First.HalfU * First.HalfV * 1e4 <= T.PlateCm * T.PlateCm + 1e-6, "no more steel than a plate as bought");
		SIMTEST_CHECK(std::max(First.HalfU, First.HalfV) * 200 <= T.LongestCm + 1e-9, "no longer than the longest strip");
		SIMTEST_CHECK(First.HalfU * 200 >= T.SmallestCm - 1e-9 && First.HalfV * 200 >= T.SmallestCm - 1e-9, "no smaller than the smallest cut");
		SIMTEST_CHECK(std::fabs((S.P - First.C).Dot(First.N)) < 0.03, "it lies on the panel's face, not off in the air");
		std::printf("       cut to %.1f x %.1f cm\n", First.HalfU * 200, First.HalfV * 200);
		// The same spot again, with that plate on: plated already, or a different plate for the rest of a big hole.
		PartPlate Again;
		if (Fit(Open, {First}, S.P, S.N, T, Again, &Why))
			SIMTEST_CHECK(!(std::fabs(Again.C.x - First.C.x) < 1e-9 && std::fabs(Again.C.y - First.C.y) < 1e-9 && std::fabs(Again.C.z - First.C.z) < 1e-9),
				"pointed there again: the next plate goes to what the first doesn't cover");
		else SIMTEST_CHECK(Why.find("plated") != std::string::npos, "pointed there again: plated already");
		PartPlate None;
		SIMTEST_CHECK(!Fit(Open, {}, S.P + S.N * 2.0, S.N, T, None, &Why) && Why.find("No hole") != std::string::npos, "pointed at nothing near a hole: it says so");
	}

	SIMTEST_SECTION("Welding round its edges");
	{
		PartPlate P = First;
		SIMTEST_CHECK(!P.IsWelded() && RunsWelded(P) == 0, "stuck on, nothing welded");
		bool bAll = true;
		for (int Seg = 0; Seg < 4 * EdgeSegs; ++Seg)
		{
			const V3 Mid = SegmentMid(P, Seg);
			bAll = bAll && SegmentNear(P, Mid, T.EdgeNearCm / 100.0) == Seg;
		}
		SIMTEST_CHECK(bAll, "looking at each run's middle finds that run");
		SIMTEST_CHECK(SegmentNear(P, P.C, T.EdgeNearCm / 100.0) == -1 || P.HalfU < 0.05 || P.HalfV < 0.05, "the middle of a plate is no edge");
		SIMTEST_CHECK(SegmentNear(P, Corner(P, 0) + P.U * 0.001, T.EdgeNearCm / 100.0) >= 0, "a corner is on an edge");
		SIMTEST_CHECK(WeldRun(P, 3) && !WeldRun(P, 3) && RunsWelded(P) == 1, "a run welded once is welded");
		SIMTEST_CHECK(!WeldRun(P, -1) && !WeldRun(P, 4 * EdgeSegs), "no runs off the end");
		DeadIronWorkshop::PartFinish G = F;
		G.Plates.push_back(P);
		DeadIronWorkshop::Job Prime;
		Prime.Act = DeadIronWorkshop::EAct::Prime;
		SIMTEST_CHECK(DeadIronWorkshop::Check(G, Prime).find("Weld") != std::string::npos, "primer waits for the plate to be welded all round");
		for (int Seg = 0; Seg < 4 * EdgeSegs; ++Seg) WeldRun(G.Plates[0], Seg);
		SIMTEST_CHECK(G.Plates[0].IsWelded(), "every run done: welded");
		SIMTEST_CHECK(DeadIronWorkshop::Check(G, Prime).empty(), "then primer goes on");
		const double Secs = 4 * EdgeSegs * T.SegmentSeconds;
		std::printf("       a plate takes %.0f s to weld round\n", Secs);
		SIMTEST_CHECK(Secs >= 5 && Secs <= 30, "a plate is welded round in five to thirty seconds");
		// Its look: bare steel until the panel is painted over.
		G.Plates[0].Sig = CoatSig(G);
		SIMTEST_CHECK(!PaintedOver(G.Plates[0], G), "stuck on bare metal: bare steel");
		G.Primer = 0.8;
		G.bPrimerTop = true;
		SIMTEST_CHECK(PaintedOver(G.Plates[0], G), "primed over since: it takes the primer");
	}

	SIMTEST_SECTION("Plate after plate until the door is sound");
	{
		DeadIronWorkshop::PartFinish G = F;
		int Plates = 0;
		bool bSound = false;
		for (int I = 0; I < 400 && !bSound; ++I)
		{
			// (As a player would: the biggest hole first.)
			const std::vector<OpenHole> Left = HolesLeft(Open, G.Plates, false, T);
			if (Left.empty()) break;
			const int K = int(Left[0].Spot);
			PartPlate P;
			std::string Why;
			if (!Fit(Open, G.Plates, Open[size_t(K)].P, Open[size_t(K)].N, T, P, &Why)) break;
			for (int Seg = 0; Seg < 4 * EdgeSegs; ++Seg) WeldRun(P, Seg);
			P.Sig = CoatSig(G);
			G.Plates.push_back(P);
			++Plates;
			bSound = Settle(G, Open, T);
		}
		std::printf("       %d plates close her door's holes\n", Plates);
		SIMTEST_CHECK(Plates <= T.MostPlates, "no more plates than a panel takes");
		SIMTEST_CHECK(bSound && G.Holes == 0, "every hole under a welded plate: the door is sound");
		SIMTEST_CHECK(G.Filled == 0 && G.Sanded == 0, "with no filler left half done");
		SIMTEST_CHECK(StickCheck("doorL", G, T).find("No holes") != std::string::npos, "and nothing more to plate");
		DeadIronWorkshop::PartFinish Half = F;
		Half.Plates.push_back(First);
		SIMTEST_CHECK(!Settle(Half, Open, T) && Half.Holes > 0, "one plate not welded doesn't make a rotten door sound");
	}
	return SimTest::Finish("weld_test");
}
