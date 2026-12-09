// A truck's lasting state through a saved game's text and back (Source/DeadIron/Sim/Front/TruckSave):
// the person, 0.13.0 playtest, "continuing an existing game deletes my trucks".
#include "simtest.h"

#include "Fix/Service.h"
#include "Front/TruckSave.h"
#include "Vehicle/Truck.h"
#include "Workshop/Finish.h"
#include "Workshop/PartsRegister.h"

using namespace DeadIronSave;

int main()
{
	SIMTEST_SECTION("Her sim");
	{
		DeadIronSim::TruckState A;
		A.Variant = "v3";
		A.Handbrake = false;
		A.HandPull = 0.25;
		A.Gear = 3;
		A.Range = 0;
		A.FourWD = A.DiffLock = A.Master = true;
		A.Lights = A.Heater = true;
		A.Slack[1] = true;
		A.Engine.Warm = 0.123456789012345;
		A.Systems.Charge = 0.41;
		A.Systems.Health = 0.7;
		A.Systems.Tank = 37.5;
		A.Systems.Primed = 0.2;
		A.Systems.StopSeized = true;
		A.Systems.OilLevel = 0.55;
		A.Systems.OilAge = 0.8;
		A.Systems.Coolant = 0.3;
		A.Systems.CoolantAge = 0.6;
		A.Systems.OilInCoolant = 0.15;
		A.Systems.DrainOpen = true;
		A.Wheels.resize(4);
		A.Wheels[2].Pressure = 0.4;
		A.Wheels[3].Seized = 0.9;
		A.OwnWear = 0.66;
		DeadIronSim::FittedPart P;
		P.Slot = "starter";
		P.Wear = 0.9;
		P.Faults.push_back({"seized travel", 0.75});
		A.Fit.push_back(P);
		A.Fit.push_back({"plug2", 0.1, {}});
		const std::string Text = SaveTruck(A);

		DeadIronSim::TruckState B;
		B.Wheels.resize(4);
		B.Fit.push_back({"dealt", 0.5, {}});
		SIMTEST_CHECK(LoadTruck(Text, B), "her text reads back");
		SIMTEST_CHECK(B.Variant == "v3", "her variant");
		SIMTEST_CHECK(!B.Handbrake && B.HandPull == 0.25 && B.Gear == 3 && B.Range == 0, "her handbrake and gears");
		SIMTEST_CHECK(B.FourWD && B.DiffLock && B.Master && !B.Stop, "her switches on the dash");
		SIMTEST_CHECK(B.Lights && !B.WorkLights && B.Heater, "her lamps and heater");
		SIMTEST_CHECK(!B.Slack[0] && B.Slack[1], "her slack track");
		SIMTEST_CHECK(B.Engine.Warm == A.Engine.Warm, "her engine's warmth, every figure");
		SIMTEST_CHECK(B.Systems.Charge == 0.41 && B.Systems.Health == 0.7, "her batteries");
		SIMTEST_CHECK(B.Systems.Tank == 37.5 && B.Systems.Primed == 0.2 && B.Systems.StopSeized, "her fuel");
		SIMTEST_CHECK(B.Systems.OilLevel == 0.55 && B.Systems.OilAge == 0.8, "her oil");
		SIMTEST_CHECK(B.Systems.Coolant == 0.3 && B.Systems.CoolantAge == 0.6 && B.Systems.OilInCoolant == 0.15 && B.Systems.DrainOpen, "her water");
		SIMTEST_CHECK(B.Wheels[2].Pressure == 0.4 && B.Wheels[3].Seized == 0.9 && B.Wheels[0].Pressure == 1, "her tyres and brakes");
		SIMTEST_CHECK(B.OwnWear == 0.66, "her own wear");
		SIMTEST_CHECK(B.Fit.size() == 2 && B.Fit[0].Slot == "starter" && B.Fit[0].Wear == 0.9, "her slots as saved, not as dealt");
		SIMTEST_CHECK(B.Fit[0].Faults.size() == 1 && B.Fit[0].Faults[0].Name == "seized travel" && B.Fit[0].Faults[0].Amount == 0.75,
			"a fault's name with a space in it");
		SIMTEST_CHECK(B.Fit[1].Slot == "plug2" && B.Fit[1].Faults.empty(), "a part with no faults");

		DeadIronSim::TruckState Clean, C;
		C.Fit.push_back({"dealt", 0.5, {}});
		SIMTEST_CHECK(LoadTruck(SaveTruck(Clean), C) && C.Fit.empty(), "a truck saved with nothing in her slots has nothing in them after");
		DeadIronSim::TruckState D;
		D.Systems.Tank = 12;
		SIMTEST_CHECK(LoadTruck("newer 1 2 3\nfuel 50\n", D) && D.Systems.Tank == 50, "a line a later build wrote is passed over");
		SIMTEST_CHECK(!LoadTruck("", D), "nothing in, nothing read");
	}

	SIMTEST_SECTION("Her teardown");
	{
		DeadIronWorkshop::Teardown A;
		A.Age = 0.72;
		A.bCabUp = true;
		A.Gone = {"wheel0", "bonnet"};
		A.Unbolted["grille"] = 0x5;
		A.Unbolted["door_l"] = 0;
		A.Slack["wheel1"] = 0x3;
		A.Opened = {"door_r", "tailgate"};
		DeadIronWorkshop::Teardown B;
		B.Unbolted["fresh"] = 1;
		SIMTEST_CHECK(LoadTeardown(SaveTeardown(A), B), "her teardown reads back");
		SIMTEST_CHECK(B.Age == 0.72 && B.bCabUp, "her age and cab");
		SIMTEST_CHECK(B.Gone == A.Gone, "the parts off her");
		SIMTEST_CHECK(B.Unbolted.size() == 1 && B.Unbolted["grille"] == 0x5, "the bolts out, and nothing else");
		SIMTEST_CHECK(B.Slack.size() == 1 && B.Slack["wheel1"] == 0x3, "the bolts slack");
		SIMTEST_CHECK(B.Opened == A.Opened, "her panels open");
		DeadIronWorkshop::Teardown Shut;
		DeadIronWorkshop::Teardown C;
		C.Opened = {"bonnet"};
		C.Gone = {"engine"};
		SIMTEST_CHECK(LoadTeardown(SaveTeardown(Shut), C) && C.Opened.empty() && C.Gone.empty(), "a whole, shut truck comes back whole and shut");
	}

	SIMTEST_SECTION("A part's finish");
	{
		DeadIronWorkshop::PartFinish A;
		A.Rust = 0.31;
		A.Grime = 0.2;
		A.bBlasted = true;
		A.BlastQ = 0.88;
		A.Colour = 4;
		A.Finish = "matte";
		A.PaintQ = 0.9;
		A.Primer = 0.5;
		A.bPrimerTop = true;
		A.Coat = "";
		A.Holes = 0.12;
		A.Filled = 0.5;
		A.Sanded = 0.25;
		A.Bend = 0.4;
		DeadIronCondition::PartDent Dt;
		Dt.At = {0.1, 0.2, 0.3};
		Dt.Into = {0, -1, 0};
		Dt.R = 0.05;
		Dt.Depth = 0.01;
		Dt.Seed = 77;
		Dt.Chip = 0.3;
		A.Dents.push_back(Dt);
		DeadIronWeld::PartPlate Pl;
		Pl.C = {1, 2, 3};
		Pl.N = {0, 0, 1};
		Pl.U = {1, 0, 0};
		Pl.HalfU = 0.1;
		Pl.HalfV = 0.2;
		Pl.Welded = 0xFFu;
		Pl.Sig = 9;
		Pl.Seed = {1.5, 2, 3};
		A.Plates.push_back(Pl);
		DeadIronWorkshop::PartFinish B;
		SIMTEST_CHECK(LoadFinish(SaveFinish(A), B), "a finish reads back");
		SIMTEST_CHECK(B == A, "every field of it, dents and plates too");
		DeadIronWorkshop::PartFinish Plain, C = A;
		SIMTEST_CHECK(LoadFinish(SaveFinish(Plain), C) && C == Plain, "a plain one comes back plain (no dents, no plates)");
	}

	SIMTEST_SECTION("Her fixing");
	{
		DeadIronFix::FixState A;
		A.BleedStrokes = 7;
		A.BleedFlow = 0.6;
		A.bStopOiled = true;
		A.StopFree = 0.45;
		A.FuelSender = 0.25;
		A.bRadCap = A.bDipstick = true;
		A.bBatteriesOut = true;
		A.bRadTap = A.bBrakeCap = true;
		DeadIronFix::FixState B;
		SIMTEST_CHECK(LoadFix(SaveFix(A), B), "her fixing reads back");
		SIMTEST_CHECK(B.BleedStrokes == 7 && B.BleedFlow == 0.6 && B.bStopOiled && B.StopFree == 0.45 && B.FuelSender == 0.25, "bleed screw, stop lever, sender");
		SIMTEST_CHECK(!B.bFuelCap && B.bRadCap && !B.bOilCap && !B.bLocker && B.bDipstick, "her caps");
		SIMTEST_CHECK(!B.bBooster && B.bBatteriesOut && B.bRadTap && !B.bGearPlug && B.bBrakeCap, "her batteries, taps and plugs");
	}
	return SimTest::Finish("truck_save_test");
}
