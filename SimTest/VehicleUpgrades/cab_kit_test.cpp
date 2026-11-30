// Vehicle upgrades, plan stage V4: cab, lights and air (Docs/VehicleUpgrades.md). The lamp sets' light on
// the ground against her own headlamps (the night reach, in numbers: spot lamps further, floods wider, the
// roof bar both, work lamps behind her), their load on her batteries with the engine off, the air horns
// louder and lower and only with the compressor, the tyre pressure kit giving a Ranger (who has no such
// control) tyre pressure from her seat, and the cab controls the upgrades add being clicked from her seat.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "simtest.h"
#include "TruckSound/Layers.h"
#include "Vehicle/Cab.h"
#include "Vehicle/GridTerrain.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "VehicleUpgrades/Lamps.h"
#include "VehicleUpgrades/VehicleUpgrades.h"
#include "Workshop/PartsRegister.h"

using namespace DeadIronVehicleUpgrades;
using DeadIronSim::Json;
using DeadIronSim::V3;

namespace
{
const char* Kinds[] = {"ranger", "surveyor", "carrier", "drover", "scout", "wayfarer", "colossus", "thane", "sixty", "boxtrailer"};
const char* V4[] = {"spotLamps", "floodLamps", "roofLampBar", "workLamps", "compressor", "airHorns", "tyrePressureKit"};

V3 Vec(const Json* J) { return J && J->IsArray() ? V3(J->At(0), J->At(1), J->At(2)) : V3(); }

const Json* PartOf(const Json& V, const std::string& Id)
{
	const Json* L = V.Get("parts");
	if (L && L->IsArray())
		for (const Json& P : L->A)
			if (P.Str("id") == Id) return &P;
	return nullptr;
}

// An upgrade's beams on her, as vehicle.json places them.
std::vector<PlacedBeam> BeamsOf(const Json& V, const std::string& Upg)
{
	std::vector<PlacedBeam> Out;
	const Json* P = PartOf(V, "upg_" + Upg);
	const Json* Bs = P ? P->Get("beams") : nullptr;
	if (Bs && Bs->IsArray())
		for (const Json& X : Bs->A)
		{
			Beam B;
			B.At = Vec(X.Get("at"));
			B.Yaw = X.Num("yaw");
			B.Dip = X.Num("dip");
			B.Lumens = X.Num("lumens");
			B.Reach = X.Num("reach");
			B.Inner = X.Num("inner");
			B.Outer = X.Num("outer");
			Out.push_back(Place(B, V3()));
		}
	return Out;
}

// Her own headlamps: from the front of each headlamp's glass (Vehicle/DITruckLamps' rule).
std::vector<PlacedBeam> HeadOf(const Json& V)
{
	std::vector<PlacedBeam> Out;
	for (const char* Id : {"lampL", "lampR"})
		if (const Json* P = PartOf(V, Id))
		{
			const V3 Lo = Vec(P->Get("bounds")->Get("min")), Hi = Vec(P->Get("bounds")->Get("max"));
			Out.push_back(Headlamp(DesignOf(V3((Lo.x + Hi.x) / 2, (Lo.y + Hi.y) / 2, Hi.z + 0.02))));
		}
	return Out;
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
} // namespace

int main()
{
	std::string Err;
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());
	SIMTEST_SECTION("The cab, lights and air upgrades are listed");
	for (const char* Id : V4)
	{
		const Upgrade* U = B.Find(Id);
		SIMTEST_CHECK(U && U->Family == "cab" && B.FamilyOf(*U) && B.FamilyOf(*U)->Stage == "V4", (std::string(Id) + ": listed in the cab, lights and air family (V4)").c_str());
	}

