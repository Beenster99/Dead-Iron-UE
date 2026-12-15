// The noticeboard's list and the places an ordered vehicle may stand (Source/DeadIron/Sim/Shed/Orders).
#include "simtest.h"

#include "Shed/Orders.h"
#include "Vehicle/SimJson.h"

#include <cmath>
#include <filesystem>
#include <set>
#include <string>

using namespace DeadIronShed;

int main()
{
	SIMTEST_SECTION("Names");
	{
		std::string N, A;
		SplitName("Ranger: ex-army 4x4 cargo truck (the first truck)", N, A);
		SIMTEST_CHECK(N == "Ranger" && A == "ex-army 4x4 cargo truck", "name and about, the bracket dropped");
		SplitName("Kilbrannan box trailer", N, A);
		SIMTEST_CHECK(N == "Kilbrannan box trailer" && A.empty(), "no colon: all name");
		SplitName("  Lomond Carrier:  six-wheeled lorry  ", N, A);
		SIMTEST_CHECK(N == "Lomond Carrier" && A == "six-wheeled lorry", "spaces trimmed");
	}

	SIMTEST_SECTION("The board's list from the real index");
	{
		DeadIronSim::Json Index;
		std::string Err;
		const bool bRead = DeadIronSim::Json::ParseFile("Data/Vehicles/index.json", Index, &Err);
		SIMTEST_CHECK(bRead, "Data/Vehicles/index.json reads");
		// Ported: what has the sim's tuning (Data/Sim/Vehicles/<kind>.json), as the game's SimOf needs.
		auto Ported = [](const std::string& K) { return std::filesystem::exists("Data/Sim/Vehicles/" + K + ".json"); };
		auto Trailer = [](const std::string& K) {
			DeadIronSim::Json J;
			return DeadIronSim::Json::ParseFile("Data/Sim/Vehicles/" + K + ".json", J) && J.Get("trailer") && J.Get("trailer")->IsObject();
		};
		const std::vector<Offer> O = ReadOffers(Index, Ported, Trailer);
		SIMTEST_CHECK(O.size() >= 3, "a ranger, a trailer and the crane at least");
		SIMTEST_CHECK(!O.empty() && O.front().Kind == "ranger" && O.front().Name == "Ranger", "the Ranger, the first truck, tops the board");
		SIMTEST_CHECK(!O.empty() && O.back().bCrane && O.back().Kind == CraneKind(), "the engine crane comes last");
		bool bTrailerSeen = false, bTruckAfterTrailer = false, bSixty = false, bBox = false;
		std::set<std::string> Kinds;
		for (const Offer& F : O)
		{
			if (F.bCrane) continue;
			Kinds.insert(F.Kind);
			if (F.bTrailer) bTrailerSeen = true;
			else if (bTrailerSeen) bTruckAfterTrailer = true;
			if (F.Kind == "sixty") bSixty = F.bTrailer;
			if (F.Kind == "boxtrailer") bBox = F.bTrailer;
			SIMTEST_CHECK(!F.Name.empty() && F.Name.find(':') == std::string::npos, ("a plain name for " + F.Kind).c_str());
		}
		SIMTEST_CHECK(!bTruckAfterTrailer, "trucks before trailers");
		SIMTEST_CHECK(bSixty, "the Sixty low trailer is offered, as a trailer (her tuning came with V5's hauling kits)");
		SIMTEST_CHECK(bBox, "the box trailer is offered, as a trailer");
		SIMTEST_CHECK(Kinds.size() == O.size() - 1, "each kind once");
		// A find-only kind (new vehicles plan, Docs/NewVehicles.md) is never on the board.
		DeadIronSim::Json KindsFile;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Vehicles/kinds.json", KindsFile), "Data/Vehicles/kinds.json reads");
		for (const Offer& F : ReadOffers(Index, Ported, Trailer, &KindsFile))
			SIMTEST_CHECK(F.bCrane || !FindOnly(&KindsFile, F.Kind), (F.Kind + " is on the board and isn't find-only").c_str());
		DeadIronSim::Json Find;
		SIMTEST_CHECK(DeadIronSim::Json::Parse("{\"kinds\": {\"scout\": {\"findOnly\": true, \"rarity\": \"rare\"}}}", Find), "a find-only kind reads");
		bool bScoutOffered = false;
		for (const Offer& F : ReadOffers(Index, Ported, Trailer, &Find)) bScoutOffered = bScoutOffered || F.Kind == "scout";
		SIMTEST_CHECK(FindOnly(&Find, "scout") && !bScoutOffered && !FindOnly(&Find, "ranger"), "a kind marked find-only is left off the board, the rest stay");
	}

	SIMTEST_SECTION("Where the engine crane may stand (0.17.0: paid for, never came)");
	{
		const std::vector<Spot> S = FloorSpotsNear();
		bool bOff = true, bNearFirst = true;
		double Last = 0.0;
		for (const Spot& P : S)
		{
			const double R = std::sqrt(P.Ahead * P.Ahead + P.Right * P.Right);
			bOff = bOff && R >= 3.0 - 1e-6 && R <= 14.0 + 1e-6;
			bNearFirst = bNearFirst && R >= Last - 1e-6;
			Last = R;
		}
		SIMTEST_CHECK(S.size() > 200, "hundreds of places round the bay, not three");
		SIMTEST_CHECK(bOff && bNearFirst, "none on the bay itself, out to 14 m, nearest first");
		SIMTEST_CHECK(!S.empty() && std::fabs(S[0].Ahead) < 1e-6 && std::fabs(S[0].Right - 3.0) < 1e-6, "first beside the bay, in the next painted bay");
	}

	SIMTEST_SECTION("Where she stands");
	{
		const std::vector<Spot> S = SpotsRound();
		SIMTEST_CHECK(!S.empty() && S[0].Ahead == 0.0 && S[0].Right == 0.0, "the bay itself first");
		SIMTEST_CHECK(S.size() == 21, "the bay's row and a row ahead and behind, three either side");
		bool bApart = true;
		for (size_t I = 0; I < S.size(); ++I)
			for (size_t J = I + 1; J < S.size(); ++J)
				if (std::fabs(S[I].Ahead - S[J].Ahead) < 9.0 - 1e-9 && std::fabs(S[I].Right - S[J].Right) < 3.0 - 1e-9) bApart = false;
		SIMTEST_CHECK(bApart, "no two places within a truck's length and width of each other");
		SIMTEST_CHECK(std::fabs(S[1].Right) == 3.0 && S[1].Ahead == 0.0, "then side by side with the bay, in the next painted bay");
	}
	SIMTEST_CHECK(MostOrdered >= 2 && MostOrdered <= 8, "a sensible most at once");
	return SimTest::Finish("shed_test");
}
