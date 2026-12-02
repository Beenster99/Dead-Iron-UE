// What the thing looked at is (Source/DeadIron/Sim/Look, Data/Look/look.json). Docs/Look.md.
//
//   1. Every shed prop (Data/Shed/placed.json), every tool and supply (Data/Kit/items.json), every vehicle
//      kind (Data/Vehicles/index.json) and every piece of shed gear (Data/Gear/gear.json) has a name and a
//      short line about it, one line of the box long, saying nothing of the mouse or a click (it is shown
//      on a pad too).
//   2. Every part of every truck is said from her register: her label, and how it comes off.
//   3. Ids read as words.
#include <cstdio>
#include <string>

#include "Look/Describe.h"
#include "simtest.h"
#include "Vehicle/SimJson.h"
#include "Workshop/PartsRegister.h"

using namespace DeadIronDescribe;
using DeadIronSim::Json;

namespace
{
bool Lower(const std::string& S, const char* Word)
{
	std::string L;
	for (char C : S) L += char(std::tolower(static_cast<unsigned char>(C)));
	return L.find(Word) != std::string::npos;
}

void CheckThing(const Book& B, const std::string& Key)
{
	const Thing* T = B.Find(Key);
	if (!SIMTEST_CHECK(T, (Key + " is described in Data/Look/look.json").c_str())) return;
	char What[300];
	std::snprintf(What, sizeof What, "%s: \"%s\" has a name and a line about it of at most %zu characters (%zu)", Key.c_str(), T->Name.c_str(), MostAbout, T->About.size());
	SIMTEST_CHECK(!T->Name.empty() && !T->About.empty() && T->About.size() <= MostAbout, What);
	SIMTEST_CHECK(!Lower(T->About, "click") && !Lower(T->About, "mouse") && !Lower(T->Name, "mouse"), (Key + ": says nothing of the mouse (it shows on a pad too)").c_str());
}
} // namespace

int main()
{
	Book B;
	std::string Err;
	SIMTEST_SECTION("Data/Look/look.json");
	if (!SIMTEST_CHECK(ReadBookFile("Data/Look/look.json", B, &Err), "Data/Look/look.json reads")) return SimTest::Finish("look_test");

	SIMTEST_SECTION("1. everything in the shed, the kit and the yard is described");
	{
		Json Placed, Kit, Index, Gear;
		SIMTEST_CHECK(Json::ParseFile("Data/Shed/placed.json", Placed), "Data/Shed/placed.json reads");
		SIMTEST_CHECK(Json::ParseFile("Data/Kit/items.json", Kit), "Data/Kit/items.json reads");
		SIMTEST_CHECK(Json::ParseFile("Data/Vehicles/index.json", Index), "Data/Vehicles/index.json reads");
		SIMTEST_CHECK(Json::ParseFile("Data/Gear/gear.json", Gear), "Data/Gear/gear.json reads");
		int N = 0;
		if (const Json* P = Placed.Get("props"))
			for (const auto& KV : P->O) CheckThing(B, "prop:" + KV.first), N++;
		if (const Json* I = Kit.Get("items"))
			for (const Json& E : I->A) CheckThing(B, "kit:" + E.Str("id")), N++;
		if (const Json* K = Index.Get("kinds"))
			for (const auto& KV : K->O) CheckThing(B, "kind:" + KV.first), N++;
		if (const Json* G = Gear.Get("kinds"))
			for (const auto& KV : G->O) CheckThing(B, "prop:" + KV.first), N++;
		SIMTEST_CHECK(N > 100, "over a hundred things described");
		for (const auto& KV : B.Things)
			if (KV.first.rfind("class:", 0) == 0) CheckThing(B, KV.first);
	}

	SIMTEST_SECTION("2. every part of every truck");
	{
		Json Index;
		Json::ParseFile("Data/Vehicles/index.json", Index);
		int Parts = 0;
		if (const Json* K = Index.Get("kinds"))
			for (const auto& KV : K->O)
			{
				DeadIronWorkshop::Register R;
				if (!SIMTEST_CHECK(R.LoadFile("Data/Vehicles/" + KV.first + "/vehicle.json"), (KV.first + ": her register reads").c_str())) continue;
				const Thing* Kind = B.Find("kind:" + KV.first);
				const std::string Name = Kind ? "the " + Kind->Name : std::string();
				bool bAll = true;
				std::string Bad;
				for (const DeadIronWorkshop::Place& P : R.Places)
				{
					const Thing T = OfPart(P, Name);
					Parts++;
					if (T.Name.empty() || T.About.empty() || T.About.find(Name) == std::string::npos)
					{
						bAll = false;
						Bad = P.Id;
					}
				}
				SIMTEST_CHECK(bAll, (KV.first + ": every part said with its name and how it comes off" + (Bad.empty() ? "" : " (not " + Bad + ")")).c_str());
			}
		SIMTEST_CHECK(Parts > 200, "over two hundred parts");
		DeadIronWorkshop::Place Door;
		Door.Id = "doorL";
		Door.Label = "Driver's door";
		Door.Fixing = DeadIronWorkshop::EFixing::Bolts;
		Door.Bolts.resize(4);
		Door.bHinged = true;
		const std::string L = Line(OfPart(Door, "the Ranger"));
		SIMTEST_CHECK(L == "Driver's door: On the Ranger, opens and shuts; held by 4 bolts: the torque wrench takes it off", ("a door: \"" + L + "\"").c_str());
	}

	SIMTEST_SECTION("3. ids as words");
	SIMTEST_CHECK(Humanise("metal_jerrycan_green") == "Metal jerrycan green", "metal_jerrycan_green");
	SIMTEST_CHECK(Humanise("engineOil") == "Engine oil", "engineOil");
	SIMTEST_CHECK(Humanise("wooden_crate_01") == "Wooden crate", "wooden_crate_01 (its copy's number dropped)");
	SIMTEST_CHECK(FirstSentence("Four fittings. The switch works them.") == "Four fittings", "an upgrade's first sentence");
	SIMTEST_CHECK(FirstSentence(std::string(200, 'a') + " b").size() <= MostAbout, "cut to one line");
	return SimTest::Finish("look_test");
}
