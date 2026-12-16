// Vehicle upgrades (Sim/VehicleUpgrades, Docs/VehicleUpgrades.md), plan stage V0: every kind's fitting
// points; the tool's vehicle.json places agree with the rules; an upgrade refused where it is too big,
// too heavy, has no point, or would take her over what her engine carries; a truck's numbers changing
// while one is on and changing back when it comes off (and her springs really sitting her up); wear;
// how often a truck arrives with one.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "simtest.h"
#include "Vehicle/GridTerrain.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "VehicleUpgrades/VehicleUpgrades.h"
#include "Workshop/PartsRegister.h"

using namespace DeadIronVehicleUpgrades;
using DeadIronSim::Json;

// (Every kind of vehicle, Data/Vehicles/kinds.json: a new one is checked from its first commit.)
static const std::vector<std::string> KindList = SimTest::KindsOf({"truck", "tracked", "swimmer", "trailer"});

static bool Has(const std::vector<std::string>& L, const std::string& S) { return std::find(L.begin(), L.end(), S) != L.end(); }

int main()
{
	std::string Err;
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());
	SIMTEST_CHECK(!B.List.empty() && B.Find("helperSprings"), "the sample upgrade, helper springs, is in the list");
	SIMTEST_CHECK(B.Tune.ArrivalChance > 0 && B.Tune.ArrivalChance < 0.25, "fewer than one truck in four arrives with an upgrade (the person's answer)");
	for (const Upgrade& U : B.List)
	{
		SIMTEST_CHECK(B.FamilyOf(U) != nullptr, (U.Id + ": its family is listed").c_str());
		// (A guard's work is taking knocks, a mount's carrying kit: Sim/VehicleUpgrades/RecoveryGear.h; a
		// crane's, legs' or counterweight's lifting: Sim/VehicleUpgrades/TruckCrane.h; a gauge's telling her
		// driver what she can't otherwise know: Sim/Dash GaugeScales; a workshop fit-out's a field press and a
		// generator, V5; ballast's its weight, V5; a use is something done at it, the tea stove.)
		SIMTEST_CHECK(!U.Edits.empty() || U.GuardShare > 0 || !U.Kit.empty() || !U.Gauges.empty() || U.bCrane || U.bLegs || U.CraneMoment > 0 || U.Press || U.Ballast
				|| U.Generator || !U.Use.empty(),
			(U.Id + ": it changes something (nothing purely cosmetic)").c_str());
		SIMTEST_CHECK(U.Mass > 0 && U.Price > 0, (U.Id + ": it weighs something and costs something").c_str());
		for (const Edit& E : U.Edits) SIMTEST_CHECK(!Forbidden(E.Path), (U.Id + ": " + E.Path + " is a number an upgrade may change").c_str());
	}

	SIMTEST_SECTION("Every kind's fitting points");
	for (const std::string& Kind : KindList)
	{
		const char* K = Kind.c_str();
		Points P;
		SIMTEST_CHECK(P.LoadFile("Data/Vehicles/" + Kind + "/points.json", &Err), (Kind + ": points.json reads " + Err).c_str());
		SIMTEST_CHECK(P.Kind == Kind && P.List.size() >= 6, (Kind + ": at least six points").c_str());
		bool bSane = true;
		for (const Point& Pt : P.List) bSane = bSane && Pt.StrengthKg > 0 && Pt.Size[0] > 0 && Pt.Size[1] > 0 && Pt.Size[2] > 0 && !Pt.Label.empty();
		SIMTEST_CHECK(bSane, (Kind + ": each point has a size, a strength and a name").c_str());
		SIMTEST_CHECK(!P.OfType("bed").empty() && !P.OfType("under").empty() && !P.OfType("rear").empty(), (Kind + ": a bed or deck, an underside and a chassis rear").c_str());

		// Her allowance: the same rule here and in the tool, written into her register too.
		Json Sim;
		const bool bSim = Json::ParseFile("Data/Sim/Vehicles/" + Kind + ".json", Sim);
		Json V;
		SIMTEST_CHECK(Json::ParseFile("Data/Vehicles/" + Kind + "/vehicle.json", V, &Err), (Kind + ": vehicle.json reads").c_str());
		const double A = Allowance(B.Tune, bSim ? &Sim : nullptr, V.Num("mass"));
		SIMTEST_NEAR(P.AllowanceKg, A, 0.5, (Kind + ": her allowance is her engine's (or a trailer's share of her mass)").c_str());
		DeadIronWorkshop::Register R;
		SIMTEST_CHECK(R.LoadFile("Data/Vehicles/" + Kind + "/vehicle.json"), (Kind + ": her parts register reads").c_str());
		SIMTEST_NEAR(R.UpgradeAllowanceKg, A, 0.5, (Kind + ": her register knows her allowance").c_str());

		// Every upgrade: a place on her exactly where the rules say it fits, at that point.
		bool bHasEngine = R.Find("engine") != nullptr;
		for (const Upgrade& U : B.List)
		{
			const FitResult F = Fits(U, Kind, P, bHasEngine, bSim ? &Sim : nullptr);
			const DeadIronWorkshop::Place* Pl = R.Find(U.PlaceId());
			SIMTEST_CHECK(bool(F) == (Pl != nullptr), (Kind + ": " + U.Id + (F ? " fits and has its place" : " doesn't fit and has no place (" + F.Why + ")")).c_str());
			if (F && Pl)
			{
				SIMTEST_CHECK(Pl->Upgrade == U.Id && Pl->Point == F.At->Id && Pl->bAddon == !U.StandardOn(Kind), (Kind + ": " + U.Id + (U.StandardOn(Kind) ? " is standard" : " is an add-on") + " at her " + F.At->Label).c_str());
				SIMTEST_NEAR(Pl->Mass, U.Mass, 1e-9, (Kind + ": " + U.Id + " weighs what the list says").c_str());
				bool bPaint = false;
				for (const auto& S : Pl->Surfaces) bPaint = bPaint || (S.bPaintable && S.Tag.rfind("paint", 0) == 0);
				// (A tread or chains over her tyres is all rubber or bare steel: nothing on them to paint.)
				SIMTEST_CHECK((bPaint || U.Slot == "tyres" || U.Slot == "chains") && !Pl->Bolts.empty(), (Kind + ": " + U.Id + " has paint slots and bolts").c_str());
				SIMTEST_CHECK(Has(R.GoneAtStart(), Pl->Id) == !U.StandardOn(Kind), (Kind + ": " + U.Id + (U.StandardOn(Kind) ? " is on her as she comes" : " is not on her as she comes")).c_str());
			}
		}
	}

	{
		const Upgrade* L = B.Find("lashingPoints");
		SIMTEST_CHECK(L && L->StandardOn("carrier"), "the Carrier comes with its lashing points (the person, 15 Dec 2026)");
	}

	SIMTEST_SECTION("Refused, with the reason");
	{
		Points Ranger;
		Ranger.LoadFile("Data/Vehicles/ranger/points.json");
		Upgrade Heavy = *B.Find("helperSprings");
		Heavy.Mass = 900;
		FitResult F = Fits(Heavy, "ranger", Ranger, true);
		SIMTEST_CHECK(!F && F.Why.find("too heavy for her rear axle") == 0 && F.Why.find("900 kg") != std::string::npos, ("too heavy: \"" + F.Why + "\"").c_str());
		Upgrade Big = *B.Find("helperSprings");
		Big.Size[0] = 3.0;
		F = Fits(Big, "ranger", Ranger, true);
		SIMTEST_CHECK(!F && F.Why == "too big for her rear axle", ("too big: \"" + F.Why + "\"").c_str());
		Upgrade Home = *B.Find("helperSprings");
		Home.Home = {"carrier"};
		SIMTEST_CHECK(!Fits(Home, "ranger", Ranger, true) && Fits(Home, "ranger", Ranger, true).Why == "only for carrier", "a home upgrade is only for its own trucks");
		Upgrade Driven = *B.Find("helperSprings");
		Driven.Needs = "engine";
		SIMTEST_CHECK(!Fits(Driven, "ranger", Ranger, false), "one that needs an engine is refused on a trailer");
	}

	SIMTEST_SECTION("Fitting and removing (the workshop's rules): any kind's, up to her allowance");
	{
		using namespace DeadIronWorkshop;
		Register R;
		R.LoadFile("Data/Vehicles/ranger/vehicle.json");
		Teardown T;
		T.Start(R, 0.5);
		const std::string Id = "upg_helperSprings";
		SIMTEST_CHECK(T.IsGone(Id), "she comes without it");
		SIMTEST_CHECK(T.CanFit("ranger", "doorL") == ERefusal::NotOff, "(her own door is on)");
		SIMTEST_CHECK(T.CanFit("scout", Id) == ERefusal::None, "one bought for a Scout goes on a Ranger too (trucks cross roles)");
		SIMTEST_CHECK(T.CanFit("scout", "doorL") == ERefusal::WrongKind || T.CanFit("scout", "doorL") == ERefusal::NotOff, "a Scout's door still doesn't");
		const double Before = R.GoneMass(T.Gone);
		SIMTEST_CHECK(T.Fit("scout", Id) == ERefusal::None, "it goes on");
		SIMTEST_NEAR(R.GoneMass(T.Gone), Before - 56, 1e-9, "she is 56 kg heavier");
		SIMTEST_NEAR(R.UpgradeMass(T.Gone), 56, 1e-9, "56 kg of upgrades on her");
		SIMTEST_CHECK(T.BoltsOut(Id) != 0, "loose: its bolts to go in");
		const Place* P = R.Find(Id);
		for (size_t I = 0; I < P->Bolts.size(); ++I) T.TurnBolt(Id, int(I), false, ETool::Spanner);
		SIMTEST_CHECK(T.BoltsOut(Id) == 0, "bolted up with the spanner");
		SIMTEST_CHECK(T.CanTakeOff("spring2") != ERefusal::None, "her spring won't come off with the helper on it");
		for (size_t I = 0; I < P->Bolts.size(); ++I) T.TurnBolt(Id, int(I), true, ETool::Spanner);
		SIMTEST_CHECK(T.TakeOff(Id) == ERefusal::None && T.IsGone(Id), "unbolted, it comes off");

		Register Small = R;
		Small.UpgradeAllowanceKg = 50;
		Teardown S;
		S.Start(Small, 0.5);
		SIMTEST_CHECK(S.CanFit("ranger", Id) == ERefusal::OverAllowance, "refused on a truck whose engine can't carry it");
		SIMTEST_CHECK(std::string(RefusalText(ERefusal::OverAllowance)).find("engine") != std::string::npos, "and the hands say why");

		// One upgrade of a slot at a time (one winch drum, one set of tyres): a second is refused and
		// names the first, until it comes off.
		Register Two = R;
		Place A = *R.Find(Id), Bp = *R.Find(Id);
		A.Id = "upg_slotA", Bp.Id = "upg_slotB";
		A.Upgrade = "slotA", Bp.Upgrade = "slotB";
		A.Slot = Bp.Slot = "drum";
		A.On.clear(), Bp.On.clear();
		Two.Places.push_back(A);
		Two.Places.push_back(Bp);
		Teardown D;
		D.Start(Two, 0.5);
		SIMTEST_CHECK(D.Fit("ranger", "upg_slotA") == ERefusal::None, "the first of a slot goes on");
		std::vector<std::string> Blocking;
		SIMTEST_CHECK(D.CanFit("ranger", "upg_slotB", &Blocking) == ERefusal::SlotTaken && Blocking.size() == 1 && Blocking[0] == "upg_slotA", "a second of the same slot is refused, naming the first");
		SIMTEST_CHECK(std::string(RefusalText(ERefusal::SlotTaken)).find("already") != std::string::npos, "and the hands say why");
		for (size_t I = 0; I < A.Bolts.size(); ++I) D.TurnBolt("upg_slotA", int(I), true, ETool::Spanner);
		SIMTEST_CHECK(D.TakeOff("upg_slotA") == ERefusal::None && D.CanFit("ranger", "upg_slotB") == ERefusal::None, "with the first off, the second goes on");
	}

	SIMTEST_SECTION("Her numbers change while it is on, and change back");
	{
		using namespace DeadIronSim;
		Json Base;
		SIMTEST_CHECK(Json::ParseFile("Data/Sim/Vehicles/ranger.json", Base, &Err), "the Ranger's tuning reads");
		const Upgrade& U = *B.Find("helperSprings");
		Json On = Base, Off = Base, Worn = Base;
		SIMTEST_CHECK(ApplyEdits(On, U, 1.0, &Err), ("the edits apply " + Err).c_str());
		ApplyEdits(Off, U, 0.0);
		ApplyEdits(Worn, U, 0.5);
		VehicleSpec S0, S1, S2, S3;
		S0.FromJson(Base);
		S1.FromJson(On);
		S2.FromJson(Off);
		S3.FromJson(Worn);
		SIMTEST_NEAR(S1.Suspension.Rear.Stiffness, S0.Suspension.Rear.Stiffness * 1.35, 1e-6, "on: her rear springs 35 % stiffer");
		SIMTEST_NEAR(S1.Suspension.Rear.Damping, S0.Suspension.Rear.Damping * 1.25, 1e-6, "and damped 25 % more");
		SIMTEST_NEAR(S1.Suspension.Front.Stiffness, S0.Suspension.Front.Stiffness, 1e-9, "her front springs as they were");
		SIMTEST_NEAR(S2.Suspension.Rear.Stiffness, S0.Suspension.Rear.Stiffness, 1e-9, "off: back to her own");
		SIMTEST_CHECK(S3.Suspension.Rear.Stiffness > S0.Suspension.Rear.Stiffness && S3.Suspension.Rear.Stiffness < S1.Suspension.Rear.Stiffness, "half worn: half the help");
		SIMTEST_CHECK(S1.Com.x == S0.Com.x && S1.Com.y == S0.Com.y && S1.Com.z == S0.Com.z && S1.Mass == S0.Mass, "her centre of mass and mass untouched (her drawing stays on her)");
		Upgrade Bad = U;
		Bad.Edits = {{"com.y", Edit::EOp::Add, 0.2}};
		Json X = Base;
		SIMTEST_CHECK(!ApplyEdits(X, Bad, 1.0, &Err) && Err.find("built") != std::string::npos, "an edit to what she is built as is refused");
		Bad.Edits = {{"suspension.rear.nothing", Edit::EOp::Mul, 2}};
		SIMTEST_CHECK(!ApplyEdits(X, Bad, 1.0), "an edit to a number she hasn't is refused");

		// On the proving ground: the same Ranger with and without, standing still. The stiffer rear
		// springs hold her up: her rear springs longer under her own weight.
		SimWorld World;
		SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");
		GridTerrain Ground;
		SIMTEST_CHECK(Ground.Load("SimTest/Vehicle/data/proving", &Err), "proving ground loads");
		TruckSim Plain(S0, World), Helped(S1, World);
		TruckState A = Plain.NewTruck("a", 90, 100, 0, Ground), Bt = Helped.NewTruck("b", 90, 100, 0, Ground);
		for (int I = 0; I < 240 * 3; ++I)
		{
			Plain.Step(A, 1.0 / 240, Ground);
			Helped.Step(Bt, 1.0 / 240, Ground);
		}
		const double RearA = (A.Wheels[2].Length + A.Wheels[3].Length) / 2, RearB = (Bt.Wheels[2].Length + Bt.Wheels[3].Length) / 2;
		const double FrontA = (A.Wheels[0].Length + A.Wheels[1].Length) / 2;
		SIMTEST_CHECK(RearB > RearA + 0.005, ("with helper springs she sits up at the back (" + std::to_string(RearA) + " m -> " + std::to_string(RearB) + " m)").c_str());
		SIMTEST_CHECK(std::isfinite(FrontA) && A.Wheels.size() == Bt.Wheels.size(), "her state is the same shape with either tuning");
	}

	SIMTEST_SECTION("Wear");
	{
		SIMTEST_NEAR(EffectOf(B.Tune, Wear(0, 0)), 1.0, 1e-9, "a sound one does all it should");
		SIMTEST_NEAR(EffectOf(B.Tune, Wear(0.1, 0.05)), 1.0, 1e-9, "a little rust-through does nothing yet");
		const double Half = EffectOf(B.Tune, Wear(0, 0.575));
		SIMTEST_CHECK(Half > 0.4 && Half < 0.6, "badly bent: about half");
		SIMTEST_NEAR(EffectOf(B.Tune, Wear(1, 0)), 0.0, 1e-9, "rusted through: nothing");
		SIMTEST_CHECK(Signature({{"a", 1.0}, {"b", 0.5}}) == Signature({{"b", 0.5}, {"a", 1.0}}) && Signature({{"a", 1.0}}) != Signature({{"a", 0.95}}), "what is on her is known by a signature, in any order");
	}

	SIMTEST_SECTION("Fewer than one truck in four arrives with one");
	{
		const std::vector<std::string> On = {"helperSprings"};
		int With = 0, NewWith = 0;
		const int N = 20000;
		for (uint32_t Seed = 1; Seed <= uint32_t(N); ++Seed)
		{
			With += Arrival(B, On, 0.8, Seed).empty() ? 0 : 1;
			NewWith += Arrival(B, On, 0.0, Seed).empty() ? 0 : 1;
		}
		const double Share = double(With) / N;
		SIMTEST_CHECK(Share > B.Tune.ArrivalChance - 0.02 && Share < B.Tune.ArrivalChance + 0.02 && Share < 0.25, ("an old truck: " + std::to_string(Share)).c_str());
		SIMTEST_CHECK(NewWith == 0, "a new one never");
		SIMTEST_CHECK(Arrival(B, On, 0.8, 77) == Arrival(B, On, 0.8, 77), "the same truck always the same");
		SIMTEST_CHECK(Arrival(B, {}, 0.8, 77).empty(), "nothing for a kind that takes none");
	}
	return SimTest::Finish("vehicle_upgrades_test");
}
