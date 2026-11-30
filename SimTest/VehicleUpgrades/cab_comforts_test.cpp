// Vehicle upgrades, plan stage V4 part 2 (Docs/VehicleUpgrades.md): the tilt, oil temperature and wading
// gauges (their scales, and on every kind that takes them a face on its pod in front of her driver), her
// oil's temperature rising with the work she does, the heater and demister (its switch in her cab, her
// water's heat into her cab, her glass cleared in seconds once she is warm; misting with someone in her on
// a wet night, never more than half), the wireless set's sharper bearing, and the lockers and roof rack's
// recovery kit.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "simtest.h"
#include "Dash/Dash.h"
#include "Vehicle/Cab.h"
#include "Vehicle/GridTerrain.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "VehicleUpgrades/CabMist.h"
#include "VehicleUpgrades/VehicleUpgrades.h"
#include "Workshop/PartsRegister.h"

using namespace DeadIronVehicleUpgrades;
using DeadIronSim::Json;
using DeadIronSim::V3;

namespace
{
const char* Kinds[] = {"ranger", "surveyor", "carrier", "drover", "scout", "wayfarer", "colossus", "thane", "sixty", "boxtrailer"};
const char* Part2[] = {"tiltGauge", "oilTempGauge", "wadeGauge", "heaterDemister", "wirelessSet", "lockers", "roofRack"};
const char* Gauges[] = {"tiltGauge", "oilTempGauge", "wadeGauge"};

V3 Vec(const Json* J) { return J && J->IsArray() ? V3(J->At(0), J->At(1), J->At(2)) : V3(); }

const Json* PartOf(const Json& V, const std::string& Id)
{
	const Json* L = V.Get("parts");
	if (L && L->IsArray())
		for (const Json& P : L->A)
			if (P.Str("id") == Id) return &P;
	return nullptr;
}

DeadIronSim::VehicleSpec SpecWith(const Json& Base, const Book& B, const Fitted& F)
{
	Json J = Base;
	for (const auto& E : Working(B, F))
		if (const Upgrade* U = B.Find(E.first)) ApplyEdits(J, *U, E.second);
	DeadIronSim::VehicleSpec S;
	S.FromJson(J);
	return S;
}

DeadIronSim::GridTerrain Ground;
DeadIronSim::SimWorld World;
const double Dt = 1.0 / 240;

void Tick(const DeadIronSim::TruckSim& Sim, DeadIronSim::TruckState& t)
{
	for (int k = 0; k < 4; k++) Sim.Step(t, Dt, Ground);
}

bool Start(const DeadIronSim::TruckSim& Sim, DeadIronSim::TruckState& t)
{
	t.Master = true;
	t.Stop = false;
	for (int I = 0; I < 6 * 60 && !t.Engine.Running; I++)
	{
		t.Starter = true;
		Tick(Sim, t);
	}
	t.Starter = false;
	for (int i = 0; i < 60; i++) Tick(Sim, t);
	return t.Engine.Running;
}
} // namespace

