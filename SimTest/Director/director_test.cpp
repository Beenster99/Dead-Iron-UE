// The job director and the CB radio (Source/DeadIron/Sim/Director, Sim/Radio; Docs/Director.md), on the
// real estate (Data/Maps/Estate): the pool of places, that each is somewhere a truck can get to from the
// yard and fits its job, the dealing from a seed (the same every time, different between games, kept by a
// save), chance encounters, and the call-ins' wedges.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "Chart/MapLayers.h"
#include "Chart/PaperMap.h"
#include "Director/Director.h"
#include "Director/EstateDirectorGround.h"
#include "Radio/CallIn.h"
#include "Vehicle/SimJson.h"
#include "simtest.h"

using namespace DeadIronDirector;

static std::string ReadText(const char* Path)
{
	std::ifstream F(Path, std::ios::binary);
	std::stringstream S;
	S << F.rdbuf();
	return S.str();
}

int main()
{
	SIMTEST_SECTION("The estate and its features load");
	DeadIronSim::FEstateGround Ground;
	DeadIronSim::FEstateTrees Trees;
	std::string Err;
	const bool bGround = Ground.Load("Data/Maps/Estate", &Err);
	SIMTEST_CHECK(bGround, ("the estate's ground loads " + Err).c_str());
	if (!bGround) return SimTest::Finish("director_test");
	const bool bTrees = Trees.Load("Data/Maps/Estate/Trees", &Err);
	SIMTEST_CHECK(bTrees, ("the estate's trees load " + Err).c_str());
	FEstateDirectorGround G(Ground, bTrees ? &Trees : nullptr);
	Features F;
	SIMTEST_CHECK(F.Load("Data/Maps/Estate/features.json", "Data/Director/landmarks.json", &Err), ("features.json loads " + Err).c_str());
	FillHeights(G, F);
	SIMTEST_CHECK(F.Ways.size() > 100, "the estate has its ways");
	SIMTEST_NEAR(F.Yard.X, 3060, 1, "the yard is Glen Saddell's");
	const std::vector<bool> Reach = Reachable(F, 10);
	int NReach = 0;
	for (const bool B : Reach) NReach += B;
	std::printf("       %d of %zu ways reach the yard\n", NReach, F.Ways.size());
	SIMTEST_CHECK(NReach > int(F.Ways.size()) / 2, "most of the estate's ways join the yard's");

	SIMTEST_SECTION("The director's tuning and the contract types");
	Director D;
	SIMTEST_CHECK(D.Load("Data/Director/director.json", &Err), ("director.json loads " + Err).c_str());
	SIMTEST_CHECK(Err.empty(), ("every spot and source in director.json is known " + Err).c_str());
	SIMTEST_CHECK(D.Rules().size() >= 8, "it deals the eight ready contract types");
	{
		// Every condition is one the fixing knows (Sim/Fix/Faults.cpp's table); every job one recovery does.
		const std::string Faults = ReadText("Source/DeadIron/Sim/Fix/Faults.cpp");
		bool bConds = true, bJobs = true, bKinds = true;
		for (const TypeRule& R : D.Rules())
		{
			for (const std::string& C : R.Conditions)
				if (Faults.find("{\"" + C + "\", {") == std::string::npos)
				{
					bConds = false;
					std::printf("       %s: no condition %s\n", R.Type.c_str(), C.c_str());
				}
			if (!R.Job.empty() && R.Job != "bogged" && R.Job != "edge" && R.Job != "hill") bJobs = false;
			for (const std::string& K : R.Kinds)
				if (!std::ifstream("Data/Sim/Vehicles/" + K + ".json")) bKinds = false;
		}
		SIMTEST_CHECK(bConds, "every condition dealt is one of Sim/Fix's");
		SIMTEST_CHECK(bJobs, "every recovery job is bogged, edge or hill");
		SIMTEST_CHECK(bKinds, "every caller's truck is a kind the truck sim drives");
		// (Data/Contracts/types.json is the contract core's: once it is in, every type must be a row of it.)
		DeadIronSim::Json Types;
		if (DeadIronSim::Json::ParseFile("Data/Contracts/types.json", Types))
		{
			const std::string Text = ReadText("Data/Contracts/types.json");
			bool bRows = true;
			for (const TypeRule& R : D.Rules())
				if (Text.find("\"" + R.Type + "\"") == std::string::npos)
				{
					bRows = false;
					std::printf("       no row %s in Data/Contracts/types.json\n", R.Type.c_str());
				}
			SIMTEST_CHECK(bRows, "every type dealt is a row of Data/Contracts/types.json");
		}
		else std::printf("       (Data/Contracts/types.json not in yet: rows not checked)\n");
	}

	SIMTEST_SECTION("The pool of places");
	const std::vector<Site> Pool = FindSites(G, F, D.PlaceTuning());
	int Count[int(Spot::Count)] = {0};
	for (const Site& S : Pool) Count[int(S.Kind)]++;
	std::printf("       %zu places: track %d, soft %d, edge %d, slope %d, ford %d\n", Pool.size(), Count[0], Count[1], Count[2], Count[3], Count[4]);
	SIMTEST_CHECK(Count[int(Spot::Track)] >= 200, "plenty of places just off a track");
	SIMTEST_CHECK(Count[int(Spot::Soft)] >= 50, "plenty of soft ground beside a track");
	SIMTEST_CHECK(Count[int(Spot::Edge)] >= 30, "places where the ground falls away below a track");
	SIMTEST_CHECK(Count[int(Spot::Slope)] >= 10, "steep slopes with a top above them");
	SIMTEST_CHECK(Count[int(Spot::Ford)] >= 1, "a ford a truck can reach");
	{
		// (E5) Wild places from episodes.json: off the tracks, each harder kind with a way round.
		int ByDiff[4] = {0};
		for (const Site& S : Pool)
			if (S.Kind == Spot::Wild) ByDiff[std::clamp(S.Difficulty, 0, 3)]++;
		std::printf("       wild %d (easy %d, episode %d, long way round %d)\n", Count[int(Spot::Wild)], ByDiff[1], ByDiff[2], ByDiff[3]);
		SIMTEST_CHECK(F.Wild.size() >= 1000, "the estate's episodes.json loads");
		SIMTEST_CHECK(Count[int(Spot::Wild)] >= 300 && ByDiff[1] > 0 && ByDiff[2] > 0, "plenty of wild places off the tracks, easy and harder");
	}
	{
		const std::vector<Site> Again = FindSites(G, F, D.PlaceTuning());
		bool bSame = Again.size() == Pool.size();
		for (size_t I = 0; bSame && I < Pool.size(); ++I) bSame = Again[I].X == Pool[I].X && Again[I].Z == Pool[I].Z && Again[I].Kind == Pool[I].Kind;
		SIMTEST_CHECK(bSame, "the same ground gives the same pool (every machine agrees)");
	}
	{
		// Each place: on the map, off the yard, clear of the fixed jobs, by a way the yard reaches, standing
		// on dry ground clear of trunks, and its goal fits its job.
		bool bMap = true, bYard = true, bAvoid = true, bWay = true, bDry = true, bTrunks = true, bGoal = true;
		const SiteTuning& T = D.PlaceTuning();
		for (const Site& S : Pool)
		{
			if (std::fabs(S.X) > T.MapHalf - T.Margin || std::fabs(S.Z) > T.MapHalf - T.Margin) bMap = false;
			if (S.FromYard < T.FromYard) bYard = false;
			for (const SiteTuning::Avoid& A : T.Avoids)
				if (DistanceTo(S.X, S.Z, A.X, A.Z) < A.R) bAvoid = false;
			if (S.Kind == Spot::Wild)
			{
				// (E5) Off the tracks: where it leaves a way the yard reaches.
				double Near = 1e9;
				for (size_t W = 0; W < F.Ways.size(); ++W)
					if (Reach[W])
						for (const Point& P : F.Ways[W].Pts) Near = std::min(Near, DistanceTo(P.X, P.Z, S.WayX, S.WayZ));
				if (Near > 120) bWay = false;
			}
			else if (S.Way < 0 || !Reach[size_t(S.Way)]) bWay = false;
			else
			{
				double Near = 1e9;
				for (const Point& P : F.Ways[size_t(S.Way)].Pts) Near = std::min(Near, DistanceTo(P.X, P.Z, S.X, S.Z));
				// (Points along a way are up to tens of metres apart: within its longest stretch.)
				if (Near > 120) bWay = false;
			}
			if (S.Kind != Spot::Ford && (Ground.Height(S.X, S.Z) < F.SeaLevel + T.AboveSea || G.Class(S.X, S.Z) == 9 || G.Class(S.X, S.Z) == 11)) bDry = false;
			if (S.Kind != Spot::Ford && G.TreesWithin(S.X, S.Z, T.Clear) > 0) bTrunks = false;
			switch (S.Kind)
			{
			case Spot::Soft:
				if (G.Softness(S.X, S.Z) < Ground.DrySoftness(S.GoalX, S.GoalZ)) bGoal = false;
				break;
			case Spot::Edge:
				if (Ground.Height(S.X, S.Z) > Ground.Height(S.GoalX, S.GoalZ) + 0.01) bGoal = false;
				break;
			case Spot::Slope:
				if (Ground.Height(S.GoalX, S.GoalZ) - Ground.Height(S.X, S.Z) < T.TopGain - 0.5) bGoal = false;
				break;
			case Spot::Ford:
				if (DistanceTo(S.X, S.Z, S.GoalX, S.GoalZ) < 10) bGoal = false;
				break;
			default: break;
			}
		}
		SIMTEST_CHECK(bMap, "every place is on the map, clear of its edge");
		SIMTEST_CHECK(bYard, "none is in or by the yard");
		SIMTEST_CHECK(bAvoid, "none is on the three fixed estate jobs");
		SIMTEST_CHECK(bWay, "every place is by a way that joins the yard's (a truck can reach it)");
		SIMTEST_CHECK(bDry, "every place but a ford is on dry ground above the sea");
		SIMTEST_CHECK(bTrunks, "no tree trunk stands where her truck goes");
		SIMTEST_CHECK(bGoal, "every goal fits its job (firmer, below the track, up on the top, over the ford)");
	}

	SIMTEST_SECTION("Dealing from a seed");
	const Point Yard = F.Yard;
	const std::vector<Point> AtYard = {{Yard.X, Yard.Z}, {Yard.X + 3, Yard.Z}};
	D.Begin(42, Pool, Yard);
	std::vector<Deal> First = D.Step(0, AtYard, 1);
	SIMTEST_CHECK(First.size() == 3, "the board has its three cards when the game starts");
	bool bTier = true, bBoard = true, bClear = true;
	for (const Deal& X : First)
	{
		const TypeRule* R = D.Rule(X.Type);
		if (!R || R->Tier > 1) bTier = false;
		if (X.From != Source::Board) bBoard = false;
		if (DistanceTo(D.SiteOf(X)->X, D.SiteOf(X)->Z, Yard.X, Yard.Z) < D.Tuning().PlayerClear) bClear = false;
	}
	SIMTEST_CHECK(bTier, "only tier 1 work while only tier 1 is open");
	SIMTEST_CHECK(bBoard, "the first deals are board cards");
	SIMTEST_CHECK(bClear, "none is dealt on top of the team");
	{
		bool bApart = true;
		for (size_t I = 0; I < First.size(); ++I)
			for (size_t J = I + 1; J < First.size(); ++J)
				if (DistanceTo(D.SiteOf(First[I])->X, D.SiteOf(First[I])->Z, D.SiteOf(First[J])->X, D.SiteOf(First[J])->Z) < D.Tuning().Apart) bApart = false;
		SIMTEST_CHECK(bApart, "live deals are well apart");
	}
	SIMTEST_CHECK(D.Step(10, AtYard, 1).empty(), "nothing more while the board is full and no call is due");
	int Calls = 0;
	for (const Deal& X : D.Step(D.Tuning().FirstCB - 60, AtYard, 1)) Calls += X.From == Source::CB;
	SIMTEST_CHECK(Calls == 0, "no call-in straight away");
	for (const Deal& X : D.Step(D.Tuning().FirstCB + 1, AtYard, 1)) Calls += X.From == Source::CB;
	SIMTEST_CHECK(Calls == 1, "the first call-in comes a while into the game");
	{
		Director D2;
		D2.Load("Data/Director/director.json");
		D2.Begin(42, Pool, Yard);
		std::vector<Deal> Same = D2.Step(0, AtYard, 1);
		bool bSame = Same.size() == First.size();
		for (size_t I = 0; bSame && I < Same.size(); ++I) bSame = Same[I].Site == First[I].Site && Same[I].Type == First[I].Type && Same[I].Luck == First[I].Luck && Same[I].Condition == First[I].Condition;
		SIMTEST_CHECK(bSame, "the same seed deals the same work");
		std::set<int> Seen;
		for (uint32_t Seed = 1; Seed <= 10; ++Seed)
		{
			D2.Begin(Seed * 7919, Pool, Yard);
			for (const Deal& X : D2.Step(0, AtYard, 1)) Seen.insert(X.Site);
		}
		std::printf("       ten games' boards used %zu different places\n", Seen.size());
		SIMTEST_CHECK(Seen.size() >= 20, "different games put the work in different places");
	}
	{
		// A whole game day: the board refills after cards go, the CB keeps calling, every type turns up.
		Director D3;
		D3.Load("Data/Director/director.json");
		D3.Begin(1234, Pool, Yard);
		std::set<std::string> Types;
		bool bFar = true, bRule = true, bWildFit = true;
		int Calls = 0, Wilds = 0;
		for (double Now = 0; Now < 8 * 3600; Now += 5)
		{
			for (const Deal& X : D3.Step(Now, AtYard, 2))
			{
				Types.insert(X.Type);
				if (X.From == Source::CB) Calls++;
				const TypeRule* R = D3.Rule(X.Type);
				if (!R || !R->From[int(X.From)]) bRule = false;
				if (R && D3.SiteOf(X)->FromYard > D3.Tuning().TierFar[R->Tier - 1]) bFar = false;
				if (D3.SiteOf(X)->Kind == Spot::Wild)
				{
					Wilds++;
					if (R && D3.SiteOf(X)->Difficulty > std::max(1, R->Tier)) bWildFit = false;
				}
			}
			// (Each contract is over two game hours after it's dealt.)
			for (const Deal& X : D3.All())
				if (!X.bEnded && Now - X.Dealt > 900) D3.Ended(X.N, Now);
		}
		std::printf("       eight hours of play: %zu types, %d call-ins\n", Types.size(), Calls);
		SIMTEST_CHECK(Types.size() >= 7, "over a few days every kind of job turns up");
		SIMTEST_CHECK(Calls >= 20, "the CB keeps calling");
		SIMTEST_CHECK(bRule, "each comes only by the ways its type may arrive");
		std::printf("       %d of them out in the wild, off the tracks\n", Wilds);
		SIMTEST_CHECK(Wilds >= 1, "(E5) some work lies off the tracks");
		SIMTEST_CHECK(bWildFit, "(E5) a wild place is no harder to reach than its job's tier");
		SIMTEST_CHECK(bFar, "no tier reaches farther than it may");
		for (const Source S : {Source::Board, Source::CB})
			SIMTEST_CHECK(D3.Live(S) <= D3.Tuning().Open[int(S)], "never more live than its source may have");

		SIMTEST_SECTION("A save keeps the director");
		const std::string Saved = D3.Save();
		Director D4;
		D4.Load("Data/Director/director.json");
		D4.Begin(1234, Pool, Yard);
		SIMTEST_CHECK(D4.Restore(Saved), "the save reads back");
		SIMTEST_CHECK(D4.Save() == Saved, "and holds everything it did");
		const double Now = 8 * 3600 + 100;
		std::vector<Deal> A = D3.Step(Now, AtYard, 2), B = D4.Step(Now, AtYard, 2);
		bool bSame = A.size() == B.size();
		for (size_t I = 0; bSame && I < A.size(); ++I) bSame = A[I].Site == B[I].Site && A[I].N == B[I].N;
		SIMTEST_CHECK(bSame, "a loaded game deals on as the saved one would have");
		Director D5;
		D5.Load("Data/Director/director.json");
		D5.Begin(99, Pool, Yard);
		SIMTEST_CHECK(!D5.Restore(Saved), "a save from another game's seed is refused");
	}

	SIMTEST_SECTION("Despatch's calls to a cab");
	{
		// (The person, 2026-12-15: no more trucks come upon by the way; Despatch calls a cab with a job near it,
		// and rarely.)
		Director C;
		C.Load("Data/Director/director.json");
		C.Begin(77, Pool, Yard);
		SIMTEST_CHECK(C.Tuning().Open[int(Source::Chance)] == 1, "one cab's call-in at a time");
		SIMTEST_CHECK(C.Tuning().Every[int(Source::Chance)] >= 1200, "and rarely: twenty minutes of play or more between them");
		const Site& Out = Pool[Pool.size() / 3];
		std::vector<Point> Them = {{Out.X, Out.Z}};
		std::vector<Point> NoCabs;
		bool bOnFoot = false;
		for (double Now = 0; Now < 6000; Now += 5)
			for (const Deal& X : C.Step(Now, Them, 1, &NoCabs))
				if (X.From == Source::Chance) bOnFoot = true;
		SIMTEST_CHECK(!bOnFoot, "nobody in a cab out on the estate: no cab's call-in");
		Director C2;
		C2.Load("Data/Director/director.json");
		C2.Begin(77, Pool, Yard);
		std::vector<Deal> Got;
		double FirstAt = -1;
		int Count = 0;
		for (double Now = 0; Now < 7200; Now += 5)
			for (const Deal& X : C2.Step(Now, Them, 1, &Them))
				if (X.From == Source::Chance)
				{
					if (Got.empty()) FirstAt = Now;
					Got.push_back(X);
					++Count;
					C2.Posted(X.N, 100 + X.N);
					C2.Ended(X.N, Now + 300);   // (done in five minutes, to see how often the next comes)
				}
		SIMTEST_CHECK(!Got.empty(), "someone driving out on the estate is called now and then");
		SIMTEST_CHECK(FirstAt >= 400, "but not the moment they set off");
		SIMTEST_CHECK(Count <= 7, ("and rarely: " + std::to_string(Count) + " in two hours of play").c_str());
		if (!Got.empty())
		{
			const Deal& G = Got[0];
			const Site* S = C2.SiteOf(G);
			const double Dd = DistanceTo(S->X, S->Z, Out.X, Out.Z);
			SIMTEST_CHECK(Dd >= C2.Tuning().ChanceNear[0] && Dd <= C2.Tuning().ChanceNear[1], "near the cab, not under its nose");
			SIMTEST_CHECK(G.bHeardAway && G.FromX == Out.X && G.FromZ == Out.Z, "its wedge is from the cab it was called to");
			const Point From = C2.FromOf(G);
			SIMTEST_CHECK(From.X == Out.X && From.Z == Out.Z, "and stays from there");
		}
	}

	SIMTEST_SECTION("Call-ins on the CB");
	DeadIronRadio::Radio R;
	SIMTEST_CHECK(R.Load("Data/Radio/radio.json", "Data/Radio/lines.json", &Err), ("the radio's lines load " + Err).c_str());
	{
		bool bLines = true;
		for (const TypeRule& T : D.Rules())
			if (!R.Said().Trouble.count(T.Type) || R.Said().Trouble.at(T.Type).empty())
			{
				bLines = false;
				std::printf("       no trouble lines for %s\n", T.Type.c_str());
			}
		SIMTEST_CHECK(bLines, "callers have words for every type the director deals");
	}
	SIMTEST_CHECK(DeadIronRadio::Compass(0) == "north" && DeadIronRadio::Compass(130) == "south-east" && DeadIronRadio::Compass(350) == "north", "bearings as people say them");
	SIMTEST_CHECK(DeadIronRadio::Roughly(500) == "maybe 500 yards" && DeadIronRadio::Roughly(2400) == "a mile and a half" && DeadIronRadio::Roughly(3300) == "about two mile",
		"distances as people say them");
	{
		const double YardY = Ground.Height(Yard.X, Yard.Z);
		bool bHolds = true, bNarrows = true, bBearing = true, bWords = true, bSame = true, bCross = true, bSharp = true, bRange = true;
		int N = 0;
		for (size_t I = 0; I < Pool.size(); I += 7, ++N)
		{
			const Site& S = Pool[I];
			Deal X;
			X.N = N + 1;
			X.Type = D.Rules()[size_t(N) % D.Rules().size()].Type;
			X.Site = S.Id;
			X.Luck = Mix(5, uint32_t(N));
			const DeadIronRadio::Call C0 = R.First(X, S, F, Yard, YardY);
			if (!DeadIronRadio::InWedge(C0.W, S.X, S.Z)) bHolds = false;
			if (C0.Text.find(" of your yard") == std::string::npos || C0.Caller.empty()) bWords = false;
			if (R.First(X, S, F, Yard, YardY).Text != C0.Text) bSame = false;
			double Last = DeadIronRadio::Area(C0.W);
			for (int K = 1; K <= R.Tune().MostCallBacks; ++K)
			{
				const DeadIronRadio::Call Ck = R.Back(X, S, F, Yard, K);
				if (!DeadIronRadio::InWedge(Ck.W, S.X, S.Z)) bHolds = false;
				const double A = DeadIronRadio::Area(Ck.W);
				if (A >= Last) bNarrows = false;
				Last = A;
				if (Ck.Text.empty()) bWords = false;
			}
			// Two bearings from two cabs a kilometre apart: she is where they cross.
			const Point Cab1 = {S.X + 1500, S.Z + 400}, Cab2 = {S.X - 600, S.Z + 1400};
			const DeadIronRadio::Call B1 = R.Bearing(X, S, Cab1, 0), B2 = R.Bearing(X, S, Cab2, 1);
			if (!DeadIronRadio::InWedge(B1.W, S.X, S.Z) || !DeadIronRadio::InWedge(B2.W, S.X, S.Z)) bBearing = false;
			// (A wireless set upgrade's direction-finding aerial: a narrower wedge that still holds her.)
			const DeadIronRadio::Call B1s = R.Bearing(X, S, Cab1, 0, 0.35);
			if (!DeadIronRadio::InWedge(B1s.W, S.X, S.Z) || B1s.W.BearingMax - B1s.W.BearingMin > 0.5 * (B1.W.BearingMax - B1.W.BearingMin)) bSharp = false;
			// (A long-range wireless, Vehicle upgrades V5: the same bearing cut to a stretch of it that holds her,
			// under a third of the plain one's area, and it says how far.)
			const DeadIronRadio::Call B1r = R.Bearing(X, S, Cab1, 0, 0.35, 0.25);
			if (!DeadIronRadio::InWedge(B1r.W, S.X, S.Z) || B1r.W.DistMin <= 0 || DeadIronRadio::Area(B1r.W) > DeadIronRadio::Area(B1s.W) / 3 ||
				B1r.Text.find("km off") == std::string::npos)
				bRange = false;
			// (Their crossing is much smaller than the call-in's wedge.)
			int In = 0, InBoth = 0;
			for (double Gx = -800; Gx <= 800; Gx += 20)
				for (double Gz = -800; Gz <= 800; Gz += 20)
				{
					if (DeadIronRadio::InWedge(C0.W, S.X + Gx, S.Z + Gz)) ++In;
					if (DeadIronRadio::InWedge(B1.W, S.X + Gx, S.Z + Gz) && DeadIronRadio::InWedge(B2.W, S.X + Gx, S.Z + Gz)) ++InBoth;
				}
			if (S.FromYard > 2000 && InBoth >= In)
			{
				bCross = false;
				std::printf("       cross %d >= wedge %d at %.0f m (%.0f..%.0f deg, %.0f..%.0f m)\n", InBoth, In, S.FromYard, C0.W.BearingMin, C0.W.BearingMax, C0.W.DistMin, C0.W.DistMax);
			}
		}
		std::printf("       %d call-ins tried\n", N);
		SIMTEST_CHECK(bHolds, "every wedge holds her (the caller is a little off, but never off the map's pencil)");
		SIMTEST_CHECK(bNarrows, "each call back narrows it");
		SIMTEST_CHECK(bBearing, "a cab's bearing points at her");
		SIMTEST_CHECK(bCross, "two cabs' bearings cross in less than the call-in's wedge");
		SIMTEST_CHECK(bSharp, "a wireless set's bearing: under half as wide, and still on her");
		SIMTEST_CHECK(bRange, "a long-range wireless's bearing: cut to a stretch that holds her, a third of the area or less, and how far said");
		SIMTEST_CHECK(bWords, "every call says who, what and roughly where");
		SIMTEST_CHECK(bSame, "the same deal says the same thing (every machine hears alike)");
		SIMTEST_CHECK(R.PayAfter(200, 0) == 200 && R.PayAfter(200, 2) == 160, "each call back costs a little of the pay");
		// One for the log, to read.
		Deal X;
		X.Type = "fixOnSite";
		X.Site = Pool[40].Id;
		X.Luck = 9;
		std::printf("       e.g. \"%s\"\n", R.First(X, Pool[40], F, Yard, YardY).Text.c_str());
		std::printf("       then \"%s\"\n", R.Back(X, Pool[40], F, Yard, 1).Text.c_str());
		std::printf("       then \"%s\"\n", R.Back(X, Pool[40], F, Yard, 2).Text.c_str());
		// Despatch's call to a cab: in her words, the caller's quoted, the way from the cab, and the wedge holds her.
		Deal Cab = X;
		Cab.From = Source::Chance;
		Cab.bHeardAway = true;
		Cab.FromX = Pool[40].X + 700;
		Cab.FromZ = Pool[40].Z - 300;
		const DeadIronRadio::Call CC = R.First(Cab, Pool[40], F, {Cab.FromX, Cab.FromZ}, YardY, true);
		SIMTEST_CHECK(CC.bDespatch && CC.Text.find("Despatch") != std::string::npos && CC.Text.find("of where you are now") != std::string::npos,
			"Despatch calls the cab in her own words, the way given from the truck");
		SIMTEST_CHECK(DeadIronRadio::InWedge(CC.W, Pool[40].X, Pool[40].Z), "and her wedge from the cab holds the truck");
		SIMTEST_CHECK(!R.First(X, Pool[40], F, Yard, YardY).bDespatch, "a caller's own call-in is theirs");
		std::printf("       a cab's: \"%s\"\n", CC.Text.c_str());
	}

	SIMTEST_SECTION("The shed's radio and board upgrades");
	{
		// The base CB and the direction-finding loop: narrower wedges, still holding her; the loop's
		// cab bearings narrower too.
		const double YardY = Ground.Height(Yard.X, Yard.Z);
		bool bHolds = true, bNarrower = true;
		for (size_t I = 3; I < Pool.size(); I += 11)
		{
			const Site& S = Pool[I];
			Deal X;
			X.Type = D.Rules()[I % D.Rules().size()].Type;
			X.Site = S.Id;
			X.Luck = Mix(17, uint32_t(I));
			R.SetClear(1, 1);
			const double Plain = DeadIronRadio::Area(R.First(X, S, F, Yard, YardY).W);
			const DeadIronRadio::Call B0 = R.Bearing(X, S, {S.X + 1500, S.Z + 400}, 0);
			R.SetClear(0.5, 0.5);
			const DeadIronRadio::Call C = R.First(X, S, F, Yard, YardY), B = R.Bearing(X, S, {S.X + 1500, S.Z + 400}, 0);
			if (!DeadIronRadio::InWedge(C.W, S.X, S.Z) || !DeadIronRadio::InWedge(B.W, S.X, S.Z)) bHolds = false;
			if (DeadIronRadio::Area(C.W) >= Plain || B.W.BearingMax - B.W.BearingMin >= B0.W.BearingMax - B0.W.BearingMin) bNarrower = false;
		}
		R.SetClear(1, 1);
		SIMTEST_CHECK(bHolds, "the loop's narrower wedges and bearings still hold her");
		// The wall map's plot: the call-in and two cabs' bearings agree in a ring round her, smaller than the wedge.
		bool bPlot = true;
		for (size_t I = 5; I < Pool.size(); I += 13)
		{
			const Site& S = Pool[I];
			if (S.FromYard < 1000) continue;
			Deal X;
			X.Type = D.Rules()[I % D.Rules().size()].Type;
			X.Site = S.Id;
			X.Luck = Mix(23, uint32_t(I));
			const DeadIronRadio::Wedge W0 = R.First(X, S, F, Yard, YardY).W;
			const std::vector<DeadIronRadio::Wedge> All = {W0, R.Bearing(X, S, {S.X + 1500, S.Z + 400}, 0).W, R.Bearing(X, S, {S.X - 600, S.Z + 1400}, 1).W};
			Point At;
			double Ring = 0;
			if (!DeadIronRadio::Plot(All, At, Ring) || DistanceTo(At.X, At.Z, S.X, S.Z) > Ring || 3.14159 * Ring * Ring >= DeadIronRadio::Area(W0))
			{
				bPlot = false;
				std::printf("       plot at %.0f m: %.0f m off, ring %.0f m\n", S.FromYard, DistanceTo(At.X, At.Z, S.X, S.Z), Ring);
			}
		}
		SIMTEST_CHECK(bPlot, "the wall map plots her inside a ring smaller than the call-in's wedge");
		SIMTEST_CHECK(bNarrower, "the loop narrows the call-ins' wedges and the cabs' bearings");
		// The second noticeboard: two more cards up at once; the phone line: new ones twice as soon;
		// the base CB: call-ins from further off.
		Director E;
		E.Load("Data/Director/director.json");
		DealExtras X;
		X.Open[int(Source::Board)] = 2;
		X.EveryTimes[int(Source::Board)] = 0.5;
		X.CBFar = 1.4;
		E.SetExtras(X);
		E.Begin(42, Pool, Yard);
		SIMTEST_CHECK(E.Tuning().Open[int(Source::Board)] == D.Tuning().Open[int(Source::Board)] + 2 && E.Step(0, AtYard, 1).size() == size_t(E.Tuning().Open[int(Source::Board)]),
			"the second noticeboard: two more cards up at once");
		SIMTEST_NEAR(E.Tuning().Every[int(Source::Board)], D.Tuning().Every[int(Source::Board)] * 0.5, 1e-9, "the phone line: new cards twice as soon");
		E.SetExtras(X);
		SIMTEST_CHECK(E.Tuning().Open[int(Source::Board)] == D.Tuning().Open[int(Source::Board)] + 2, "the same extras again change nothing");
		E.SetExtras({});
		SIMTEST_CHECK(E.Tuning().Open[int(Source::Board)] == D.Tuning().Open[int(Source::Board)] && E.Tuning().CBFar == 1.0, "and without them it's as director.json has it");
		// Further: some CB place fits only with the base CB's reach.
		int OnlyFar = 0;
		for (const Site& S : Pool)
			if (S.FromYard > D.Tuning().TierFar[0] && S.FromYard <= D.Tuning().TierFar[0] * 1.4) ++OnlyFar;
		SIMTEST_CHECK(OnlyFar > 0, "the base CB's reach takes in places tier 1 didn't reach");
	}

	SIMTEST_SECTION("The paper map");
	{
		DeadIronChart::PrintTuning PT;
		DeadIronSim::Json RJ;
		if (DeadIronSim::Json::ParseFile("Data/Radio/radio.json", RJ) && RJ.Get("map")) PT.Read(*RJ.Get("map"));
		DeadIronChart::Sheet Sh;
		const auto T0 = std::chrono::steady_clock::now();
		DeadIronChart::Print(G, F, -5000, -5000, 10000, PT, Sh);
		const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
		std::printf("       printed %d px square in %.0f ms\n", Sh.Pixels, Ms);
		SIMTEST_CHECK(Sh.Pixels == PT.Pixels && Sh.Rgba.size() == size_t(Sh.Pixels) * Sh.Pixels * 4, "the sheet is printed whole");
		SIMTEST_CHECK(Sh.Pixels >= 2048, "at 2048 px or more (5 m a pixel), so the contours stay sharp when zoomed in");
		auto Px = [](const DeadIronChart::Sheet& S, double X, double Z) {
			double U, V;
			S.ToSheet(X, Z, U, V);
			return S.At(std::clamp(int(U * S.Pixels), 0, S.Pixels - 1), std::clamp(int(V * S.Pixels), 0, S.Pixels - 1));
		};
		const uint8_t* Sea = Px(Sh, 4900, 4300);
		SIMTEST_CHECK(Sea[2] > Sea[0] + 20, "the sea in the south-east is blue");
		const DeadIronDirector::Line& W = F.Ways[size_t(Pool[0].Way)];
		const DeadIronDirector::Point Mid = W.Pts[W.Pts.size() / 2];
		const uint8_t* Bare = Px(Sh, Mid.X, Mid.Z);
		const int BareRgb[3] = {Bare[0], Bare[1], Bare[2]};
		SIMTEST_CHECK(Ms < 5000, "it prints in a few seconds at most (once a game, on every machine)");

		// (Docs/Director.md "The paper map's top layers") Every way, burn, trail, wall and mark, over the sheet.
		DeadIronChart::Layers Ly;
		const auto T1 = std::chrono::steady_clock::now();
		Ly.Build(F, "Data/Maps/Estate/");
		const double MsBuild = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T1).count();
		using DeadIronChart::EStyle;
		const size_t Tracks = Ly.Count(EStyle::Track), Roads = Ly.Count(EStyle::Road) + Ly.Count(EStyle::Minor) + Ly.Count(EStyle::Service);
		const size_t Sheep = Ly.Count(EStyle::Sheep) + Ly.Count(EStyle::SheepRocky), Paths = Ly.Count(EStyle::Path) + Ly.Count(EStyle::PathRocky);
		std::printf("       layers read in %.0f ms: %zu tracks, %zu roads, %zu burns, %zu sheep-trail runs, %zu path runs, %zu walls, %zu fences, %zu marks\n", MsBuild, Tracks,
			Roads, Ly.Count(EStyle::Stream) + Ly.Count(EStyle::River), Sheep, Paths, Ly.Count(EStyle::Wall), Ly.Count(EStyle::Fence), Ly.Marks().size());
		SIMTEST_CHECK(Tracks + Roads == F.Ways.size(), "every way of features.json is a layer line");
		SIMTEST_CHECK(Roads > 0 && Tracks > 100, "roads and tracks both");
		SIMTEST_CHECK(Sheep >= 1000 && Paths > 0, "the sheep trails and the mapped paths (Trails/trails.json)");
		SIMTEST_CHECK(Ly.Count(EStyle::SheepRocky) + Ly.Count(EStyle::PathRocky) > 0, "rocky stretches drawn as their own");
		SIMTEST_CHECK(Ly.Count(EStyle::Wall) > 100 && Ly.Count(EStyle::Fence) > 100, "walls and fences (Barriers/barriers.json)");
		using MK = DeadIronChart::LayerMark::EKind;
		SIMTEST_CHECK(Ly.CountMarks(MK::Jump) == 25, ("the 25 built jumps are marked: " + std::to_string(Ly.CountMarks(MK::Jump))).c_str());
		SIMTEST_CHECK(Ly.CountMarks(MK::Gate) > 10 && Ly.CountMarks(MK::Bridge) > 0 && Ly.CountMarks(MK::Ford) > 0, "gates, bridges and fords are marked");

		// The whole sheet: the shed's wall map is printed with its layers inked in.
		std::vector<DeadIronChart::Stroke> St;
		const auto T2 = std::chrono::steady_clock::now();
		DeadIronChart::Layers().Draw(DeadIronChart::SheetView(Sh), St);
		SIMTEST_CHECK(St.empty(), "no layers, no strokes");
		Ly.Draw(DeadIronChart::SheetView(Sh), St);
		const size_t WholeStrokes = St.size();
		DeadIronChart::Sheet Inked = Sh;
		DeadIronChart::Ink(St, Inked);
		const double MsInk = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T2).count();
		std::printf("       the whole sheet: %zu strokes, inked in %.0f ms\n", WholeStrokes, MsInk);
		SIMTEST_CHECK(MsInk < 3000, "the wall map's sheet inks in a few seconds at most");
		const uint8_t* On = Px(Inked, Mid.X, Mid.Z);
		SIMTEST_CHECK(std::abs(On[0] - BareRgb[0]) + std::abs(On[1] - BareRgb[1]) + std::abs(On[2] - BareRgb[2]) > 60, "a way is inked over the bare sheet");

		// Close in (400 m across, the closest the panel goes): the sheep trails are dots, walls and gates show, and
		// it stays cheap enough to redraw every frame of a drag.
		{
			DeadIronChart::View V;
			V.W = 1200;
			V.H = 900;
			V.Mx = V.Mz = 400.0 / V.W;
			V.X0 = Mid.X - 200;
			V.Z0 = Mid.Z - 150;
			const auto T3 = std::chrono::steady_clock::now();
			Ly.Draw(V, St);
			const double MsClose = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T3).count();
			std::printf("       400 m across: %zu strokes in %.1f ms\n", St.size(), MsClose);
			SIMTEST_CHECK(!St.empty() && St.size() < 20000, "a close view has a few thousand strokes at most");
			bool bInView = true;
			for (const DeadIronChart::Stroke& S : St)
				for (size_t K = 0; K < S.P.size(); ++K) bInView = bInView && std::abs(S.P[K]) < 1e5f;
			SIMTEST_CHECK(bInView, "every stroke is in the view's pixels");
		}
		// And the whole map at a panel's size redraws fast too.
		{
			DeadIronChart::View V;
			V.W = V.H = 1000;
			V.Mx = V.Mz = 10;
			V.X0 = V.Z0 = -5000;
			const auto T3 = std::chrono::steady_clock::now();
			Ly.Draw(V, St);
			const double MsFar = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T3).count();
			std::printf("       the whole map at 1000 px: %zu strokes in %.1f ms\n", St.size(), MsFar);
			SIMTEST_CHECK(MsFar < 50, "the whole map's layers are worked out in well under a frame's worth of a drag");
		}
		// (Copies to look at: build/simtest/paper_map.ppm, the wall map's sheet; paper_map_close_<n>.ppm, panel views.)
		auto Save = [](const DeadIronChart::Sheet& S, const char* Path, int W, int H) {
			if (FILE* Out = std::fopen(Path, "wb"))
			{
				std::fprintf(Out, "P6 %d %d 255\n", W, H);
				for (int J = 0; J < H; ++J)
					for (int I = 0; I < W; ++I) std::fwrite(&S.Rgba[(size_t(J) * size_t(S.Pixels) + size_t(I)) * 4], 1, 3, Out);
				std::fclose(Out);
			}
		};
		Save(Inked, "build/simtest/paper_map.ppm", Inked.Pixels, Inked.Pixels);
		// A panel's view: the sheet scaled up (smoothly, as the panel's texture is) and the layers drawn at that zoom.
		auto Close = [&](double Cx, double Cz, double Across, const char* Path) {
			const int Wd = 1200, Ht = 900;
			DeadIronChart::Sheet V;
			V.Pixels = Wd;
			V.Rgba.assign(size_t(Wd) * size_t(Wd) * 4, 255);
			DeadIronChart::View Vw;
			Vw.W = Wd;
			Vw.H = Ht;
			Vw.Mx = Vw.Mz = Across / Wd;
			Vw.X0 = Cx - Across * 0.5;
			Vw.Z0 = Cz - Vw.Mz * Ht * 0.5;
			for (int J = 0; J < Ht; ++J)
				for (int I = 0; I < Wd; ++I)
				{
					double U, Vv;
					Sh.ToSheet(Vw.X0 + (I + 0.5) * Vw.Mx, Vw.Z0 + (J + 0.5) * Vw.Mz, U, Vv);
					const double Fx = std::clamp(U * Sh.Pixels - 0.5, 0.0, Sh.Pixels - 1.001), Fy = std::clamp(Vv * Sh.Pixels - 0.5, 0.0, Sh.Pixels - 1.001);
					const int X0 = int(Fx), Y0 = int(Fy);
					const double Ax = Fx - X0, Ay = Fy - Y0;
					for (int C = 0; C < 3; ++C)
					{
						const double A = Sh.At(X0, Y0)[C] * (1 - Ax) + Sh.At(X0 + 1, Y0)[C] * Ax, B = Sh.At(X0, Y0 + 1)[C] * (1 - Ax) + Sh.At(X0 + 1, Y0 + 1)[C] * Ax;
						V.Rgba[(size_t(J) * size_t(Wd) + size_t(I)) * 4 + size_t(C)] = uint8_t(std::lround(A * (1 - Ay) + B * Ay));
					}
				}
			std::vector<DeadIronChart::Stroke> Sv;
			Ly.Draw(Vw, Sv);
			DeadIronChart::Ink(Sv, V);
			Save(V, Path, Wd, Ht);
		};
		Close(Mid.X, Mid.Z, 400, "build/simtest/paper_map_close_1.ppm");
		Close(Yard.X, Yard.Z, 1500, "build/simtest/paper_map_close_2.ppm");
		Close(Yard.X - 1500, Yard.Z + 500, 4000, "build/simtest/paper_map_close_3.ppm");
		// The key: a sample of every layer (drawn by the same code) and the sheet's colours, each with its label.
		{
			std::vector<DeadIronChart::Stroke> Ks;
			std::vector<DeadIronChart::KeyLabel> Kl;
			float Kw = 0, Kh = 0;
			DeadIronChart::Key(2, 190, 20, 44, 52, Ks, Kl, Kw, Kh);
			SIMTEST_CHECK(Kl.size() >= 20 && !Ks.empty(), ("the key has a row for every layer: " + std::to_string(Kl.size())).c_str());
			bool bRoad = false, bJump = false, bSheep = false, bWall = false;
			for (const DeadIronChart::KeyLabel& L : Kl)
			{
				bRoad = bRoad || L.Text == "B road";
				bJump = bJump || L.Text == "Bike jump (built)";
				bSheep = bSheep || L.Text == "Sheep trail";
				bWall = bWall || L.Text == "Wall";
			}
			SIMTEST_CHECK(bRoad && bJump && bSheep && bWall, "roads, jumps, sheep trails and walls are in the key");
			bool bInside = true;
			for (const DeadIronChart::Stroke& S : Ks)
				for (size_t K = 0; K + 1 < S.P.size(); K += 2) bInside = bInside && S.P[K] >= -8 && S.P[K] <= Kw + 8 && S.P[K + 1] >= -8 && S.P[K + 1] <= Kh + 8;
			SIMTEST_CHECK(bInside && Kw > 0 && Kh > 0, "its samples stay inside the key");
			// (build/simtest/paper_map_key.ppm: the samples only; the labels are the panel's text.)
			DeadIronChart::Sheet Kp;
			Kp.Pixels = int(Kw) + 4;
			Kp.Rgba.assign(size_t(Kp.Pixels) * size_t(Kp.Pixels) * 4, 0);
			for (size_t K = 0; K < Kp.Rgba.size(); K += 4) Kp.Rgba[K] = 250, Kp.Rgba[K + 1] = 244, Kp.Rgba[K + 2] = 226;
			DeadIronChart::Ink(Ks, Kp);
			Save(Kp, "build/simtest/paper_map_key.ppm", Kp.Pixels, int(Kh) + 4);
		}
		if (!F.Trails.empty())
		{
			const DeadIronDirector::Line& T = F.Trails.front();
			Close(T.Pts[T.Pts.size() / 2].X, T.Pts[T.Pts.size() / 2].Z, 800, "build/simtest/paper_map_close_4.ppm");
		}
	}
	return SimTest::Finish("director_test");
}
