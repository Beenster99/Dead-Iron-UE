// Wrecks that are hard to find, and surveying them (Source/DeadIron/Sim/Wreck, Docs/Wreck.md): the director
// deals a rumoured wreck a lie that fits its place, the call-in gives a bearing and distance (from a cab when
// it was taken out on the estate), each lie does what it says to the wreck, and a survey's range narrows as
// parts are surveyed. Run from the repository root (ctest does).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>

#include "Director/Director.h"
#include "Director/Sites.h"
#include "Radio/CallIn.h"
#include "Vehicle/SimJson.h"
#include "Workshop/Finish.h"
#include "Workshop/PartsRegister.h"
#include "Wreck/Survey.h"
#include "Wreck/Wreck.h"
#include "simtest.h"

using namespace DeadIronDirector;
using namespace DeadIronWreck;
using namespace DeadIronSurvey;

namespace
{
// A made-up pool: open track, track in the trees, soft ground, and fords, far from the yard at (0, 0).
std::vector<Site> Pool()
{
	std::vector<Site> P;
	for (int I = 0; I < 40; ++I)
	{
		Site S;
		S.Id = I;
		const int K = I % 4;
		S.Kind = K == 2 ? Spot::Soft : K == 3 ? Spot::Ford : Spot::Track;
		S.Setting = K == 1 ? "trees" : "open";
		const double A = I * 0.7;
		const double D = 600 + 40 * I;
		S.X = std::sin(A) * D;
		S.Z = -std::cos(A) * D;
		S.GoalX = S.X + 10;
		S.GoalZ = S.Z;
		S.GoalR = 6;
		S.Y = 20;
		S.Way = 0;
		S.FromYard = D;
		P.push_back(S);
	}
	return P;
}
} // namespace

