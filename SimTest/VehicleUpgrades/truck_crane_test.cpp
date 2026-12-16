// Vehicle upgrades stage V5, cranes and lifting (Docs/VehicleUpgrades.md "Cranes and lifting"): every
// crane, boom, set of legs and counterweight goes on the trucks it is for; the tool's crane blocks agree
// with the rows; a Ranger's loading crane lifts her own engine out at three metres with her legs down and
// refuses it without; a counterweight and wear move what it lifts; the Scout and the Wayfarer are too
// small for it; a load at the hook leans her, and her legs down hold her nearly level.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "VehicleUpgrades/TruckCrane.h"
#include "VehicleUpgrades/VehicleUpgrades.h"

using namespace DeadIronVehicleUpgrades;
using DeadIronSim::Json;
using DeadIronSim::V3;

namespace
{
struct Flat : DeadIronSim::ITerrain
{
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return 0; }
	int Surface(double, double) const override { return DeadIronSim::SurfaceGravel; }
};

const Json* PlaceOf(const Json& Vehicle, const std::string& Id)
{
	if (const Json* Ps = Vehicle.Get("parts"))
		for (const Json& P : Ps->A)
			if (P.Str("id") == Id) return &P;
	return nullptr;
}

V3 Vec(const Json* J)
{
	if (!J || !J->IsArray() || J->A.size() < 3) return V3();
	return V3(J->A[0].N, J->A[1].N, J->A[2].N);
}

// Her roll (degrees, + her right side down) from her rotation.
double RollOf(const DeadIronSim::Quat& Q)
{
	const V3 Right = V3(1, 0, 0).Rotated(Q);
	return std::asin(std::max(-1.0, std::min(1.0, -Right.y))) * 180.0 / 3.14159265358979323846;
}

// A Ranger on flat ground, her crane swung to her right side at Reach with LoadKg on its hook (its weight
// pulling her down at the hook), her legs down or not, after she has settled: her roll (degrees).
double Lean(const DeadIronSim::SimWorld& World, const Json& Vehicle, double LoadKg, double Reach, bool bLegs)
{
	DeadIronSim::VehicleSpec Spec;
	if (!DeadIronSim::VehicleSpec::LoadFile("Data/Sim/Vehicles/ranger.json", Spec)) return 1e9;
	DeadIronSim::TruckSim Sim(Spec, World);
	Flat G;
	DeadIronSim::TruckState S = Sim.NewTruck("ranger", 0, 0, 0, G);
	S.Handbrake = true;
	const Json* Crane = PlaceOf(Vehicle, "upg_loadingCrane");
	const Json* Legs = PlaceOf(Vehicle, "upg_stabiliserLegs");
	if (!Crane || !Legs) return 1e9;
	const Json* CB = Crane->Get("crane");
	const Json* LB = Legs->Get("legs");
	if (!CB || !LB) return 1e9;
	LegsSpec L;
	L.Out = LB->Num("out");
	const V3 Com = Spec.Com;
	for (int i = 0; i < 240; i++) Sim.Step(S, 1.0 / 60, G);
	// (her legs run out and let down to the ground under each foot)
	std::vector<V3> Feet;
	std::vector<double> Heads;
	if (bLegs)
		if (const Json* Fs = LB->Get("feet"))
			for (const Json& F : Fs->A)
			{
				// (its jack run down until its pad is on the ground, and pumped 5 mm on: the leg stands from
				// there to her, a prop whose head is where the foot is now)
				Feet.push_back(DesignOf(FootOut(Vec(&F), L, 1.0)) - Com);
				Heads.push_back((Feet.back().Rotated(S.Rot) + S.Pos).y + 0.005);
			}
	const V3 Hook = HookAt(Vec(CB->Get("pivot")), CB->Num("pinHeight"), 90, Reach, 0.5);
	for (int i = 0; i < 600; i++)
	{
		for (int k = 0; k < 4; k++)
		{
			S.Pulls.clear();
			HookLoad(LoadKg, 0, (DesignOf(Hook) - Com).Rotated(S.Rot) + S.Pos, S.Pulls);
			LegForces(Spec, S, Feet, Heads, S.Pulls);
			Sim.Step(S, 1.0 / 240, G);
		}
	}
	return RollOf(S.Rot);
}
} // namespace

