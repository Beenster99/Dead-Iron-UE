// Diagnosis (Sim/Fix/Diagnosis): every fault the truck sim models has a player's diagnosis, covered in the
// help's "Diagnosing faults" topics, and "What's wrong with her?" (the cheat page) is a good help topic
// for any truck: each fault alone, all at once, low fluids, healthy, and real dealt trucks. Docs/Diagnosis.md.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <set>
#include <sstream>
#include <string>

#include "Fix/Diagnosis.h"
#include "Fix/Faults.h"
#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "Help/Help.h"
#include "Vehicle/Truck.h"
#include "simtest.h"

using namespace DeadIronSim;
using namespace DeadIronFix;

namespace
{
const char* TopicsDir = "Data/Help/Topics";

std::string ReadFile(const std::string& P)
{
	std::ifstream F(P, std::ios::binary);
	std::stringstream S;
	S << F.rdbuf();
	return S.str();
}

bool TopicExists(const std::string& Id) { return std::filesystem::exists(std::string(TopicsDir) + "/" + Id + ".md"); }

// The page parses as the game parses it, under its id, and every link goes to a real topic.
bool PageGood(const HerLook& Her, const char* What, DeadIronHelp::Topic* Out = nullptr)
{
	const std::string Text = HerFaultsTopic(Her);
	DeadIronHelp::ParseResult R = DeadIronHelp::ParseTopic(Text, std::string(HerFaultsId) + ".md");
	if (!R.bOk)
	{
		std::printf("  %s: page doesn't parse: %s\n%s\n", What, R.Error.c_str(), Text.c_str());
		return false;
	}
	bool bOk = R.T.Id == HerFaultsId && R.T.Title == HerFaultsTitle && R.T.Section == "Diagnosing faults";
	for (const std::string& L : R.T.Links)
		if (!TopicExists(L))
		{
			std::printf("  %s: links to [[%s]], no such topic\n", What, L.c_str());
			bOk = false;
		}
	if (Out) *Out = R.T;
	return bOk;
}

size_t Count(const std::string& Text, const std::string& Of)
{
	size_t N = 0;
	for (size_t At = Text.find(Of); At != std::string::npos; At = Text.find(Of, At + 1)) N++;
	return N;
}

void TableChecks()
{
	SIMTEST_SECTION("Every modelled fault has a diagnosis in the help");
	int Missing = 0;
	// (A tracked kind's track faults stay in the sim, but no kind in the game has tracks since the Thane went,
	// 14 Dec 2026: their rows and help went with her.)
	static const std::set<std::string> Tracks = {"thrownTrack", "brokenTrack", "slackTrack", "wornSprocket", "seizedRoadWheel"};
	for (const FaultDef& F : Faults())
		if (F.bModelled && !Tracks.count(F.Id) && !DiagnosisOf(F.Id))
		{
			std::printf("  no diagnosis for %s\n", F.Id);
			Missing++;
		}
	SIMTEST_CHECK(Missing == 0, "every fault the sim can deal has one");
	std::set<std::string> Names;
	int Bad = 0;
	int Last = -1;
	for (const Diagnosis& D : Diagnoses())
	{
		const FaultDef* F = FaultById(D.Fault);
		if (!F) { std::printf("  %s: no such fault\n", D.Fault); Bad++; continue; }
		if (!Names.insert(D.Name).second) { std::printf("  %s: name '%s' used twice\n", D.Fault, D.Name); Bad++; }
		if (D.Order < Last) { std::printf("  %s out of order\n", D.Fault); Bad++; }
		Last = D.Order;
		if (D.Steps.empty() || !*D.Symptom || !*D.Cheat) { std::printf("  %s: empty\n", D.Fault); Bad++; }
		if (!TopicExists(D.Topic)) { std::printf("  %s: topic %s missing\n", D.Fault, D.Topic); Bad++; continue; }
		const std::string Topic = ReadFile(std::string(TopicsDir) + "/" + D.Topic + ".md");
		if (Topic.find(std::string("\n## ") + D.Name + "\n") == std::string::npos)
		{
			std::printf("  %s: topic %s has no '## %s'\n", D.Fault, D.Topic, D.Name);
			Bad++;
		}
		DeadIronHelp::ParseResult R = DeadIronHelp::ParseTopic(Topic, std::string(D.Topic) + ".md");
		if (!R.bOk || R.T.Section != "Diagnosing faults") { std::printf("  %s: topic %s bad or not in Diagnosing faults\n", D.Fault, D.Topic); Bad++; }
	}
	SIMTEST_CHECK(Bad == 0, "each names a real fault and a topic with its heading, in order");
	SIMTEST_CHECK(WheelNumber("wheel2") == 3 && WheelNumber("wheel0") == 1 && WheelNumber("engine") == 0 && WheelNumber(nullptr) == 0,
		"wheel numbers count from 1 as in the parts book");
}

void PageChecks()
{
	SIMTEST_SECTION("What's wrong with her: the page");
	int Bad = 0;
	for (const Diagnosis& D : Diagnoses())
	{
		HerLook Her;
		Her.Name = "Ranger";
		Her.Faults = {D.Fault};
		DeadIronHelp::Topic T;
		if (!PageGood(Her, D.Fault, &T)) { Bad++; continue; }
		const std::string Text = HerFaultsTopic(Her);
		if (Text.find(std::string("## 1. ") + D.Name) == std::string::npos || Text.find("{wheel}") != std::string::npos
			|| Text.find(std::string("[[") + D.Topic + "]]") == std::string::npos)
		{
			std::printf("  %s: page doesn't name it, link its topic, or left {wheel}\n%s\n", D.Fault, Text.c_str());
			Bad++;
		}
		if (!HasTrouble(Her)) { std::printf("  %s: no trouble?\n", D.Fault); Bad++; }
	}
	SIMTEST_CHECK(Bad == 0, "each fault alone makes a good page that names it and links its topic");

	HerLook Flat;
	Flat.Faults = {"flatTyre"};
	SIMTEST_CHECK(HerFaultsTopic(Flat).find("Wheel 3") != std::string::npos, "a flat tyre names its wheel (wheel 3)");

	HerLook All;
	All.Name = "Surveyor";
	for (auto It = Diagnoses().rbegin(); It != Diagnoses().rend(); ++It) All.Faults.push_back(It->Fault);   // backwards
	All.Faults.push_back("flatBatteries");                                                                   // and twice
	All.Faults.push_back("deadCoil");                                                                        // not modelled: left out
	All.Water = 0.45;
	All.Oil = 0.55;
	SIMTEST_CHECK(PageGood(All, "all"), "every fault at once makes a good page");
	const std::string AllText = HerFaultsTopic(All);
	size_t At = 0;
	bool bInOrder = true;
	for (const Diagnosis& D : Diagnoses())
	{
		const size_t Here = AllText.find(std::string(". ") + D.Name + "\n");
		if (Here == std::string::npos || Here < At) bInOrder = false;
		else At = Here;
	}
	SIMTEST_CHECK(bInOrder, "in the order to see to them, whatever order they came in");
	SIMTEST_CHECK(Count(AllText, "## ") == Diagnoses().size() + 1, "each once, then the fluids");
	SIMTEST_CHECK(AllText.find("Low on water and oil") != std::string::npos && AllText.find("45 %") != std::string::npos
			&& AllText.find("55 %") != std::string::npos,
		"low water and oil, with how full");

	HerLook Fine;
	Fine.Name = "Ranger";
	SIMTEST_CHECK(!HasTrouble(Fine), "a healthy, topped-up truck has no trouble");
	SIMTEST_CHECK(PageGood(Fine, "healthy") && HerFaultsTopic(Fine).find("nothing wrong") != std::string::npos, "and her page says so");
	Fine.bStopPulled = true;
	Fine.bMasterOff = true;
	const std::string FineText = HerFaultsTopic(Fine);
	SIMTEST_CHECK(PageGood(Fine, "stop out") && FineText.find("master switch") != std::string::npos && FineText.find("stop knob") != std::string::npos,
		"with the master off and the stop out, it says so");
	HerLook Thirsty;
	Thirsty.Water = 0.5;
	SIMTEST_CHECK(HasTrouble(Thirsty) && PageGood(Thirsty, "water") && HerFaultsTopic(Thirsty).find("## 1. Low on water\n") != std::string::npos,
		"low water alone is trouble");
}

void DealtChecks()
{
	SIMTEST_SECTION("Real trucks as dealt: every fault on her page");
	VehicleSpec Spec;
	SimWorld World;
	FixSpec Fix;
	std::string E;
	const std::string Path = "Data/Sim/Vehicles/ranger.json";
	const bool bLoaded = VehicleSpec::LoadFile(Path, Spec, &E) && SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &E)
		&& FixSpec::LoadFiles(Path, "Data/Fix/fix.json", Spec, Fix, nullptr, &E);
	SIMTEST_CHECK(bLoaded, "the Ranger loads");
	if (!bLoaded) return;
	struct Level : ITerrain
	{
		double Height(double, double) const override { return 0; }
		double Softness(double, double) const override { return 0.05; }
		int Surface(double, double) const override { return SurfaceHard; }
	} Ground;
	TruckSim Sim(Spec, World);
	std::mt19937 Rng(99);
	std::uniform_real_distribution<double> U(0, 1);
	int Bad = 0, Dealt = 0;
	for (const std::string& C : Conditions())
	{
		if (!ConditionFits(C, Spec)) continue;
		TruckState T = Sim.NewTruck("truck-1", 0, 0, 0, Ground);
		FixState F;
		if (!DealCondition(T, F, Fix, C, [&]() { return U(Rng); })) continue;
		Dealt++;
		HerLook Her;
		Her.Name = "Ranger";
		Her.Faults = FaultsOf(T, F, Fix);
		Her.Water = CoolantLevel(T);
		Her.Oil = DipstickMark(T);
		if (!PageGood(Her, C.c_str())) { Bad++; continue; }
		const std::string Text = HerFaultsTopic(Her);
		for (const std::string& Id : Her.Faults)
		{
			const Diagnosis* D = DiagnosisOf(Id);
			if (!D || Text.find(std::string(". ") + D->Name + "\n") == std::string::npos)
			{
				std::printf("  %s: %s not on her page\n", C.c_str(), Id.c_str());
				Bad++;
			}
		}
		// Low on water or oil (as most are found), it says so; topped up, it doesn't.
		const bool bSaysLow = Text.find("Low on ") != std::string::npos;
		if (bSaysLow != (Her.Water < LowWater || Her.Oil < LowOil)) { std::printf("  %s: low water/oil said wrongly (%.2f, %.2f)\n", C.c_str(), Her.Water, Her.Oil); Bad++; }
		if (C == "batteries" && Text.find("Low on water and oil") == std::string::npos) { std::printf("  batteries: an old truck not low on both\n"); Bad++; }
	}
	SIMTEST_CHECK(Dealt > 10, "the Ranger is dealt many conditions");
	SIMTEST_CHECK(Bad == 0, "each one's faults are all on her page, and her low water and oil");
}
} // namespace

int main()
{
	TableChecks();
	PageChecks();
	DealtChecks();
	return SimTest::Finish("diagnosis_test");
}
