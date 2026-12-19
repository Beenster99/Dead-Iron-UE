// Moving things by hand (Source/DeadIron/Sim/Gear/Gear.h) against the real data.
#include "simtest.h"

#include <cmath>
#include <string>

#include "Gear/Gear.h"
#include "Vehicle/SimJson.h"

using namespace DeadIronGear;

int main()
{
	SIMTEST_SECTION("Data/Gear/gear.json");
	DeadIronSim::Json J;
	std::string Err;
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Gear/gear.json", J, &Err), "gear.json parses");
	Table T;
	SIMTEST_CHECK(ReadTable(J, T, &Err), "gear.json reads (every kind named, carry or push)");
	if (!Err.empty()) std::printf("       %s\n", Err.c_str());
	const Kind* Stand = T.Find("axle_stand");
	const Kind* Press = T.Find("body_press");
	const Kind* Chest = T.Find("metal_tool_chest");
	const Kind* EngineStand = T.Find("engine_stand");
	SIMTEST_CHECK(Stand && Stand->Move == EMove::Carry, "axle stands are carried");
	SIMTEST_CHECK(Press && Press->Move == EMove::Carry, "the bench press is carried");
	SIMTEST_CHECK(Chest && Chest->Move == EMove::Push, "the tool chest is pushed (castors)");
	SIMTEST_CHECK(EngineStand && EngineStand->Move == EMove::Push, "the engine stand is pushed (castors)");
	DeadIronSim::Json Bad;
	SIMTEST_CHECK(DeadIronSim::Json::Parse("{\"kinds\": {\"x\": {\"name\": \"x\", \"move\": \"throw\"}}}", Bad), "a bad row parses");
	Table B;
	SIMTEST_CHECK(!ReadTable(Bad, B), "a move that isn't carry or push is refused");

	SIMTEST_SECTION("The square");
	SIMTEST_NEAR(StepReach(0, 1), ReachStep, 1e-9, "a notch up puts it a step further");
	SIMTEST_NEAR(StepReach(0, -5), ReachMin, 1e-9, "never nearer than ReachMin");
	SIMTEST_NEAR(StepReach(ReachMax, 3), ReachMax, 1e-9, "never further than ReachMax");
	SIMTEST_NEAR(SquareAhead(20, 0), ArmCm + 20, 1e-9, "at arm's length beyond half its depth");
	SIMTEST_CHECK(SquareAhead(20, 100) > SquareAhead(20, 0), "the wheel moves the square further away");
	SIMTEST_CHECK(HostCanPutDown(SquareAhead(30, ReachMax), 0, -40, 30), "the furthest square is allowed");
	SIMTEST_CHECK(!HostCanPutDown(900, 0, 0, 30), "9 m away is refused");
	SIMTEST_CHECK(!HostCanPutDown(100, 0, 400, 30), "4 m up is refused");
	// Shelves: every board of the shed's racks up to the 1.65 m one is in reach from in front of it, and
	// the host lets a thing be put there; the top of a rack (2.3 m) and a rack across the shed are not.
	SIMTEST_CHECK(CanReachShelf(90, 0, 13.5) && CanReachShelf(90, 20, 114.5) && CanReachShelf(90, 0, 165), "the boards of a rack in front of you are in reach");
	SIMTEST_CHECK(!CanReachShelf(90, 0, 230), "the top of a tall rack is out of reach");
	SIMTEST_CHECK(!CanReachShelf(400, 0, 64), "a rack 4 m off is out of reach");
	SIMTEST_CHECK(HostCanPutDown(ShelfReach, 0, ShelfTop, 30), "the host allows whatever shelf is in reach");
	// On a board: square to the rack, clear of the uprights, wholly on it (the shed's racks are 59 cm wide
	// and 50 deep; 0.10.0's gate put a can 33 by 38 down 7 cm along and 10.6 forward, turned as she stood).
	{
		const double HW = 29.67, HD = 25.12;
		ShelfSpot S = OnBoard(-7.0, 10.6, HW, HD, 16.6, 18.9, 23.0);
		SIMTEST_CHECK(S.bFits && S.YawToRack == 0.0, "a can put down askew lies square to the rack");
		SIMTEST_CHECK(std::fabs(S.Along) + 16.6 <= HW - ShelfUpright + 1e-9 && std::fabs(S.Deep) + 18.9 <= HD + 1e-9, "and is wholly on the board, clear of the uprights");
		SIMTEST_NEAR(S.Along, -7.0, 1e-9, "where there is room it stays where you looked");
		S = OnBoard(26.0, -20.0, HW, HD, 10.0, 6.0, 0.0);
		SIMTEST_NEAR(S.Along, HW - ShelfUpright - 10.0, 1e-9, "looked at by an upright, it is moved in from it");
		SIMTEST_NEAR(S.Deep, -(HD - 6.0), 1e-9, "and in from the back edge");
		S = OnBoard(0.0, 0.0, HW, HD, 28.0, 12.0, 0.0);
		SIMTEST_CHECK(S.bFits && std::fabs(S.YawToRack) == 90.0 && S.Along == 0.0, "a long thing that only goes across the board is turned across it");
		S = OnBoard(0.0, 5.0, HW, HD, 20.0, 29.0, 0.0);
		SIMTEST_CHECK(S.bFits && S.Deep == 0.0, "a thing a little deeper than the board sits on its middle, hanging over each edge alike");
		SIMTEST_CHECK(!OnBoard(0.0, 0.0, HW, HD, 40.0, 40.0, 0.0).bFits, "a thing too big for the rack either way round does not go on it");
		SIMTEST_CHECK(OnBoard(0.0, 0.0, HW, HD, 16.6, 18.9, 178.0).YawToRack == 180.0, "it keeps the way it faces, to the nearest quarter turn");
	}

	SIMTEST_SECTION("Put down in a field: rough ground under it");
	{
		const GroundRest Flat = RestOnGround({0.0, 0.0, 0.0, 0.0, 0.0});
		SIMTEST_CHECK(Flat.bOk && Flat.Z == 0.0, "on a flat floor it rests where it always did");
		// A wing 1.4 m long on a grass bank: 12 cm higher at its far end than under its middle.
		const GroundRest Bank = RestOnGround({3.0, 0.0, 12.0, -4.0, 7.0, 1.0, 9.0, 2.0, 5.0});
		SIMTEST_CHECK(Bank.bOk, "on a bumpy field it can go down");
		SIMTEST_NEAR(Bank.Z, 12.0, 1e-9, "resting on the highest ground under it, never sunk in the bank");
		SIMTEST_NEAR(Bank.Spread, 16.0, 1e-9, "the ground's fall under it");
		SIMTEST_CHECK(!RestOnGround({0.0, 60.0, -5.0}).bOk, "a drop of more than RoughMostCm under it (a ditch's side, a wall top) is refused");
		SIMTEST_CHECK(!RestOnGround({}).bOk, "no ground under it: refused");
	}

	SIMTEST_SECTION("Axle stands: the pin's height");
	SIMTEST_NEAR(StepStandRaise(0, 1), StandRaiseStep, 1e-9, "a notch up winds the pin up a notch");
	SIMTEST_NEAR(StepStandRaise(0, -1), 0, 1e-9, "never below its lowest");
	SIMTEST_NEAR(StepStandRaise(StandRaiseMax, 2), StandRaiseMax, 1e-9, "never above its highest");
	SIMTEST_NEAR(StepStandRaise(6.1, 0), 5.0, 1e-9, "a raise between notches is on a notch");
	SIMTEST_CHECK(StandRaiseUnder(0.2) < 0, "too low under her: it doesn't go under");
	SIMTEST_NEAR(StandRaiseUnder(1.0), 0, 1e-9, "just room: at its lowest");
	SIMTEST_NEAR(StandRaiseUnder(27.0), 25.0, 1e-9, "27 cm of room: wound up 25 cm, under her");
	SIMTEST_NEAR(StandRaiseUnder(200.0), StandRaiseMax, 1e-9, "far under her: at its highest");

	SIMTEST_SECTION("Pushing");
	const Pose Me{100, 200, 90};
	const Pose Want = PushedAt(Me, 30, 0, 0);
	SIMTEST_NEAR(Want.X, 100, 1e-6, "pushed straight ahead (x)");
	SIMTEST_NEAR(Want.Y, 200 + ArmCm + 30, 1e-6, "pushed straight ahead, arm's length beyond half its depth");
	SIMTEST_NEAR(PushedAt(Me, 30, 0, 45).Yaw, 135, 1e-6, "it keeps the turn it had to you when taken");
	SIMTEST_CHECK(PushedAt(Me, 30, 100, 0).Y > Want.Y, "the wheel pushes it further out");
	SIMTEST_NEAR(StepPushReach(PushReachMax, 2), PushReachMax, 1e-9, "push reach kept to its range");
	Pose P{0, 0, 170};
	const Pose Goal{100, 0, -170};
	for (int i = 0; i < 120; ++i) P = Follow(P, Goal, 1.0 / 60.0);
	SIMTEST_NEAR(P.X, 100, 1.0, "it rolls up to where it's wanted within 2 s");
	SIMTEST_CHECK(std::fabs(Wrap(P.Yaw - Goal.Yaw)) < 1.0, "turning the short way round");
	return SimTest::Finish("gear_test");
}
