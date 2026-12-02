// Spark and glow plugs in the truck sim (Docs/SparkPlugs.md): the Scout's petrol four lit by a spark at each
// cylinder's plug (Dead Iron's sim/ignition.ts), its choke, and a diesel's glow plugs for a cold start. Each
// plug is a place of its own (`plug<n>`, `glow<n>`): out (Gone), screwed out (Loosened) or fouled, its
// cylinder doesn't fire. Driven on the proving ground, standing.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include "simtest.h"
#include "Vehicle/EngineModel.h"
#include "Vehicle/GridTerrain.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"

using namespace DeadIronSim;

namespace
{
constexpr double Dt = 1.0 / 240;

struct Rig
{
	VehicleSpec Spec;
	std::unique_ptr<TruckSim> Sim;
	const ITerrain* G = nullptr;
	bool Make(const std::string& Kind, const SimWorld& World, const ITerrain& Ground)
	{
		std::string Err;
		if (!VehicleSpec::LoadFile("Data/Sim/Vehicles/" + Kind + ".json", Spec, &Err)) return false;
		Sim = std::make_unique<TruckSim>(Spec, World);
		G = &Ground;
		return true;
	}
	TruckState Fresh() const
	{
		TruckState t = Sim->NewTruck("plugs", 90, 60, 0, *G);
		t.Engine.Warm = 0;   // stood overnight: cold
		return t;
	}
	void Tick(TruckState& t) const
	{
		for (int k = 0; k < 4; k++) Sim->Step(t, Dt, *G, nullptr, nullptr, nullptr, nullptr, nullptr);
	}
	// Master (her ignition) on, the starter held up to Seconds, let go, a second to settle. True if she runs.
	bool Start(TruckState& t, double Seconds = 6) const
	{
		t.Master = true;
		for (int i = 0; i < int(Seconds * 60) && !t.Engine.Running; i++)
		{
			t.Starter = true;
			Tick(t);
		}
		t.Starter = false;
		for (int i = 0; i < 60; i++) Tick(t);
		return t.Engine.Running;
	}
	void Run(TruckState& t, double Seconds) const
	{
		for (int i = 0; i < int(Seconds * 60); i++) Tick(t);
	}
};
} // namespace