int main()
{
	std::string Err;
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());
	SIMTEST_CHECK(DeadIronSim::SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");
	SIMTEST_CHECK(Ground.Load("SimTest/Vehicle/data/proving", &Err), "proving ground loads");
	SIMTEST_SECTION("Gauges, heater, wireless, lockers and roof rack are listed in V4");
	for (const char* Id : Part2)
	{
		const Upgrade* U = B.Find(Id);
		SIMTEST_CHECK(U && U->Family == "cab" && B.FamilyOf(*U) && B.FamilyOf(*U)->Stage == "V4", (std::string(Id) + ": listed in the cab, lights and air family (V4)").c_str());
	}

	SIMTEST_SECTION("The gauges' scales");
	{
		using namespace DeadIronDash;
		const DialTuning T;
		SIMTEST_NEAR(Share(Tilt, 0, T), 0.5, 1e-9, "tilt: level reads mid-scale");
		SIMTEST_CHECK(Share(Tilt, 20, T) > 0.7 && Share(Tilt, -20, T) < 0.3, "leaning right swings it right, left swings it left");
		SIMTEST_NEAR(Share(OilTemp, 100, T), 0.5, 1e-9, "oil temperature: 100 C mid-scale (40 .. 160)");
		SIMTEST_NEAR(Share(Wade, 1.0, T), 0.5, 1e-9, "wading: a metre mid-scale (0 .. 2 m)");
		const std::vector<DialScale> S = GaugeScales();
		SIMTEST_CHECK(S.size() == 3 && S[0].Id == Tilt && S[1].Id == OilTemp && S[2].Id == Wade, "three faces painted: tilt, oil temperature, wading");
		EDial Id;
		SIMTEST_CHECK(GaugeOf("tilt", Id) && Id == Tilt && GaugeOf("oilTemp", Id) && Id == OilTemp && GaugeOf("wade", Id) && Id == Wade && !GaugeOf("oil", Id), "each gauge's name");
	}

	SIMTEST_SECTION("Every kind that takes them: a gauge face on its pod in front of her driver");
	{
		std::map<std::string, DeadIronSim::CabSeat> Seats;
		SIMTEST_CHECK(DeadIronSim::ReadCabsFile("Data/Vehicles/cabs.json", Seats, &Err), "the cabs read");
		int Faces = 0;
		bool bAll = true, bFacing = true, bReach = true, bApart = true;
		for (const char* K : Kinds)
		{
			Json V;
			if (!Json::ParseFile(std::string("Data/Vehicles/") + K + "/vehicle.json", V)) continue;
			const auto Seat = Seats.find(K);
			std::vector<V3> Mids;
			for (const char* G : Gauges)
			{
				const Json* P = PartOf(V, std::string("upg_") + G);
				if (!P) continue;   // (a kind that doesn't take it: the "kinds" section says why)
				const Json* Gs = P->Get("gauges");
				if (!Gs || !Gs->IsArray() || Gs->Size() != 1) { bAll = false; std::printf("  %s %s: no gauge on its place\n", K, G); continue; }
				DeadIronDash::EDial Id;
				if (!DeadIronDash::GaugeOf(Gs->A[0].Str("dial"), Id)) bAll = false;
				const V3 Mid = DesignOf(Vec(Gs->A[0].Get("at")));
				Mids.push_back(Mid);
				++Faces;
				if (Seat == Seats.end()) continue;
				const V3 ToEye = Seat->second.Eye - Mid;
				// (Its face looks back along +z, at her driver; he sees it from his seat, within arm's reach.)
				if (ToEye.z <= 0.05 || std::fabs(ToEye.x) > ToEye.z * 2.0) { bFacing = false; std::printf("  %s %s: its face doesn't look at her driver\n", K, G); }
				if (ToEye.Length() > 1.1) { bReach = false; std::printf("  %s %s: %.2f m from her driver's eye\n", K, G, ToEye.Length()); }
			}
			for (size_t i = 0; i < Mids.size(); i++)
				for (size_t j = i + 1; j < Mids.size(); j++)
					if ((Mids[i] - Mids[j]).Length() < 0.045) { bApart = false; std::printf("  %s: two gauge faces overlap\n", K); }
		}
		std::printf("  %d gauge faces placed\n", Faces);
		SIMTEST_CHECK(Faces >= 3 * 7 && bAll, "each gauge on every kind that takes it has its face (and a dial the cab knows)");
		SIMTEST_CHECK(bFacing, "every face looks back at her driver");
		SIMTEST_CHECK(bReach, "and is within his reach");
		SIMTEST_CHECK(bApart, "their faces don't overlap (no fighting faces)");
	}

	SIMTEST_SECTION("Her oil's temperature: her water's at idle, hotter working hard");
	{
		using namespace DeadIronSim;
		Json Base;
		Json::ParseFile("Data/Sim/Vehicles/ranger.json", Base);
		const VehicleSpec Plain = SpecWith(Base, B, {});
		TruckSim Sim(Plain, World);
		auto Run = [&](bool bPull) {
			TruckState t = Sim.NewTruck("t", 90, 140, 0, Ground);
			t.Systems.Temp = t.Systems.OilTemp = 80;
			Start(Sim, t);
			for (int i = 0; i < 120 * 60; i++)
			{
				if (bPull)
				{
					t.Handbrake = false;
					t.Range = 0;
					t.FourWD = true;
					t.Gear = 2;
					t.Throttle = 1;
					t.Brake = 0.6;
					t.Steer = Clamp((90 - t.Pos.x) * 0.6, -1, 1);
				}
				Tick(Sim, t);
			}
			return std::make_pair(t.Systems.Temp, t.Systems.OilTemp);
		};
		const auto Idle = Run(false), Pull = Run(true);
		std::printf("  two minutes idling: water %.1f C, oil %.1f C; pulling hard: water %.1f C, oil %.1f C\n", Idle.first, Idle.second, Pull.first, Pull.second);
		SIMTEST_CHECK(std::fabs(Idle.second - Idle.first) < 6, "idling, her oil sits near her water");
		SIMTEST_CHECK(Pull.second > Pull.first + 8, "pulling hard, her oil runs well above her water");
	}

	SIMTEST_SECTION("The heater: her water's heat into her cab, only on a truck with an engine");
	{
		using namespace DeadIronSim;
		Json Base;
		Json::ParseFile("Data/Sim/Vehicles/ranger.json", Base);
		const VehicleSpec Plain = SpecWith(Base, B, {}), Heated = SpecWith(Base, B, {{"heaterDemister", 1.0}});
		SIMTEST_CHECK(Plain.Cooling.Heater == 0 && Heated.Cooling.Heater > 0, "the heater and demister gives her a heater");
		auto Water = [&](const VehicleSpec& S, bool bOn) {
			TruckSim Sim(S, World);
			TruckState t = Sim.NewTruck("t", 90, 140, 0, Ground);
			t.Systems.Temp = t.Systems.OilTemp = 85;
			Start(Sim, t);
			t.Heater = bOn;
			for (int i = 0; i < 180 * 60; i++) Tick(Sim, t);
			return t.Systems.Temp;
		};
		const double Off = Water(Heated, false), On = Water(Heated, true), Bare = Water(Plain, true);
		std::printf("  three minutes idling from 85 C: heater off %.1f C, on %.1f C (no heater, switch on: %.1f C)\n", Off, On, Bare);
		SIMTEST_CHECK(On < Off - 1, "on, it takes heat out of her water");
		SIMTEST_NEAR(Bare, Off, 1e-9, "with no heater on her the switch does nothing");
		const Upgrade* H = B.Find("heaterDemister");
		SIMTEST_CHECK(H && H->Controls.size() == 1 && H->Controls[0].Id == "heater", "it brings a heater switch to her cab");
	}

	SIMTEST_SECTION("Her glass: misting with her driver in on a wet night, cleared by the demister");
	{
		const MistTuning T;
		MistIn Wet;
		Wet.bOccupied = true;
		Wet.Damp = 1;
		Wet.Cold = 1;
		double M = 0;
		for (int s = 0; s < 60; s++) M = StepMist(M, Wet, T, 1.0);
		const double Minute = M;
		for (int s = 0; s < 1200; s++) M = StepMist(M, Wet, T, 1.0);
		std::printf("  wet night, driver in: %.3f after a minute, %.3f after twenty\n", Minute, M);
		SIMTEST_CHECK(Minute > 0.1 && Minute < T.Most, "it mists over a minute or so");
		SIMTEST_NEAR(M, T.Most, 1e-9, "never more than half: hard to see out of, never blind");
		MistIn Cold = Wet;
		Cold.bDemister = true;
		Cold.WaterTemp = 20;
		double C = M;
		for (int s = 0; s < 30; s++) C = StepMist(C, Cold, T, 1.0);
		SIMTEST_CHECK(C >= M - 1e-9, "the demister on a cold engine blows cold: no help");
		MistIn Warm = Cold;
		Warm.WaterTemp = 80;
		double W = M;
		int Took = 0;
		for (; Took < 60 && W > 0; Took++) W = StepMist(W, Warm, T, 1.0);
		std::printf("  warm demister: clear in %d s\n", Took);
		SIMTEST_CHECK(W == 0 && Took <= 15, "warm, it clears her glass in seconds");
		MistIn Empty = Wet;
		Empty.bOccupied = false;
		double E = M;
		for (int s = 0; s < 60; s++) E = StepMist(E, Empty, T, 1.0);
		SIMTEST_CHECK(E < M && E > 0, "with no one in she clears, slowly");
		MistIn Dry;
		Dry.bOccupied = true;
		double D = 0;
		for (int s = 0; s < 600; s++) D = StepMist(D, Dry, T, 1.0);
		SIMTEST_NEAR(D, 0.0, 1e-9, "a dry day: no mist");
	}

	SIMTEST_SECTION("The wireless set, lockers and roof rack");
	{
		using namespace DeadIronSim;
		Json Base;
		Json::ParseFile("Data/Sim/Vehicles/ranger.json", Base);
		const VehicleSpec Plain = SpecWith(Base, B, {}), Set = SpecWith(Base, B, {{"wirelessSet", 1.0}});
		SIMTEST_CHECK(Plain.RadioBearing == 1 && Set.RadioBearing < 0.5, "the wireless set narrows her bearings on a caller");
		const Upgrade* L = B.Find("lockers");
		const Upgrade* R = B.Find("roofRack");
		SIMTEST_CHECK(L && !L->Kit.empty() && R && !R->Kit.empty(), "the lockers and roof rack each carry recovery kit");
	}

	SIMTEST_SECTION("Every kind: which take them, and why not");
	{
		int Fit = 0;
		for (const char* K : Kinds)
		{
			Points P;
			P.LoadFile(std::string("Data/Vehicles/") + K + "/points.json");
			DeadIronWorkshop::Register R;
			R.LoadFile(std::string("Data/Vehicles/") + K + "/vehicle.json");
			const bool bEngine = R.Find("engine") != nullptr || std::string(K) == "thane";
			std::string Line = std::string("  ") + K + ":";
			for (const char* Id : Part2)
			{
				const FitResult F = Fits(*B.Find(Id), K, P, bEngine);
				Fit += F ? 1 : 0;
				Line += std::string(" ") + Id + (F ? "" : " (" + F.Why + ")");
			}
			std::printf("%s\n", Line.c_str());
		}
		SIMTEST_CHECK(Fit >= 7 * 7, "every powered truck with a cab takes them all");
	}
	return SimTest::Finish("cab_comforts_test");
}
