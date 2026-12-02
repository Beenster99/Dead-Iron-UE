// Leaks you can see (Source/DeadIron/Sim/Leak): the drips come at the very rate the truck sim's levels
// fall (oil faster running, water faster hot), the drops fall and land, and what lands makes puddles that
// grow while she stands, leave a trail when she moves, soak in and dry away, and never z-fight. Run from
// the repository root (ctest does). Docs/Leaks.md.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <string>

#include "Fix/Faults.h"
#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "Leak/Drips.h"
#include "Leak/Puddles.h"
#include "Vehicle/EngineModel.h"
#include "Vehicle/Truck.h"
#include "simtest.h"

using namespace DeadIronSim;
using namespace DeadIronFix;
using namespace DeadIronLeak;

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
	std::string Id;
	VehicleSpec Spec;
	SimWorld World;
	FixSpec Fix;
	Flat Ground;
	std::unique_ptr<TruckSim> Sim;
	TruckState T;
	FixState F;
	std::mt19937 Rng{777};

	bool Load(const char* Kind)
	{
		Id = Kind;
		std::string E;
		const std::string Path = std::string("Data/Sim/Vehicles/") + Kind + ".json";
		if (!VehicleSpec::LoadFile(Path, Spec, &E) || !SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &E) ||
			!FixSpec::LoadFiles(Path, "Data/Fix/fix.json", Spec, Fix, nullptr, &E))
		{
			std::printf("  can't load %s: %s\n", Kind, E.c_str());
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
	}
	// One sixtieth of a second, as the game steps her.
	void Tick()
	{
		T.Events = 0;
		for (int s = 0; s < 4; s++) Sim->Step(T, 1.0 / 240, Ground);
		StepFix(Fix, T, F);
	}
	bool Start(double Seconds = 12)
	{
		T.Master = true;
		T.Stop = false;
		T.Starter = true;
		for (int k = 0; k < int(Seconds * 60) && !T.Engine.Running; k++) Tick();
		T.Starter = false;
		for (int k = 0; k < 60; k++) Tick();
		return T.Engine.Running;
	}
	LeakRates Rates(const LeakSpec& L) const { return RatesOf(Spec, T, Fix.Tools.Sump, Fix.Tools.Radiator, L.BowlLitres); }
};
} // namespace

