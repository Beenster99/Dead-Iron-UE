// Putting things in a truck and on her roof (Source/DeadIron/Sim/Gear/LoadSpace.h): the square on a load
// floor or a roof where the look meets it, brought in from her edges and turned square to her; reaching a
// floor from beside her and a roof only from up on her or a ladder; and every truck with a roof the person
// asked for (the Lochaber Scout, the Kintail Wayfarer) has its roofLoad and its load floor.
#include "simtest.h"

#include <cmath>
#include <string>

#include "Gear/LoadSpace.h"
#include "Vehicle/SimJson.h"

using namespace DeadIronGear;

int main()
{
	SIMTEST_SECTION("The look onto a space");
	// A floor 120 cm across, 100 cm along, 60 cm up (her frame).
	const LoadRect Floor{-60, 60, 50, 150, 60};
	{
		// Stood behind her, eyes 165 cm up, looking down into her at its middle.
		const double Eye[3] = {0, 260, 165};
		const double Dir[3] = {0, 100 - 260, 60 - 165};
		const LoadAim A = AimOnRect(Floor, Eye, Dir, 20, 15, LookReach, FloorSlack);
		SIMTEST_CHECK(A.Hit && A.Fits, "looking into her at her floor's middle: on it, and a small thing fits");
		SIMTEST_NEAR(A.X, 0, 1e-6, "  where the look meets it, across");
		SIMTEST_NEAR(A.Y, 100, 1e-6, "  and along");
		// At its far corner: brought in so the footprint lies on it.
		const double Dir2[3] = {58 - 0, 52 - 260, 60 - 165};
		const LoadAim B = AimOnRect(Floor, Eye, Dir2, 20, 15, LookReach, FloorSlack);
		SIMTEST_CHECK(B.Hit, "its far corner is on it");
		SIMTEST_NEAR(B.X, 40, 1e-6, "  brought in from her side by its half width");
		SIMTEST_NEAR(B.Y, 65, 1e-6, "  and from the front by its half depth");
		// Looking at the ground beside her: not on it.
		const double Dir3[3] = {200, 100 - 260, -165};
		SIMTEST_CHECK(!AimOnRect(Floor, Eye, Dir3, 20, 15, LookReach, FloorSlack).Hit, "looking at the ground beside her isn't her floor");
		// Looking up: never her floor below you.
		const double Up[3] = {0, -100, 30};
		SIMTEST_CHECK(!AimOnRect(Floor, Eye, Up, 20, 15, LookReach, FloorSlack).Hit, "looking up isn't her floor");
		// Too big for it: shown, but it doesn't fit.
		const LoadAim Big = AimOnRect(Floor, Eye, Dir, 80, 15, LookReach, FloorSlack);
		SIMTEST_CHECK(Big.Hit && !Big.Fits, "a thing wider than her floor doesn't fit");
		// Out of reach.
		const double Far[3] = {0, 260 + 1000, 165};
		SIMTEST_CHECK(!AimOnRect(Floor, Far, Dir, 20, 15, LookReach, FloorSlack).Hit, "her floor 10 m off is out of reach");
	}
	{
		// Her roof, 200 cm up, looked up at from beside her (eyes under it): the near edge, with its slack.
		const LoadRect Roof{-70, 70, -40, 170, 200};
		const double Eye[3] = {-150, 60, 165};
		const double Dir[3] = {150 - 70 + 10, 0, 40};
		const LoadAim A = AimOnRect(Roof, Eye, Dir, 25, 25, LookReach, RoofSlack);
		SIMTEST_CHECK(A.Hit && A.Fits, "her roof looked up at from beside her");
		SIMTEST_CHECK(A.X >= Roof.X0 + 25 - 1e-6 && A.X <= Roof.X1 - 25 + 1e-6, "  the square lies on her roof");
		// Stood on her bonnet, looking down onto it.
		const double High[3] = {0, -150, 300};
		const double Down[3] = {0, 120, -100};
		SIMTEST_CHECK(AimOnRect(Roof, High, Down, 25, 25, LookReach, RoofSlack).Hit, "her roof looked down onto from her bonnet");
	}

	SIMTEST_SECTION("Square to her");
	SIMTEST_NEAR(SquareToHer(10), 0, 1e-9, "a little turned: square to her");
	SIMTEST_NEAR(SquareToHer(80), 90, 1e-9, "nearly across her: across her");
	SIMTEST_NEAR(SquareToHer(-170), -180, 1e-9, "nearly back to front: back to front");
	double HX = 0, HY = 0;
	HalvesOnHer(40, 10, 0, HX, HY);
	SIMTEST_NEAR(HX, 40, 1e-9, "unturned, its width is across her");
	HalvesOnHer(40, 10, 90, HX, HY);
	SIMTEST_NEAR(HX, 10, 1e-6, "turned a quarter, its depth is across her");
	SIMTEST_NEAR(HY, 40, 1e-6, "  and its width along her");

	SIMTEST_SECTION("Reaching");
	SIMTEST_NEAR(DistToRect(Floor, 0, 100), 0, 1e-9, "inside it, 0 from it");
	SIMTEST_NEAR(DistToRect(Floor, 0, 250), 100, 1e-9, "a metre behind her tail");
	SIMTEST_CHECK(CanReachFloor(DistToRect(Floor, 0, 250)), "her floor reached from a metre behind her");
	SIMTEST_CHECK(!CanReachFloor(DistToRect(Floor, 0, 400)), "but not from 2.5 m");
	SIMTEST_CHECK(!CanReachRoof(200, false), "her roof 2 m over your feet: not from the ground");
	SIMTEST_CHECK(CanReachRoof(120, false), "stood on her bonnet or her step: within your arm");
	SIMTEST_CHECK(CanReachRoof(200, true), "or with a ladder against her");
	SIMTEST_CHECK(OnRect(Floor, 0, 100, 61, 15, 25), "the host takes a foot on her floor");
	SIMTEST_CHECK(!OnRect(Floor, 0, 100, 200, 15, 25), "but not one a metre and a half over it");
	SIMTEST_CHECK(!OnRect(Floor, 200, 100, 60, 15, 25), "nor one beside her");

	SIMTEST_SECTION("The trucks' spaces (Data/Sim/Vehicles)");
	for (const char* K : {"scout", "wayfarer", "ranger", "surveyor"})
	{
		DeadIronSim::Json J;
		std::string Err;
		const std::string Path = std::string("Data/Sim/Vehicles/") + K + ".json";
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile(Path, J, &Err), (std::string(K) + " parses").c_str());
		const DeadIronSim::Json* R = J.Get("roofLoad");
		SIMTEST_CHECK(R && R->IsObject(), (std::string(K) + " has a roofLoad (things go on her roof)").c_str());
		if (!R) continue;
		const DeadIronSim::Json* Z = R->Get("z");
		SIMTEST_CHECK(R->Num("x") > 0.3 && Z && Z->IsArray() && Z->At(1) - Z->At(0) > 0.6, (std::string(K) + ": her roof is big enough to carry something").c_str());
		SIMTEST_CHECK(!R->Str("word", "").empty(), (std::string(K) + ": what her roof is called").c_str());
		if (const DeadIronSim::Json* F = J.Get("loadFloor"))
			SIMTEST_CHECK(R->Num("y") > F->Num("y") + 0.8, (std::string(K) + ": her roof is well over her load floor").c_str());
	}
	for (const char* K : {"scout", "wayfarer"})
	{
		DeadIronSim::Json J;
		std::string Err;
		DeadIronSim::Json::ParseFile(std::string("Data/Sim/Vehicles/") + K + ".json", J, &Err);
		const DeadIronSim::Json* F = J.Get("loadFloor");
		SIMTEST_CHECK(F && F->Num("x") > 0.4, (std::string(K) + " has a load floor in her back for the square").c_str());
	}
	return SimTest::Finish("load_space_test");
}
