// Vehicle upgrades stage V6: balance and paths (Docs/VehicleUpgrades.md "Balance and paths").
//  - every upgrade is sold from a contract tier 1..5, and costs no more than a dozen hours of the
//    average pay of that tier's contracts;
//  - whatever a contract type needs (Data/VehicleUpgrades/career.json `needs`) is on sale by the tier the
//    type is offered at, so no contract is offered that the team could not yet equip for;
//  - the scripted career (Sim/VehicleUpgrades/Career) from the free Ranger and an empty purse buys every
//    truck on the noticeboard and the kit on the list, within career.json's hours, never waiting longer
//    than its `waitHours` for the next thing.
#include <cstdio>
#include <map>
#include <string>

#include "simtest.h"
#include "Contracts/Contracts.h"
#include "Vehicle/SimJson.h"
#include "VehicleUpgrades/Career.h"
#include "VehicleUpgrades/VehicleUpgrades.h"

using namespace DeadIronSim;
using namespace DeadIronVehicleUpgrades;

int main()
{
	std::string Err;
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());
	Json TypesJ, TuneJ, PricesJ, CareerJ;
	SIMTEST_CHECK(Json::ParseFile("Data/Contracts/types.json", TypesJ, &Err), "the contract types read");
	SIMTEST_CHECK(Json::ParseFile("Data/Contracts/tuning.json", TuneJ, &Err), "the contract tuning reads");
	SIMTEST_CHECK(Json::ParseFile("Data/Contracts/prices.json", PricesJ, &Err), "the noticeboard's prices read");
	SIMTEST_CHECK(Json::ParseFile("Data/VehicleUpgrades/career.json", CareerJ, &Err), "career.json reads");
	const std::vector<DeadIronContracts::TypeDef> Types = DeadIronContracts::ReadTypes(TypesJ);
	const DeadIronContracts::Tuning Tune = DeadIronContracts::Tuning::Read(TuneJ);
	CareerSpec Spec;
	SIMTEST_CHECK(Spec.Load(CareerJ, &Err), ("career.json loads " + Err).c_str());
	std::map<std::string, int> TruckPrice;
	if (const Json* K = PricesJ.Get("kinds"))
		for (const auto& KV : K->O)
			if (KV.first != "crane") TruckPrice[KV.first] = int(KV.second.N);
	SIMTEST_CHECK(!Types.empty() && !TruckPrice.empty(), "contract types and truck prices");

	// Each tier's pay by the hour: its contract types' pay over the hours they take.
	double Rate[6] = {0, 0, 0, 0, 0, 0};
	for (int Tier = 1; Tier <= 5; Tier++)
	{
		double Pay = 0, Hours = 0;
		for (const auto& T : Types)
			if (T.Tier == Tier) Pay += T.Pay, Hours += T.WorkMinutes / 60.0 * Spec.WorkShare + Spec.TravelHours;
		Rate[Tier] = Hours > 0 ? Pay / Hours : 0;
		std::printf("  tier %d: about %.0f pounds an hour of work\n", Tier, Rate[Tier]);
		SIMTEST_CHECK(Rate[Tier] > 0, ("tier " + std::to_string(Tier) + " has contracts").c_str());
	}
	int PerTier[6] = {0, 0, 0, 0, 0, 0};
	for (const Upgrade& U : B.List)
	{
		SIMTEST_CHECK(U.Tier >= 1 && U.Tier <= 5, (U.Id + ": sold from a tier 1..5").c_str());
		PerTier[U.Tier]++;
		const double Hours = U.Price / Rate[U.Tier];
		SIMTEST_CHECK(Hours <= 12.0, (U.Id + ": " + std::to_string(U.Price) + " pounds is " + std::to_string(int(Hours)) + " hours of tier " + std::to_string(U.Tier) + " work (12 at most)").c_str());
	}
	for (int Tier = 1; Tier <= 5; Tier++)
	{
		std::printf("  tier %d: %d upgrades come on sale\n", Tier, PerTier[Tier]);
		SIMTEST_CHECK(PerTier[Tier] > 0, ("something comes on sale at tier " + std::to_string(Tier)).c_str());
	}

	// What each contract needs is on sale by the tier it is offered at.
	for (const auto& T : Types)
	{
		const int At = TierToDo(Spec, B, T.Id);
		SIMTEST_CHECK(At > 0, (T.Id + ": what it needs is sold somewhere").c_str());
		SIMTEST_CHECK(At <= T.Tier, (T.Id + " (tier " + std::to_string(T.Tier) + "): what it needs is on sale only from tier " + std::to_string(At)).c_str());
	}
	for (const auto& KV : Spec.Needs)
	{
		bool bKnown = false;
		for (const auto& T : Types) bKnown = bKnown || T.Id == KV.first;
		SIMTEST_CHECK(bKnown, ("career.json needs: " + KV.first + " is a contract type").c_str());
	}

	// The fleet is every truck on the noticeboard, and each upgrade on it is one of the book's.
	for (const auto& KV : TruckPrice)
	{
		bool bIn = false;
		for (const std::string& F : Spec.Fleet) bIn = bIn || F == "kind:" + KV.first;
		SIMTEST_CHECK(bIn, ("the career's fleet has a " + KV.first).c_str());
	}

	// The career.
	const CareerResult R = RunCareer(Spec, B, Types, Tune, TruckPrice);
	for (const CareerStep& S : R.Bought)
		std::printf("  %5.1f h  tier %d  %-22s %6d  (purse after %d)\n", S.Hour, S.TierOpen, S.What.c_str(), S.Price, S.Purse);
	std::printf("  the whole fleet in %.1f hours of work; the longest wait %.1f h, for %s\n", R.Hours, R.LongestWait, R.LongestFor.c_str());
	SIMTEST_CHECK(R.bDone, ("the career buys the whole fleet: " + R.Stuck).c_str());
	SIMTEST_CHECK(R.Hours <= Spec.MostHours, ("the whole fleet within " + std::to_string(int(Spec.MostHours)) + " hours").c_str());
	SIMTEST_CHECK(R.LongestWait <= Spec.MostWait, ("never more than " + std::to_string(int(Spec.MostWait)) + " hours to the next thing (" + R.LongestFor + ")").c_str());
	bool bNeverShort = true;
	for (const CareerStep& S : R.Bought) bNeverShort = bNeverShort && S.Purse >= 0;
	SIMTEST_CHECK(bNeverShort, "the purse never goes below nothing");

	// A team with only the Ranger can't do a low loader collect, and can once the Carrier is bought.
	Have H;
	H.Kinds.insert("ranger");
	H.Trucks = 1;
	SIMTEST_CHECK(CanDo(Spec, H, "towHome") && !CanDo(Spec, H, "lowLoader") && !CanDo(Spec, H, "engineOut"), "a lone Ranger: a tow home, not a low loader or an engine out");
	H.Kinds.insert("carrier");
	H.Trucks = 2;
	H.Ups.insert("loadingCrane");
	SIMTEST_CHECK(CanDo(Spec, H, "lowLoader") && CanDo(Spec, H, "engineOut") && !CanDo(Spec, H, "incident"), "with the Carrier and a crane: a low loader and an engine out, not yet an incident");

	return SimTest::Finish("career_test");
}