int main()
{
	std::string Err;
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());

	// Every role kit: a crane with numbers that make sense, legs, or a counterweight.
	std::vector<const Upgrade*> Role;
	for (const Upgrade& U : B.List)
		if (U.Family == "role" && (U.bCrane || U.bLegs || U.CraneMoment > 0)) Role.push_back(&U);
	SIMTEST_CHECK(Role.size() >= 8, "eight cranes, booms, legs and counterweights in the list (the Surveyor jib gone, 16 Dec 2026)");
	for (const Upgrade* U : Role)
	{
		if (U->bCrane)
		{
			const CraneSpec& C = U->Crane;
			SIMTEST_CHECK(U->Slot == "crane" && U->Needs == "engine", (U->Id + ": one crane at a time, on a truck with an engine").c_str());
			SIMTEST_CHECK(C.ReachMin > 0 && C.ReachMax > C.ReachMin && C.Stages >= 1 && C.Post > 0, (U->Id + ": reach, stages and post").c_str());
			SIMTEST_CHECK(C.MomentKgm > 0 && C.MaxKg > 0 && C.NoLegs > 0 && C.NoLegs <= 1, (U->Id + ": moment, most and share without legs").c_str());
			SIMTEST_CHECK(C.MomentKgm / C.ReachMin >= C.MaxKg * 0.9, (U->Id + ": lifts close to its most close in").c_str());
		}
		if (U->bLegs) SIMTEST_CHECK(U->Slot == "legs" && U->Legs.Share >= 1 && U->Legs.Out > 0 && U->Legs.Drop > 0, (U->Id + ": legs").c_str());
		if (U->CraneMoment > 0) SIMTEST_CHECK(U->CraneMoment > 1 && U->CraneMoment < 2, (U->Id + ": a counterweight's moment").c_str());
	}

	// Each goes on every kind it is for (its home kinds), and the tool's crane block agrees with its row.
	auto Kinds = {"ranger", "scout", "wayfarer", "carrier", "colossus", "drover", "surveyor"};
	for (const char* K : Kinds)
	{
		Points P;
		SIMTEST_CHECK(P.LoadFile(std::string("Data/Vehicles/") + K + "/points.json", &Err), (std::string(K) + " points read").c_str());
		Json V;
		SIMTEST_CHECK(Json::ParseFile(std::string("Data/Vehicles/") + K + "/vehicle.json", V), (std::string(K) + " vehicle.json reads").c_str());
		Json Sim;
		const bool bSim = Json::ParseFile(std::string("Data/Sim/Vehicles/") + K + ".json", Sim);
		for (const Upgrade* U : Role)
		{
			const FitResult F = Fits(*U, K, P, true, bSim ? &Sim : nullptr);
			const bool bHome = std::find(U->Home.begin(), U->Home.end(), K) != U->Home.end();
			if (bHome) SIMTEST_CHECK(bool(F), (U->Id + " goes on its home kind " + K + ": " + F.Why).c_str());
			const Json* Place = PlaceOf(V, U->PlaceId());
			SIMTEST_CHECK(bool(F) == (Place != nullptr), (U->Id + " on " + K + ": a place in her register exactly where it fits").c_str());
			if (!Place || !U->bCrane) continue;
			const Json* CB = Place->Get("crane");
			SIMTEST_CHECK(CB != nullptr, (U->Id + " on " + K + ": its crane block").c_str());
			if (!CB) continue;
			const Json* R = CB->Get("reach");
			SIMTEST_CHECK(R && R->A.size() == 2 && std::fabs(R->A[0].N - U->Crane.ReachMin) < 1e-6 && std::fabs(R->A[1].N - U->Crane.ReachMax) < 1e-6,
				(U->Id + " on " + K + ": the tool's reach is the row's").c_str());
			SIMTEST_CHECK(std::fabs(CB->Num("slew") - U->Crane.Slew) < 1e-6 && int(CB->Num("stages")) == U->Crane.Stages,
				(U->Id + " on " + K + ": the tool's slew and stages are the row's").c_str());
			SIMTEST_CHECK(CB->Num("pinHeight") > 0.5, (U->Id + " on " + K + ": its pin stands above her").c_str());
			const Json* Moving = Place->Get("moving");
			SIMTEST_CHECK(Moving && Moving->A.size() >= size_t(3 + U->Crane.Stages), (U->Id + " on " + K + ": column, boom, stages and head move").c_str());
		}
	}

	// The Drover comes with her own crane (the person, 7 Dec 2026: "the drover crane should work out of the
	// box"): Tools/vehicles/drover_crane.py writes it on her fixtures, as VehicleUpgrades/DITruckCrane reads it.
	for (const char* Folder : {"Data/Vehicles/"})
	{
		Json V;
		SIMTEST_CHECK(Json::ParseFile(std::string(Folder) + "drover/vehicle.json", V), "the Drover's vehicle.json reads");
		const Json* Fx = PlaceOf(V, "fixtures");
		const Json* CB = Fx ? Fx->Get("crane") : nullptr;
		const Json* Own = CB ? CB->Get("own") : nullptr;
		const Json* Moving = Fx ? Fx->Get("moving") : nullptr;
		SIMTEST_CHECK(CB && Own, (std::string(Folder) + "drover: her own crane on her fixtures").c_str());
		// (15 Dec 2026: and its luffing ram, cylinder and rod, with crane.luff.)
		SIMTEST_CHECK(Moving && Moving->A.size() == 6, "her crane's column, boom, stage, head, ram and rod move");
		SIMTEST_CHECK(CB && CB->Get("luff") && CB->Get("remote"), "her crane luffs (crane.luff) and its remote has a holder (crane.remote)");
		if (!CB || !Own) continue;
		Upgrade Row;
		Row.Id = "own";
		Row.bCrane = true;
		const Json* R = CB->Get("reach");
		SIMTEST_CHECK(R && R->A.size() == 2 && R->A[0].N > 1.5 && R->A[1].N > R->A[0].N, "her crane's reach");
		if (!R || R->A.size() != 2) continue;
		Row.Crane.ReachMin = R->A[0].N;
		Row.Crane.ReachMax = R->A[1].N;
		Row.Crane.MomentKgm = Own->Num("momentKgm");
		Row.Crane.MaxKg = Own->Num("maxKg");
		Row.Crane.NoLegs = Own->Num("noLegs", 1.0);
		Row.Crane.Slew = Own->Num("slew");
		SIMTEST_CHECK(Row.Crane.Slew >= 180 && std::fabs(Own->Num("stow") - 180) < 1e-6, "it turns right round, and is stowed folded forward over her bed");
		CraneRig Rig;
		Rig.Crane = &Row;
		Rig.Effect = 1.0;
		// (Behind her at three metres: a Ranger's engine, 560 kg, on her own legs-less.)
		std::printf("  Drover's own crane at 3 m: %.0f kg\n", Rated(Rig, 3.0, false));
		SIMTEST_CHECK(Refuse(Rig, 560, 3.0, false).empty(), "the Drover's own crane lifts an engine at 3 m");
		SIMTEST_CHECK(!Refuse(Rig, 6000, Row.Crane.ReachMax, false).empty(), "and not six tonnes at full reach (the long boom's work)");
	}

	// The Surveyor III's A-frame gantry is its own crane (16 Dec 2026, the person: "allow the gantry to pivot about
	// the hinge and go up and down"): Tools/vehicles/surveyor3_parts.py writes it on its fixed part, the frame
	// (boom) with its two back stays and winch rope as ram/rod pairs (crane.luff.more) that follow it as it tilts.
	{
		Json V;
		SIMTEST_CHECK(Json::ParseFile("Data/Vehicles/surveyor/vehicle.json", V), "the Surveyor's vehicle.json reads");
		const Json* Fx = PlaceOf(V, "fixed");
		const Json* CB = Fx ? Fx->Get("crane") : nullptr;
		const Json* Own = CB ? CB->Get("own") : nullptr;
		const Json* Luff = CB ? CB->Get("luff") : nullptr;
		const Json* More = Luff ? Luff->Get("more") : nullptr;
		const Json* Moving = Fx ? Fx->Get("moving") : nullptr;
		SIMTEST_CHECK(CB && Own && Luff, "surveyor: its A-frame gantry is its own crane, and tilts (crane.luff)");
		SIMTEST_CHECK(More && More->A.size() == 2, "its right-hand stay and its winch rope follow it (two more pairs)");
		SIMTEST_CHECK(Moving && Moving->A.size() == 7, "its frame, its two stays and its rope (a cylinder and a rod each) move");
		if (CB && Own && Luff)
		{
			SIMTEST_CHECK(std::fabs(Own->Num("slew")) < 1e-6, "it does not turn: it tilts on its foot hinges");
			SIMTEST_CHECK(Luff->Num("min") < -10 && Luff->Num("max") > 10, "it tilts down out over the tail and up toward upright");
			Upgrade Row;
			Row.Id = "own";
			Row.bCrane = true;
			const Json* R = CB->Get("reach");
			Row.Crane.ReachMin = R && R->A.size() == 2 ? R->A[0].N : 0.0;
			Row.Crane.ReachMax = R && R->A.size() == 2 ? R->A[1].N : 0.0;
			Row.Crane.MomentKgm = Own->Num("momentKgm");
			Row.Crane.MaxKg = Own->Num("maxKg");
			Row.Crane.NoLegs = Own->Num("noLegs", 1.0);
			CraneRig Rig;
			Rig.Crane = &Row;
			Rig.Effect = 1.0;
			std::printf("  Surveyor's gantry at its head: %.0f kg\n", Rated(Rig, Row.Crane.ReachMin, false));
			SIMTEST_CHECK(Refuse(Rig, 560, Row.Crane.ReachMin, false).empty(), "the Surveyor's gantry lifts an engine at its head");
		}
	}

	// The proof: a Ranger with a loading crane lifts her own engine (560 kg) at three metres with her
	// stabiliser legs down, and refuses it with them up, or with no legs on her at all.
	{
		Points P;
		P.LoadFile("Data/Vehicles/ranger/points.json");
		const Upgrade* Crane = B.Find("loadingCrane");
		SIMTEST_CHECK(Crane && Fits(*Crane, "ranger", P, true), "a loading crane goes on a Ranger");
		SIMTEST_CHECK(Fits(*B.Find("stabiliserLegs"), "ranger", P, true), "stabiliser legs go on a Ranger");
		const Fitted Both = {{"loadingCrane", 1.0}, {"stabiliserLegs", 1.0}};
		const CraneRig R = RigOf(B, Both);
		SIMTEST_CHECK(bool(R) && R.Legs, "her rig: the crane and its legs");
		const double Down = Rated(R, 3.0, true), Up = Rated(R, 3.0, false);
		std::printf("  Ranger loading crane at 3 m: %.0f kg legs down, %.0f kg legs up\n", Down, Up);
		SIMTEST_CHECK(Refuse(R, 560, 3.0, true).empty(), "it lifts her engine at 3 m with her legs down");
		const std::string Why = Refuse(R, 560, 3.0, false);
		std::printf("  legs up: %s\n", Why.c_str());
		SIMTEST_CHECK(!Why.empty() && Why.find("legs") != std::string::npos, "it refuses her engine at 3 m with her legs up, and says so");
		const CraneRig Bare = RigOf(B, {{"loadingCrane", 1.0}});
		SIMTEST_CHECK(!Refuse(Bare, 560, 3.0, true).empty(), "with no legs on her, 'legs down' gives nothing");
		SIMTEST_CHECK(Refuse(Bare, 560, 1.6, false).empty() == (Rated(Bare, 1.6, false) >= 560), "close in, it lifts what its rating says");
		SIMTEST_CHECK(Rated(R, 0.2, true) <= Crane->Crane.MaxKg + 1e-6, "never more than its most");
		SIMTEST_CHECK(ClampReach(Crane->Crane, 9) == Crane->Crane.ReachMax && ClampSlew(Crane->Crane, -400) == -Crane->Crane.Slew, "reach and slew kept to the crane's");

		// A worn crane lifts less; a counterweight more.
		const CraneRig Worn = RigOf(B, {{"loadingCrane", 0.6}, {"stabiliserLegs", 1.0}});
		SIMTEST_CHECK(Rated(Worn, 3.0, true) < Down * 0.7, "a worn crane lifts less");
		const CraneRig Heavy = RigOf(B, {{"loadingCrane", 1.0}, {"stabiliserLegs", 1.0}, {"counterweight", 1.0}});
		SIMTEST_CHECK(Rated(Heavy, 3.5, true) > Rated(R, 3.5, true) * 1.2, "a counterweight lifts a quarter more at reach");

		// Her lean: a 400 kg load swung out to her side at 3 m leans her; her legs down hold her nearly level.
		Json V;
		DeadIronSim::SimWorld World;
		SIMTEST_CHECK(DeadIronSim::SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");
		if (Json::ParseFile("Data/Vehicles/ranger/vehicle.json", V))
		{
			const double Level = Lean(World, V, 0, 3.0, false);
			const double Free = Lean(World, V, 400, 3.0, false);
			const double Held = Lean(World, V, 400, 3.0, true);
			std::printf("  Ranger's roll: %.2f deg empty, %.2f deg with 400 kg at 3 m, %.2f deg with her legs down\n", Level, Free, Held);
			SIMTEST_CHECK(std::fabs(Free - Level) > 0.5, "the load at her side leans her");
			SIMTEST_CHECK(std::fabs(Held - Level) < std::fabs(Free - Level) * 0.5, "her legs down hold her up against it");
		}
	}

	// Too small: the Scout and the Wayfarer have no room on their beds for a loading crane.
	for (const char* K : {"scout", "wayfarer"})
	{
		Points P;
		P.LoadFile(std::string("Data/Vehicles/") + K + "/points.json");
		const FitResult F = Fits(*B.Find("loadingCrane"), K, P, true);
		std::printf("  loading crane on a %s: %s\n", K, F ? "fits" : F.Why.c_str());
		SIMTEST_CHECK(!F, (std::string("a loading crane is refused on a ") + K).c_str());
	}
	return SimTest::Finish("truck_crane_test");
}