int main()
{
	std::string Err;
	SimWorld World;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");
	GridTerrain Ground;
	SIMTEST_CHECK(Ground.Load("SimTest/Vehicle/data/proving", &Err), "proving ground loads");

	SIMTEST_SECTION("The Scout is a petrol four; every other kind a diesel with glow plugs");
	{
		for (const char* K : {"ranger", "surveyor", "carrier", "drover", "wayfarer", "colossus", "thane"})
		{
			Rig R;
			SIMTEST_CHECK(R.Make(K, World, Ground) && !R.Spec.Engine.Petrol && R.Spec.Engine.Glow.On && R.Spec.HasSlot("glowPlugs"), (std::string(K) + ": a diesel with glow plugs").c_str());
		}
		Rig S;
		SIMTEST_CHECK(S.Make("scout", World, Ground) && S.Spec.Engine.Petrol && !S.Spec.Engine.Glow.On && S.Spec.Engine.Cylinders == 4, "the Scout: a petrol four, no glow plugs");
		SIMTEST_CHECK(S.Spec.HasSlot("plugs") && S.Spec.HasSlot("carburettor") && !S.Spec.HasSlot("injection"), "her slots: plugs and carburettor, no injection pump");
		SIMTEST_CHECK(PlugPlace(2) == "plug2" && GlowPlace(5) == "glow5", "plug places are plug<n>, glow plug places glow<n>");
	}

	Rig S;
	S.Make("scout", World, Ground);
	SIMTEST_SECTION("The Scout's spark: her ignition, her volts, each plug");
	{
		TruckState t = S.Fresh();
		SIMTEST_CHECK(SparkShare(S.Spec, t, 24) == 0, "ignition off: no spark");
		t.Master = true;
		SIMTEST_NEAR(SparkShare(S.Spec, t, 24), 1.0, 1e-12, "ignition on, 24 V: every plug sparks");
		SIMTEST_CHECK(SparkShare(S.Spec, t, 14) == 0, "batteries sagged under the noVolts: none");
		t.Loosened = {"plug1"};
		SIMTEST_NEAR(SparkShare(S.Spec, t, 24), 0.75, 1e-12, "one plug screwed out: three of four");
		SIMTEST_CHECK(!PlugFires(S.Spec, t, 1) && PlugFires(S.Spec, t, 0) && PlugsOpen(S.Spec, t), "its cylinder doesn't fire and she is open");
		t.Loosened.clear();
		t.Gone = {"plug3"};
		SIMTEST_CHECK(!PlugFires(S.Spec, t, 3) && PlugsOpen(S.Spec, t), "a plug out: the same");
		t.Gone.clear();
		t.SetFault("plug0", "fouled", 1);
		t.SetFault("plug2", "fouled", 1);
		SIMTEST_NEAR(SparkShare(S.Spec, t, 24), 0.5, 1e-12, "two plugs fouled: half her cylinders fire");
		SIMTEST_CHECK(!PlugsOpen(S.Spec, t), "fouled is not open");
	}

	SIMTEST_SECTION("The Scout starts on the choke from cold, and not with no spark");
	{
		TruckState t = S.Fresh();
		t.Stop = true;   // the choke out
		SIMTEST_CHECK(ChokeWanted(S.Spec, t) == false && !TooRich(S.Spec, t), "cold with the choke out: as she wants");
		SIMTEST_CHECK(S.Start(t), "cold, choke out: she starts");
		S.Run(t, 10);
		SIMTEST_CHECK(t.Engine.Running && TooRich(S.Spec, t), "warm with the choke still out: too rich");
		t.Stop = false;
		S.Run(t, 3);
		SIMTEST_CHECK(t.Engine.Running && !TooRich(S.Spec, t), "choke in once warm: she runs on");
		t.Master = false;
		S.Run(t, 4);
		SIMTEST_CHECK(!t.Engine.Running, "ignition off: no spark, she stops");

		TruckState c = S.Fresh();
		SIMTEST_CHECK(ChokeWanted(S.Spec, c) && !S.Start(c, 4), "cold with the choke in: too thin, she won't catch");

		TruckState f = S.Fresh();
		f.Stop = true;
		for (int c = 0; c < 4; c++) f.SetFault(PlugPlace(c).c_str(), "fouled", 1);
		SIMTEST_CHECK(!S.Start(f), "every plug fouled: she cranks and never fires");
		for (int c = 0; c < 4; c++) f.TakePart(PlugPlace(c).c_str());   // out, and new ones in their places
		for (int c = 0; c < 4; c++) f.PutPart({PlugPlace(c), 0, {}});
		SIMTEST_CHECK(S.Start(f), "a new set in: she starts");

		TruckState o = S.Fresh();
		o.Stop = true;
		o.Gone = {"plug0", "plug1", "plug2", "plug3"};
		SIMTEST_CHECK(!S.Start(o, 4), "every plug out: nothing fires");
	}

	SIMTEST_SECTION("A part's record travels with it (TakePart, PutPart)");
	{
		TruckState t = S.Fresh();
		t.SetFault("plug1", "fouled", 1);
		const FittedPart Off = t.TakePart("plug1");
		SIMTEST_CHECK(Off.Slot == "plug1" && Off.Faults.size() == 1 && Off.Faults[0].Name == "fouled" && t.FaultIn("plug1", "fouled") == 0, "taken off, the fouled plug carries its fault; her place is clean");
		FittedPart Moved = Off;
		Moved.Slot = "plug3";
		t.PutPart(Moved);
		SIMTEST_CHECK(t.FaultIn("plug3", "fouled") == 1 && t.FaultIn("plug1", "fouled") == 0, "put in another hole, the fault goes with it");
		const FittedPart Own = t.TakePart("plug0");
		SIMTEST_CHECK(Own.Faults.empty() && Own.Wear == t.OwnWear, "her own plug off: her own wear, nothing wrong");
	}

	SIMTEST_SECTION("A diesel's glow plugs: a cold start with them, none without");
	for (const char* K : {"ranger", "wayfarer"})
	{
		Rig R;
		R.Make(K, World, Ground);
		const int N = R.Spec.Engine.Cylinders;
		TruckState t = R.Fresh();
		SIMTEST_CHECK(GlowDead(R.Spec, t) == 0 && !GlowOpen(R.Spec, t), (std::string(K) + ": every glow plug good").c_str());
		SIMTEST_CHECK(R.Start(t), (std::string(K) + ": cold, she starts").c_str());

		TruckState b = R.Fresh();
		for (int c = 0; c < N; c++) b.SetFault(GlowPlace(c).c_str(), "burnt", 1);
		SIMTEST_NEAR(GlowDead(R.Spec, b), 1.0, 1e-12, (std::string(K) + ": every glow plug burnt out").c_str());
		SIMTEST_CHECK(!R.Start(b), (std::string(K) + ": cold with them all burnt out, she won't fire").c_str());
		b.Systems.Ether = 2;   // starting spray in her intake
		SIMTEST_CHECK(R.Start(b), (std::string(K) + ": starting spray gets her going").c_str());

		TruckState o = R.Fresh();
		o.Loosened = {GlowPlace(0)};
		SIMTEST_CHECK(GlowOpen(R.Spec, o) && !GlowSealed(R.Spec, o, 0) && GlowSealed(R.Spec, o, 1), (std::string(K) + ": a glow plug screwed out opens its cylinder only").c_str());
		SIMTEST_CHECK(R.Start(o), (std::string(K) + ": she still starts on the rest").c_str());
	}

	SIMTEST_SECTION("A petrol engine has no glow plugs; a diesel no spark plugs");
	{
		TruckState t = S.Fresh();
		SIMTEST_CHECK(GlowDead(S.Spec, t) == 0 && GlowSealed(S.Spec, t, 0), "the Scout: glow plugs don't come into it");
		Rig R;
		R.Make("ranger", World, Ground);
		TruckState r = R.Fresh();
		r.Master = true;
		SIMTEST_CHECK(SparkShare(R.Spec, r, 24) == 0 && !PlugsOpen(R.Spec, r), "the Ranger: no spark plugs");
	}
	return SimTest::Finish("plugs_test");
}
