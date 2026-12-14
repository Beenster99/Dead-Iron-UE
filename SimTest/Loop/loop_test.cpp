// Closing the game loop, stage L0 (Docs/Loop.md): a truck's history survives a save, parts carry who they
// are from truck to truck, and what a truck can do changes when kit is fitted or taken off.
#include "simtest.h"

#include "Loop/Capability.h"
#include "Loop/History.h"
#include "Vehicle/SimJson.h"
#include "VehicleUpgrades/VehicleUpgrades.h"
#include "Workshop/PartsRegister.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace DeadIronLoop;
using DeadIronSim::Json;

namespace
{
Json Load(const std::string& Path)
{
	Json J;
	std::string Err;
	if (!Json::ParseFile(Path, J, &Err)) std::printf("  %s: %s\n", Path.c_str(), Err.c_str());
	return J;
}

// A kind's tuning with upgrades on (as the game's Retune builds it).
Json Tuned(const std::string& Kind, const DeadIronVehicleUpgrades::Book& B, const DeadIronVehicleUpgrades::Fitted& On)
{
	Json J = Load("Data/Sim/Vehicles/" + Kind + ".json");
	for (const auto& E : DeadIronVehicleUpgrades::Working(B, On))
		if (const DeadIronVehicleUpgrades::Upgrade* U = B.Find(E.first)) DeadIronVehicleUpgrades::ApplyEdits(J, *U, E.second);
	return J;
}

Capabilities Caps(const CapabilityTuning& T, const DeadIronVehicleUpgrades::Book& B, const std::string& Kind, const DeadIronVehicleUpgrades::Fitted& On,
	const std::vector<std::string>& Gone)
{
	const Json J = Tuned(Kind, B, On);
	CapabilityInputs In;
	In.Kind = Kind;
	In.Tuned = &J;
	In.Gone = Gone;
	In.Upgrades = &B;
	In.On = On;
	return CapabilitiesOf(T, In);
}
} // namespace

