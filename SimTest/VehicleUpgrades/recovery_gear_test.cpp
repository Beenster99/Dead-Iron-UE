// Vehicle upgrades stage V3, recovery gear (Docs/VehicleUpgrades.md "Recovery gear"): every row fits
// somewhere and changes something; a truck's own winch numbers from her upgraded tuning; a heavier winch
// frees a bogged truck her own winch can't; an electric winch winds with her engine stopped and flattens
// her battery; plank mounts carry more planks; a bullbar takes the knock that dents a bare bumper.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "Condition/Condition.h"
#include "Recovery/Recovery.h"
#include "Vehicle/GridTerrain.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "VehicleUpgrades/RecoveryGear.h"
#include "VehicleUpgrades/VehicleUpgrades.h"
#include "Workshop/Glb.h"
#include "Workshop/PartsRegister.h"

using namespace DeadIronVehicleUpgrades;
using DeadIronSim::Json;
using DeadIronSim::V3;

namespace
{
// A kind's tuning with some upgrades on it: her spec, her sim, her recovery numbers.
struct Tuned
{
	DeadIronSim::VehicleSpec Spec;
	std::unique_ptr<DeadIronSim::TruckSim> Sim;
	DeadIronSim::RecoverySpec Rec;
};

bool Tune(const Book& B, const std::string& Kind, const std::vector<std::string>& On, const DeadIronSim::SimWorld& World, Tuned& Out, double Effect = 1.0)
{
	Json J;
	if (!Json::ParseFile("Data/Sim/Vehicles/" + Kind + ".json", J)) return false;
	for (const std::string& Id : On)
	{
		const Upgrade* U = B.Find(Id);
		if (!U || !ApplyEdits(J, *U, Effect)) return false;
	}
	if (!Out.Spec.FromJson(J) || !Out.Rec.FromJson(J)) return false;
	for (const std::string& Id : On)
		if (Effect >= 0.5)
			for (const auto& KV : B.Find(Id)->Kit) Out.Rec.ExtraKit[KV.first] += KV.second;
	Out.Sim = std::make_unique<DeadIronSim::TruckSim>(Out.Spec, World);
	return true;
}

// One truck in a recovery world.
struct Truck
{
	Tuned* T = nullptr;
	DeadIronSim::TruckState S;
	int Slot = -1;
};

void Tick(DeadIronSim::RecoveryWorld& W, std::vector<Truck*>& Ts, const DeadIronSim::ITerrain& G, double Dt)
{
	std::vector<DeadIronSim::Obstacle> Others;
	W.BeginTick(Dt, nullptr);
	for (Truck* O : Ts)
	{
		Others.clear();
		for (Truck* B : Ts)
			if (B != O) B->T->Sim->AsPosts(B->S, Others);
		O->S.Events = 0;
		for (int k = 0; k < 4; k++)
		{
			W.BeforeStep(O->Slot);
			O->T->Sim->Step(O->S, Dt / 4, G, nullptr, Others.empty() ? nullptr : &Others, W.Boards(), W.WinchOf(O->Slot));
		}
	}
	W.EndTick(Dt);
}

// Starts her engine (the master switch, the starter until she runs).
void Start(DeadIronSim::RecoveryWorld& W, std::vector<Truck*>& Ts, const DeadIronSim::ITerrain& G, Truck& T)
{
	T.S.Master = true;
	T.S.Starter = true;
	for (int i = 0; i < 600 && !T.S.Engine.Running; i++) Tick(W, Ts, G, 1.0 / 60);
	T.S.Starter = false;
}

// A truck in the middle of the proving ground's bog (lane A, its softest, z -100 to -112; firm from
// -122), her brakes locked on, winching herself to the tree beyond it (tree-1, z -136) at a fast idle
// for Seconds. Where she got to (her z), and whether her winch's clutch slipped.
double SelfRecover(const Book& B, const DeadIronSim::SimWorld& World, const DeadIronSim::KitTuning& Kit, const DeadIronSim::GridTerrain& G,
	const std::string& Kind, const std::vector<std::string>& On, double Seconds, bool& Slipped)
{
	Tuned A;
	if (!Tune(B, Kind, On, World, A)) return 0;
	DeadIronSim::RecoveryWorld W(Kit, G);
	W.AddAnchor("tree-1", true, 0, -136);
	Truck T;
	T.T = &A;
	T.S = A.Sim->NewTruck("truck-1", 0, -106, 0, G);
	T.Slot = W.AddTruck(&T.S, A.Sim.get(), &A.Rec, true);
	std::vector<Truck*> Ts = {&T};
	T.S.Handbrake = true;
	for (int i = 0; i < 300; i++) Tick(W, Ts, G, 1.0 / 60);
	Start(W, Ts, G, T);
	W.TakeHook(T.Slot, "p1");
	W.CarryHook(T.Slot, "p1", W.Anchors[0].At);
	W.AttachHook(T.Slot, "p1", W.Find("tree-1"));
	T.S.HandThrottle = 0.75;
	T.S.Brake = 1;
	W.Winch(T.Slot)->Lever = 1;
	Slipped = false;
	for (int i = 0; i < int(Seconds * 60); i++)
	{
		Tick(W, Ts, G, 1.0 / 60);
		Slipped = Slipped || W.Winch(T.Slot)->Slipping;
	}
	return T.S.Pos.z;
}
} // namespace

