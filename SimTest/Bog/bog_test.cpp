// Bog (Docs/Ground.md "Deep mud"): every truck in the game driven flat out in low first, diff locked, from firm ground
// into a flat field of bog with the game's deep, worked dig map; how far it gets in a minute, alone and on a hand winch's
// pull; and how fast it goes flat out on firm flat ground.
//
// 19 Dec 2026, the person (0.20.2): "The bogs do seem a little too treacherous - even a 6 wheel drive vehicle should be
// able to make some progress - albeit slow and with help from strategic winching", and "The Colossus is very slow - on the
// flat on a dry road and in top gear flat out I couldn't make 30 mph". Before the fix, at bog 0.95 every truck over 7 t
// stopped dead within 7 m (its sunk tyres dragged twice what they gripped), and the Colossus topped out at 28 mph.
//
//   cmake -S SimTest -B build/simtest && cmake --build build/simtest --config Release
//   ctest --test-dir build/simtest -C Release --output-on-failure -R bog
//   (or build/simtest/Bog/bog_test [kind]   for one kind)
#include <cmath>
#include <cstdio>
#include <string>

#include "simtest.h"
#include "Ground/DigMap.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"

using namespace DeadIronSim;

namespace
{
constexpr double Dt = 1.0 / 240;
constexpr double BogFrom = 8; // m north of where she stands

// Flat; firm where she starts, bog of `Soft` from BogFrom on (north is -z).
struct Field : ITerrain
{
	double Soft = 0.95;
	double Height(double, double) const override { return 0; }
	double Softness(double, double Z) const override { return Z < -BogFrom ? Soft : 0.15; }
	int Surface(double, double) const override { return SurfaceGrass; }
};

void Tick(const TruckSim& Sim, TruckState& t, const ITerrain& G, IDig* Dig)
{
	for (int k = 0; k < 4; k++) Sim.Step(t, Dt, G, Dig);
}

bool Start(const TruckSim& Sim, TruckState& t, const ITerrain& G, IDig* Dig)
{
	t.Master = true;
	for (int i = 0; i < 360 && !t.Engine.Running; i++)
	{
		t.Starter = true;
		Tick(Sim, t, G, Dig);
	}
	t.Starter = false;
	for (int i = 0; i < 60; i++) Tick(Sim, t, G, Dig);
	return t.Engine.Running;
}

// How far into the bog she gets in a minute (m), low first flat out, all wheels driven and locked; Pull (N) drawn
// north at her middle the whole time (a hand winch's wire to a tree ahead).
double IntoBog(const TruckSim& Sim, double Soft, double Pull)
{
	Field G;
	G.Soft = Soft;
	FDigConfig C;
	C.bWork = true;
	C.bDeep = true;
	C.MaxSteps = 600;
	FDigMap Dig(C);
	TruckState t = Sim.NewTruck("t", 0, 0, 0, G);
	if (!Start(Sim, t, G, &Dig)) return -1;
	double Far = 0;
	for (int i = 0; i < 60 * 60; i++)
	{
		t.Handbrake = false;
		t.Range = 0;
		t.FourWD = true;
		t.DiffLock = true;
		t.Gear = 1;
		t.Throttle = 1;
		t.Steer = 0;
		t.Pulls.clear();
		if (Pull > 0) t.Pulls.push_back({V3(0, 0, -Pull), t.Pos + V3(0, 0.5, 0).Rotated(t.Rot)});
		Tick(Sim, t, G, &Dig);
		Far = std::fmax(Far, -t.Pos.z - BogFrom);
	}
	return Far;
}

// Flat out on firm flat ground in high range, up through the box: the most she does (m/s).
double TopSpeed(const VehicleSpec& Spec, const TruckSim& Sim)
{
	Field G;
	G.Soft = 0.15;
	TruckState t = Sim.NewTruck("t", 0, 0, 0, G);
	if (!Start(Sim, t, G, nullptr)) return -1;
	double Top = 0;
	const int Forward = int(Spec.Gearbox.Gears.size()) - 2;
	for (int i = 0; i < 60 * 120; i++)
	{
		t.Handbrake = false;
		t.Range = 1;
		t.FourWD = false;
		if (t.Gear < 1) t.Gear = 1;
		if (t.Engine.Rpm > Spec.Engine.MaxRpm * 0.93 && t.Gear < Forward) t.Gear++;
		t.Throttle = 1;
		t.Steer = 0;
		Tick(Sim, t, G, nullptr);
		Top = std::fmax(Top, t.Speed);
	}
	return Top;
}
} // namespace

int main(int argc, char** argv)
{
	const std::string Only = argc > 1 ? argv[1] : "";
	std::string Err;
	SimWorld World;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), ("the world's numbers load " + Err).c_str());
	int Kinds = 0;
	for (const std::string& Kind : SimTest::KindsOf({"truck"}))
	{
		if (!Only.empty() && Kind != Only) continue;
		const std::string Path = "Data/Sim/Vehicles/" + Kind + ".json";
		if (SimTest::KindStage(Kind) != "in game") continue;
		VehicleSpec Spec;
		if (!VehicleSpec::LoadFile(Path, Spec, &Err)) continue;
		if (Spec.Tracked) continue;
		SIMTEST_SECTION(("The " + Kind + " in bog").c_str());
		Kinds++;
		const TruckSim Sim(Spec, World);
		const bool bSix = Spec.HasRear2;
		const double Wet = IntoBog(Sim, 0.95, 0), Worst = IntoBog(Sim, 1.0, 0), Winched = IntoBog(Sim, 1.0, 30000);
		const double Top = TopSpeed(Spec, Sim);
		std::printf("    %.0f kg %s: bog 0.95 %.1f m, bog 1.0 %.1f m, bog 1.0 on a 30 kN winch %.1f m; top %.0f mph\n", Spec.Mass, bSix ? "6x6" : "4x4", Wet, Worst,
			Winched, Top * 2.237);
		SIMTEST_CHECK(Wet > 15, "in wet bog (0.95) she makes way under her own power: 15 m or more in a minute, flat out in low first");
		if (bSix && Spec.Mass < 12000) SIMTEST_CHECK(Worst > 15, "a 6x6 under 12 t crawls through the worst bog (1.0) too");
		SIMTEST_CHECK(Winched > 25, "and in the worst bog a hand winch's 30 kN pull brings her through (25 m or more in a minute)");
		SIMTEST_CHECK(Top * 2.237 > 30, "flat out on a firm flat road she does more than 30 mph");
		if (Kind == "colossus") SIMTEST_CHECK(Top * 2.237 > 38, "the Colossus, geared up: more than 38 mph");
	}
	SIMTEST_CHECK(Kinds >= 5, "trucks tried");
	return SimTest::Finish("bog_test");
}
