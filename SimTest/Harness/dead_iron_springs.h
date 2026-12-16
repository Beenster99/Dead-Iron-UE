// Dead Iron's springs, for the tests that follow Dead Iron's recorded traces (vehicle_test, recovery_test). Since the
// 0.17.0 playtest (the person: "the larger trucks seem to have too stiff suspension, there needs to be more travel")
// Dead Iron UE's bigger trucks ride softer, on more travel, with a second stage to their leaf packs (Data/Sim/Vehicles, SimTest/Ride),
// and since 0.18.0 ("too much body roll") anti-roll bars. Dead Iron had none of these.
#pragma once
#include <string>

#include "Vehicle/VehicleSpec.h"

inline void DeadIronSprings(DeadIronSim::VehicleSpec& S)
{
	auto& Su = S.Suspension;
	Su.Front.Second = Su.Rear.Second = 0;
	Su.Front.AntiRoll = Su.Rear.AntiRoll = Su.Front.AntiRollDamping = Su.Rear.AntiRollDamping = 0;
	if (S.Id == "ranger")
	{
		Su.MaxLength = 0.45;
		Su.Hang = 0;
		Su.Front = {160000, 9000};
		Su.Rear = {145000, 7200};
	}
	else if (S.Id == "carrier")
	{
		Su.MaxLength = 0.45;
		Su.Hang = 0;
		Su.Front = {205000, 11500};
		Su.Rear = {250000, 12500};
	}
}