int main()
{
	LeakSpec L;
	std::string Error;
	SIMTEST_SECTION("The numbers");
	SIMTEST_CHECK(LeakSpec::LoadFile("Data/Leaks/leaks.json", L, &Error), "Data/Leaks/leaks.json loads");
	if (!Error.empty()) std::printf("  %s\n", Error.c_str());
	{
		bool Apart = true, Up = true;
		for (int A = 0; A < FluidCount; ++A)
		{
			Up = Up && L.Fluids[A].Lift >= 0.2;
			for (int B = A + 1; B < FluidCount; ++B) Apart = Apart && std::fabs(L.Fluids[A].Lift - L.Fluids[B].Lift) >= 0.1;
		}
		SIMTEST_CHECK(Up, "every puddle is drawn at least 2 mm off the ground it lies on (no z-fighting with the floor)");
		SIMTEST_CHECK(Apart, "each fluid is drawn at its own height, at least 1 mm apart (overlapping puddles never z-fight)");
		SIMTEST_CHECK(!L.Of(EFluid::Oil).Clear() && L.Of(EFluid::Coolant).Clear(), "oil is drawn dark and solid, coolant see-through");
		SIMTEST_CHECK(L.Of(EFluid::Coolant).Colour.G > L.Of(EFluid::Coolant).Colour.R * 2 && L.Of(EFluid::Coolant).Colour.G > L.Of(EFluid::Coolant).Colour.B * 2,
			"coolant is green");
		const Rgb& O = L.Of(EFluid::Oil).Colour;
		SIMTEST_CHECK(O.R < 0.05 && O.G < 0.05 && O.B < 0.05, "oil is near black");
		// Diesel on a shed floor (0.10.0 drew it as the checker): a dark wet stain, see-through, a rainbow film.
		const FluidLook& D = L.Of(EFluid::Fuel);
		SIMTEST_CHECK(D.Clear() && D.Opacity >= 0.4 && D.Colour.R < 0.15 && D.Colour.G < 0.15 && D.Colour.B < 0.15 && D.Sheen >= 0.6,
			"diesel is a dark wet stain you can see the floor through, with a rainbow sheen");
		SIMTEST_CHECK(L.Of(EFluid::Coolant).Sheen < 0.2 && L.Of(EFluid::Water).Sheen < 0.2, "coolant and water have no oily sheen");
		EFluid F;
		SIMTEST_CHECK(FluidFromName("coolant", F) && F == EFluid::Coolant && !FluidFromName("custard", F), "fluids by name");
	}

	SIMTEST_SECTION("Her leaks drip at the rate her levels fall");
	const char* const Kinds[] = {"scout", "ranger", "carrier", "colossus"};
	for (const char* Kind : Kinds)
	{
		Rig R;
		if (!SIMTEST_CHECK(R.Load(Kind), (std::string(Kind) + " loads").c_str())) continue;
		R.New("healthy");
		R.T.Systems.OilLevel = 1;
		R.T.Systems.Coolant = 1;
		SIMTEST_CHECK(!R.Rates(L).Any(), (R.Id + ": healthy, nothing leaks").c_str());
		R.T.SetFault("engine", "leak", 1);
		R.T.SetFault("radiator", "leak", 1);
		// Standing, cold, for a minute: every litre gone from her is a litre dripped.
		double OilBefore = R.T.Systems.OilLevel * R.Fix.Tools.Sump, WaterBefore = R.T.Systems.Coolant * R.Fix.Tools.Radiator;
		double OilDripped = 0, WaterDripped = 0;
		for (int k = 0; k < 60 * 60; ++k)
		{
			const LeakRates Now = R.Rates(L);
			OilDripped += Now[EFluid::Oil] / 60;
			WaterDripped += Now[EFluid::Coolant] / 60;
			R.Tick();
		}
		const double OilGone = OilBefore - R.T.Systems.OilLevel * R.Fix.Tools.Sump, WaterGone = WaterBefore - R.T.Systems.Coolant * R.Fix.Tools.Radiator;
		SIMTEST_CHECK(OilGone > 0.01 && WaterGone > 0.01, (R.Id + ": standing, the oil and the water both go down").c_str());
		SIMTEST_NEAR(OilDripped, OilGone, OilGone * 0.03 + 1e-4, (R.Id + ": the oil dripped is the oil gone from her sump").c_str());
		SIMTEST_NEAR(WaterDripped, WaterGone, WaterGone * 0.03 + 1e-4, (R.Id + ": the water dripped is the water gone from her radiator").c_str());
		const double OilStanding = R.Rates(L)[EFluid::Oil], WaterCold = R.Rates(L)[EFluid::Coolant];
		// Running, and hot.
		R.T.Systems.OilLevel = 1;
		R.T.Systems.Coolant = 1;
		if (SIMTEST_CHECK(R.Start(), (R.Id + " starts").c_str()))
		{
			R.T.Systems.Temp = R.Spec.Cooling.Thermostat0 - 5;
			const LeakRates Running = R.Rates(L);
			SIMTEST_CHECK(Running[EFluid::Oil] > OilStanding * 3, (R.Id + ": oil drips much faster running").c_str());
			R.T.Systems.Temp = R.Spec.Cooling.BoilAt - 1;
			SIMTEST_CHECK(R.Rates(L)[EFluid::Coolant] > WaterCold * 3, (R.Id + ": water drips much faster once she is hot").c_str());
			SIMTEST_CHECK(DropsPerSecond(L, EFluid::Oil, Running[EFluid::Oil]) > DropsPerSecond(L, EFluid::Oil, OilStanding),
				(R.Id + ": more drops a second running").c_str());
		}
		// Dry: nothing left to drip.
		R.T.Systems.OilLevel = 0;
		R.T.Systems.Coolant = 0;
		SIMTEST_CHECK(R.Rates(L)[EFluid::Oil] == 0 && R.Rates(L)[EFluid::Coolant] == 0, (R.Id + ": a dry sump and an empty radiator drip nothing").c_str());
	}

	SIMTEST_SECTION("Her fuel filter's drain tap");
	{
		Rig R;
		if (R.Load("ranger"))
		{
			R.New("healthy");
			R.T.Systems.DrainOpen = false;
			R.T.SetFault("fuelFilter", "water", 0.5);
			SIMTEST_CHECK(R.Rates(L)[EFluid::Water] == 0, "shut, nothing");
			R.T.Systems.DrainOpen = true;
			SIMTEST_CHECK(R.Rates(L)[EFluid::Water] > 0 && R.Rates(L)[EFluid::Fuel] == 0, "open with water in the bowl: water runs out first");
			R.T.SetFault("fuelFilter", "water", 0);
			R.T.Systems.Tank = 20;
			SIMTEST_CHECK(R.Rates(L)[EFluid::Fuel] > 0 && R.Rates(L)[EFluid::Water] == 0, "then fuel");
			R.T.Systems.Tank = 0;
			SIMTEST_CHECK(!R.Rates(L).Any(), "an empty tank runs nothing");
		}
	}

	SIMTEST_SECTION("Drops");
	{
		const double Slow = 0.0036; // l/s: a weeping sump plug, standing
		SIMTEST_NEAR(DropsPerSecond(L, EFluid::Oil, Slow), Slow * 1000 / L.Of(EFluid::Oil).DropMl, 1e-9, "a slow weep: a drop every so often, each one a drop's worth");
		SIMTEST_NEAR(DropScale(L, EFluid::Oil, Slow), 1, 1e-9, "a drip's drops are drop-sized");
		SIMTEST_NEAR(DropsPerSecond(L, EFluid::Oil, 1.0), L.MaxDrops, 1e-9, "a run never drips faster than MaxDrops");
		SIMTEST_CHECK(DropScale(L, EFluid::Oil, 1.0) > 1 && DropScale(L, EFluid::Oil, 1.0) <= L.MaxDropScale, "a run's drops come bigger, to a limit");
		SIMTEST_CHECK(DropsPerSecond(L, EFluid::Oil, 0) == 0, "no leak, no drops");
		const double D = DropDiameter(L, EFluid::Oil);
		SIMTEST_CHECK(D > 0.01 && D < 0.025, "a drop is a centimetre or two across");

		DripSource S;
		const double Rate = 0.012; // l/s: 4.8 drops a second
		const double Per = DropsPerSecond(L, EFluid::Oil, Rate);
		int MostInAir = 0;
		bool AllAbove = true;
		for (int k = 0; k < 600; ++k)
		{
			S.Step(L, EFluid::Oil, Rate, 0, 0, 0.5, 0, 0, 0, 1.0 / 60);
			MostInAir = std::max(MostInAir, int(S.Falling().size()));
			for (const Drop& Dr : S.Falling()) AllAbove = AllAbove && Dr.Z > 0 && Dr.Z <= 0.5;
		}
		SIMTEST_NEAR(double(S.Released()), Per * 10, 1.01, "ten seconds of drips: as many drops as the rate says");
		SIMTEST_CHECK(S.Landed() + S.Falling().size() == S.Released(), "every drop let go is falling or has landed");
		SIMTEST_CHECK(AllAbove, "drops fall between her and the ground, never through it");
		SIMTEST_CHECK(MostInAir <= 2, "from half a metre a drop lands in a third of a second");
		SIMTEST_CHECK(S.Bead() >= 0 && S.Bead() < 1, "a bead swells where it leaks");
		for (int k = 0; k < 600; ++k) S.Step(L, EFluid::Oil, 0, 0, 0, 0.5, 0, 0, 0, 1.0 / 60);
		SIMTEST_CHECK(S.Falling().empty() && S.Bead() == 0, "the leak stopped: the drops land and the bead dries back");
		// Moving: a drop keeps her speed as it falls.
		DripSource M;
		for (int k = 0; k < 7 && M.Falling().empty(); ++k) M.Step(L, EFluid::Oil, 1.0, 0, 0, 0.5, 5, 0, 0, 1.0 / 60);
		SIMTEST_CHECK(!M.Falling().empty() && M.Falling()[0].Vx == 5, "a drop leaves her with her speed");
		int Cap = 0;
		for (int k = 0; k < 600; ++k)
		{
			M.Step(L, EFluid::Oil, 100.0, 0, 0, 50, 0, 0, 0, 1.0 / 60);
			Cap = std::max(Cap, int(M.Falling().size()));
		}
		SIMTEST_CHECK(Cap <= DripSource::MostFalling, "never more than MostFalling drops in the air from one place (the frame rate)");
	}

	SIMTEST_SECTION("Puddles");
	{
		PuddleField P(L);
		SIMTEST_NEAR(RadiusOf(L, EFluid::Oil, 1.0), std::sqrt(0.001 / (3.14159265358979 * L.Of(EFluid::Oil).Depth)), 1e-9, "a litre of oil spreads as thick as oil lies");
		SIMTEST_CHECK(RadiusOf(L, EFluid::Coolant, 1.0) > RadiusOf(L, EFluid::Oil, 1.0), "water spreads wider than oil");
		SIMTEST_NEAR(RadiusOf(L, EFluid::Oil, 1000.0), L.MaxRadius, 1e-9, "no wider than MaxRadius");
		// She stands: the drips land in one place and one puddle grows.
		double Last = 0;
		bool Grows = true;
		for (int k = 0; k < 400; ++k)
		{
			P.Spill(EFluid::Oil, 0.01 * std::sin(k), 0.01 * std::cos(k), 0, 0, 0, 1, 0.0025, false);
			const double R = RadiusOf(L, EFluid::Oil, P.All()[0].Litres);
			Grows = Grows && R > Last;
			Last = R;
		}
		SIMTEST_CHECK(P.All().size() == 1, "standing: every drip runs into the one puddle under her");
		SIMTEST_NEAR(P.Total(EFluid::Oil), 1.0, 1e-9, "it holds every drop");
		SIMTEST_CHECK(Grows, "and it grows with every drop");
		// Coolant under her nose, a little way off, overlapping: its own puddle, never joined to the oil.
		P.Spill(EFluid::Coolant, 0.2, 0, 0, 0, 0, 1, 0.5, false);
		SIMTEST_CHECK(P.All().size() == 2, "a different fluid makes its own puddle");
		// A trail: she drives on, dripping every two metres.
		for (int k = 1; k <= 10; ++k) P.Spill(EFluid::Oil, 2.0 * k, 0, 0, 0, 0, 1, 0.0025, false);
		SIMTEST_CHECK(P.All().size() == 12, "driving on, the drips leave a trail of spots");
		// Up a bank: a spill a metre above a puddle doesn't join it.
		P.Spill(EFluid::Oil, 0.02, 0, 1.0, 0, 0, 1, 0.01, false);
		SIMTEST_CHECK(P.All().size() == 13, "a spill well above a puddle doesn't run into it");
		// A slope: its normal kept; a wall's not (nothing lies on a wall).
		const int Slope = P.Spill(EFluid::Fuel, 50, 50, 0, 0.3, 0, 0.95, 0.05, false);
		SIMTEST_CHECK(Slope >= 0 && P.All()[size_t(Slope)].Nx > 0.25, "a puddle on a slope lies along it");
		const int Wall = P.Spill(EFluid::Fuel, 60, 50, 0, 1, 0, 0, 0.05, false);
		SIMTEST_CHECK(Wall >= 0 && P.All()[size_t(Wall)].Nz == 1, "spilt against a wall it lies flat");
		SIMTEST_CHECK(P.Spill(EFluid::Oil, 0, 0, 0, 0, 0, 1, 0, false) < 0 && P.Spill(EFluid::Oil, std::nan(""), 0, 0, 0, 0, 1, 1, false) < 0, "nothing, or nowhere, spills nothing");

		// Soaking in and drying.
		PuddleField Hard(L), Soft(L), Oil(L);
		Hard.Spill(EFluid::Coolant, 0, 0, 0, 0, 0, 1, 1, false);
		Soft.Spill(EFluid::Coolant, 0, 0, 0, 0, 0, 1, 1, true);
		Oil.Spill(EFluid::Oil, 0, 0, 0, 0, 0, 1, 1, false);
		for (int k = 0; k < 600; ++k)
		{
			Hard.Step(1);
			Soft.Step(1);
			Oil.Step(1);
		}
		SIMTEST_CHECK(Hard.Total(EFluid::Coolant) < 0.9, "ten minutes: a litre of coolant on the floor is drying");
		SIMTEST_CHECK(Soft.Total(EFluid::Coolant) < Hard.Total(EFluid::Coolant), "earth drinks it faster than the floor");
		SIMTEST_CHECK(Oil.Total(EFluid::Oil) > Hard.Total(EFluid::Coolant), "oil stays longer than water");
		for (int k = 0; k < 6 * 3600; ++k) Hard.Step(1);
		SIMTEST_CHECK(Hard.All().empty(), "six hours on, the coolant is gone from the floor");
		const uint32_t V = Oil.Version();
		Oil.Step(1, 0);
		SIMTEST_CHECK(Oil.Version() == V, "nothing dried, nothing to redraw");

		// The most there can be: the smallest goes.
		LeakSpec Few = L;
		Few.MaxPuddles = 5;
		PuddleField Full(Few);
		for (int k = 0; k < 5; ++k) Full.Spill(EFluid::Oil, 10.0 * k, 0, 0, 0, 0, 1, 0.1 * (k + 1), false);
		Full.Spill(EFluid::Oil, 100, 0, 0, 0, 0, 1, 0.3, false);
		SIMTEST_CHECK(Full.All().size() == 5, "never more than MaxPuddles");
		bool SmallGone = true;
		for (const Puddle& Q : Full.All()) SmallGone = SmallGone && Q.Litres > 0.15;
		SIMTEST_CHECK(SmallGone, "the smallest made room");
		// Saved and loaded.
		PuddleField Back(L);
		Back.Restore(Full.All());
		SIMTEST_CHECK(Back.All().size() == 5 && std::fabs(Back.Total(EFluid::Oil) - Full.Total(EFluid::Oil)) < 1e-9, "a save's puddles come back as they were");
	}

	SIMTEST_SECTION("Standing in the shed with a weeping sump plug");
	{
		Rig R;
		if (R.Load("ranger"))
		{
			R.New("healthy");
			R.T.Systems.OilLevel = 1;
			R.T.SetFault("engine", "leak", 1);
			PuddleField P(L);
			DripSource S;
			// The host's way: what falls is gathered a drop at a time and landed where it falls.
			double Gathered = 0, Gone0 = R.T.Systems.OilLevel * R.Fix.Tools.Sump;
			for (int k = 0; k < 60 * 300; ++k)
			{
				const double Rate = R.Rates(L)[EFluid::Oil];
				S.Step(L, EFluid::Oil, Rate, 0, 0, 0.45, 0, 0, 0, 1.0 / 60);
				Gathered += Rate / 60;
				if (Gathered * 1000 >= L.Of(EFluid::Oil).DropMl)
				{
					P.Spill(EFluid::Oil, 0, 0, 0, 0, 0, 1, Gathered, false);
					Gathered = 0;
				}
				R.Tick();
				if (k % 60 == 0) P.Step(1);
			}
			const double Lost = Gone0 - R.T.Systems.OilLevel * R.Fix.Tools.Sump;
			SIMTEST_CHECK(P.All().size() == 1, "five minutes standing: one puddle under her engine");
			SIMTEST_CHECK(P.Total(EFluid::Oil) > Lost * 0.9 && P.Total(EFluid::Oil) <= Lost + 1e-9, "it holds what she lost (less a little soaked in)");
			const double Rad = RadiusOf(L, EFluid::Oil, P.Total(EFluid::Oil));
			std::printf("  %.2f l lost, puddle %.0f cm across, %u drops\n", Lost, Rad * 200, S.Released());
			SIMTEST_CHECK(Rad > 0.1, "big enough to see from beside her (a hand's width or more)");
		}
	}
	return SimTest::Finish("leak_test");
}