	SIMTEST_SECTION("Lamp sets on the ground at night, against her own headlamps (Ranger)");
	{
		Json V;
		SIMTEST_CHECK(Json::ParseFile("Data/Vehicles/ranger/vehicle.json", V, &Err), "the Ranger's vehicle.json reads");
		const std::vector<PlacedBeam> Head = HeadOf(V);
		SIMTEST_CHECK(Head.size() == 2, "her two headlamps");
		const double Nose = -3.42, Tail = 3.52;   // (her bumper's front and her chassis' end, design frame)
		const double HeadReach = ReachAhead(Head, 0, Nose), HeadW5 = WidthAt(Head, Nose - 5), HeadW10 = WidthAt(Head, Nose - 10);
		std::printf("  %-14s reach %5.1f m ahead, lit %4.1f m wide at 5 m, %4.1f m at 10 m\n", "headlamps", HeadReach, HeadW5, HeadW10);
		SIMTEST_CHECK(HeadReach > 8 && HeadW5 > 1, "her headlamps light the track ahead");
		SIMTEST_CHECK(ReachBehind(Head, 0, Tail) == 0, "and nothing behind her");
		std::map<std::string, double> Reach, W5, W10, Behind;
		for (const char* Id : {"spotLamps", "floodLamps", "roofLampBar", "workLamps"})
		{
			const std::vector<PlacedBeam> Set = BeamsOf(V, Id);
			SIMTEST_CHECK(Set.size() == B.Find(Id)->Beams.size() && !Set.empty(), (std::string(Id) + ": each lamp of the set has its beam on her").c_str());
			std::vector<PlacedBeam> All = Head;
			All.insert(All.end(), Set.begin(), Set.end());
			Reach[Id] = ReachAhead(All, 0, Nose);
			W5[Id] = WidthAt(All, Nose - 5);
			W10[Id] = WidthAt(All, Nose - 10);
			Behind[Id] = ReachBehind(Set, 0, Tail);
			std::printf("  %-14s reach %5.1f m ahead, lit %4.1f m wide at 5 m, %4.1f m at 10 m, %4.1f m behind\n", Id, Reach[Id], W5[Id], W10[Id], Behind[Id]);
		}
		SIMTEST_CHECK(Reach["spotLamps"] > 2.5 * HeadReach, "spot lamps: more than two and a half times as far as her headlamps");
		SIMTEST_CHECK(W5["floodLamps"] > 1.8 * HeadW5, "flood lamps: close in, nearly twice as wide");
		SIMTEST_CHECK(Reach["roofLampBar"] > 2 * HeadReach && W10["roofLampBar"] > 2 * HeadW10, "the roof bar: twice as far and twice as wide at 10 m");
		SIMTEST_CHECK(Behind["workLamps"] > 6 && Reach["workLamps"] == HeadReach, "work lamps: the ground behind her lit, nothing more ahead");
		for (const char* Id : {"spotLamps", "floodLamps", "roofLampBar", "workLamps"})
		{
			DeadIronWorkshop::Register R;
			R.LoadFile("Data/Vehicles/ranger/vehicle.json");
			const DeadIronWorkshop::Place* P = R.Find(std::string("upg_") + Id);
			bool bLens = false;
			for (const auto& S : P ? P->Surfaces : decltype(P->Surfaces)()) bLens = bLens || S.Tag == "lamp_lens";
			SIMTEST_CHECK(bLens, (std::string(Id) + ": its glass is lamp_lens, so it glows when lit").c_str());
		}
	}

	SIMTEST_SECTION("Lamps on her batteries with the engine off");
	{
		using namespace DeadIronSim;
		Json Base;
		SIMTEST_CHECK(Json::ParseFile("Data/Sim/Vehicles/ranger.json", Base, &Err), "the Ranger's tuning reads");
		SimWorld World;
		SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");
		GridTerrain Ground;
		SIMTEST_CHECK(Ground.Load("SimTest/Vehicle/data/proving", &Err), "proving ground loads");
		const VehicleSpec Plain = SpecWith(Base, B, {}), Lit = SpecWith(Base, B, {{"spotLamps", 1.0}, {"roofLampBar", 1.0}, {"workLamps", 1.0}});
		SIMTEST_NEAR(Lit.Lamps.Extra, 1.8, 1e-9, "spot lamps and the roof bar add to her lamps' load");
		SIMTEST_NEAR(Lit.Lamps.Work, 0.5, 1e-9, "work lamps load her work lamps switch");
		auto Drop = [&](const VehicleSpec& S, bool bLights, bool bWork) {
			TruckSim Sim(S, World);
			TruckState T = Sim.NewTruck("t", 90, 100, 0, Ground);
			T.Master = true;
			T.Lights = bLights;
			T.WorkLights = bWork;
			const double C0 = T.Systems.Charge;
			for (int I = 0; I < 60 * 60; ++I) Sim.Step(T, 1.0 / 60, Ground);
			return C0 - T.Systems.Charge;
		};
		const double Dark = Drop(Plain, false, false), Own = Drop(Plain, true, false), All = Drop(Lit, true, true);
		std::printf("  a minute, engine off: %.4f of a charge dark, %.4f her headlamps, %.4f with spots, bar and work lamps\n", Dark, Own, All);
		SIMTEST_CHECK(Own > Dark + 0.003, "her own headlamps run her batteries down with the engine off");
		SIMTEST_NEAR(All - Dark, (Own - Dark) * (1 + 1.8 + 0.5), 0.001, "the lamp upgrades three times as fast again");
		SIMTEST_CHECK((Own - Dark) * 60 * 2 < 0.8, "her headlamps alone take hours, not minutes, to flatten her");
	}

