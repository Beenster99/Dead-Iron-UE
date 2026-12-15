// V3 vehicles (Source/DeadIron/Sim/V3, Docs/V3.md): the pilot variants, their line on the shed's board, and the
// A/B baseline (a variant with its layers off drives bit for bit as its base kind).
#include "simtest.h"

#include "Shed/Orders.h"
#include "V3/Pilot.h"
#include "V3/Research.h"
#include "Vehicle/GridTerrain.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

using namespace DeadIronSim;

int main()
{
	std::string Err;

	SIMTEST_SECTION("The pilot variants from the real Data/V3/pilot.json");
	Json Pilot;
	SIMTEST_CHECK(Json::ParseFile("Data/V3/pilot.json", Pilot, &Err), ("Data/V3/pilot.json reads " + Err).c_str());
	std::vector<std::string> Bad;
	const std::vector<DeadIronV3::Variant> All = DeadIronV3::ReadVariants(Pilot, &Bad);
	SIMTEST_CHECK(Bad.empty(), "every variant has a kind and an offer");
	const DeadIronV3::Variant* V = DeadIronV3::FindById(All, "v3");
	SIMTEST_CHECK(V != nullptr, "the first V3 pilot is there");
	SIMTEST_CHECK(V && V->Kind == "surveyor" && V->Offer == "surveyor3", "it is a Surveyor, ordered as surveyor3 (the person's choice, 7 Dec 2026)");
	for (const DeadIronV3::Variant& A : All)
		SIMTEST_CHECK(std::filesystem::exists("Data/Sim/Vehicles/" + A.Kind + ".json"), ("its base kind has the sim's tuning: " + A.Kind).c_str());
	SIMTEST_CHECK(DeadIronV3::FindByOffer(All, "surveyor3") == V, "found by its board line");

	SIMTEST_SECTION("Bad variants are left out");
	{
		Json J;
		SIMTEST_CHECK(Json::Parse(R"({"variants":{"a":{"kind":"ranger"},"b":{"offer":"x"},"c":{"kind":"ranger","offer":"ranger"},"d":{"kind":"ranger","offer":"ranger3","mech":true}}})", J, &Err), "parses");
		std::vector<std::string> B;
		const std::vector<DeadIronV3::Variant> L = DeadIronV3::ReadVariants(J, &B);
		SIMTEST_CHECK(L.size() == 1 && L[0].Id == "d" && L[0].bMech && !L[0].bAudio, "only the whole one is kept, its switches read");
		SIMTEST_CHECK(B.size() == 3, "the three bad ones are named");
	}

	SIMTEST_SECTION("The Surveyor III is the only Surveyor (15 Dec 2026): one board line, the Surveyor's, carrying v3");
	SIMTEST_CHECK(V && V->bOnly, "v3 is marked only: it replaced the Surveyor");
	SIMTEST_CHECK(DeadIronV3::OnlyFor(All, "surveyor") == V && DeadIronV3::OnlyFor(All, "ranger") == nullptr, "every Surveyor carries it, no other kind does");
	{
		Json Index;
		SIMTEST_CHECK(Json::ParseFile("Data/Vehicles/index.json", Index, &Err), "Data/Vehicles/index.json reads");
		auto Ported = [](const std::string& K) { return std::filesystem::exists("Data/Sim/Vehicles/" + K + ".json"); };
		auto Trailer = [](const std::string& K) {
			Json J;
			return Json::ParseFile("Data/Sim/Vehicles/" + K + ".json", J) && J.Get("trailer") && J.Get("trailer")->IsObject();
		};
		std::vector<DeadIronShed::Offer> O = DeadIronShed::ReadOffers(Index, Ported, Trailer);
		const size_t Before = O.size();
		DeadIronShed::AddVariants(O, All);
		DeadIronShed::AddVariants(O, All);
		SIMTEST_CHECK(O.size() == Before, "no line of its own, never twice");
		int Surveyors = 0;
		for (const DeadIronShed::Offer& L : O)
		{
			SIMTEST_CHECK(L.Kind != "surveyor3", "no surveyor3 line");
			if (L.Stands() != "surveyor") continue;
			++Surveyors;
			SIMTEST_CHECK(L.Kind == "surveyor" && L.Variant == "v3" && !L.bTrailer && !L.bCrane, "the Surveyor's line carries v3");
			SIMTEST_CHECK(L.Name == "Carrick Surveyor III" && !L.About.empty(), "under the Surveyor III's name");
		}
		SIMTEST_CHECK(Surveyors == 1, "one Surveyor on the board");
	}

	SIMTEST_SECTION("A plain variant gets its own line, right after its base kind");
	{
		Json J, Index;
		SIMTEST_CHECK(Json::Parse(R"({"variants":{"t":{"kind":"ranger","offer":"ranger3","name":"Tarbert Ranger III: a test"}}})", J, &Err), "parses");
		const std::vector<DeadIronV3::Variant> Plain = DeadIronV3::ReadVariants(J);
		SIMTEST_CHECK(Plain.size() == 1 && !Plain[0].bOnly, "read, not only");
		SIMTEST_CHECK(Json::ParseFile("Data/Vehicles/index.json", Index, &Err), "Data/Vehicles/index.json reads");
		auto Ported = [](const std::string& K) { return std::filesystem::exists("Data/Sim/Vehicles/" + K + ".json"); };
		auto Trailer = [](const std::string&) { return false; };
		std::vector<DeadIronShed::Offer> O = DeadIronShed::ReadOffers(Index, Ported, Trailer);
		const size_t Before = O.size();
		DeadIronShed::AddVariants(O, Plain);
		DeadIronShed::AddVariants(O, Plain);
		SIMTEST_CHECK(O.size() == Before + 1, "one line, never twice");
		size_t At = O.size();
		for (size_t I = 0; I < O.size(); ++I)
			if (O[I].Kind == "ranger3") At = I;
		SIMTEST_CHECK(At < O.size() && At > 0 && O[At - 1].Kind == "ranger", "ranger3 sits right after the Ranger");
		if (At < O.size())
		{
			SIMTEST_CHECK(O[At].Stands() == "ranger" && O[At].Variant == "t", "it stands as a Ranger carrying t");
			SIMTEST_CHECK(O[At].Name == "Tarbert Ranger III", "its own name on the board");
			SIMTEST_CHECK(O[At - 1].Variant.empty(), "the Ranger's own line is untouched");
		}
	}

	SIMTEST_SECTION("A/B baseline: with its layers off it drives as the Surveyor, bit for bit");
	{
		SimWorld World;
		SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), ("the world's numbers load " + Err).c_str());
		GridTerrain Ground;
		SIMTEST_CHECK(Ground.Load("SimTest/Vehicle/data/proving", &Err), ("proving ground loads " + Err).c_str());
		VehicleSpec Spec;
		SIMTEST_CHECK(VehicleSpec::LoadFile("Data/Sim/Vehicles/surveyor.json", Spec, &Err), ("the Surveyor's tuning loads " + Err).c_str());
		TruckSim Sim(Spec, World);
		auto Drive = [&](TruckState& t, int Ticks) {
			for (int Tick = 0; Tick < Ticks; Tick++)
			{
				t.Master = true;
				t.Starter = !t.Engine.Running && Tick < 240;
				if (Tick > 200)
				{
					t.Handbrake = false;
					t.Gear = Tick < 700 ? 1 : 2;
					t.Throttle = Tick < 1100 ? 1 : 0.3;
					t.Steer = std::sin(Tick * 0.01);
				}
				for (int k = 0; k < 4; k++) Sim.Step(t, 1.0 / 240, Ground);
			}
		};
		TruckState Base = Sim.NewTruck("a", 0, 60, 0, Ground), Pilot3 = Sim.NewTruck("a", 0, 60, 0, Ground);
		Pilot3.Variant = "v3";
		Drive(Base, 1500);
		Drive(Pilot3, 1500);
		SIMTEST_CHECK(Base.Engine.Running, "the Surveyor started and drove");
		SIMTEST_CHECK(Base.Pos.x == Pilot3.Pos.x && Base.Pos.z == Pilot3.Pos.z && Base.Pos.y == Pilot3.Pos.y && Base.Rot.w == Pilot3.Rot.w
				&& Base.Engine.Rpm == Pilot3.Engine.Rpm && Base.Vel.x == Pilot3.Vel.x,
			"surveyor3 (v3, layers off) ends bit for bit where the Surveyor does");
	}
	SIMTEST_SECTION("The research workbook as the game reads it (Data/V3/research, M2)");
	{
		DeadIronV3::Research R;
		std::vector<std::string> Errs;
		const bool bOk = R.Load("", &Errs);
		for (const std::string& E : Errs) std::printf("       %s\n", E.c_str());
		SIMTEST_CHECK(bOk, "every file reads and every reference names a row");
		SIMTEST_CHECK(R.Components.size() == 65 && R.Faults.size() == 73 && R.Outputs.size() == 36, "65 components, 73 faults, 36 output keys (workbook v1.2)");
		size_t Core = 0;
		for (const auto& KV : R.Faults) Core += KV.second.bCore ? 1 : 0;
		SIMTEST_CHECK(Core == 38, "38 Core faults on, the 35 Extension ones off");
		const DeadIronV3::Fault* F1 = R.FindFault("F001");
		SIMTEST_CHECK(F1 && F1->Output == "CrankTorque" && F1->Value == 0.55 && F1->bCore && F1->Gate == DeadIronV3::EGate::Always, "F001 a flat battery: CrankTorque 0.55, always");
		const DeadIronV3::Fault* F21 = R.FindFault("F021");
		SIMTEST_CHECK(F21 && F21->Gate == DeadIronV3::EGate::Cold, "F021 a dirty flame heater filter: cold only");
		SIMTEST_CHECK(R.Outputs.count("ExhaustLeak") && R.Outputs.at("ExhaustLeak").bMax && R.Outputs.at("ExhaustLeak").Healthy == 0, "ExhaustLeak is a MAX key, healthy at 0");
		SIMTEST_CHECK(R.Cases.size() == 15 && R.Cases.count("D15") && R.Cases.at("D15").Faults.empty(), "the 15 diagnostic cases, D15 the healthy control");
		SIMTEST_CHECK(R.Wrecks.size() == 15 && R.Wrecks.count("W01") && !R.Wrecks.at("W01").Fixed.empty(), "the 15 wreck profiles with their fixed faults");
		SIMTEST_CHECK(!R.OutcomesOf("T001").empty(), "a test has its outcomes");
		for (const auto& KV : R.Faults)
			if (KV.second.bCore) SIMTEST_CHECK(!KV.second.Tests.empty() && !KV.second.Repairs.empty(), ("Core fault " + KV.first + " can be found and put right").c_str());
	}

	SIMTEST_SECTION("A broken research file is refused");
	{
		const std::string Dir = (std::filesystem::temp_directory_path() / "di_v3_bad").string();
		std::filesystem::create_directories(Dir + "/Data/V3/research");
		for (const auto& E : std::filesystem::directory_iterator("Data/V3/research"))
			std::filesystem::copy_file(E.path(), Dir + "/Data/V3/research/" + E.path().filename().string(), std::filesystem::copy_options::overwrite_existing);
		{
			std::ifstream In("Data/V3/research/cases.json");
			std::string T((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
			const size_t At = T.find("\"F001\"");
			if (At != std::string::npos) T.replace(At, 6, "\"F999\"");
			std::ofstream(Dir + "/Data/V3/research/cases.json") << T;
		}
		DeadIronV3::Research R;
		std::vector<std::string> Errs;
		SIMTEST_CHECK(!R.Load(Dir, &Errs), "a case naming a fault that isn't there fails the load");
		bool bNamed = false;
		for (const std::string& E : Errs) bNamed |= E.find("F999") != std::string::npos;
		SIMTEST_CHECK(bNamed, "and the error names it");
		std::filesystem::remove_all(Dir);
	}
	return SimTest::Finish("v3_test");
}
