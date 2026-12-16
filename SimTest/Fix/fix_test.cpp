// Find, fix and start (Source/DeadIron/Sim/Fix): the yard's three starting faults, each found and put
// right with nothing but the truck, the tools and the senses, then started; the two cranks-but-won't-
// fire faults told apart only at the bleed screw; and the rest of the rules. Run from the repository
// root (ctest does). See Docs/Fix.md.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <string>

#include "Fix/Faults.h"
#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "Kit/Items.h"
#include "Vehicle/EngineModel.h"
#include "Vehicle/Truck.h"
#include "simtest.h"

using namespace DeadIronSim;
using namespace DeadIronFix;

namespace
{
struct Flat : ITerrain
{
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return 0.05; }
	int Surface(double, double) const override { return SurfaceHard; }
};

struct Rig
{
	VehicleSpec Spec;
	SimWorld World;
	FixSpec Fix;
	Flat Ground;
	std::unique_ptr<TruckSim> Sim;
	TruckState T;
	FixState F;
	std::mt19937 Rng{1234};
	uint32_t Seen = 0; // events since the last Run

	bool Load(const char* Kind)
	{
		std::string E;
		const std::string Path = std::string("Data/Sim/Vehicles/") + Kind + ".json";
		if (!VehicleSpec::LoadFile(Path, Spec, &E) || !SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &E))
		{
			std::printf("  can't load %s: %s\n", Kind, E.c_str());
			return false;
		}
		if (!FixSpec::LoadFiles(Path, "Data/Fix/fix.json", Spec, Fix, nullptr, &E))
		{
			std::printf("  can't load fix numbers: %s\n", E.c_str());
			return false;
		}
		Sim = std::make_unique<TruckSim>(Spec, World);
		return true;
	}
	void New(const std::string& Condition)
	{
		T = Sim->NewTruck("truck-1", 0, 0, 0, Ground);
		std::uniform_real_distribution<double> U(0, 1);
		DealCondition(T, F, Fix, Condition, [this, U]() mutable { return U(Rng); });
		// (Settled on her springs first.)
		Run(2);
	}
	// Seconds of her model at 60 Hz, four small steps a tick.
	void Run(double Seconds)
	{
		Seen = 0;
		const int Ticks = int(Seconds * 60 + 0.5);
		for (int k = 0; k < Ticks; k++)
		{
			T.Events = 0;
			for (int s = 0; s < 4; s++) Sim->Step(T, 1.0 / 240, Ground);
			StepFix(Fix, T, F);
			Seen |= T.Events;
		}
	}
	// Turns her over for up to `Seconds` with the starter held; true if she runs. Also the most smoke and revs seen.
	double MaxWhite = 0, MaxRpm = 0;
	bool TryStart(double Seconds)
	{
		T.Master = true;
		T.Stop = false;
		T.Starter = true;
		MaxWhite = MaxRpm = 0;
		uint32_t Ev = 0;
		for (int k = 0; k < int(Seconds * 60); k++)
		{
			Run(1.0 / 60);
			Ev |= Seen;
			MaxWhite = std::max(MaxWhite, ExhaustSmoke(Fix, T).White);
			MaxRpm = std::max(MaxRpm, std::fabs(T.Engine.Rpm));
			if (T.Engine.Running) break;
		}
		T.Starter = false;
		Seen = Ev;
		Run(3); // (and let her settle, or die)
		return T.Engine.Running;
	}
	bool Has(const char* Fault) const
	{
		for (const std::string& Id : FaultsOf(T, F, Fix))
			if (Id == Fault) return true;
		return false;
	}
};
} // namespace

