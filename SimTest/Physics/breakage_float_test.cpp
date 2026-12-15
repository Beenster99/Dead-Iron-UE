// Breakage and floating of loose things (Source/DeadIron/Sim/Physics/Breakage.h and Float.h, Docs/Physics.md)
// against the real data: what a knock does to each kind of thing, and what floats, drifts and sinks.
#include "simtest.h"

#include <cmath>
#include <cstdio>
#include <string>

#include "Kit/Items.h"
#include "Physics/Breakage.h"
#include "Physics/Float.h"
#include "Physics/PhysicsData.h"
#include "Vehicle/SimJson.h"
#include "Water/Water.h"

using namespace DeadIronPhysics;
using DeadIronSim::V3;

namespace
{
// A flat-bottomed burn 1.2 m deep, surface at 10 m, running east at Current m/s, from x -50 to 50 m.
struct Burn : DeadIronSim::IWater
{
	double Current = 0;
	bool At(double X, double Z, DeadIronSim::WaterHere& Out) const override
	{
		if (X < -50 || X > 50 || Z < -10 || Z > 10) return false;
		Out.Surface = 10.0;
		Out.Depth = 1.2;
		Out.CurrentX = Current;
		Out.CurrentZ = 0;
		return true;
	}
};
} // namespace

int main()
{
	std::string Err;
	SIMTEST_SECTION("Data/Physics/breakage.json");
	DeadIronSim::Json BJ;
	BreakTable B;
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Physics/breakage.json", BJ, &Err) && ReadBreakage(BJ, B, &Err), "breakage.json reads");
	if (!Err.empty()) std::printf("       %s\n", Err.c_str());
	DeadIronSim::Json Mats;
	Table MT;
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Physics/materials.json", Mats) && ReadMaterials(Mats, MT), "materials.json reads");
	for (const BreakClass& C : B.Classes)
		for (const std::string& M : C.Mats) SIMTEST_CHECK(MT.FindMaterial(M) != nullptr, (C.Id + ": its material " + M + " is a material").c_str());
	DeadIronKit::ItemTable Items;
	SIMTEST_CHECK(Items.LoadFile("Data/Kit/items.json", &Err), "items.json reads");
	for (const BreakClass& C : B.Classes)
		for (const std::string& K : C.Kit) SIMTEST_CHECK(Items.Find(K) != nullptr, (C.Id + ": kit " + K + " is a kit item").c_str());

	SIMTEST_SECTION("What a knock does");
	{
		const BreakClass* Lens = B.ClassOf("", "lampL", "glass");
		const BreakClass* Engine = B.ClassOf("", "engine", "steel");
		const BreakClass* Door = B.ClassOf("", "doorL", "steel");
		const BreakClass* Tyre = B.ClassOf("", "wheel2", "rubber");
		const BreakClass* Can = B.ClassOf("jerry", "", "steel");
		const BreakClass* Battery = B.ClassOf("batteries", "", "plastic");
		const BreakClass* Spanner = B.ClassOf("spanner", "", "steel");
		SIMTEST_CHECK(Lens && Lens->Id == "glass" && Engine && Engine->Id == "cast" && Door && Door->Id == "steel", "a lamp is glass, an engine cast, a door steel");
		SIMTEST_CHECK(Can && Can->Id == "can" && Battery && Battery->Id == "battery" && Spanner && Spanner->Id == "steel", "a jerry can, a battery, a spanner (by its steel)");
		SIMTEST_CHECK(Tyre && Judge(B, Tyre, 12.0, "wheel2").What == EBreak::None, "a wheel bounces: nothing breaks");
		// Sliding about on a bed or being put down: nothing.
		for (const BreakClass& C : B.Classes) SIMTEST_CHECK(Judge(B, &C, 2.0).What == EBreak::None, (C.Id + ": a 2 m/s knock (a 20 cm drop) does nothing").c_str());
		std::printf("       a lens smashes from %.1f m, a door dents from %.1f m, an engine cracks from %.1f m, a can splits from %.1f m\n", DropFor(Lens->Shatter), DropFor(Door->Dent),
			DropFor(Engine->Crack), DropFor(Can->Split));
		SIMTEST_CHECK(Judge(B, Lens, DropSpeed(0.3)).What == EBreak::None && Judge(B, Lens, DropSpeed(0.8)).What == EBreak::Shatter, "a lens: dropped 30 cm it's fine, 80 cm onto concrete it smashes");
		const BreakResult D = Judge(B, Door, DropSpeed(2.0), "doorL");
		SIMTEST_CHECK(D.What == EBreak::Dent && D.Depth > 0.005 && D.Depth <= B.DentMost && D.Radius >= B.DentRadiusLo, "a door dropped 2 m dents");
		SIMTEST_CHECK(Judge(B, Door, DropSpeed(0.6)).What == EBreak::None, "a door put down hard doesn't");
		const BreakResult E = Judge(B, Engine, DropSpeed(3.0), "engine");
		SIMTEST_CHECK(E.What == EBreak::Crack && E.Fault == "leak" && E.Wear > 0 && E.Depth > 0, "an engine dropped 3 m off a bed: its casing cracks (an oil leak the board finds), dented where it hit");
		const BreakResult G = Judge(B, Engine, DropSpeed(3.0), "gearbox");
		SIMTEST_CHECK(Judge(B, B.ClassOf("", "gearbox", "steel"), DropSpeed(3.0), "gearbox").What == EBreak::Crack && G.Wear > 0, "a gearbox cracks too: worn, no leak fault of its own");
		const BreakResult Bt = Judge(B, Battery, DropSpeed(1.5));
		SIMTEST_CHECK(Bt.What == EBreak::Crack && Bt.ChargeLost > 0 && Bt.ChargeLost <= 1, "a battery dropped 1.5 m: a cracked case, charge lost");
		SIMTEST_CHECK(Judge(B, Can, DropSpeed(1.5)).What == EBreak::None, "a jerry can off the tailgate is fine (they're made for it)");
		const BreakResult Sp = Judge(B, Can, DropSpeed(4.0));
		SIMTEST_CHECK(Sp.What == EBreak::Split && Sp.LeakPerSec > 0, "thrown off a moving truck its seam splits and it runs out");
		SIMTEST_CHECK(DeltaVOf(230 * 6.0, 230) == 6.0, "a knock's strength: the impulse over the weight");
	}

	SIMTEST_SECTION("Data/Physics/floating.json");
	DeadIronSim::Json FJ;
	FloatTable F;
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Physics/floating.json", FJ, &Err) && ReadFloating(FJ, F, &Err), "floating.json reads");
	for (const Material& M : MT.Materials)
	{
		bool bHas = false;
		for (const auto& KV : F.Densities) bHas = bHas || KV.first == M.Name;
		SIMTEST_CHECK(bHas, ("material " + M.Name + " has a density").c_str());
	}

	SIMTEST_SECTION("What floats, drifts and sinks");
	{
		Burn Still;
		auto Body = [&](double Kg, const std::string& Kit, const std::string& Mat, V3 Box, double Hollow, double Litres) {
			FloatBody Bd;
			Bd.Kg = Kg;
			Bd.Volume = DisplacedVolume(Kg, F.DensityFor(Kit, Mat), Box, Hollow, Litres);
			Bd.Half = Box * 0.5;
			return Bd;
		};
		const DeadIronKit::ItemKind* PlankK = Items.Find("plank");
		const DeadIronKit::ItemKind* JerryK = Items.Find("jerry");
		const DeadIronKit::ItemKind* BattK = Items.Find("batteries");
		SIMTEST_CHECK(PlankK && JerryK && BattK, "plank, jerry can and batteries are kit");
		if (!PlankK || !JerryK || !BattK) return SimTest::Finish("breakage_float_test");
		const FloatBody Plank = Body(PlankK->Kg, "plank", PlankK->Mat, V3(2.4, 0.06, 0.25), 0, 0);
		const FloatBody Empty = Body(JerryK->Kg, "jerry", "steel", V3(0.35, 0.47, 0.16), 0, JerryK->Capacity);
		const FloatBody Full = Body(Items.MassOf(*JerryK, JerryK->Capacity), "jerry", "steel", V3(0.35, 0.47, 0.16), 0, JerryK->Capacity);
		const FloatBody Batt = Body(BattK->Kg, "batteries", BattK->Mat, V3(0.5, 0.25, 0.22), 0, 0);
		const FloatBody Wheel = Body(42, "", "rubber", V3(0.8, 0.8, 0.24), F.HollowOf("wheel3"), 0);
		const FloatBody Engine = Body(230, "", "steel", V3(0.8, 0.7, 0.6), 0, 0);
		std::printf("       under when floating: plank %.0f%%, empty can %.0f%%, full can of diesel %.0f%%, wheel %.0f%%\n", 100 * Plank.Under(F), 100 * Empty.Under(F), 100 * Full.Under(F),
			100 * Wheel.Under(F));
		SIMTEST_CHECK(Plank.Floats(F) && Plank.Under(F) < 0.7, "a plank floats");
		SIMTEST_CHECK(Empty.Floats(F) && Empty.Under(F) < 0.3, "an empty jerry can floats high");
		SIMTEST_CHECK(Full.Floats(F) && Full.Under(F) > 0.8, "a full can of diesel floats, just, very low (as a real one does)");
		SIMTEST_CHECK(Wheel.Floats(F), "a wheel with its tyre floats");
		SIMTEST_CHECK(!Batt.Floats(F) && !Engine.Floats(F), "a battery and an engine sink");

		const FloatRun P = RunFor(F, Plank, Still, V3(0, 10.5, 0), 15.0);
		std::printf("       a plank after 15 s: %.3f m under, moving %.3f m/s\n", P.CentreUnder, P.Vel.y);
		SIMTEST_CHECK(std::fabs(P.Vel.y) < 0.05 && P.CentreUnder > -0.05 && P.CentreUnder < 0.06, "dropped in still water, a plank settles on the surface");
		const FloatRun En = RunFor(F, Engine, Still, V3(0, 10.5, 0), 15.0);
		SIMTEST_CHECK(En.CentreUnder > 0.7, "an engine sinks to the bed");
		Burn Running;
		Running.Current = 1.2;
		const FloatRun Drift = RunFor(F, Empty, Running, V3(-40, 10.3, 0), 20.0);
		std::printf("       in a 1.2 m/s burn for 20 s: an empty can goes %.1f m, an engine %.2f m\n", Drift.Pos.x + 40, RunFor(F, Engine, Running, V3(-40, 10.5, 0), 20.0).Pos.x + 40);
		SIMTEST_CHECK(Drift.Pos.x + 40 > 15 && std::fabs(Drift.Vel.x - 1.2) < 0.3, "an empty can drifts downstream at about the water's speed");
		SIMTEST_CHECK(RunFor(F, Engine, Running, V3(-40, 10.5, 0), 20.0).Pos.x + 40 < 1.0, "an engine stays within a metre of where it went in");
		Burn None;
		const DeadIronPhysics::FloatPush Dry = Forces(F, Plank, None, V3(80, 10, 0), DeadIronSim::Quat(), V3(), V3());
		SIMTEST_CHECK(Dry.Wet == 0 && Dry.Force.LengthSq() == 0, "out of the water, nothing");
		// Tipped on its side and let go, a floating plank's push turns it back flat (a torque that rights it).
		const DeadIronSim::Quat Tip = DeadIronSim::Quat::FromAxisAngle(V3(1, 0, 0), 0.6);
		const DeadIronPhysics::FloatPush T = Forces(F, Plank, Still, V3(0, 10.0, 0), Tip, V3(), V3());
		SIMTEST_CHECK(T.Torque.x < 0, "a tipped plank is turned back flat");
	}
	return SimTest::Finish("breakage_float_test");
}
