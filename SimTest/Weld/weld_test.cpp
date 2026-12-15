// Welding steel plates over rust holes (Source/DeadIron/Sim/Weld/Plate.h, Docs/Weld.md) against the real
// data: Data/Weld/weld.json, a real door's .glb and its rust field, and the generators' power
// (Data/Lights/lights.json): the welder's arc trips the small generator and the field generator carries it.
#include "simtest.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <string>

#include "Condition/Filler.h"
#include "Lights/Power.h"
#include "Vehicle/SimJson.h"
#include "Weld/Drape.h"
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
	SIMTEST_SECTION("90%: the last runs finish themselves");
	{
		PartPlate P = First;
		const int Need = int(std::ceil(T.AutoDoneShare * 4 * EdgeSegs - 1e-9));
		SIMTEST_NEAR(T.AutoDoneShare, 0.9, 1e-9, "weld.json finishes a plate at 90% (the person, 14 Dec)");
		for (int Seg = 0; Seg < Need - 1; ++Seg) WeldRun(P, Seg);
		SIMTEST_CHECK(!AutoFinish(P, T) && !P.IsWelded(), "one run short of 90%: not yet");
		WeldRun(P, Need - 1);
		SIMTEST_CHECK(AutoFinish(P, T) && P.IsWelded(), "at 90% the rest are laid: welded all round");
		SIMTEST_CHECK(!AutoFinish(P, T), "and only once");
	}

	SIMTEST_SECTION("The plate in hand: moved, sized and turned freely");
	{
		const Spot& S = Open[Open.size() / 2];
		PartPlate P;
		std::string Why;
		SIMTEST_CHECK(PlaceFree(Open, {}, S.P, S.N, 0.0, 0.08, 0.08, T, P, &Why), "over a hole, it goes where you look");
		SIMTEST_CHECK((P.C - S.P).Length() < 0.01, "its middle where the look meets the panel");
		SIMTEST_NEAR(P.HalfU, 0.08, 1e-9, "the size asked for");
		PartPlate Turned;
		SIMTEST_CHECK(PlaceFree(Open, {}, S.P, S.N, 0.6, 0.08, 0.08, T, Turned, &Why), "turned, it goes too");
		SIMTEST_NEAR(TurnOf(Turned.N, Turned.U), 0.6, 1e-6, "turned the way asked");
		SIMTEST_NEAR(TurnOf(Turned.N, AcrossAt(Turned.N, -1.2)), -1.2, 1e-6, "turn and across agree");
		PartPlate Big;
		SIMTEST_CHECK(PlaceFree(Open, {}, S.P, S.N, 0.0, 0.5, 0.5, T, Big, &Why), "asked for a huge one");
		SIMTEST_CHECK(4 * Big.HalfU * Big.HalfV * 1e4 <= T.PlateCm * T.PlateCm + 1e-6, "it gets no more steel than one plate");
		PartPlate Long;
		SIMTEST_CHECK(PlaceFree(Open, {}, S.P, S.N, 0.0, 0.6, 0.04, T, Long, &Why), "a long strip");
		SIMTEST_CHECK(Long.HalfU * 200 <= T.LongestCm + 1e-9 && 4 * Long.HalfU * Long.HalfV * 1e4 <= T.PlateCm * T.PlateCm + 1e-6,
			"no longer than the longest strip, no more steel than a plate");
		PartPlate Tiny;
		SIMTEST_CHECK(PlaceFree(Open, {}, S.P, S.N, 0.0, 0.001, 0.001, T, Tiny, &Why) && Tiny.HalfU * 200 >= T.SmallestCm - 1e-9, "never smaller than the smallest cut");
		PartPlate None;
		SIMTEST_CHECK(!PlaceFree(Open, {}, S.P + S.N * 0.5, S.N, 0.0, 0.05, 0.05, T, None, &Why), "away from every hole: it won't go");
		std::vector<PartPlate> Done{P};
		Done[0].Welded = AllWelded;
		const bool bAgain = PlaceFree(Open, Done, S.P, S.N, 0.0, 0.03, 0.03, T, None, &Why);
		SIMTEST_CHECK(!bAgain && Why.find("plated") != std::string::npos, "over a hole plated already: it says so");
	}

	SIMTEST_SECTION("Every hole of the ranger's door takes its own cut: along the window frame and the rim too (14 Dec 2026)");
	{
		// (Her window frame and rim are narrower than a cut with its overlap: over half of it hung over nothing and was refused.)
		SIMTEST_CHECK(Open.size() < 40000, "one spot a quarter step, not one a tiny triangle (200,000: 2 to 3 s to join into holes)");
		Panel Pn;
		Pn.From(Prims);
		std::vector<PartPlate> On;
		int Trimmed = 0;
		bool bAll = true;
		for (int N = 0; N < T.MostPlates; ++N)
		{
			const std::vector<OpenHole> Left = HolesLeft(Open, On, false, T);
			if (Left.empty()) break;
			const Spot& S = Open[Left[0].Spot];
			PartPlate P;
			if (!Fit(Open, On, S.P, S.N, T, P, &Err))
			{
				bAll = false;
				break;
			}
			// (As the game places it: UDIWeldSubsystem::PlaceOn.)
			LieOn(P, DrapeOn(Pn, P, 0.02), T.ThickMm / 1000.0);
			Drape D = DrapeOn(Pn, P, 0.01);
			for (int I = 0; I < 2 && D.Missed > 0.05; ++I)
			{
				const V3 Seed = P.Seed;
				if (!TrimToPanel(P, D, T.SmallestCm / 200.0)) break;
				SIMTEST_CHECK(P.HalfU * 200 >= T.SmallestCm - 1e-6 && P.HalfV * 200 >= T.SmallestCm - 1e-6, "trimmed no smaller than the smallest cut");
				P.Seed = Seed;
				D = DrapeOn(Pn, P, 0.01);
				++Trimmed;
			}
			std::printf("       %.0f x %.0f cm, %.0f%% off the panel\n", P.HalfU * 200, P.HalfV * 200, D.Missed * 100);
			bAll = bAll && D.Valid() && D.Missed <= 0.3;
			P.Welded = AllWelded;
			On.push_back(P);
		}
		std::printf("       %zu plates, %d trims\n", On.size(), Trimmed);
		SIMTEST_CHECK(bAll, "each lies on the metal, less than a third of it over the edge");
		SIMTEST_CHECK(Trimmed > 0, "some cut back to the frame");
		SIMTEST_CHECK(HolesLeft(Open, On, true, T).empty(), "and the door is sound");
	}

	SIMTEST_SECTION("Flush on the panel: the Scout's door (0.16.0's plate stood off it)");
	{
		std::vector<DeadIronWorkshop::GlbPrimitive> Doors;
		for (const char* Kind : {"scout", "ranger"})
			for (const char* Door : {"doorL", "doorR"})
			{
				std::vector<DeadIronWorkshop::GlbPrimitive> Pr;
				const std::string Path = std::string("Data/Vehicles/") + Kind + "/parts/" + Door + ".glb";
				SIMTEST_CHECK(DeadIronWorkshop::ReadGlb(Path, Pr, &Err), "the door's .glb reads");
				Panel Pn;
				Pn.From(Pr);
				SIMTEST_CHECK(!Pn.Empty(), "its triangles");
				// A plate on its outside, near the bottom (where they rot): the door's own spots for the face.
				const std::vector<Spot> Os = OpenSpots(Pr, Door, V3(), OpenCutOf(Rotten(0.9)), 0.02);
				if (Os.empty()) continue;
				// A hole low on its face (where they rot), a plate's width in from its edges: the spot nearest a point a
				// quarter of the way up the spots' spread, over its middle.
				V3 Lo(1e9, 1e9, 1e9), Hi(-1e9, -1e9, -1e9);
				for (const Spot& Sp : Os)
				{
					Lo = V3(std::min(Lo.x, Sp.P.x), std::min(Lo.y, Sp.P.y), std::min(Lo.z, Sp.P.z));
					Hi = V3(std::max(Hi.x, Sp.P.x), std::max(Hi.y, Sp.P.y), std::max(Hi.z, Sp.P.z));
				}
				const V3 Aim((Lo.x + Hi.x) / 2, Lo.y + (Hi.y - Lo.y) * 0.3, (Lo.z + Hi.z) / 2);
				// (On its face: the door's thin way is the way its face looks.)
				const V3 Ext = Hi - Lo;
				const V3 Face = Ext.x <= Ext.y && Ext.x <= Ext.z ? V3(1, 0, 0) : (Ext.y <= Ext.z ? V3(0, 1, 0) : V3(0, 0, 1));
				size_t Lo_ = size_t(-1);
				for (size_t I = 0; I < Os.size(); ++I)
					if (std::fabs(Os[I].N.Dot(Face)) > 0.8 && (Lo_ == size_t(-1) || (Os[I].P - Aim).LengthSq() < (Os[Lo_].P - Aim).LengthSq())) Lo_ = I;
				if (Lo_ == size_t(-1)) continue;
				const size_t LoI = Lo_;
				PartPlate P;
				std::string Why;
				if (!PlaceFree(Os, {}, Os[LoI].P, Os[LoI].N, 0.3, 0.12, 0.09, T, P, &Why)) continue;
				const Drape D0 = DrapeOn(Pn, P, 0.01);
				std::printf("       %s %s\n", Kind, Door);
				SIMTEST_CHECK(D0.Valid(), "the plate drapes over it");
				LieOn(P, D0, T.ThickMm / 1000.0);
				const auto T0 = std::chrono::steady_clock::now();
				const Drape D = DrapeOn(Pn, P, 0.01);
				const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
				std::printf("       draped in %.1f ms (%zu triangles in the door)\n", Ms, Pn.A.size());
				SIMTEST_CHECK(Ms < 50, "draped quickly enough to follow the look (under 50 ms here)");
				SIMTEST_CHECK(D.Missed < 0.3, "a plate on the door's face is on the door (under 30% hanging off)");
				std::printf("       %s %s: %dx%d points, %.0f%% off the panel, bends %.1f mm\n", Kind, Door, D.Nu, D.Nv, D.Missed * 100, D.Gap * 1000);
				// Every point of the plate is on the panel under it: its top lies its gauge (and a hair) over the metal.
				WeldMesh M;
				PlateOf(D, P, T.ThickMm / 1000.0, M);
				SIMTEST_CHECK(M.Idx.size() % 3 == 0 && !M.Idx.empty() && M.Pos.size() == M.Nrm.size() && M.Uv.size() == 2 * M.Pos.size(), "its mesh is whole");
				double Worst = 0;
				int Checked = 0;
				for (int Jj = 0; Jj < D.Nv; ++Jj)
					for (int I = 0; I < D.Nu; ++I)
					{
						const size_t K = size_t(Jj * D.Nu + I);
						if (!D.Hit[K]) continue;
						// The real panel straight under this point, found afresh: the drape is on it.
						const V3 Q = D.P[K] + D.N[K] * 0.02;
						double Best = 1e9;
						for (size_t Tr = 0; Tr < Pn.A.size(); ++Tr)
						{
							const V3 E1 = Pn.B[Tr] - Pn.A[Tr], E2 = Pn.C[Tr] - Pn.A[Tr], Dd = -D.N[K];
							const V3 Pv = Dd.Cross(E2);
							const double Det = E1.Dot(Pv);
							if (std::fabs(Det) < 1e-14) continue;
							const V3 Tv = Q - Pn.A[Tr];
							const double U = Tv.Dot(Pv) / Det;
							if (U < 0 || U > 1) continue;
							const V3 Qq = Tv.Cross(E1);
							const double V = Dd.Dot(Qq) / Det;
							if (V < 0 || U + V > 1) continue;
							const double Tt = E2.Dot(Qq) / Det;
							if (Tt >= 0 && Tt < Best) Best = Tt;
						}
						if (Best > 1e8) continue;
						Worst = std::max(Worst, std::fabs(Best - 0.02));
						++Checked;
					}
				std::printf("       %d points checked, worst %.2f mm off the metal\n", Checked, Worst * 1000);
				SIMTEST_CHECK(Checked > 20 && Worst < 0.0025, "the plate lies on the metal everywhere (within 2.5 mm)");
				// Its edges: each run found from where the look meets the panel just outside it.
				bool bAll = true;
				for (int Seg = 0; Seg < 4 * EdgeSegs; ++Seg)
				{
					const V3 On = RunOn(D, P, Seg, 0.0);
					const int Got = SegmentNear(P, On, T.EdgeNearCm / 100.0);
					bAll = bAll && Got == Seg;
				}
				SIMTEST_CHECK(bAll, "every run of every edge is found where the edge lies on the panel (no hidden edges)");
				// The beads.
				WeldMesh B;
				BeadOf(D, P, AllWelded, T.ThickMm / 1000.0, T, B);
				SIMTEST_CHECK(!B.Idx.empty() && B.Idx.size() % 3 == 0 && B.Run.size() == B.Pos.size(), "welded all round: beads along every edge");
				bool bRuns = true;
				for (int R : B.Run) bRuns = bRuns && R >= 0 && R < 4 * EdgeSegs;
				SIMTEST_CHECK(bRuns, "each bead corner knows its run (for when it was laid: its glow)");
				std::printf("       beads: %zu corners, %zu triangles; plate %zu corners\n", B.Pos.size(), B.Idx.size() / 3, M.Pos.size());
				SIMTEST_CHECK(B.Pos.size() < 40000, "a plate's beads cost under 40,000 corners");
				WeldMesh Half;
				BeadOf(D, P, 0x000000FFu, T.ThickMm / 1000.0, T, Half);
				SIMTEST_CHECK(!Half.Pos.empty() && Half.Pos.size() < B.Pos.size() / 3, "one edge welded: one bead");
			}
		// The ripples: a crown with ridges every pitch, curving back at its sides.
		const double Pitch = T.RipplePitchMm / 1000.0;
		SIMTEST_CHECK(BeadCrown(0, 0, T) > BeadCrown(Pitch / 2, 0, T), "a ridge, then a trough half a pitch on");
		SIMTEST_NEAR(BeadCrown(0, 0, T), BeadCrown(Pitch, 0, T), 1e-9, "the next ridge a pitch on");
		SIMTEST_CHECK(BeadCrown(0, 0.0, T) > BeadCrown(0, 0.8, T) && BeadCrown(0, 1.0, T) == 0, "highest in its middle, down to the metal at its sides");
		SIMTEST_CHECK(BeadCrown(0, 0, T) <= T.BeadHeightMm / 1000.0 * 1.11, "no higher than its crown");
	}
	return SimTest::Finish("weld_test");
}
