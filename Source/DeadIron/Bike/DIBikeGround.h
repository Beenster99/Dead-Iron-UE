// The ground as a bike's wheels see it (Docs/Bikes.md "Ground"): the sim's ray (TorqueSim::RayFn) answered from
// the same ground the trucks' wheels read (UDITruckSubsystem::GroundAround: the estate's survey with its ground
// types, lumps, rocks and logs, or traces onto a level without one), the ruts the trucks have dug (the dig map's
// HeightAt), and the made things a tyre can ride on (another truck's deck, a ramp, a plank: the trucks' wheel
// probe, FDITruckWheelProbe, swept as a thin wheel).
//
// What it is to a tyre: the ground's surface (Dead Iron's grass, gravel, hard, earth) as Torque Shed's (grass,
// gravel, tarmac), and its own grip (GripScale). M1 (off-road) works softness, mud and water into it.
// Physics thread (inside the bikes' substep) on the host; nothing else calls it.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Bike/BikeSim.h"
#include "Vehicle/DITruckPhysics.h"

class UWorld;
class AActor;

class FDIBikeGround
{
public:
	TWeakObjectPtr<UWorld> World;
	FDITruckWheelProbe Probe;   // (made things; its Ignore holds the bike itself)

	// From and To in the sim's frame (m): the first ground or made thing between them.
	TorqueSim::RayHit Ray(const TorqueSim::V3& From, const TorqueSim::V3& To) const;
	// Dead Iron's surface (Sim/Vehicle/Ground.h ESurface) as the bike sim's.
	static int SurfaceFor(int DeadIronSurface);
	// The ground's height at (x, z) as a wheel feels it: the survey, its lumps and clutter, the ruts. NoGround: none.
	double HeightAt(double X, double Z, double AroundY, double& Grip, int& Surface) const;
};
