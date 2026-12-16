// Cooling (Sim/Vehicle/Engine.cpp "COOLING"; 0.15.1 playtest, the person: "each vehicle has a tendency to overheat
// too quickly (even the new and healthy vehicles)"). Every kind, healthy, worked as hard as a player works her for
// ten minutes (full throttle, wheels spinning in deep mud; flat out on the road; idling) stays in the gauge's green,
// well under its warning mark; and her cooling faults still overheat her: a thermostat stuck shut or a snapped fan
// belt boils her, her radiator's fins packed solid or two thirds of her coolant gone run her hot.
//
//   build/simtest/Cooling/cooling_test [-v]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "Vehicle/Truck.h"

using namespace DeadIronSim;

namespace
{
const char* const Kinds[] = {"ranger", "surveyor", "carrier", "drover", "scout", "wayfarer", "colossus"};
// The water gauge's warning mark (Data/Dash/dash.json tempWarn): the needle past it reads as running hot.
constexpr double TempWarn = 98;

struct Flat : ITerrain
{
	double Soft = 0.05;
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return Soft; }
	int Surface(double, double) const override { return SurfaceHard; }
};

struct Run
{
	double Hottest = 0, End = 0;
	bool Running = false;
	double BoiledAt = -1; // seconds to her boiling point, -1 never
	double HotAt = -1;    // seconds to the gauge's warning mark, -1 never
	double CoolantEnd = 1;
};

// A truck as the player finds her (Sim/Fix/Faults.cpp DealCondition, every stood-for-years deal): low on coolant
// and oil, both old (FixSpec CoolantStart/OilStart, Faults OilAgeOther).
constexpr double FoundCoolant = 0.7, FoundOil = 0.55, FoundAge = 0.8;

// Minutes of her model at 60 Hz (4 small steps a tick, as the game's), started first.
Run Work(const TruckSim& Sim, const VehicleSpec& Spec, double Minutes, int Gear, double Throttle, double Soft, const char* Fault = nullptr, const char* Part = nullptr, double Coolant = 1, bool bFound = false)
{
	Flat G;
	G.Soft = Soft;
	TruckState t = Sim.NewTruck("t", 0, 0, 0, G);
	if (Fault && Part) t.SetFault(Part, Fault, 1);
	t.Systems.Coolant = Coolant;
	if (bFound)
	{
		t.Systems.Coolant = FoundCoolant;
		t.Systems.OilLevel = FoundOil;
		t.Systems.OilAge = t.Systems.FilterAge = t.Systems.CoolantAge = FoundAge;
	}
	Run R;
	const int Ticks = int(Minutes * 3600);
	for (int i = 0; i < Ticks; i++)
	{
		t.Master = true;
		t.Starter = !t.Engine.Running && i < 240;
		if (i > 300)
		{
			t.Handbrake = Gear == 0;
			t.Gear = Gear;
			t.Range = 1;
			t.Throttle = Throttle;
		}
		for (int k = 0; k < 4; k++) Sim.Step(t, 1.0 / 240, G);
		R.Hottest = std::max(R.Hottest, t.Systems.Temp);
		if (R.BoiledAt < 0 && t.Systems.Temp >= Spec.Cooling.BoilAt) R.BoiledAt = i / 60.0;
		if (R.HotAt < 0 && t.Systems.Temp >= TempWarn) R.HotAt = i / 60.0;
	}
	R.End = t.Systems.Temp;
	R.CoolantEnd = t.Systems.Coolant;
	R.Running = t.Engine.Running;
	return R;
}
} // namespace