int main()
{
	std::string Err;
	DeadIronWreck::Tuning T;
	SIMTEST_SECTION("wreck.json");
	SIMTEST_CHECK(T.LoadFile("Data/Wreck/wreck.json", &Err), ("Data/Wreck/wreck.json loads " + Err).c_str());
	for (int I = 1; I < int(Lie::Count); ++I)
	{
		Lie L;
		SIMTEST_CHECK(LieByName(LieName(Lie(I)), L) && L == Lie(I), (std::string("lie ") + LieName(Lie(I)) + " is named").c_str());
	}
	SIMTEST_CHECK(T.Of(Lie::Barn).FoundWithin < T.Of(Lie::Trees).FoundWithin && T.Of(Lie::Trees).FoundWithin < T.Of(Lie::Sections).FoundWithin,
		"a barn's wreck is found only by going in, the trees' from close to, the others further off");
	SIMTEST_CHECK(T.Of(Lie::Buried).Sink > 0.2, "a buried wreck is sunk to its axles");

	SIMTEST_SECTION("the director deals wrecks a lie that fits the place");
	Director D;
	SIMTEST_CHECK(D.Load("Data/Director/director.json", &Err), ("director.json loads " + Err).c_str());
	const TypeRule* R = D.Rule("rumouredWreck");
	SIMTEST_CHECK(R && !R->Lies.empty() && R->From[int(Source::CB)], "rumouredWreck is dealt over the CB, with lies");
	std::set<std::string> Seen;
	bool bFit = true, bDrowned = true, bOnly = true;
	for (uint32_t Seed = 1; Seed <= 120; ++Seed)
	{
		Director Dd;
		Dd.Load("Data/Director/director.json");
		Dd.Begin(Seed, Pool(), {0, 0});
		Deal Out;
		if (!Dd.DealNow(Source::CB, 600, {}, 2, "rumouredWreck", Out)) continue;
		const Site* S = Dd.SiteOf(Out);
		Lie L;
		if (!S || !LieByName(Out.Lie, L))
		{
			bFit = false;
			continue;
		}
		Seen.insert(Out.Lie);
		if ((L == Lie::Barn || L == Lie::Fire) && S->Kind != Spot::Track) bFit = false;
		if (L == Lie::Trees && S->Setting != "trees") bFit = false;
		if (L == Lie::Buried && S->Kind != Spot::Soft) bFit = false;
		if (L == Lie::Flood && Out.Condition != "drowned") bDrowned = false;
		if (L != Lie::Flood && Out.Condition != "abandoned") bOnly = false;
	}
	SIMTEST_CHECK(bFit, "every lie dealt fits its place (a barn or fire on a track, trees in the trees, buried in soft ground)");
	SIMTEST_CHECK(Seen.size() == size_t(Lie::Count) - 1, ("all six lies come up (" + std::to_string(Seen.size()) + ")").c_str());
	SIMTEST_CHECK(bDrowned && bOnly, "a flooded wreck's engine is drowned; the rest are abandoned");
	{
		Director Dd;
		Dd.Load("Data/Director/director.json");
		Dd.Begin(7, Pool(), {0, 0});
		Deal Out;
		Dd.DealNow(Source::CB, 600, {}, 2, "rumouredWreck", Out);
		Dd.HeardFrom(Out.N, {120, -340});
		Director Back;
		Back.Load("Data/Director/director.json");
		Back.Begin(7, Pool(), {0, 0});
		SIMTEST_CHECK(Back.Restore(Dd.Save()), "a director with a wreck saves and loads");
		const Deal* B = Back.Find(Out.N);
		SIMTEST_CHECK(B && B->Lie == Out.Lie && B->bHeardAway && B->FromX == 120 && B->FromZ == -340, "the lie and where the call was taken are kept");
		SIMTEST_CHECK(B && Back.FromOf(*B).X == 120 && Back.FromOf(Out).X == 0, "its wedges are from the cab; one not taken away, from the yard");
	}

	SIMTEST_SECTION("the call-in: a bearing and distance, from the yard or the cab");
	{
		DeadIronRadio::Radio Ra;
		SIMTEST_CHECK(Ra.Load("Data/Radio/radio.json", "Data/Radio/lines.json", &Err), ("the radio's lines load " + Err).c_str());
		Features F;
		bool bHold = true, bWords = true, bLie = true;
		for (uint32_t Seed = 1; Seed <= 60; ++Seed)
		{
			Director Dd;
			Dd.Load("Data/Director/director.json");
			Dd.Begin(Seed, Pool(), {0, 0});
			Deal Out;
			if (!Dd.DealNow(Source::CB, 600, {}, 2, "rumouredWreck", Out)) continue;
			const Site& S = *Dd.SiteOf(Out);
			const Point Cab{S.X * 0.5 + 90, S.Z * 0.5 - 60};
			const DeadIronRadio::Call Y = Ra.First(Out, S, F, {0, 0}, 0);
			const DeadIronRadio::Call C = Ra.First(Out, S, F, Cab, 0, true);
			const DeadIronRadio::Call B = Ra.Back(Out, S, F, Cab, 1, true);
			if (!DeadIronRadio::InWedge(Y.W, S.X, S.Z) || !DeadIronRadio::InWedge(C.W, S.X, S.Z) || !DeadIronRadio::InWedge(B.W, S.X, S.Z)) bHold = false;
			if (C.W.FromX != Cab.X || C.W.FromZ != Cab.Z || DeadIronRadio::Area(B.W) >= DeadIronRadio::Area(C.W)) bHold = false;
			if (Y.Title.rfind("Bearing ", 0) != 0 || Y.Title.find("from the yard") == std::string::npos || C.Title.find("from where you took it") == std::string::npos ||
				C.Text.find(" of where you are") == std::string::npos || Y.Text.find(" of your yard") == std::string::npos)
				bWords = false;
			if (Out.Lie == "barn" && Y.Text.find("shed") == std::string::npos) bLie = false;
			if (Out.Lie == "fire" && Y.Text.find("burnt") == std::string::npos) bLie = false;
		}
		SIMTEST_CHECK(bHold, "every wedge holds the wreck, from the yard or from the cab, and a call back narrows it");
		SIMTEST_CHECK(bWords, "the title gives the bearing and distance, said from the yard or from where you took it");
		SIMTEST_CHECK(bLie, "the caller says how it lies (a barn's in a shed, a fire's burnt out)");
		const DeadIronRadio::Call* None = nullptr;
		(void)None;
	}

	SIMTEST_SECTION("a barn: walls round three sides, open to the track");
	{
		bool bClear = true, bOut = true, bShut = true;
		for (int I = 0; I < 16; ++I)
		{
			const double A = I * 3.14159265358979 / 8;
			const double Ox = std::cos(A), Oz = std::sin(A);
			const Barn B = BarnFor(500, -300, Ox, Oz, T.Barn);
			const double Sx = -Oz, Sz = Ox;   // across her
			// Her footprint (2 m wide, 4.6 m long, nose along Out) clear of the walls.
			for (double L = -2.3; L <= 2.3; L += 0.5)
				for (double W = -1.0; W <= 1.0; W += 0.5)
					if (!ClearOfWalls(B, 500 + Ox * L + Sx * W, -300 + Oz * L + Sz * W, 0.05)) bClear = false;
			// Straight out of the front: clear; straight out of the back: walls.
			bool bFront = true, bBack = true;
			for (double L = 2.3; L <= 12; L += 0.25)
			{
				if (!ClearOfWalls(B, 500 + Ox * L, -300 + Oz * L, 0.9)) bFront = false;
				if (!ClearOfWalls(B, 500 - Ox * L, -300 - Oz * L, 0.9)) bBack = false;
			}
			if (!bFront) bOut = false;
			if (bBack) bShut = false;
			if (std::fabs(std::remainder(B.TruckYaw - A * 180 / 3.14159265358979, 360.0)) > 0.01) bOut = false;
		}
		SIMTEST_CHECK(bClear, "the wreck stands clear of the barn's walls, whichever way it faces");
		SIMTEST_CHECK(bOut, "it comes out of the open front, nose first, toward the track");
		SIMTEST_CHECK(bShut, "it can't come out through the back");
	}

	SIMTEST_SECTION("in sections, burnt out, flooded, buried");
	DeadIronWorkshop::Register Reg;
	SIMTEST_CHECK(Reg.LoadFile("Data/Vehicles/ranger/vehicle.json", &Err), ("the Ranger's register loads " + Err).c_str());
	{
		const std::vector<std::string> Gone = Reg.GoneAtStart();
		const LieTuning& L = T.Of(Lie::Sections);
		bool bOk = true, bSame = true, bSome = false;
		for (uint32_t Seed = 1; Seed <= 30; ++Seed)
		{
			const std::vector<Piece> P = Sections(Reg, Gone, Seed, L, T, 100, 100);
			const std::vector<Piece> Q = Sections(Reg, Gone, Seed, L, T, 100, 100);
			if (P.size() != Q.size()) bSame = false;
			int Lying = 0, Missing = 0;
			for (const Piece& Pc : P)
			{
				bool bPat = false;
				for (const std::string& S : T.SectionParts) bPat = bPat || Matches(S, Pc.Id);
				if (!bPat || !Reg.Find(Pc.Id) || Reg.Find(Pc.Id)->Wheel >= 0) bOk = false;
				for (const DeadIronWorkshop::Place& Pl : Reg.Places)
					if (std::find(Gone.begin(), Gone.end(), Pl.Id) == Gone.end())
						for (const std::string& On : Pl.On)
							if (On == Pc.Id) bOk = false;
				if (Pc.bLying)
				{
					++Lying;
					const double Dd = std::hypot(Pc.X - 100, Pc.Z - 100);
					if (Dd < L.ScatterNear - 0.01 || Dd > L.ScatterFar + 0.01) bOk = false;
				}
				else ++Missing;
			}
			if (Lying < L.Apart[0] || Lying > L.Apart[1] || Missing < L.Missing[0] || Missing > L.Missing[1]) bOk = false;
			bSome = bSome || !P.empty();
		}
		SIMTEST_CHECK(bSome && bOk, "a wreck in sections has some parts lying round it and some gone, of its body parts, none another hangs on");
		SIMTEST_CHECK(bSame, "the same seed, the same pieces");
		const std::vector<std::string> Burnt = BurntAway(Reg, Gone, T);
		std::set<std::string> B(Burnt.begin(), Burnt.end());
		SIMTEST_CHECK(B.count("screenL") && B.count("fanBelt") && !B.count("wheel0") && !B.count("engine"), "a fire burns the glass and rubber away, not the wheels or the engine");
	}
	{
		DeadIronWorkshop::PartFinish F;
		F.Rust = 0.3;
		F.Colour = 4;
		F.Finish = "gloss";
		Burn(F, 0.5, true);
		SIMTEST_CHECK(F.Rust >= 0.85 && F.Colour == -1 && F.Finish.empty() && F.Holes > 0.1, "a burnt part is rust and soot, its paint gone, holed through");
		DeadIronWorkshop::PartFinish G;
		Silt(G, 0.5, true);
		SIMTEST_CHECK(G.Grime > 0.8 && G.Rust > 0.1, "a flooded part is full of silt and rusty low down");
		DeadIronWorkshop::PartFinish H;
		Bury(H, 0.5, false);
		SIMTEST_CHECK(H.Rust == 0 && Low("wheel2") && Low("axle0") && !Low("roof"), "buried: only its low parts take the wet");
	}

	SIMTEST_SECTION("surveying");
	DeadIronSurvey::Tuning St;
	{
		DeadIronSim::Json J;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Wreck/wreck.json", J, &Err) && J.Get("survey"), "wreck.json has its survey");
		if (const DeadIronSim::Json* S = J.Get("survey")) St.Read(*S);
	}
	{
		int Last = -1;
		bool bUp = true, bAll = true;
		std::set<int> Grades;
		for (int I = 0; I <= 20; ++I)
		{
			PartLook P;
			P.Rust = I / 20.0;
			P.Holes = I > 10 ? (I - 10) / 10.0 : 0;
			P.New = 400;
			const Grade G = GradeOf(P, St);
			if (int(G) < Last) bUp = false;
			Last = int(G);
			Grades.insert(int(G));
			const Range W = Worth(P, G, St);
			if (W.Low > W.High) bAll = false;
		}
		SIMTEST_CHECK(bUp && Grades.count(0) && Grades.count(4), "the worse a part, the more it needs: from Do nothing to Full restoration");
		SIMTEST_CHECK(bAll, "each grade's range is low to high");
		PartLook Sound, Done;
		Sound.New = Done.New = 400;
		Done.Rust = 1;
		Done.Holes = 1;
		SIMTEST_CHECK(Worth(Sound, GradeOf(Sound, St), St).Low > Worth(Done, GradeOf(Done, St), St).High, "a sound part is worth more than one past saving");
		PartLook Worn;
		Worn.Wear = 0.9;
		Worn.Faults = 2;
		SIMTEST_CHECK(int(GradeOf(Worn, St)) >= int(Grade::Rebuild), "a worn-out engine with faults needs a rebuild, however clean its paint");
		SIMTEST_CHECK(std::string(GradeName(Grade::DoNothing)) == "Do nothing" && std::string(GradeName(Grade::FullRestoration)) == "Full restoration", "the grades' names");
	}
	{
		std::vector<PartLook> Parts;
		for (int I = 0; I < 10; ++I)
		{
			PartLook P;
			P.Id = "p" + std::to_string(I);
			P.Label = "part " + std::to_string(I);
			P.New = I == 1 ? 2000 : I == 0 ? 400 : 100;
			P.Mass = I == 0 ? 300 : 20;
			P.Rust = I < 2 ? 0.05 : 0.9;
			P.Holes = I < 2 ? 0 : 0.8;
			Parts.push_back(P);
		}
		std::map<std::string, Grade> Done;
		Summary S0 = Sum(Parts, Done, 2, St);
		bool bNarrow = true;
		for (int I = 0; I < 10; ++I)
		{
			Done[Parts[size_t(I)].Id] = GradeOf(Parts[size_t(I)], St);
			const Summary S = Sum(Parts, Done, 2, St);
			if (S.Total.High - S.Total.Low > S0.Total.High - S0.Total.Low || S.Total.Low > S.Total.High) bNarrow = false;
			S0 = S;
		}
		SIMTEST_CHECK(bNarrow, "the wreck's range narrows as each part is surveyed");
		SIMTEST_CHECK(S0.Surveyed == 10 && S0.Total.Low == S0.Known.Low && S0.Total.High == S0.Known.High, "all surveyed: the range is the parts' own");
		SIMTEST_CHECK(S0.bAdvice && S0.bStrip && !S0.Best.empty() && S0.Best[0] == "part 1", "most of its worth in one good part a person can carry: strip it, that part first (not the one too heavy to carry)");
		const std::string L = SummaryLine(S0);
		SIMTEST_CHECK(L.find("Surveyed 10 of 10 parts (2 missing or lying apart)") == 0 && L.find("Strip it") != std::string::npos, ("the summary says so: " + L).c_str());
		std::map<std::string, Grade> Half;
		for (int I = 0; I < 3; ++I) Half[Parts[size_t(I)].Id] = GradeOf(Parts[size_t(I)], St);
		SIMTEST_CHECK(!Sum(Parts, Half, 0, St).bAdvice, "too little surveyed to advise");
		for (PartLook& P : Parts) P.New = 100, P.Rust = 0.05, P.Holes = 0, P.Mass = 20;
		for (auto& KV : Done) KV.second = Grade::DoNothing;
		SIMTEST_CHECK(Sum(Parts, Done, 0, St).bAdvice && !Sum(Parts, Done, 0, St).bStrip, "its worth all through it: take it whole");
		SIMTEST_CHECK(Pounds(1900) == "1,900" && Pounds(1234567) == "1,234,567" && Pounds(40) == "40", "pounds with commas");
		SIMTEST_CHECK(PartLine(Parts[0], Grade::Repair, St).find("part 0: Repair (") == 0, "a part's line");
	}
	// A fallen tree across a wreck: it pins the wreck until a winch drags it off.
	{
		DeadIronWreck::Tuning Tl;
		SIMTEST_CHECK(Tl.LoadFile("Data/Wreck/wreck.json"), "wreck.json loads (fallenTree)");
		const LogTuning& T = Tl.Log;
		int Trees = 0, Barns = 0;
		for (uint32_t S = 1; S <= 400; ++S)
		{
			Trees += HasLog(Lie::Trees, S, T) ? 1 : 0;
			Barns += HasLog(Lie::Barn, S, T) ? 1 : 0;
		}
		SIMTEST_CHECK(Trees > 160 && Trees < 320 && Barns == 0, "most wrecks in the trees have a tree across them, none in a barn");
		bool bAcross = true, bSame = true;
		for (uint32_t S = 1; S <= 50; ++S)
		{
			const Log G = LogOver(100, 200, 0.3 * S, S, T);
			bAcross = bAcross && Across(G, 100, 200, T) && std::hypot(G.X - 100, G.Z - 200) > T.WreckR;
			const Log G2 = LogOver(100, 200, 0.3 * S, S, T);
			bSame = bSame && G.X == G2.X && G.Yaw == G2.Yaw;
		}
		SIMTEST_CHECK(bAcross, "the tree lies across the wreck, its root off to one side");
		SIMTEST_CHECK(bSame, "the same tree from the same seed on every machine");
		Log G = LogOver(0, 0, 0, 7, T);
		SIMTEST_CHECK(LogPitch(G, 0, 0, T) > 0.1, "it rests on the wreck, raised toward its top");
		// A pull under its drag does nothing; a winch 25 m off on the root's side drags it clear.
		const double Fx = G.X - 25 * std::cos(G.Yaw + 0.4), Fz = G.Z - 25 * std::sin(G.Yaw + 0.4);
		Log Held = G;
		for (int I = 0; I < 600; ++I) Drag(Held, Fx, Fz, T.Drag * 0.9, 1.0 / 60, T);
		SIMTEST_CHECK(Held.X == G.X && Held.Z == G.Z, "a pull short of its drag doesn't move it");
		double Moved = 0;
		int Ticks = 0;
		while (Across(G, 0, 0, T) && Ticks < 60 * 120)
		{
			Moved += Drag(G, Fx, Fz, T.Drag * 3, 1.0 / 60, T);
			++Ticks;
		}
		SIMTEST_CHECK(!Across(G, 0, 0, T), "a winch drags it off the wreck");
		SIMTEST_CHECK(Moved / (Ticks / 60.0) <= T.MaxSpeed + 1e-9, "no faster than it slides");
		SIMTEST_CHECK(LogPitch(G, 0, 0, T) == 0, "off it, it lies flat");
		SIMTEST_CHECK(std::hypot(G.HookX() - Fx, G.HookZ() - Fz) < 25, "it came toward the winch");
		Log Cut = LogOver(0, 0, 0, 7, T);
		Cut.Cut = 1.0;
		SIMTEST_CHECK(!Across(Cut, 0, 0, T), "(room for a chainsaw) cut through short of the wreck, it no longer pins it");
	}
	return SimTest::Finish("wreck_test");
}