	SIMTEST_SECTION("Air: the compressor, air horns and what needs it");
	{
		using namespace DeadIronSim;
		Json Base;
		Json::ParseFile("Data/Sim/Vehicles/ranger.json", Base);
		const VehicleSpec Plain = SpecWith(Base, B, {}), Air = SpecWith(Base, B, {{"compressor", 1.0}});
		SIMTEST_CHECK(!Plain.HasAir && Air.HasAir, "the compressor gives her air");
		SIMTEST_NEAR(Air.Engine.Friction, Plain.Engine.Friction + 4, 1e-9, "and takes some of her engine's power");
		const VehicleSpec HornsOnly = SpecWith(Base, B, {{"airHorns", 1.0}}), Horns = SpecWith(Base, B, {{"airHorns", 1.0}, {"compressor", 1.0}});
		SIMTEST_CHECK(!HornsOnly.Horn.Air && HornsOnly.Horn.Level == 1, "air horns with no compressor: her own horn still");
		SIMTEST_CHECK(Horns.Horn.Air && Horns.Horn.Level > 2 && Horns.Horn.Pitch < 0.8, "with it: air horns, twice as loud and lower");
		SIMTEST_CHECK(Lacks(B, *B.Find("airHorns"), {{"airHorns", 1.0}}) == "needs an onboard compressor on her to work", "and the hands are told why");
		SIMTEST_CHECK(Lacks(B, *B.Find("airHorns"), {{"airHorns", 1.0}, {"compressor", 1.0}}).empty(), "nothing to say once it is on");
		const Fitted W = Working(B, {{"airHorns", 1.0}, {"compressor", 0.0}});
		SIMTEST_CHECK(W[0].second == 0, "a rusted-through compressor: the horns do nothing either");
		SIMTEST_CHECK(AirHornShare(true, true, true) == 1 && AirHornShare(true, true, false) == 0 && AirHornShare(true, false, true) == 0, "air horns blow while she runs, with her master switch on");
		SIMTEST_CHECK(HornShare(true, true, 0, 25) == 0 && AirHornShare(true, true, true) == 1, "flat batteries don't stop air horns (her own horn dies)");
	}