int main(int argc, char** argv)
{
	const bool Verbose = argc > 1 && !std::strcmp(argv[1], "-v");
	std::string Err;
	SimWorld World;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), ("the world's numbers load " + Err).c_str());
	for (const char* K : Kinds)
	{
		SIMTEST_SECTION((std::string("Her cooling: ") + K).c_str());
		VehicleSpec Spec;
		if (!SIMTEST_CHECK(VehicleSpec::LoadFile(std::string("Data/Sim/Vehicles/") + K + ".json", Spec, &Err), ("loads " + Err).c_str())) continue;
		TruckSim Sim(Spec, World);
		const std::string P = std::string(K) + ": ";

		// Healthy, worked hard: the hottest she gets in ten minutes of each (a stall counts as not worked: try the
		// next gear down, as a player would).
		double Hottest = 0;
		std::string Where;
		auto Take = [&](const char* What, const Run& R) {
			if (Verbose) std::printf("  %-28s hottest %.1f, ends %.1f%s\n", What, R.Hottest, R.End, R.Running ? "" : " (stalled)");
			if (R.Running && R.Hottest > Hottest) Hottest = R.Hottest, Where = What;
		};
		Take("idling", Work(Sim, Spec, 10, 0, 0, 0.05));
		Take("revved standing", Work(Sim, Spec, 10, 0, 1, 0.05));
		Take("flat out, 2nd, hard ground", Work(Sim, Spec, 10, 2, 1, 0.05));
		Take("flat out, 5th, hard ground", Work(Sim, Spec, 10, 5, 1, 0.05));
		for (int Gear = 1; Gear <= 3; Gear++)
			Take((std::string("flat out, ") + std::to_string(Gear) + ", deep mud").c_str(), Work(Sim, Spec, 10, Gear, 1, 0.9));
		if (Verbose) std::printf("  %s: hottest healthy %.1f C (%s)\n", K, Hottest, Where.c_str());
		SIMTEST_CHECK(Hottest > Spec.Cooling.Thermostat0, (P + "worked, she warms past her thermostat's opening").c_str());
		SIMTEST_CHECK(Hottest < TempWarn - 3, (P + "healthy, worked as hard as she can be for ten minutes, she stays in the green (" + Where + ")").c_str());

		// As found (low, old coolant and oil), worked hard for ten minutes: she may run hot enough to warn and lose
		// some power (the gauge past its mark tells the player to top her up), but her pressure cap holds her water in: she doesn't boil dry
		// and seize on a player who hasn't yet looked under her bonnet (0.17.0 playtest: a found Scout boiled dry).
		{
			double FoundHottest = 0, FoundLeft = 1;
			std::string FoundWhere;
			auto TakeFound = [&](const char* What, const Run& R) {
				if (Verbose) std::printf("  found, %-21s hottest %.1f, coolant left %.2f%s\n", What, R.Hottest, R.CoolantEnd, R.Running ? "" : " (stalled)");
				// (A stall from bogging down doesn't count; one from seizing hot does.)
				if (!R.Running && R.Hottest < Spec.Cooling.Thermostat1) return;
				if (R.Hottest > FoundHottest) FoundHottest = R.Hottest, FoundWhere = What;
				FoundLeft = std::min(FoundLeft, R.CoolantEnd);
			};
			TakeFound("revved standing", Work(Sim, Spec, 10, 0, 1, 0.05, nullptr, nullptr, 1, true));
			TakeFound("flat out, 2nd, hard", Work(Sim, Spec, 10, 2, 1, 0.05, nullptr, nullptr, 1, true));
			TakeFound("flat out, 5th, hard", Work(Sim, Spec, 10, 5, 1, 0.05, nullptr, nullptr, 1, true));
			for (int Gear = 1; Gear <= 3; Gear++)
				TakeFound((std::string("flat out, ") + std::to_string(Gear) + ", deep mud").c_str(), Work(Sim, Spec, 10, Gear, 1, 0.9, nullptr, nullptr, 1, true));
			if (Verbose) std::printf("  %s: found, hottest %.1f C (%s), least coolant left %.2f\n", K, FoundHottest, FoundWhere.c_str(), FoundLeft);
			SIMTEST_CHECK(FoundLeft > FoundCoolant - 0.05, (P + "as found, worked hard for ten minutes, she keeps her water (no boiling dry before she's topped up)").c_str());
			SIMTEST_CHECK(FoundHottest < Spec.Cooling.SeizeAt - 5, (P + "as found, worked hard for ten minutes, she never comes near seizing (" + FoundWhere + ")").c_str());
		}

		// Her cooling's faults still boil her, flogged in deep mud in low gear.
		struct F { const char* Part; const char* Fault; double Coolant; const char* Name; };
		const F Faults[] = {{"thermostat", "shut", 1, "a thermostat stuck shut"}, {"fanBelt", "snapped", 1, "a snapped fan belt"}, {"radiator", "fins", 1, "her radiator's fins packed solid"}, {nullptr, nullptr, 0.35, "two thirds of her coolant gone"}};
		for (const F& Fa : Faults)
		{
			if (Fa.Part && !Spec.HasSlot(Fa.Part)) continue;
			// (Whichever low gear she pulls in deep mud without stalling.)
			Run R;
			for (int Gear = 1; Gear <= 2; Gear++)
			{
				R = Work(Sim, Spec, 10, Gear, 1, 0.9, Fa.Fault, Fa.Part, Fa.Coolant);
				if (R.HotAt >= 0) break;
			}
			if (Verbose) std::printf("  %-34s hot at %.0f s, boils at %.0f s (hottest %.1f)\n", Fa.Name, R.HotAt, R.BoiledAt, R.Hottest);
			// (A thermostat stuck shut or a snapped belt boils any of them. Fins packed solid or a low radiator run
			// the bigger engines hot; the Scout's and Wayfarer's small engines, revving flat out with their fans,
			// only run warmer than a healthy one (as before this retune: the Scout never boiled on packed fins).)
			const bool bBoils = !std::strcmp(Fa.Name, "a thermostat stuck shut") || !std::strcmp(Fa.Name, "a snapped fan belt");
			if (bBoils) SIMTEST_CHECK(R.BoiledAt >= 0, (P + std::string(Fa.Name) + ": worked hard she boils within ten minutes").c_str());
			else if (Spec.Cool.RatedPower > 100000) SIMTEST_CHECK(R.HotAt >= 0, (P + std::string(Fa.Name) + ": worked hard she runs hot (past the gauge's mark) within ten minutes").c_str());
			else SIMTEST_CHECK(R.Hottest > Hottest + 2, (P + std::string(Fa.Name) + ": worked hard she runs warmer than healthy").c_str());
		}
	}
	return SimTest::Finish("cooling_test");
}
