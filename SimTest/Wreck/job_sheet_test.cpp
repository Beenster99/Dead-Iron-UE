// The job sheet a survey makes (Source/DeadIron/Sim/Wreck/JobSheet, Docs/Wreck.md "The job sheet"; motorbikes plan
// M6), with the real fleet (Data/Sim/Vehicles) over made-up ground:
//   1. Every kind's figures read (mass, winch, deck, trailer, length behind its axle), and the decks take what
//      Sim/Haul/Deck takes (the Carrier takes a Scout and a Ranger, not a Drover; the car transporter a Scout).
//   2. A Scout by the track on firm ground: carried on the car transporter (smallest deck), any winch will do,
//      nothing much to bring.
//   3. A Ranger down a 30 degree bank, in the trees: pulled up, a tree strap and block, the bank and pitch noted.
//   4. A buried Ranger in bog 60 m off the track: planks, a shovel, a bigger pull than on firm ground.
//   5. A Drover on its side, burnt: no deck takes it, no wheels, the lifting bag, a big winch or a snatch block.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "simtest.h"
#include "Vehicle/Ground.h"
#include "Wreck/JobSheet.h"

using namespace DeadIronWreck;

namespace
{
char Buf[512];
const char* Say(const char* Fmt, ...) __attribute__((format(printf, 1, 2)));
const char* Say(const char* Fmt, ...)
{
	va_list A;
	va_start(A, Fmt);
	std::vsnprintf(Buf, sizeof Buf, Fmt, A);
	va_end(A);
	return Buf;
}

// Made-up ground: flat at 0 for x < Edge, then falling away at Slope (rise over run) for x >= Edge; Soft and Type
// past BogFrom; trees at the given spots.
struct FakeGround : DeadIronSim::ITerrain
{
	double Edge = 1e9, Slope = 0, BogFrom = 1e9, Soft = 0.1;
	int BogType = 4;
	std::vector<DeadIronSim::Obstacle> Trees;
	double Height(double X, double) const override { return X < Edge ? 0.0 : -(X - Edge) * Slope; }
	double Softness(double X, double) const override { return X >= BogFrom ? 0.85 : Soft; }
	int Surface(double, double) const override { return 3; }
	int GroundType(double X, double) const override { return X >= BogFrom ? BogType : 1; }
	void ObstaclesNear(double X, double Z, double R, std::vector<DeadIronSim::Obstacle>& Out) const override
	{
		Out.clear();
		for (const auto& T : Trees)
			if (std::hypot(T.X - X, T.Z - Z) < R) Out.push_back(T);
	}
};

bool Has(const std::vector<std::string>& V, const std::string& Part)
{
	for (const std::string& S : V)
		if (S.find(Part) != std::string::npos) return true;
	return false;
}
bool HasKind(const std::vector<std::string>& V, const std::string& K)
{
	for (const std::string& S : V)
		if (S == K) return true;
	return false;
}
void Print(const JobSheet& S)
{
	for (const std::string& L : JobSheetLines(S)) std::printf("      %s\n", L.c_str());
}
} // namespace