int main()
{
	std::string Err;
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());
	DeadIronSim::SimWorld World;
	SIMTEST_CHECK(DeadIronSim::SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");
	DeadIronSim::GridTerrain Ground;
	SIMTEST_CHECK(Ground.Load("SimTest/Vehicle/data/proving", &Err), "proving ground loads");
	DeadIronSim::KitTuning Kit;
	SIMTEST_CHECK(DeadIronSim::KitTuning::LoadFile("Data/Sim/Recovery/kit.json", Kit, &Err), "the kit's numbers load");

	std::vector<const Upgrade*> Gear;
	for (const Upgrade& U : B.List)
		if (U.Family == "recovery") Gear.push_back(&U);
	SIMTEST_CHECK(Gear.size() >= 12, "a dozen pieces of recovery gear in the list");

	SIMTEST_SECTION("Every piece fits some trucks, changes something, and her numbers take it");
	static const char* Kinds[] = {"ranger", "surveyor", "carrier", "drover", "scout", "wayfarer", "colossus", "thane", "sixty", "boxtrailer"};
	for (const Upgrade* U : Gear)
	{
		SIMTEST_CHECK(!U->Edits.empty() || U->GuardShare > 0 || !U->Kit.empty(), (U->Id + ": changes her numbers, guards her or carries kit (nothing cosmetic)").c_str());
		int On = 0;
		bool bApplies = true;
		for (const char* K : Kinds)
		{
			Points P;
			if (!P.LoadFile(std::string("Data/Vehicles/") + K + "/points.json")) continue;
			DeadIronWorkshop::Register R;
			R.LoadFile(std::string("Data/Vehicles/") + K + "/vehicle.json");
			if (!Fits(*U, K, P, R.Find("engine") != nullptr || std::string(K) == "thane")) continue;
			On++;
			Json J;
			if (Json::ParseFile(std::string("Data/Sim/Vehicles/") + K + ".json", J)) bApplies = bApplies && ApplyEdits(J, *U, 1.0, &Err);
		}
		SIMTEST_CHECK(On >= 1, (U->Id + ": fits at least one kind").c_str());
		SIMTEST_CHECK(bApplies, (U->Id + ": its edits apply to every kind it fits " + Err).c_str());
	}
	for (const char* Id : {"winchUprated", "winchHeavy", "winchElectric", "capstan", "twinWinch"})
		SIMTEST_CHECK(B.Find(Id) && B.Find(Id)->Slot == "winchDrum", (std::string(Id) + ": one winch drum at a time").c_str());
	for (const char* Id : {"ropeSynthetic", "cableLong"})
		SIMTEST_CHECK(B.Find(Id) && B.Find(Id)->Slot == "winchLine", (std::string(Id) + ": one line at a time").c_str());
	{
		Tuned Own, Heavy, Elec, Rope;
		Tune(B, "ranger", {}, World, Own);
		Tune(B, "ranger", {"winchHeavy"}, World, Heavy);
		Tune(B, "ranger", {"winchElectric", "ropeSynthetic"}, World, Elec);
		SIMTEST_NEAR(Heavy.Rec.Winch.Pull, Own.Rec.Winch.Pull * 2, 1e-6, "a Ranger's heavy winch pulls twice her own");
		SIMTEST_NEAR(Heavy.Rec.Winch.MaxCable, Own.Rec.Winch.MaxCable + 10, 1e-9, "with ten metres more cable");
		SIMTEST_CHECK(!Own.Rec.Winch.Electric && Elec.Rec.Winch.Electric, "the electric winch is electric");
		SIMTEST_CHECK(Elec.Rec.Winch.Stiffness < Own.Rec.Winch.Stiffness && Elec.Rec.Winch.MaxCable > Own.Rec.Winch.MaxCable, "synthetic rope: stretchier and longer");
		Tune(B, "ranger", {"winchHeavy"}, World, Rope, 0.5);
		SIMTEST_CHECK(Rope.Rec.Winch.Pull > Own.Rec.Winch.Pull && Rope.Rec.Winch.Pull < Heavy.Rec.Winch.Pull, "a worn one does part of it");
		DeadIronWorkshop::Register R;
		R.LoadFile("Data/Vehicles/scout/vehicle.json");
		Points P;
		P.LoadFile("Data/Vehicles/scout/points.json");
		const FitResult F = Fits(*B.Find("winchHeavy"), "scout", P, true);
		SIMTEST_CHECK(!F && F.Why.find("too heavy for her front bumper") == 0, ("the heavy winch is refused on the Scout: \"" + F.Why + "\"").c_str());
		SIMTEST_CHECK(Fits(*B.Find("capstan"), "scout", P, true) && !Fits(*B.Find("capstan"), "ranger", P, true), "the capstan is the Scout's own");
	}

	SIMTEST_SECTION("A heavier winch frees a bogged truck her own can't");
	{
		// A Drover (17.5 t) in the bog with her brakes locked on: her own winch's clutch slips at its
		// 110 kN and she creeps; the heavy winch (220 kN) drags her out onto firm ground.
		bool SlipOwn = false, SlipHeavy = false;
		const double Own = SelfRecover(B, World, Kit, Ground, "drover", {}, 120, SlipOwn);
		const double Heavy = SelfRecover(B, World, Kit, Ground, "drover", {"winchHeavy"}, 120, SlipHeavy);
		std::printf("       after two minutes: her own winch has her at z %.1f, the heavy one at z %.1f (firm from -122)\n", Own, Heavy);
		SIMTEST_CHECK(SlipOwn && Own > -116, "her own winch slips and leaves her in the bog");
		SIMTEST_CHECK(Heavy < -124, "the heavy winch has her out on firm ground");
	}

	SIMTEST_SECTION("An electric winch winds with her engine stopped, on her battery");
	{
		for (bool Electric : {false, true})
			for (double Charge : {1.0, 0.04})
			{
				Tuned A;
				Tune(B, "ranger", Electric ? std::vector<std::string>{"winchElectric"} : std::vector<std::string>{}, World, A);
				DeadIronSim::RecoveryWorld W(Kit, Ground);
				W.AddAnchor("post-7", false, 6, 46);
				Truck T;
				T.T = &A;
				T.S = A.Sim->NewTruck("truck-1", 6, 70, 0, Ground);
				T.Slot = W.AddTruck(&T.S, A.Sim.get(), &A.Rec, true);
				std::vector<Truck*> Ts = {&T};
				T.S.Systems.Charge = Charge;
				T.S.Handbrake = false;
				for (int i = 0; i < 120; i++) Tick(W, Ts, Ground, 1.0 / 60);
				W.TakeHook(T.Slot, "p1");
				W.CarryHook(T.Slot, "p1", W.Anchors[0].At);
				W.AttachHook(T.Slot, "p1", W.Find("post-7"));
				W.Winch(T.Slot)->Lever = 1;
				const double Z0 = T.S.Pos.z;
				for (int i = 0; i < 60 * 30; i++) Tick(W, Ts, Ground, 1.0 / 60);
				const double Came = Z0 - T.S.Pos.z;
				const std::string What = std::string(Electric ? "electric" : "her own") + (Charge > 0.5 ? ", a good battery" : ", a flat battery");
				std::printf("       %s, engine stopped: she came %.1f m, battery %.0f %%\n", What.c_str(), Came, 100 * T.S.Systems.Charge);
				if (!Electric) SIMTEST_CHECK(Came < 0.2, (What + ": with her engine stopped her own winch doesn't turn").c_str());
				else if (Charge > 0.5)
				{
					SIMTEST_CHECK(Came > 3, (What + ": she winches herself to the post").c_str());
					SIMTEST_CHECK(T.S.Systems.Charge < Charge - 0.01, (What + ": and it draws her battery down").c_str());
					SIMTEST_CHECK(!T.S.Engine.Running, "(her engine never ran)");
				}
				else SIMTEST_CHECK(Came < 0.2, (What + ": nothing to drive it").c_str());
			}
	}

	SIMTEST_SECTION("Plank mounts carry two more planks; a truck's numbers swapped mid-game");
	{
		Tuned Own, Mounts;
		Tune(B, "ranger", {}, World, Own);
		Tune(B, "ranger", {"plankMounts"}, World, Mounts);
		DeadIronSim::RecoveryWorld W(Kit, Ground);
		Truck T;
		T.T = &Own;
		T.S = Own.Sim->NewTruck("truck-1", 6, 70, 0, Ground);
		T.Slot = W.AddTruck(&T.S, Own.Sim.get(), &Own.Rec, true);
		auto Planks = [&]() {
			int N = 0;
			for (const DeadIronSim::KitPiece& K : W.Kit) N += K.On == T.Slot && K.Kind == DeadIronSim::EKit::Plank && K.Health > 0 && K.Place == DeadIronSim::EKitPlace::Stowed;
			return N;
		};
		const int Base = Planks();
		SIMTEST_CHECK(Base == 4, "a Ranger carries her four planks");
		W.Retarget(T.Slot, Mounts.Sim.get(), &Mounts.Rec);
		SIMTEST_CHECK(Planks() == Base + 2 && W.SpecOf(T.Slot) == &Mounts.Rec && W.SimOf(T.Slot) == Mounts.Sim.get(), "the mounts bolted on: six, and she steps with her new numbers");
		W.Retarget(T.Slot, Mounts.Sim.get(), &Mounts.Rec);
		SIMTEST_CHECK(Planks() == Base + 2, "(told again: no more)");
		const int One = W.FindKit("plank-1@truck-1");
		W.Kit[size_t(One)].Health = 0;
		W.Retarget(T.Slot, Mounts.Sim.get(), &Mounts.Rec);
		SIMTEST_CHECK(Planks() == Base + 1, "a broken plank isn't made good by it");
		W.Retarget(T.Slot, Own.Sim.get(), &Own.Rec);
		SIMTEST_CHECK(Planks() == Base - 1 || Planks() == Base, "the mounts off: the extra planks go with them");
		int Hers = 0;
		for (const DeadIronSim::KitPiece& K : W.Kit) Hers += K.On == T.Slot && K.Kind == DeadIronSim::EKit::Plank;
		SIMTEST_CHECK(Hers == Base, "she is back to her four (the broken one among them)");
	}

	SIMTEST_SECTION("A bullbar takes the knock that dents a bare bumper");
	{
		using namespace DeadIronCondition;
		Json J;
		Json::ParseFile("Data/Sim/Vehicles/ranger.json", J);
		Outline O;
		SIMTEST_CHECK(O.Read(J), "her outline reads from her tuning");
		// Driven into a tree at 7 m/s (as the condition test: her bumper's front at -3.4 m).
		struct FTree : DeadIronSim::ITerrain
		{
			std::vector<DeadIronSim::Obstacle> Posts{{0, -4.2, 0.3}};
			double Height(double, double) const override { return 0; }
			double Softness(double, double) const override { return 0; }
			int Surface(double, double) const override { return DeadIronSim::SurfaceGrass; }
			void ObstaclesNear(double, double, double, std::vector<DeadIronSim::Obstacle>& Out) const override { Out = Posts; }
		} Tree;
		std::vector<Knock> Ks;
		SkinMemory M;
		Pose P;
		const V3 Com(0, 1.1, 0);
		P.Pos = V3(0, 1.1, -0.4);
		StepDamage("ranger", P, Com, 7000, Tree, Ks, M);
		P.Pos.z = -0.6;
		P.Vel = V3(0, 0, -7);
		StepDamage("ranger", P, Com, 7000, Tree, Ks, M);
		SIMTEST_CHECK(!Ks.empty(), "the tree knocks her front");
		// Her bumper's shape, from its model.
		DeadIronWorkshop::Register R;
		R.LoadFile("Data/Vehicles/ranger/vehicle.json");
		PartGeom Bumper;
		Bumper.Id = "bumper";
		Bumper.Pivot = R.Find("bumper")->Pivot;
		std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
		SIMTEST_CHECK(DeadIronWorkshop::ReadGlb("Data/Vehicles/ranger/parts/bumper.glb", Prims), "her bumper's model reads");
		for (const auto& Pr : Prims)
		{
			const uint32_t Base = uint32_t(Bumper.Pos.size());
			Bumper.Pos.insert(Bumper.Pos.end(), Pr.Pos.begin(), Pr.Pos.end());
			for (size_t i = 0; i + 2 < Pr.Idx.size(); i += 3)
			{
				for (int k = 0; k < 3; k++) Bumper.Idx.push_back(Base + Pr.Idx[i + size_t(k)]);
				Bumper.Painted.push_back(Pr.Material.rfind("paint", 0) == 0);
			}
		}
		Bumper.Bound();
		double Bare = 0, Behind = 0, Bent = 0;
		const Fitted With = {{"bullbar", 1.0}}, Worn = {{"bullbar", 0.5}};
		bool bWornLess = true;
		for (const Knock& K : Ks)
		{
			PartDent D;
			if (DentOn(K, Bumper, D)) Bare = std::max(Bare, D.Depth);
			const Guarded G = GuardKnock(B, With, O, K.At, K.Into);
			Knock L = K;
			L.Depth = K.Depth * (1 - G.Taken);
			if (L.Depth >= Damage().Least && DentOn(L, Bumper, D)) Behind = std::max(Behind, D.Depth);
			Bent += GuardBend(K.Depth * G.Taken);
			bWornLess = bWornLess && GuardKnock(B, Worn, O, K.At, K.Into).Taken < G.Taken;
		}
		std::printf("       bare bumper dented %.1f cm; behind the bullbar %.1f cm; the bullbar bent %.2f\n", 100 * Bare, 100 * Behind, Bent);
		SIMTEST_CHECK(Bare > 0.02, "without one, the knock dents her bumper");
		SIMTEST_CHECK(Behind <= 0.2 * Bare, "with one, her bumper gets a fifth of it or less");
		SIMTEST_CHECK(Bent > 0, "and the bullbar is bent by it (it wears; the repair tools straighten it)");
		SIMTEST_CHECK(bWornLess, "a worn bullbar takes less");
		SIMTEST_CHECK(GuardKnock(B, With, O, V3(0, 1.0, 3.3), V3(0, 0, -1)).Taken == 0, "a knock at her tail is nothing to do with it");
		// The others' zones.
		const Fitted Under = {{"sumpGuard", 1.0}}, Sides = {{"rockSliders", 1.0}};
		SIMTEST_CHECK(GuardKnock(B, Under, O, V3(0, 0.4, -2.0), V3(0, 1, 0)).Taken > 0.8, "a sump guard takes a knock from below");
		SIMTEST_CHECK(GuardKnock(B, Under, O, V3(0, 2.6, 0), V3(0, -1, 0)).Taken == 0, "not one on her roof");
		SIMTEST_CHECK(GuardKnock(B, Sides, O, V3(-1.15, 0.9, 0.2), V3(1, 0, 0)).Taken > 0.8, "rock sliders take a knock along her sill");
		SIMTEST_CHECK(GuardKnock(B, Sides, O, V3(-1.15, 2.0, 0.2), V3(1, 0, 0)).Taken == 0, "not one on her door's top");
	}
	return SimTest::Finish("recovery_gear_test");
}