	SIMTEST_SECTION("Tyre pressure from the seat of a Ranger, who has no such control");
	{
		using namespace DeadIronSim;
		Json Base;
		Json::ParseFile("Data/Sim/Vehicles/ranger.json", Base);
		SimWorld World;
		SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World);
		GridTerrain Ground;
		Ground.Load("SimTest/Vehicle/data/proving");
		const VehicleSpec Plain = SpecWith(Base, B, {}), Kit = SpecWith(Base, B, {{"tyrePressureKit", 1.0}, {"compressor", 1.0}});
		const VehicleSpec NoAir = SpecWith(Base, B, {{"tyrePressureKit", 1.0}}), Worn = SpecWith(Base, B, {{"tyrePressureKit", 0.4}, {"compressor", 1.0}});
		SIMTEST_CHECK(!Plain.Ctis.On, "a bare Ranger has no tyre pressure control");
		SIMTEST_CHECK(Kit.Ctis.On && Kit.Ctis.Floor > 0.2 && Kit.Ctis.Deflate > 0, "the kit (and its compressor) gives her the big trucks' system");
		SIMTEST_CHECK(!NoAir.Ctis.On, "with no compressor it does nothing");
		SIMTEST_CHECK(!Worn.Ctis.On, "worn past half, it stops working");
		auto Let = [&](const VehicleSpec& S) {
			TruckSim Sim(S, World);
			TruckState T = Sim.NewTruck("t", 90, 100, 0, Ground);
			T.CtisLever = -1;   // (the valve at DOWN, from her seat)
			for (int I = 0; I < 60 * 10; ++I) Sim.Step(T, 1.0 / 60, Ground);
			return T.Wheels[0].Pressure;
		};
		const double Before = 1.0, Bare = Let(Plain), Down = Let(Kit);
		std::printf("  ten seconds at DOWN: %.2f of road pressure bare, %.2f with the kit\n", Bare, Down);
		SIMTEST_NEAR(Bare, Before, 1e-9, "bare: nothing happens");
		SIMTEST_CHECK(Down < 0.7 && Down >= Kit.Ctis.Floor - 1e-9, "with the kit her tyres go down, no further than the system lets them");
		Json V;
		Json::ParseFile("Data/Vehicles/ranger/vehicle.json", V);
		const Json* P = PartOf(V, "upg_tyrePressureKit");
		const Json* Cs = P ? P->Get("controls") : nullptr;
		SIMTEST_CHECK(Cs && Cs->IsArray() && Cs->Size() == 1 && Cs->A[0].Str("id") == "ctis", "the kit puts a tyre pressure valve in her cab");
		std::map<std::string, CabSeat> Seats;
		SIMTEST_CHECK(ReadCabsFile("Data/Vehicles/cabs.json", Seats, &Err), "the cabs read");
		CabSeat Seat = Seats["ranger"];
		SIMTEST_CHECK(!Seat.Find("ctis"), "her own cab has no such control");
		if (Cs && Cs->Size() == 1)
		{
			CabControl C;
			C.Id = "ctis";
			C.Label = "Tyre pressure valve";
			C.At = DesignOf(Vec(Cs->A[0].Get("at")));
			C.Reach = Cs->A[0].Num("reach", 0.06);
			Seat.Controls.push_back(C);
			const V3 Look = (C.At - Seat.Eye).Normalized();
			const CabControl* Picked = PickCabControl(Seat, Seat.Eye, Look);
			SIMTEST_CHECK(Picked && Picked->Id == "ctis", "looking at it from her seat picks it");
			SIMTEST_CHECK((C.At - Seat.Eye).Length() < 0.9, "within her driver's reach");
		}
	}

	SIMTEST_SECTION("Every kind: which take them, and why not");
	{
		for (const char* K : Kinds)
		{
			Points P;
			P.LoadFile(std::string("Data/Vehicles/") + K + "/points.json");
			DeadIronWorkshop::Register R;
			R.LoadFile(std::string("Data/Vehicles/") + K + "/vehicle.json");
			const bool bEngine = R.Find("engine") != nullptr || std::string(K) == "thane";
			std::string Line = std::string("  ") + K + ":";
			for (const char* Id : V4)
			{
				const FitResult F = Fits(*B.Find(Id), K, P, bEngine);
				Line += std::string(" ") + Id + (F ? "" : " (" + F.Why + ")");
			}
			std::printf("%s\n", Line.c_str());
		}
		Points Carrier;
		Carrier.LoadFile("Data/Vehicles/carrier/points.json");
		SIMTEST_CHECK(!Fits(*B.Find("tyrePressureKit"), "carrier", Carrier, true), "the Carrier has her own tyre pressure control: the kit isn't for her");
		Points Box;
		Box.LoadFile("Data/Vehicles/boxtrailer/points.json");
		SIMTEST_CHECK(!Fits(*B.Find("spotLamps"), "boxtrailer", Box, false) && Fits(*B.Find("workLamps"), "boxtrailer", Box, false), "a trailer takes work lamps, but no lamps to light the road ahead");
		Points Ranger;
		Ranger.LoadFile("Data/Vehicles/ranger/points.json");
		const Point* Cab = Ranger.Find("cab");
		std::map<std::string, DeadIronSim::CabSeat> Seats;
		DeadIronSim::ReadCabsFile("Data/Vehicles/cabs.json", Seats);
		SIMTEST_CHECK(Cab && (DesignOf(Cab->At) - Seats["ranger"].Eye).Length() < 0.8, "her cab console is in front of her driver, within reach");
		SIMTEST_CHECK(Cab && Cab->At.y > Seats["ranger"].Eye.y, "and above the driver's eye line, out of the way of the road");
	}
	return SimTest::Finish("cab_kit_test");
}