int main()
{
	SIMTEST_SECTION("The fleet's figures (Data/Sim/Vehicles)");
	std::vector<Hauler> Fleet;
	// (The fleet a yard can order: a find-only kind, the Gunner, is on a sheet only once owned.)
	const char* Kinds[] = {"scout", "ranger", "wayfarer", "surveyor", "drover", "colossus", "carrier", "sixty", "cartrailer", "boxtrailer"};
	bool bAll = true;
	for (const char* K : Kinds)
	{
		Hauler H;
		std::string Err;
		if (!ReadHauler(std::string("Data/Sim/Vehicles/") + K + ".json", K, H, &Err)) bAll = false;
		else Fleet.push_back(H);
	}
	SIMTEST_CHECK(bAll, Say("every kind read (%d)", int(Fleet.size())));
	JobTuning Tu;
	SIMTEST_CHECK(Tu.LoadFile("Data/Wreck/jobsheet.json"), "the sheet's numbers read (Data/Wreck/jobsheet.json)");
	auto K = [&](const char* Kind) -> const Hauler& {
		for (const Hauler& H : Fleet)
			if (H.Kind == Kind) return H;
		return Fleet[0];
	};
	SIMTEST_CHECK(K("carrier").bDeck && K("carrier").DeckCapacity == 8000 && K("carrier").WinchPull > 0, "the Carrier: a deck for 8 t and a winch");
	SIMTEST_CHECK(K("sixty").bTrailer && K("cartrailer").bTrailer && !K("ranger").bTrailer, "trailers known");
	SIMTEST_CHECK(K("ranger").Behind > 3.0 && K("ranger").Behind < 6.0, Say("a Ranger's length behind its axle (%.2f m)", K("ranger").Behind));
	SIMTEST_CHECK(DeckTakes(K("carrier"), K("scout"), 0) && DeckTakes(K("carrier"), K("ranger"), 0), "the Carrier's deck takes a Scout and a Ranger");
	std::string Why;
	const bool bDrover = DeckTakes(K("carrier"), K("drover"), 0, &Why);
	SIMTEST_CHECK(!bDrover && Why.find("too heavy") != std::string::npos, Say("not a Drover (%s)", Why.c_str()));
	SIMTEST_CHECK(DeckTakes(K("cartrailer"), K("scout"), 0) && !DeckTakes(K("cartrailer"), K("ranger"), 0), "the car transporter takes a Scout, not a Ranger");

	SIMTEST_SECTION("A Scout by the track on firm ground");
	{
		FakeGround Gr;
		JobSite S;
		S.Kind = "scout";
		S.X = 8;
		S.Z = 0;
		S.bWay = true;
		S.WayX = 0;
		S.WayZ = 0;
		const JobSheet J = MakeJobSheet(S, Fleet, &Gr, Tu);
		Print(J);
		SIMTEST_CHECK(!J.CarryKinds.empty() && J.CarryKinds[0] == "cartrailer", Say("carried on the smallest deck that takes it (%s)", J.CarryKinds.empty() ? "none" : J.CarryKinds[0].c_str()));
		SIMTEST_CHECK(J.CarryOn.find("own wheels") != std::string::npos, "or towed on its own wheels");
		SIMTEST_CHECK(J.PullN < 2000, Say("a light pull (%.0f N)", J.PullN));
		SIMTEST_CHECK(HasKind(J.WinchKinds, "wayfarer") && J.WinchWith.find("Scout") == std::string::npos, Say("the lightest other truck's winch will do (%s)", J.WinchWith.c_str()));
		SIMTEST_CHECK(!Has(J.Kit, "planks") && !Has(J.Kit, "shovel") && !Has(J.Kit, "tree strap"), "no planks, shovel or tree strap");
		SIMTEST_CHECK(Has(J.WayIn, "right by the track"), "right by the track");
	}

	SIMTEST_SECTION("A Ranger down a 30 degree bank in the trees");
	{
		FakeGround Gr;
		Gr.Edge = 5;
		Gr.Slope = std::tan(30.0 * 3.14159265 / 180.0);
		Gr.Trees = {{25, 6, 0.3}, {27, -8, 0.4}};
		JobSite S;
		S.Kind = "ranger";
		S.L = Lie::Trees;
		S.X = 25;
		S.bWay = true;
		const JobSheet J = MakeJobSheet(S, Fleet, &Gr, Tu);
		Print(J);
		SIMTEST_CHECK(J.BelowTrackM > 10 && J.SteepestDeg > 28, Say("down the bank (%.1f m below, %.0f deg)", J.BelowTrackM, J.SteepestDeg));
		SIMTEST_CHECK(Has(J.Kit, "tree strap and block") && J.Anchors == 2, Say("tree strap and block (%d anchors)", J.Anchors));
		SIMTEST_CHECK(Has(J.WayIn, "too steep to drive") && Has(J.WayIn, "down a bank"), "the bank and the pitch on the way in");
		SIMTEST_CHECK(J.PullN > 7000 * 9.81 * 0.5, Say("pulled up the bank: over half its weight (%.1f t)", J.PullN / 9810));
		SIMTEST_CHECK(HasKind(J.CarryKinds, "carrier"), "home on the Carrier");
	}

	SIMTEST_SECTION("A buried Ranger 60 m into a bog");
	{
		FakeGround Gr;
		Gr.BogFrom = 20;
		JobSite S;
		S.Kind = "ranger";
		S.L = Lie::Buried;
		S.SinkM = 0.45;
		S.X = 60;
		S.bWay = true;
		const JobSheet J = MakeJobSheet(S, Fleet, &Gr, Tu);
		Print(J);
		SIMTEST_CHECK(J.BogM > 35 && J.BogM < 45, Say("40 m of bog on the way (%.0f)", J.BogM));
		SIMTEST_CHECK(Has(J.Kit, "planks") && J.Planks == 4, Say("two pairs of planks to leapfrog (%d)", J.Planks));
		SIMTEST_CHECK(Has(J.Kit, "shovel"), "a shovel to dig it out");
		JobSite Firm = S;
		Firm.SinkM = 0;
		Firm.L = Lie::None;
		FakeGround Hard;
		const JobSheet F = MakeJobSheet(Firm, Fleet, &Hard, Tu);
		SIMTEST_CHECK(J.PullN > 5 * F.PullN, Say("far more pull than on firm ground (%.1f t vs %.1f t)", J.PullN / 9810, F.PullN / 9810));
	}

	SIMTEST_SECTION("A Drover on its side, burnt out");
	{
		FakeGround Gr;
		JobSite S;
		S.Kind = "drover";
		S.L = Lie::Fire;
		S.bWheelsTurn = false;
		S.RollDeg = 85;
		S.X = 30;
		S.bWay = true;
		const JobSheet J = MakeJobSheet(S, Fleet, &Gr, Tu);
		Print(J);
		SIMTEST_CHECK(!HasKind(J.CarryKinds, "carrier"), "the Carrier can't take it");
		SIMTEST_CHECK(HasKind(J.CarryKinds, "sixty"), "the Sixty can");
		SIMTEST_CHECK(Has(J.Kit, "lifting bag"), "the lifting bag to stand it up");
		SIMTEST_CHECK(Has(J.Notes, "burnt out") && Has(J.Notes, "on its side"), "burnt and on its side noted");
		SIMTEST_CHECK(J.PullN > 17500 * 9.81 * 0.5, Say("dragged, not rolled (%.1f t)", J.PullN / 9810));
		SIMTEST_CHECK(!J.WinchWith.empty(), Say("a winch named (%s)", J.WinchWith.c_str()));
	}

	SIMTEST_SECTION("No place known");
	{
		JobSite S;
		S.Kind = "scout";
		const JobSheet J = MakeJobSheet(S, Fleet, nullptr, Tu);
		SIMTEST_CHECK(Has(J.WayIn, "no track near it") && !JobSheetLines(J).empty(), "still a sheet, the way in unknown");
	}
	return SimTest::Finish("job_sheet_test");
}