int main()
{
	const Json Loop = Load("Data/Loop/loop.json");
	HistoryTuning HT;
	CapabilityTuning CT;
	SIMTEST_CHECK(Loop.Get("history") && HT.Load(*Loop.Get("history")), "loop.json has its history numbers");
	SIMTEST_CHECK(Loop.Get("capability") && CT.Load(*Loop.Get("capability")), "loop.json has its capability numbers");

	DeadIronWorkshop::Register Ranger;
	std::string Err;
	SIMTEST_CHECK(Ranger.LoadFile("Data/Vehicles/ranger/vehicle.json", &Err), "the Ranger's register reads");
	const std::vector<std::string> AtStart = Ranger.GoneAtStart();

	SIMTEST_SECTION("History: where it came from");
	{
		History H;
		SIMTEST_CHECK(!H.IsTeams(), "a truck nobody has claimed is not the team's");
		H.Became(EOrigin::Wreck, "wreck", 0.97, 12.5, "barn");
		H.Became(EOrigin::Bought, "new", 0, 20);
		SIMTEST_CHECK(H.Origin == EOrigin::Wreck && H.Lie == "barn" && H.Hour == 12.5, "its origin is set once and never changes");
		const Counts C = H.Count(Ranger, AtStart, HT);
		SIMTEST_CHECK(C.Places > 20 && C.Original == C.Places && C.Restored() == 0, "as it came: every counted place its own part, nothing restored");
	}

	SIMTEST_SECTION("History: parts off and on");
	{
		History Wreck, Mine;
		Wreck.Became(EOrigin::Wreck, "wreck", 0.97, 1, "trees");
		Mine.Became(EOrigin::Bought, "rough", 0.5, 2);
		// A gearbox off the wreck: a wreck's own part.
		const PartTag Box = Wreck.TakeOff("Wreck_1", "ranger", "gearbox", true);
		SIMTEST_CHECK(Box.bFromWreck && !Box.bNew && Box.From == "Wreck_1" && Box.Fate == EFate::Original, "a wreck's own part comes off tagged as one");
		// Its own gearbox off the bought truck, and the wreck's in.
		const PartTag OwnBox = Mine.TakeOff("Mine_1", "ranger", "gearbox", false);
		SIMTEST_CHECK(!OwnBox.bFromWreck && OwnBox.From == "Mine_1", "a sound truck's part is not a wreck's");
		Mine.Fit("Mine_1", "ranger", "gearbox", Box);
		const PlaceRecord* R = Mine.Find("gearbox");
		SIMTEST_CHECK(R && R->Fate == EFate::Salvaged && R->bFromWreck && R->From == "Wreck_1", "the wreck's gearbox in: salvaged, off a wreck, and from which truck");
		// Its own bonnet off and back on: reused.
		const PartTag Bonnet = Mine.TakeOff("Mine_1", "ranger", "bonnet", false);
		Mine.Fit("Mine_1", "ranger", "bonnet", Bonnet);
		SIMTEST_CHECK(Mine.FateAt("bonnet") == EFate::Reused, "its own part back in its own place is reused");
		// A new radiator from the parts book.
		Mine.Fit("Mine_1", "ranger", "radiator", PartTag::New("ranger", "radiator"));
		SIMTEST_CHECK(Mine.FateAt("radiator") == EFate::Renewed, "a new part is renewed");
		// The new radiator off again and onto the wreck: a used part, not new and not a wreck's.
		const PartTag Rad = Mine.TakeOff("Mine_1", "ranger", "radiator", false);
		SIMTEST_CHECK(!Rad.bNew && !Rad.bFromWreck && Rad.Fate == EFate::Renewed, "a renewed part off again is used, not new");
		Wreck.Fit("Wreck_1", "ranger", "radiator", Rad);
		SIMTEST_CHECK(Wreck.FateAt("radiator") == EFate::Salvaged && !Wreck.Find("radiator")->bFromWreck, "and on another truck it is salvaged, not off a wreck");
		// The wreck's gearbox off Mine again keeps where it came from first.
		const PartTag Again = Mine.TakeOff("Mine_1", "ranger", "gearbox", false);
		SIMTEST_CHECK(Again.From == "Wreck_1" && Again.bFromWreck, "a salvaged part off again keeps its first truck and its wreck flag");
		// A part worked on (blasted) off a truck carries that.
		PartTag Wing = Wreck.TakeOff("Wreck_1", "ranger", "bonnet", true);
		Wing.bWorked = true;
		Wreck.Fit("Wreck_1", "ranger", "bonnet", Wing);
		SIMTEST_CHECK(Wreck.FateAt("bonnet") == EFate::Reused && Wreck.Find("bonnet")->bWorked, "worked off the truck and put back: reused and worked");
		Wreck.Worked("cab");
		SIMTEST_CHECK(Wreck.Find("cab") && Wreck.Find("cab")->bWorked && Wreck.FateAt("cab") == EFate::Original, "worked where it is: still its own part");
	}

	SIMTEST_SECTION("History: how far restored, the yard's own restoration");
	{
		History H;
		H.Became(EOrigin::Wreck, "wreck", 0.97, 3, "buried");
		const Counts C0 = H.Count(Ranger, AtStart, HT);
		int Need = int(C0.Places * HT.RestoredShare) + 1;
		SIMTEST_CHECK(!H.OwnRestoration(Ranger, AtStart, HT), "a wreck nobody has touched is not a restoration");
		for (const DeadIronWorkshop::Place& P : Ranger.Places)
		{
			if (Need <= 0) break;
			if (!P.Upgrade.empty() || P.bLeftOff || P.bAddon || P.Mass < HT.MinKg) continue;
			if (std::find(AtStart.begin(), AtStart.end(), P.Id) != AtStart.end()) continue;
			H.Worked(P.Id);
			--Need;
		}
		const Counts C1 = H.Count(Ranger, AtStart, HT);
		SIMTEST_CHECK(C1.Restored() >= HT.RestoredShare && H.OwnRestoration(Ranger, AtStart, HT), "worked on past the share: the yard's own restoration");
		History Bought = H;
		Bought.Origin = EOrigin::Bought;
		SIMTEST_CHECK(!Bought.OwnRestoration(Ranger, AtStart, HT), "a bought truck, however worked, is not one recovered and restored");
		std::vector<std::string> Gone = AtStart;
		Gone.push_back("gearbox");
		SIMTEST_CHECK(H.Count(Ranger, Gone, HT).Missing == 1, "a part off it counts as missing");
		const std::string W = H.Words(Ranger, AtStart, HT, "Ranger");
		SIMTEST_CHECK(W.find("wreck") != std::string::npos && W.find("own restoration") != std::string::npos, "its words say where it came from and that it is the yard's own");
		std::printf("  %s\n", W.c_str());
	}

	SIMTEST_SECTION("History: saved and read back");
	{
		History H;
		H.Became(EOrigin::Wreck, "wreck", 0.97, 7.25, "in a barn");
		H.WorkedBy("Simon");
		H.WorkedBy("A friend with spaces");
		H.WorkedBy("Simon");
		SIMTEST_CHECK(H.Restorers.size() == 2, "a restorer is named once");
		PartTag T = H.TakeOff("DITruck_3", "ranger", "gearbox", true);
		H.Fit("DITruck_3", "ranger", "radiator", PartTag::New("ranger", "radiator"));
		H.Worked("cab");
		PartTag Other;
		Other.Kind = "ranger";
		Other.Place = "bonnet";
		Other.From = "DITruck 9 % odd";
		Other.FromKind = "ranger";
		Other.bFromWreck = true;
		H.Fit("DITruck_3", "ranger", "bonnet", Other);
		const std::string Text = H.Save();
		History Back;
		SIMTEST_CHECK(Back.Load(Text) && Back == H, "every field of a history comes back");
		History Mixed;
		SIMTEST_CHECK(Mixed.Load("someday a line we don't know\n" + Text + "another 1 2 3\n") && Mixed == H, "lines a build doesn't know are passed over");
		History None;
		SIMTEST_CHECK(!None.Load("nothing here\n"), "text with none of it is not a history");
		PartTag TB;
		SIMTEST_CHECK(TB.Load(T.Save()) && TB == T, "a part's tag comes back");
		PartTag Odd;
		SIMTEST_CHECK(Odd.Load(Other.Save()) && Odd == Other, "a tag with spaces and % in its truck's name comes back");
		SIMTEST_CHECK(PartTag().Save().empty(), "a part with no tag writes nothing");
	}

	SIMTEST_SECTION("Capabilities: worked out from the kit on the truck");
	DeadIronVehicleUpgrades::Book Book;
	SIMTEST_CHECK(Book.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), "the upgrades read");
	{
		const Capabilities Bare = Caps(CT, Book, "ranger", {}, AtStart);
		SIMTEST_CHECK(Bare.WinchKg > 5000 && Bare.WinchLine > 30, "a Ranger as it comes has its front winch");
		SIMTEST_CHECK(Bare.CraneKg == 0 && Bare.DeckKg == 0 && Bare.UnderliftKg == 0, "and no crane, deck or underlift");
		SIMTEST_CHECK(Bare.TowKg == 6000 && Bare.PayloadKg == 4000, "its tow rating and payload from loop.json (its tuning has none)");
		SIMTEST_CHECK(Bare.WadeM > 1.0 && Bare.WadeM < 1.62, "it wades to just under its intake");
		SIMTEST_CHECK(Bare.Snow == CT.SnowOwn && !Bare.Tracked, "its own tyres in snow, no tracks");

		std::vector<std::string> NoWinch = AtStart;
		NoWinch.push_back("winch");
		SIMTEST_CHECK(Caps(CT, Book, "ranger", {}, NoWinch).WinchKg == 0, "its winch off: no winch");

		std::vector<std::string> Snorkel;
		for (const std::string& G : AtStart)
			if (G != "snorkel") Snorkel.push_back(G);
		SIMTEST_CHECK(Caps(CT, Book, "ranger", {}, Snorkel).WadeM > Bare.WadeM + 0.4, "its snorkel on: it wades deeper");

		const Capabilities Crane = Caps(CT, Book, "ranger", {{"loadingCrane", 1.0}}, AtStart);
		SIMTEST_CHECK(Crane.CraneKg > 0 && Crane.CraneReach > 0, "a loading crane on: it has a crane");
		SIMTEST_CHECK(Caps(CT, Book, "ranger", {{"loadingCrane", 0.3}}, AtStart).CraneKg == 0, "a crane worn past use doesn't count");
		const Capabilities Heavy = Caps(CT, Book, "ranger", {{"heavyCrane", 1.0}}, AtStart);
		SIMTEST_CHECK(Heavy.CraneKg > Crane.CraneKg, "a heavy crane lifts more than a loading crane");

		SIMTEST_CHECK(Caps(CT, Book, "ranger", {{"tyreChains", 1.0}}, AtStart).Snow == 3, "chains: made for snow");
		SIMTEST_CHECK(Caps(CT, Book, "ranger", {{"roadTyres", 1.0}}, AtStart).Snow == 0, "road tyres: poor in snow");
		SIMTEST_CHECK(Caps(CT, Book, "ranger", {{"heavySprings", 1.0}}, AtStart).PayloadKg > Bare.PayloadKg, "heavy springs carry more");
		SIMTEST_CHECK(Caps(CT, Book, "ranger", {{"rearWinch", 1.0}}, AtStart).RearWinchKg > 0 && Bare.RearWinchKg == 0, "a rear winch fitted: a second winch");

		DeadIronWorkshop::Register Carrier, Thane, Drover;
		Carrier.LoadFile("Data/Vehicles/carrier/vehicle.json");
		Thane.LoadFile("Data/Vehicles/thane/vehicle.json");
		Drover.LoadFile("Data/Vehicles/drover/vehicle.json");
		SIMTEST_CHECK(Caps(CT, Book, "carrier", {}, Carrier.GoneAtStart()).DeckKg == 8000, "the Carrier's deck carries 8 t");
		const Capabilities Tank = Caps(CT, Book, "thane", {}, Thane.GoneAtStart());
		SIMTEST_CHECK(Tank.Tracked && Tank.Snow == 3, "the Thane is on tracks and made for snow");
		SIMTEST_CHECK(Caps(CT, Book, "drover", {{"underlift", 1.0}}, Drover.GoneAtStart()).UnderliftKg > 0, "an underlift fitted: it has one");

		SIMTEST_SECTION("Capabilities: needs, words, the network");
		Need N;
		SIMTEST_CHECK(Need::Parse("crane:2000", N) && N.Id == "crane" && N.Least == 2000, "a need reads");
		SIMTEST_CHECK(!Need::Parse("hovercraft", N), "an unknown need is refused");
		Need Tow, Winch, Tracks;
		Need::Parse("tow:8000", Tow);
		Need::Parse("winch", Winch);
		Need::Parse("tracks", Tracks);
		SIMTEST_CHECK(Meets(Bare, Winch) && !Meets(Bare, Tow) && !Meets(Bare, Tracks), "a Ranger has a winch, but not 8 t towing or tracks");
		const std::string Miss = Missing(Bare, {Winch, Tow, Tracks});
		SIMTEST_CHECK(Miss == "needs 8 t towing, needs tracks", "what is missing is said plainly");
		std::printf("  %s\n", Miss.c_str());
		Need C2;
		Need::Parse("crane:2000", C2);
		SIMTEST_CHECK(C2.Words() == "needs a crane (2 t)", "a crane need reads as a card says it");
		std::printf("  %s\n", Heavy.Words().c_str());
		Capabilities Back;
		SIMTEST_CHECK(Back.Load(Heavy.Save()) && Back == Heavy, "the list comes back over the network as it went");
	}
	return SimTest::Finish("loop_test");
}
