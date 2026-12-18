// Between the bike sim's frame (Torque Shed's, Sim/Bike/SimMath.h) and Unreal's (Docs/Bikes.md "Frames").
//
//   The bike sim: metres, right-handed, +Y up; its body x right, y up, z back (nose -z); the same frame as the
//   truck sim's, so a point is DITruckFrame's rule: UE = (x, z, y) * 100.
//   The bike actor: its root's origin is the body's centre of mass (BikeSim::BodyCom), its local +X the bike's
//   right, +Y its back (nose -Y, as a truck's), +Z its up: the body frame put through the same swap.
//   The model (Data/Bikes/<id>/model.json, imported with Interchange): X forward from the rear axle, Y right,
//   Z up from the ground, cm.
// A turn keeps its angle and its axis is swapped and negated (the swap is a reflection), as DITruckFrame says.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Bike/SimMath.h"

namespace DIBikeFrame
{
inline FVector ToUnreal(const TorqueSim::V3& P) { return FVector(P.x, P.z, P.y) * 100.0; }
inline TorqueSim::V3 FromUnreal(const FVector& P) { return TorqueSim::V3(P.X / 100.0, P.Z / 100.0, P.Y / 100.0); }
inline FVector DirToUnreal(const TorqueSim::V3& D) { return FVector(D.x, D.z, D.y); }
inline TorqueSim::V3 DirFromUnreal(const FVector& D) { return TorqueSim::V3(D.X, D.Z, D.Y); }
// An angular velocity or a torque (a pseudo-vector).
inline FVector AxialToUnreal(const TorqueSim::V3& A) { return -FVector(A.x, A.z, A.y); }
inline TorqueSim::V3 AxialFromUnreal(const FVector& A) { return TorqueSim::V3(-A.X, -A.Z, -A.Y); }
// A sim turn about Axis (sim frame) by Angle, as Unreal's.
inline FQuat TurnToUnreal(const TorqueSim::V3& Axis, double Angle) { return FQuat(-DirToUnreal(Axis).GetSafeNormal(), Angle); }

// The bike's axes in the world (sim) from an actor's rotation, and back.
inline TorqueSim::M3 BasisFromUnreal(const FQuat& Q)
{
	// The actor's X is the body's x (right), its Y the body's z (back), its Z the body's y (up).
	return TorqueSim::M3(DirFromUnreal(Q.GetAxisX()), DirFromUnreal(Q.GetAxisZ()), DirFromUnreal(Q.GetAxisY()));
}
inline FQuat BasisToUnreal(const TorqueSim::M3& B)
{
	const FMatrix M(DirToUnreal(B.X), DirToUnreal(B.Z), DirToUnreal(B.Y), FVector::ZeroVector);
	FQuat Q(M);
	Q.Normalize();
	return Q;
}
// A body-space point (sim, m) in the actor's own frame (cm), the actor's origin at Com (body space).
inline FVector BodyToActor(const TorqueSim::V3& P, const TorqueSim::V3& Com) { return ToUnreal(P - Com); }
// The model's frame (m: x forward from the rear axle, y left, z up from the ground) in body space, the body's
// origin at axle height (RearRadius up) midway between the axles.
inline TorqueSim::V3 ModelToBody(double X, double YLeft, double Z, double Wheelbase, double RearRadius)
{
	return TorqueSim::V3(-YLeft, Z - RearRadius, Wheelbase * 0.5 - X);
}
} // namespace DIBikeFrame
