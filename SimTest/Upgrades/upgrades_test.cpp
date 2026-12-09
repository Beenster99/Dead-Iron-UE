// The shed's upgrades (Source/DeadIron/Sim/Upgrades, Data/Upgrades). Docs/Upgrades.md.
#include "simtest.h"

#include "Upgrades/Upgrades.h"
#include "Vehicle/SimJson.h"

#include <map>
#include <set>
#include <string>

using namespace DeadIronUpgrades;

int main()
{
	FCatalogue C;
	SIMTEST_SECTION("The real catalogue");
	{
		DeadIronSim::Json J;
		std::string Err;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Upgrades/upgrades.json", J, &Err), "Data/Upgrades/upgrades.json reads");
		const bool bOk = C.Read(J, &Err);
		if (!bOk) std::printf("    %s\n", Err.c_str());
		SIMTEST_CHECK(bOk, "it holds together (ids, prices, needs, stages, no circles)");
		SIMTEST_CHECK(C.All().size() == 41, "(2026-12-07, the person's 3 Dec list: the weather glass, the blackboard, the telephone and the parts racking out; the radio, shelving grades 2 and 3, straps and ropes, the store shed, the petrol bund and the test plate shed in; the bench press out and the tyre changer in; then the mechanic's platform in) forty-one");
		int Built = 0;
		for (const FUpgrade& U : C.All()) Built += U.bBuilt ? 1 : 0;
		SIMTEST_CHECK(Built >= 15, "at least fifteen on sale now");
		SIMTEST_CHECK(C.Groups().size() >= 6, "in groups");
		// Taps are kit kinds the kit knows.
		DeadIronSim::Json Kit;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Kit/items.json", Kit, &Err), "Data/Kit/items.json reads");
		std::set<std::string> Kinds;
		if (const DeadIronSim::Json* I = Kit.Get("items"))
			for (const DeadIronSim::Json& E : I->A) Kinds.insert(E.Str("id"));
		bool bTapsKnown = true;
		for (const FUpgrade& U : C.All())
			for (const std::string& K : U.Taps)
				if (!Kinds.count(K))
				{
					std::printf("    %s keeps %s to hand, which isn't kit\n", U.Id.c_str(), K.c_str());
					bTapsKnown = false;
				}
		SIMTEST_CHECK(bTapsKnown, "everything kept to hand is kit (Data/Kit/items.json)");
		// The cheap first ones: about one tier 1 job each (the plan).
		int Cheap = 0;
		for (const FUpgrade& U : C.All()) Cheap += (U.bBuilt && U.Price <= 300) ? 1 : 0;
		SIMTEST_CHECK(Cheap >= 10, "most of those on sale now are cheap (300 or less)");
	}

	SIMTEST_SECTION("The layout tags only real upgrades, and every one on sale has a prop");
	{
		DeadIronSim::Json L;
		std::string Err;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Upgrades/layout_upgrades.json", L, &Err), "Data/Upgrades/layout_upgrades.json reads");
		std::set<std::string> WithProps;
		std::map<std::string, std::set<std::string>> PropModels;
		bool bKnown = true;
		if (const DeadIronSim::Json* S = L.Get("sheds"))
			for (const auto& Shed : S->O)
			{
				if (const DeadIronSim::Json* T = Shed.second.Get("tag"))
					for (const auto& KV : T->O)
					{
						bKnown = bKnown && C.Find(KV.second.S);
						WithProps.insert(KV.second.S);
					}
				if (const DeadIronSim::Json* I = Shed.second.Get("items"))
					for (const DeadIronSim::Json& E : I->A)
					{
						// (An `instead_of` item stands in an upgrade's place until it's bought, the pit's plates: buying
						// it takes them away, so that is what changes in the shed.)
						const bool bInstead = E.Get("instead_of") != nullptr;
						const std::string Up = bInstead ? E.Str("instead_of") : E.Str("upgrade");
						bKnown = bKnown && C.Find(Up);
						if (E.Get("prop")) WithProps.insert(Up);
						if (E.Get("prop")) PropModels[Up].insert(E.Str("prop"));
					}
			}
		SIMTEST_CHECK(bKnown, "every upgrade the layout names is in the catalogue");
		// A light hangs on a prop of its own upgrade's, by that prop's model (UDIUpgradeSubsystem::LightUp):
		// 0.11.0's floodlights never lit, their light named "flood_lights" and their prop security_light.
		bool bLightsOn = true;
		for (const FUpgrade& U : C.All())
			if (U.bHasLight && !PropModels[U.Id].count(U.Light.On))
			{
				std::printf("    %s's light is on a %s, which isn't one of its props\n", U.Id.c_str(), U.Light.On.c_str());
				bLightsOn = false;
			}
		SIMTEST_CHECK(bLightsOn, "every upgrade's light hangs on one of its own props");
		bool bAll = true;
		for (const FUpgrade& U : C.All())
			// (The work lights are stood by Lights/DIWorkLightSubsystem when bought, not laid out as props.)
			// (The trucks' CB sets hang in each cab: Director/DIDirectorSubsystem, shown once bought.)
			if (U.bBuilt && U.Id != "work_lights" && U.Id != "truck_cb" && !WithProps.count(U.Id))
			{
				std::printf("    %s is on sale but has nothing in the shed\n", U.Id.c_str());
				bAll = false;
			}
		SIMTEST_CHECK(bAll, "every upgrade on sale stands in the shed");
	}

	SIMTEST_SECTION("Buying");
	{
		FOwned O;
		std::string Say;
		SIMTEST_CHECK(O.CanBuy(C, "nonsense", 10000, &Say) == EWhy::Unknown, "an unknown id");
		SIMTEST_CHECK(O.CanBuy(C, "tool_board", 10000, &Say) == EWhy::Needs, "the tool board needs the workbench first");
		SIMTEST_CHECK(Say.find("Workbench") != std::string::npos, "and names the workbench");
		SIMTEST_CHECK(O.CanBuy(C, "workbench", 100, &Say) == EWhy::Money, "not enough money");
		SIMTEST_CHECK(Say.find("\xC2\xA3" "250") != std::string::npos, "the price in pounds in the reason");
		SIMTEST_CHECK(O.CanBuy(C, "workbench", 250, &Say) == EWhy::Ok, "exactly the price is enough");
		SIMTEST_CHECK(O.Add(C, "workbench"), "bought");
		SIMTEST_CHECK(!O.Add(C, "workbench"), "not twice");
		SIMTEST_CHECK(O.CanBuy(C, "workbench", 10000, &Say) == EWhy::Owned, "owned already");
		SIMTEST_CHECK(O.CanBuy(C, "tool_board", 10000, &Say) == EWhy::Ok, "the tool board once the bench is in");
		SIMTEST_CHECK(O.CanBuy(C, "df_loop", 10000, &Say) == EWhy::Needs, "the direction-finding loop needs the base CB first");
		SIMTEST_CHECK(!O.Add(C, "nonsense"), "an unknown id can't be added");
		// (Every row of the plan is on sale now; one not built yet, in a catalogue of its own.)
		FCatalogue Later;
		std::string Err;
		SIMTEST_CHECK(Later.ReadText(R"({"upgrades": [{"id": "later", "name": "Later thing", "group": "Fleet", "price": 100, "gives": "Something.", "stage": "c3", "needs": [], "built": false}]})", &Err),
			("a catalogue with one still to come reads " + Err).c_str());
		FOwned L;
		SIMTEST_CHECK(L.CanBuy(Later, "later", 10000, &Say) == EWhy::NotYet, "one not built yet isn't on sale");
		SIMTEST_CHECK(!Say.empty(), "and says when it comes");
		SIMTEST_CHECK(L.Add(Later, "later"), "a grant ignores the stage (the shop's or a test's)");
	}

	SIMTEST_SECTION("What they give");
	{
		// Nothing on sale is only for looks: each keeps kit to hand, speeds a job, has a use or lights the shed.
		for (const FUpgrade& U : C.All())
			// (The work lights and the generator are Lights' own: they work there;
			// the creepers are lain on: Lie/DICreeper, Docs/Lie.md; the mechanic's platform is stood on: Docs/Gear.md; the welder and the field generator are Weld's: Docs/Weld.md;
			// the wash bay's pressure washer is Washer's: Docs/Washer.md; the parts washer is Bench's: Bench/ADIPartsWasher.)
			if (U.bBuilt && U.Id != "work_lights" && U.Id != "generator" && U.Id != "creeper" && U.Id != "work_platform" && U.Id != "welder" &&
				U.Id != "field_generator" && U.Id != "wash_bay" && U.Id != "parts_washer" && U.Id != "tyre_changer")
				SIMTEST_CHECK(!U.Taps.empty() || !U.BoostWhat.empty() || !U.Use.empty() || U.bHasLight || U.bHolds || U.bFirm || !U.Unlocks.empty(), (U.Id + " does something").c_str());
	}
	{
		FOwned O;
		double Reach = 0;
		SIMTEST_NEAR(O.Boost(C, "jackTonnes", &Reach), 1.0, 1e-9, "no heavy jack with nothing owned");
		O.Add(C, "trolley_jack");
		SIMTEST_NEAR(O.Boost(C, "jackTonnes", &Reach), 20.0, 1e-9, "the heavy lift trolley jack takes 20 tonnes");
		SIMTEST_CHECK(Reach > 500.0, "within the shed");
		SIMTEST_NEAR(O.Boost(C, "jack", &Reach), 1.0, 1e-9, "and jacking goes no faster (the person, 2026-12-03: weight, not speed)");
		SIMTEST_NEAR(O.Boost(C, "tyrePump", &Reach), 1.0, 1e-9, "nothing for the pump yet");
		O.Add(C, "compressor");
		SIMTEST_NEAR(O.Boost(C, "tyrePump", &Reach), 4.0, 1e-9, "the compressor: four times");
		SIMTEST_CHECK(O.Boosts(C, "tyrePump").size() == 1 && O.Boosts(C, "tyrePump")[0].bAir, "only with air in its tank");
		SIMTEST_NEAR(O.Boost(C, "bolt", &Reach), 1.0, 1e-9, "bolts at their own pace without the tool board");
		O.Add(C, "tool_board");
		SIMTEST_NEAR(O.Boost(C, "bolt", &Reach), 2.0, 1e-9, "the tool board: bolts twice as fast");
		O.Add(C, "impact_wrench");
		const auto Out = O.Boosts(C, "boltOut");
		SIMTEST_CHECK(Out.size() == 1 && Out[0].By == "impact_wrench" && Out[0].X >= 6.0 && Out[0].bAir,
			"the impact wrench: six times the torque wrench's pace in hand, on the compressor's air");
		SIMTEST_CHECK(O.Boosts(C, "bolt").size() == 1, "and it doesn't do bolts up (the torque wrench does)");
		const FUpgrade* Kit = C.Find("panel_kit");
		SIMTEST_CHECK(Kit && Kit->BoostWhat == "dent" && Kit->BoostX >= 3.0, "the panel beating kit: three times the hammer's own");
		SIMTEST_CHECK(!C.Find("body_press"), "the bench press is gone (the person, 2026-12-03)");
		const FUpgrade* Tyres = C.Find("tyre_changer");
		SIMTEST_CHECK(Tyres && Tyres->bBuilt && Tyres->Use.empty(), "the tyre changer: on sale, worked at its own column (Bench/ADITyreChanger)");
		SIMTEST_CHECK(O.Boosts(C, "nothing").empty(), "nothing boosts what nothing boosts");
		SIMTEST_NEAR(O.Boost(C, "stands", &Reach), 1.0, 1e-9, "two places held up without more stands");
		O.Add(C, "axle_stands");
		SIMTEST_NEAR(2.0 * O.Boost(C, "stands", &Reach), 4.0, 1e-9, "four with the extra axle stands");
		O.Add(C, "workbench");
		O.Add(C, "recovery_kit");
		O.Add(C, "fuel_tank");
		auto T = O.Taps(C);
		std::set<std::string> K;
		for (auto& P : T) K.insert(P.first);
		SIMTEST_CHECK(K.count("jerry") && K.count("shovel") && K.count("strap") && K.count("kineticRope"), "the diesel bund and the straps and ropes keep their kit to hand");
		SIMTEST_CHECK(K.count("booster"), "the workbench keeps a booster pack to hand");
		SIMTEST_CHECK(!K.count("water"), "nothing from what isn't owned");
		const FUpgrade* Lamps = C.Find("better_lamps");
		SIMTEST_CHECK(Lamps && Lamps->bHasLight && Lamps->Light.Lumens > 1000 && Lamps->Light.bSwitched, "the better lamps light, on the switch");
		const FUpgrade* WallClock = C.Find("wall_clock");
		SIMTEST_CHECK(WallClock && WallClock->Use == "clock", "the wall clock: put the estate's clock on at it");
		SIMTEST_CHECK(!C.Find("stove") && !C.Find("tyre_rack"), "the stove and the tyre rack are gone (the person, 2026-12-03)");
		SIMTEST_CHECK(O.TapPlace(C, "strap", "recovery_kit") == "recovery_kit", "without the store shed, the strap is laid by its own rack");
		O.Add(C, "store_shed");
		SIMTEST_CHECK(O.TapPlace(C, "strap", "recovery_kit") == "store_shed" && O.TapPlace(C, "jerry", "fuel_tank") == "fuel_tank", "with it, the field kit is laid in the store shed (the cans stay by their bunds)");
		const FUpgrade* Diesel = C.Find("fuel_tank");
		const FUpgrade* Petrol = C.Find("petrol_bund");
		SIMTEST_CHECK(Diesel && Diesel->bTapBeside && Petrol && Petrol->bTapBeside && Petrol->Taps.size() == 1 && Petrol->Taps[0] == "petrol", "both bunds stand their can on the floor beside them");
		const FUpgrade* Shelf = C.Find("shelving");
		const FUpgrade* Shelf2 = C.Find("shelving_2");
		const FUpgrade* Shelf3 = C.Find("shelving_3");
		SIMTEST_CHECK(Shelf && Shelf2 && Shelf3 && Shelf->Taps.empty() && Shelf2->Needs == std::vector<std::string>{"shelving"} && Shelf3->Needs == std::vector<std::string>{"shelving_2"},
			"shelving in three grades, each needing the one before; no kit laid by the shelves");
		const FUpgrade* Radio = C.Find("radio");
		SIMTEST_CHECK(Radio && Radio->Use == "radio", "the workshop radio");
		SIMTEST_CHECK(!C.Find("weather_glass") && !C.Find("second_board") && !C.Find("telephone") && !C.Find("parts_racking"), "the weather glass, blackboard, telephone and parts racking are gone (the person, 2026-12-03)");
		const FUpgrade* Drum = C.Find("oil_drums");
		SIMTEST_CHECK(Drum && Drum->Taps.size() == 1, "one oil drum");
		const FUpgrade* Flood = C.Find("floodlight");
		SIMTEST_CHECK(Flood && Flood->bHasLight && Flood->Light.Switch == "yard" && Lamps->Light.Switch.empty(), "the floodlights are on the yard's own switch, the tubes on the shed's");
	}

	SIMTEST_SECTION("The save");
	{
		FOwned O;
		O.Add(C, "workbench");
		O.Add(C, "wall_clock");
		const std::string S = O.Save();
		FOwned P;
		SIMTEST_CHECK(P.Load(C, S + "gone_from_a_later_build\r\n") == 2, "loads what it saved, drops what the catalogue no longer has");
		SIMTEST_CHECK(P.Has("workbench") && P.Has("wall_clock") && !P.Has("shelving"), "the same upgrades");
		SIMTEST_CHECK(P.Load(C, "") == 0, "an empty save is a shed with none");
		SIMTEST_CHECK(P.Load(C, "weather_glass\nparts_racking\n") == 2 && P.Has("radio") && P.Has("shelving_3"), "an old save's weather glass is the radio, its parts racking shelving grade 3");
	}

	SIMTEST_SECTION("A bad catalogue is refused");
	{
		FCatalogue B;
		std::string Err;
		SIMTEST_CHECK(!B.ReadText("{\"upgrades\":[{\"id\":\"a\",\"name\":\"A\",\"price\":5,\"needs\":[\"b\"]}]}", &Err), "a need that isn't an upgrade");
		SIMTEST_CHECK(!B.ReadText("{\"upgrades\":[{\"id\":\"a\",\"name\":\"A\",\"price\":5,\"needs\":[\"b\"]},{\"id\":\"b\",\"name\":\"B\",\"price\":5,\"needs\":[\"a\"]}]}", &Err), "a circle");
		SIMTEST_CHECK(!B.ReadText("{\"upgrades\":[{\"id\":\"a\",\"name\":\"A\",\"price\":5},{\"id\":\"a\",\"name\":\"A2\",\"price\":5}]}", &Err), "two with one id");
		SIMTEST_CHECK(!B.ReadText("{\"upgrades\":[{\"id\":\"a\",\"name\":\"A\",\"price\":5,\"built\":true,\"needs\":[\"b\"]},{\"id\":\"b\",\"name\":\"B\",\"price\":5}]}", &Err), "on sale but needing one that isn't");
		SIMTEST_CHECK(!B.ReadText("{\"upgrades\":[{\"id\":\"a\",\"name\":\"A\",\"price\":0}]}", &Err), "no price");
	}

	SIMTEST_SECTION("Money");
	{
		SIMTEST_CHECK(Money(0) == "\xC2\xA3" "0", "nothing");
		SIMTEST_CHECK(Money(1250) == "\xC2\xA3" "1,250", "thousands");
		SIMTEST_CHECK(Money(1000000) == "\xC2\xA3" "1,000,000", "millions");
	}
	return SimTest::Finish("upgrades_test");
}