int main()
{
	Rig R;
	if (!SIMTEST_CHECK(R.Load("ranger"), "the Ranger's numbers load")) return SimTest::Finish("fix_test");

	SIMTEST_SECTION("The fault list and the conditions");
	{
		SIMTEST_CHECK(Faults().size() - RunningGearFaults().size() - EngineFaultCount() == 50, "50 faults: Dead Iron's 28, the damp starter, burnt glow plugs, D3L's six oil leaks and the special machines' 14 (and D3's engine faults: engine_chart_test; D4's running gear: gear_faults_test)");
		SIMTEST_CHECK(FaultById("seizedStop") && FaultById("seizedStop")->Needs == 1, "the seized stop lever is a quick fix");
		SIMTEST_CHECK(ConditionFits("batteries", R.Spec) && ConditionFits("fuel", R.Spec) && ConditionFits("stop", R.Spec), "the yard's three conditions fit the Ranger");
		SIMTEST_CHECK(!ConditionFits("coil", R.Spec), "a diesel has no coil");
		SIMTEST_CHECK(!ConditionFits("nonsense", R.Spec), "an unknown condition is refused");
		// The conditions a truck is ordered in (Data/Shop/prices.json "vehicles"): a rough runner has stood
		// but nothing stops her; a wreck has stood for years, seized and with air in her line.
		SIMTEST_CHECK(ConditionFits("healthy", R.Spec) && ConditionFits("neglected", R.Spec) && ConditionFits("abandoned", R.Spec), "new, rough runner and wreck fit the Ranger");
		SIMTEST_CHECK(ConditionFaults("neglected").empty() && ConditionFaults("abandoned").size() == 2, "a rough runner has no fault dealt; a wreck has two");
		R.New("healthy");
		SIMTEST_CHECK(R.TryStart(4), "a healthy truck starts");
		SIMTEST_CHECK(FaultsOf(R.T, R.F, R.Fix).empty(), "and has no faults");
	}

	SIMTEST_SECTION("Stood for years (any of the three)");
	{
		R.New("stop");
		SIMTEST_CHECK(CoolantLevel(R.T) < 0.85 && std::fabs(CoolantLevel(R.T) - R.Fix.CoolantStart) < 1e-9, "coolant low at the start (the spec: always; below the neck, 70% since 15 Dec)");
		SIMTEST_NEAR(DipstickMark(R.T), R.Fix.OilStart, 1e-9, "oil on the dipstick at the old level");
		SIMTEST_CHECK(R.T.Stop && R.T.Systems.StopLever > 0.99, "stopped by the knob: the lever over at stop");
		SIMTEST_CHECK(R.T.Engine.Warm == 0, "cold");
		Gauges G = GaugeReadings(R.Fix, R.T, R.F);
		SIMTEST_CHECK(G.Volts == 0 && G.Fuel == 0, "electric dials dead with the master off");
		R.T.Master = true;
		G = GaugeReadings(R.Fix, R.T, R.F);
		SIMTEST_NEAR(G.Fuel, R.Fix.StuckSender, 1e-9, "the fuel gauge's sender is stuck (it reads the same whatever is in her)");
		SIMTEST_CHECK(G.LampOil && G.LampCharge, "oil and charge lamps lit, stopped");
		R.T.Master = false;
		// The water: radiator cap only with the bonnet open.
		SIMTEST_CHECK(!SetCap(R.T, R.F, "radCap", true), "the radiator cap wants the bonnet open");
		R.F.bBonnetOpen = true;
		SIMTEST_CHECK(SetCap(R.T, R.F, "radCap", true), "bonnet open: the cap comes off");
		const double Room = RoomFor(R.Fix, R.T, R.F, "water");
		SIMTEST_NEAR(Room, (1 - R.Fix.CoolantStart) * R.Fix.Tools.Radiator, 1e-9, "room for the water she's short");
		double In = 0;
		for (int i = 0; i < 40; i++) In += Pour(R.Fix, R.T, R.F, "water", R.Fix.Tools.PourWater * 0.5);
		SIMTEST_NEAR(CoolantLevel(R.T), 1, 1e-9, "topped up to the neck");
		SIMTEST_NEAR(In, Room, 1e-9, "and no more went in than there was room for");
		SIMTEST_CHECK(Pour(R.Fix, R.T, R.F, "jerry", 5) == 0, "diesel won't go in with the tank's cap on");
		SIMTEST_CHECK(SetCap(R.T, R.F, "oilCap", true) && Pour(R.Fix, R.T, R.F, "engineOil", 5) > 0, "fresh oil in at the filler");
		SIMTEST_CHECK(DipstickMark(R.T) > R.Fix.OilStart, "and the dipstick shows it");
	}

	SIMTEST_SECTION("Fault 1: flat batteries");
	{
		R.New("batteries");
		SIMTEST_CHECK(R.Has("flatBatteries"), "dealt");
		SIMTEST_CHECK(MultimeterVolts(R.T) < 23.5, "the multimeter across the batteries reads well under 24 V");
		const bool Ran = R.TryStart(8);
		SIMTEST_CHECK(!Ran, "she won't start");
		SIMTEST_CHECK((R.Seen & EvClick) || R.MaxRpm < R.Spec.Engine.Starter.FireRpm, "a click or a slow groan, no proper cranking");
		// The booster pack (the locker open first).
		SIMTEST_CHECK(!SetBooster(R.T, R.F, true), "the booster's leads want the locker open");
		SetCap(R.T, R.F, "locker", true);
		SIMTEST_CHECK(SetBooster(R.T, R.F, true), "the booster's leads on");
		SIMTEST_CHECK(R.TryStart(6), "on the booster she starts");
		// Driven off with the leads on: they pull off.
		R.T.Speed = 3;
		SIMTEST_CHECK(StepFix(R.Fix, R.T, R.F) && !R.F.bBooster && !R.T.Systems.Boost, "driven off, the booster's leads pull off");
		// The charged pair instead (a fresh truck).
		R.New("batteries");
		SetCap(R.T, R.F, "locker", true);
		SIMTEST_CHECK(FitBatteries(R.T, R.F), "the charged pair from the bench fitted");
		SIMTEST_CHECK(MultimeterVolts(R.T) > 25, "the meter reads a full pair");
		SIMTEST_CHECK(!R.Has("flatBatteries"), "fault gone");
		SIMTEST_CHECK(R.TryStart(6), "and she starts");
		// Lifted out with empty hands (to charge on the bench), and put back at its own charge.
		R.New("batteries");
		SetCap(R.T, R.F, "locker", false);
		SIMTEST_CHECK(TakeBatteriesOut(R.T, R.F) < 0, "not out through a shut locker");
		SetCap(R.T, R.F, "locker", true);
		const double Out = TakeBatteriesOut(R.T, R.F);
		SIMTEST_CHECK(Out >= 0 && Out < 0.5 && R.F.bBatteriesOut, "the flat pair lifted out");
		SIMTEST_CHECK(!R.TryStart(4), "no batteries, no start");
		SIMTEST_CHECK(TakeBatteriesOut(R.T, R.F) < 0 && !FitBatteries(R.T, R.F), "an empty locker: nothing to take, no swap");
		SIMTEST_CHECK(PutBatteriesIn(R.T, R.F, 1.0) && !R.F.bBatteriesOut, "a charged pair put in");
		SIMTEST_CHECK(MultimeterVolts(R.T) > 25, "the meter reads it full");
	}

	SIMTEST_SECTION("Fault 2: a dry tank and air in the fuel system");
	int StrokesToBleed = 0;
	{
		R.New("fuel");
		SIMTEST_CHECK(R.Has("emptyTank") && R.Has("airInLine"), "dealt");
		SIMTEST_CHECK(MultimeterVolts(R.T) > 25, "the batteries are fine");
		SIMTEST_CHECK(!R.TryStart(8), "she won't start");
		SIMTEST_CHECK(R.MaxRpm > R.Spec.Engine.Starter.FireRpm, "she cranks strongly");
		SIMTEST_CHECK(R.MaxWhite == 0, "with no smoke at the stack");
		// The bleed screw check.
		R.F.bBonnetOpen = true;
		SIMTEST_CHECK(SetBleed(R.T, R.F, true), "the bleed screw opened with the spanner");
		SIMTEST_CHECK(PrimerStroke(R.Fix, R.T, R.F) == EBleed::Nothing, "pumping the primer: nothing comes (the tank is dry)");
		// Fill from a jerry can.
		SIMTEST_CHECK(SetCap(R.T, R.F, "fuelCap", true), "the tank's filler cap off");
		double In = 0;
		for (int i = 0; i < 16; i++) In += Pour(R.Fix, R.T, R.F, "jerry", R.Fix.Tools.PourJerry * 0.5);
		SIMTEST_NEAR(In, 20, 1e-9, "a jerry can's 20 litres in");
		EBleed Last = EBleed::Nothing;
		bool SawAir = false, SawFroth = false;
		for (StrokesToBleed = 1; StrokesToBleed < 200; StrokesToBleed++)
		{
			Last = PrimerStroke(R.Fix, R.T, R.F);
			SawAir |= Last == EBleed::Air;
			SawFroth |= Last == EBleed::Froth;
			if (Last == EBleed::Fuel) break;
		}
		std::printf("       (bled in %d strokes)\n", StrokesToBleed);
		SIMTEST_CHECK(SawAir && SawFroth && Last == EBleed::Fuel, "the primer gives air, then froth, then solid fuel");
		SIMTEST_CHECK(StrokesToBleed > 5 && StrokesToBleed < 30, "bled in a sensible number of strokes");
		SIMTEST_CHECK(SetBleed(R.T, R.F, false), "the screw shut");
		SIMTEST_CHECK(!R.Has("airInLine") && !R.Has("emptyTank"), "faults gone");
		SIMTEST_CHECK(R.TryStart(8), "she starts");
		SIMTEST_CHECK(R.MaxWhite > 0.2, "a burst of white smoke as she catches");
	}

	SIMTEST_SECTION("Fault 3: a seized stop lever");
	{
		R.New("stop");
		SIMTEST_CHECK(R.Has("seizedStop"), "dealt");
		SIMTEST_CHECK(!R.TryStart(8), "she won't start");
		SIMTEST_CHECK(R.MaxRpm > R.Spec.Engine.Starter.FireRpm && R.MaxWhite == 0, "cranks strongly, no smoke: the same as fault 2 from the cab");
		SIMTEST_CHECK(R.T.Systems.StopLever > 0.99, "the cab's knob pushed in, but the lever on the pump stays at stop");
		R.F.bBonnetOpen = true;
		SetBleed(R.T, R.F, true);
		SIMTEST_CHECK(PrimerStroke(R.Fix, R.T, R.F) == EBleed::Fuel, "the bleed screw gives solid fuel at once: this is the check that tells 2 and 3 apart");
		SetBleed(R.T, R.F, false);
		// Worked dry it barely moves; oiled, it frees.
		for (int i = 0; i < 20; i++) WorkStopLever(R.Fix, R.T, R.F, 1);
		SIMTEST_CHECK(R.T.Systems.StopSeized, "worked dry, it won't free");
		SIMTEST_CHECK(OilStopLever(R.F), "penetrating oil on the lever");
		int Strokes = 0;
		while (R.T.Systems.StopSeized && Strokes < 100)
		{
			WorkStopLever(R.Fix, R.T, R.F, 1);
			Strokes++;
		}
		std::printf("       (freed in %d strokes)\n", Strokes);
		SIMTEST_CHECK(!R.T.Systems.StopSeized && Strokes >= 3 && Strokes <= 12, "oiled and worked by hand, it frees");
		SIMTEST_CHECK(!R.Has("seizedStop"), "fault gone");
		SIMTEST_CHECK(R.TryStart(8), "she starts");
		R.T.Stop = true;
		R.Run(4);
		SIMTEST_CHECK(!R.T.Engine.Running, "and the knob stops her again");
	}

	SIMTEST_SECTION("A bodge: bled in a hurry");
	{
		R.New("rushed");
		SIMTEST_CHECK(R.T.Systems.Primed < R.Spec.FuelSystem.SolidAt, "the primer stopped before solid fuel");
		SIMTEST_CHECK(R.Has("airInLine"), "air left in her line");
	}

	SIMTEST_SECTION("Tyres and the foot pump");
	{
		R.New("tyre");
		SIMTEST_CHECK(R.Has("flatTyre"), "a flat tyre dealt");
		double Secs = 0;
		while (R.T.Wheels[2].Pressure < 1 && Secs < 30)
		{
			Inflate(R.Fix, R.T, 2, 0.1);
			Secs += 0.1;
		}
		SIMTEST_CHECK(!R.Has("flatTyre") && Secs > 5 && Secs < 15, "pumped up with the foot pump in about 9 s");
		SIMTEST_CHECK(!Inflate(R.Fix, R.T, 2, 0.1), "at road pressure the pump does no more");
		// Let down at the valve (the pump's release, right mouse) for soft ground, then back up for the road.
		Secs = 0;
		while (R.T.Wheels[2].Pressure > 0.3 && Secs < 30)
		{
			Deflate(R.Fix, R.T, 2, 0.1);
			Secs += 0.1;
		}
		SIMTEST_CHECK(Secs > 8 && Secs < 15, "let down to 30% in about 12 s");
		SIMTEST_CHECK(R.T.Wheels[0].Pressure == 1 && R.T.Wheels[3].Pressure > 0.99, "only that tyre");
		while (Deflate(R.Fix, R.T, 2, 0.5)) {}
		SIMTEST_CHECK(R.T.Wheels[2].Pressure == 0 && !Deflate(R.Fix, R.T, 2, 0.1), "all the way down to flat, and no further");
		SIMTEST_CHECK(Inflate(R.Fix, R.T, 2, 0.1), "and it pumps back up");
		R.T.SetFault("wheel1", "noTyre", 1);
		SIMTEST_CHECK(!Inflate(R.Fix, R.T, 1, 0.5), "no tyre: nothing to pump up");
		SIMTEST_CHECK(!Deflate(R.Fix, R.T, 1, 0.5), "nor to let down");
	}

	SIMTEST_SECTION("After a ford: a drowned engine, water in the fuel, a damp starter");
	{
		R.New("forded");
		SIMTEST_CHECK(R.Has("drownedEngine") && R.Has("waterInFilter") && R.Has("dampStarter"), "found drowned, with water in her fuel and her starter wet");
		SIMTEST_CHECK(!R.TryStart(3), "she won't start");
		SIMTEST_CHECK(R.MaxRpm < 30, "hydraulically locked: the starter can't turn her");
		// The bonnet open: what can be seen.
		R.F.bBonnetOpen = true;
		SIMTEST_CHECK(StarterDamp(R.T) > 0.5, "beads of water on her starter and dynamo");
		SIMTEST_CHECK(BowlWater(R.T) > 0.5, "a layer of water in the filter's glass bowl");
		// Dry the starter with the dispersant.
		SIMTEST_CHECK(DryStarter(R.Fix, R.T, R.F, 3), "dispersant on the starter");
		SIMTEST_CHECK(StarterDamp(R.T) <= 0, "dried");
		SIMTEST_CHECK(!R.Has("dampStarter"), "the damp starter is put right");
		// Crack the injectors and turn her over: the water blows out.
		SIMTEST_CHECK(SetInjectors(R.Fix, R.T, R.F, true), "the injectors' pipe nuts cracked with the spanner");
		bool SawWater = false, SawAfter = false;
		R.T.Master = true;
		R.T.Stop = false;
		R.T.Starter = true;
		for (int k = 0; k < 12 * 60 && R.T.FaultIn("engine", "water") > 0; k++)
		{
			R.Run(1.0 / 60);
			SawWater |= InjectorSpit(R.Fix, R.T, R.T.Engine.Rpm) == EOut::Water;
		}
		for (int k = 0; k < 30; k++)
		{
			R.Run(1.0 / 60);
			const EOut O = InjectorSpit(R.Fix, R.T, R.T.Engine.Rpm);
			SawAfter |= O == EOut::Fuel || O == EOut::Air;
		}
		SIMTEST_CHECK(!R.T.Engine.Running, "cracked, she turns but can't fire");
		R.T.Starter = false;
		R.Run(2);
		SIMTEST_CHECK(SawWater, "turned over, water spurts from the cracked injectors");
		SIMTEST_CHECK(R.T.FaultIn("engine", "water") <= 0 && SawAfter, "then it's gone: fuel and air come out instead");
		SIMTEST_CHECK(SetInjectors(R.Fix, R.T, R.F, false), "the injectors done up");
		// Drain the bowl: water first, then fuel.
		SIMTEST_CHECK(DrainOut(R.T) == EOut::Nothing, "the tap shut: nothing runs out");
		SIMTEST_CHECK(SetDrain(R.T, R.F, true), "the drain tap opened");
		SIMTEST_CHECK(DrainOut(R.T) == EOut::Water, "water runs out first");
		for (int k = 0; k < 30 * 60 && DrainOut(R.T) == EOut::Water; k++) R.Run(1.0 / 60);
		SIMTEST_CHECK(DrainOut(R.T) == EOut::Fuel, "then fuel");
		SIMTEST_CHECK(SetDrain(R.T, R.F, false), "the tap shut again");
		SIMTEST_CHECK(BowlWater(R.T) <= 0 && !R.Has("waterInFilter"), "the bowl clear");
		// The drain let air in: bleed her.
		SetBleed(R.T, R.F, true);
		EBleed Last = EBleed::Nothing;
		for (int k = 0; k < 40 && Last != EBleed::Fuel; k++) Last = PrimerStroke(R.Fix, R.T, R.F);
		SetBleed(R.T, R.F, false);
		SIMTEST_CHECK(Last == EBleed::Fuel, "bled through to solid fuel");
		SIMTEST_CHECK(R.TryStart(8), "she starts");
		SIMTEST_CHECK(!R.Has("drownedEngine") && !R.Has("waterInFilter") && !R.Has("dampStarter"), "nothing of the ford left");
		// A petrol engine has no injectors to crack; the bonnet shut, nothing can be reached.
		R.F.bBonnetOpen = false;
		SIMTEST_CHECK(!SetInjectors(R.Fix, R.T, R.F, true) && !SetDrain(R.T, R.F, true), "with the bonnet shut, neither the injectors nor the tap");
	}

	SIMTEST_SECTION("A damp starter on its own");
	{
		R.New("damp");
		const double Charge = R.T.Systems.Charge;
		SIMTEST_CHECK(Charge <= 0.7 + 1e-9, "the damp has leaked her batteries down");
		R.TryStart(3);
		const double Weak = R.MaxRpm;
		R.New("damp");
		R.F.bBonnetOpen = true;
		DryStarter(R.Fix, R.T, R.F, 5);
		R.TryStart(1.0);
		SIMTEST_CHECK(R.MaxRpm > Weak * 1.2 || R.T.Engine.Running, "dried, she turns over faster");
	}

	SIMTEST_SECTION("The kit's things");
	{
		DeadIronKit::ItemTable Items;
		std::string E;
		SIMTEST_CHECK(Items.LoadFile("Data/Kit/items.json", &E), "Data/Kit/items.json loads");
		const DeadIronKit::ItemKind* Jerry = Items.Find("jerry");
		const DeadIronKit::ItemKind* Meter = Items.Find("multimeter");
		SIMTEST_CHECK(Jerry && Meter, "the jerry can and the multimeter are in it");
		// An id that has been an Unreal FName may come back in another case ("water" as "Water": the parts
		// book said "nothing to carry it home in" for water, 0.5.2). Still found, and no two ids differ only by case.
		const DeadIronKit::ItemKind* Water = Items.Find("water");
		SIMTEST_CHECK(Water && Items.Find("Water") == Water && Items.Find("WATER") == Water && Items.Find("EngineOil") == Items.Find("engineOil") && !Items.Find("watr"), "a thing of the kit is found whatever the case of its id");
		SIMTEST_CHECK(Water && Water->Name == "Big bottle of water" && Water->Capacity == 10, "water comes as a big 10 litre bottle");
		if (Jerry && Meter)
		{
			SIMTEST_NEAR(Items.MassOf(*Jerry, Jerry->Capacity), 4 + 0.84 * 20, 1e-9, "a full jerry can weighs 20.8 kg");
			SIMTEST_CHECK(Jerry->Size == DeadIronKit::ESize::Large && Items.PackRefusal(*Jerry, 20, 0) == DeadIronKit::ERefusal::Large, "a jerry can is carried, never packed");
			SIMTEST_CHECK(Meter->Category == DeadIronKit::ECategory::Tool && Meter->bBackpack, "the multimeter is a backpack tool");
			const DeadIronKit::ItemKind* Oil = Items.Find("engineOil");
			SIMTEST_CHECK(Oil && Items.PackRefusal(*Oil, Oil->Capacity, 0) == DeadIronKit::ERefusal::None, "a can of engine oil goes in the pack");
			SIMTEST_CHECK(Oil && Items.PackRefusal(*Oil, Oil->Capacity, 13) == DeadIronKit::ERefusal::Heavy, "but not into a full one");
			const DeadIronKit::ItemKind* Booster = Items.Find("booster");
			SIMTEST_CHECK(Booster && Items.PackRefusal(*Booster, 0, 0) == DeadIronKit::ERefusal::Truck, "the booster pack lives on a truck or the bench");
		}
		const auto Bar = Items.DefaultHotBar();
		SIMTEST_CHECK(Bar.size() == 10 && Bar[0].empty() && Bar[1] == "spanner", "the hot bar: 1 empties the hands, 2 the spanner");
	}

	SIMTEST_SECTION("Plugs (Docs/SparkPlugs.md): fouled spark plugs on the petrol Scout, burnt-out glow plugs on a diesel");
	{
		Rig P;
		if (SIMTEST_CHECK(P.Load("scout"), "the Scout's numbers load"))
		{
			SIMTEST_CHECK(ConditionFits("plugs", P.Spec) && !ConditionFits("glow", P.Spec) && ConditionFits("coil", P.Spec), "the Scout can have fouled plugs and a dead coil (Docs/EngineFaults.md); no glow plugs");
			SIMTEST_CHECK(ConditionFits("stop", P.Spec) && ConditionFits("abandoned", P.Spec), "no stop lever on a petrol engine: fouled plugs stand in (a wreck of a Scout too)");
			P.New("plugs");
			int Fouled = 0;
			for (int c = 0; c < 4; c++) Fouled += P.T.FaultIn(PlugPlace(c).c_str(), "fouled") > 0.5;
			SIMTEST_CHECK(P.Has("fouledPlugs") && Fouled >= 3, "dealt: three or four of her plugs fouled, and the fault list says so");
			auto Crank = [&P](double Seconds) {
				P.T.Master = true;
				P.T.Stop = true;   // her choke out: she's cold
				for (int k = 0; k < int(Seconds * 60) && !P.T.Engine.Running; k++)
				{
					P.T.Starter = true;
					P.Run(1.0 / 60);
				}
				P.T.Starter = false;
				P.Run(1);
				return P.T.Engine.Running;
			};
			SIMTEST_CHECK(!Crank(5), "she cranks on the choke and won't run");
			for (int c = 0; c < 4; c++)
			{
				P.T.TakePart(PlugPlace(c).c_str());
				P.T.PutPart({PlugPlace(c), 0, {}});
			}
			SIMTEST_CHECK(!P.Has("fouledPlugs"), "new plugs in every hole: the fault is gone");
			SIMTEST_CHECK(Crank(6), "and she starts");
		}
		Rig D;
		D.Load("ranger");
		SIMTEST_CHECK(ConditionFits("glow", D.Spec) && !ConditionFits("plugs", D.Spec), "the Ranger can have burnt-out glow plugs, no spark plugs");
		D.New("glow");
		SIMTEST_CHECK(D.Has("burntGlowPlugs") && D.T.FaultIn("glow5", "burnt") == 1, "dealt: every glow plug burnt out");
		SIMTEST_CHECK(!D.TryStart(6), "cold, she won't fire");
		for (int c = 0; c < D.Spec.Engine.Cylinders; c++)
		{
			D.T.TakePart(GlowPlace(c).c_str());
			D.T.PutPart({GlowPlace(c), 0, {}});
		}
		SIMTEST_CHECK(!D.Has("burntGlowPlugs") && D.TryStart(6), "new glow plugs in: she starts");
	}

	return SimTest::Finish("fix_test");
}
