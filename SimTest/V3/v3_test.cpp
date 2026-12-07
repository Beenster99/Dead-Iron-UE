// V3 vehicles (Source/DeadIron/Sim/V3, Docs/V3.md): the pilot variants, their line on the shed's board, and the
// A/B baseline (a variant with its layers off drives bit for bit as its base kind).
#include "simtest.h"

#include "Shed/Orders.h"
#include "V3/Pilot.h"
#include "Vehicle/GridTerrain.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"

#include <cmath>
#include <filesystem>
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

	SIMTEST_SECTION("Its line on the shed's board, right after its base kind");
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
		SIMTEST_CHECK(O.size() == Before + All.size(), "one line per variant, never twice");
		size_t At = O.size();
		for (size_t I = 0; I < O.size(); ++I)
			if (O[I].Kind == "surveyor3") At = I;
		SIMTEST_CHECK(At < O.size() && At > 0 && O[At - 1].Kind == "surveyor", "surveyor3 sits right after the Surveyor");
		if (At < O.size())
		{
			SIMTEST_CHECK(O[At].Stands() == "surveyor" && O[At].Variant == "v3" && !O[At].bTrailer && !O[At].bCrane, "it stands as a Surveyor carrying v3");
			SIMTEST_CHECK(O[At].Name == "Carrick Surveyor III" && !O[At].About.empty(), "its own name on the board");
			SIMTEST_CHECK(O[At - 1].Stands() == "surveyor" && O[At - 1].Variant.empty(), "the Surveyor's own line is untouched");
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
	return SimTest::Finish("v3_test");
}
