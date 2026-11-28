// Between the truck sim's frame and Unreal's, the one rule used everywhere (the Ground thread's
// DIGround::ToUnreal is the same, so the wheels sit in the drawn ruts).
//
//   Dead Iron: metres, right-handed, +Y up, +X right, -Z forward.
//   Unreal:    centimetres, left-handed, +Z up.
//   UE = (sim.x, sim.z, sim.y) * 100.
//
// Swapping y and z turns the right-handed frame into the left-handed one with no mirror, so a truck
// is the same shape on both sides; her nose (sim -z) points along Unreal's -Y. A rotation keeps its
// angle and its axis is swapped and negated (P R P with P the swap: an improper P turns the axis of
// a proper rotation round), so a sim quaternion (x, y, z, w) is Unreal's (-x, -z, -y, w).
#pragma once

#include "CoreMinimal.h"
#include "Sim/Vehicle/VecMath.h"

namespace DITruckFrame
{
inline FVector ToUnreal(const DeadIronSim::V3& P) { return FVector(P.x, P.z, P.y) * 100.0; }
inline DeadIronSim::V3 FromUnreal(const FVector& P) { return DeadIronSim::V3(P.X / 100.0, P.Z / 100.0, P.Y / 100.0); }
// A direction or velocity (m/s into cm/s).
inline FVector DirToUnreal(const DeadIronSim::V3& D) { return FVector(D.x, D.z, D.y); }
inline FQuat ToUnreal(const DeadIronSim::Quat& Q) { return FQuat(-Q.x, -Q.z, -Q.y, Q.w); }
inline DeadIronSim::Quat FromUnreal(const FQuat& Q) { return DeadIronSim::Quat(-Q.X, -Q.Z, -Q.Y, Q.W); }

// The sim's yaw (rad about +y, 0 faces -z) for an Unreal actor facing its +X at Yaw degrees.
inline double SimYawOf(double UnrealYawDeg)
{
	const double Psi = FMath::DegreesToRadians(UnrealYawDeg);
	// Her forward in the sim is (-sin a, 0, -cos a); Unreal's +X at yaw psi is sim (cos psi, 0, sin psi).
	return FMath::Atan2(-FMath::Cos(Psi), -FMath::Sin(Psi));
}
} // namespace DITruckFrame
