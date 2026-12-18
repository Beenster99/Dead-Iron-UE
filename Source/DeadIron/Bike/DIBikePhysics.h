// The bikes' hook into the Chaos solver (Docs/Bikes.md "Physics"): before each substep integrates, the host's
// bike sims push their bodies (ADIBike::PhysicsSubstep), and a guest's bodies get the host's last push. As the
// trucks' (Vehicle/DITruckPhysics), but its own callback, so neither waits on the other's lists.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Bike/SimMath.h"

class UWorld;
class UDIBikeSubsystem;
class UPrimitiveComponent;
class FDIBikeSimCallback;

namespace DIBikePhysics
{
FDIBikeSimCallback* RegisterCallback(UWorld* World, UDIBikeSubsystem* Owner);
void UnregisterCallback(UWorld* World, FDIBikeSimCallback* Callback);

// The body under a bike's root, on the physics thread: its centre of mass (the root's origin) and turn, its
// velocities, in the bike sim's frame; and the sim's push onto it (N and N m about the centre, sim frame).
struct FBody
{
	void* Handle = nullptr;   // Chaos::FRigidBodyHandle_Internal*
	bool Valid() const { return Handle != nullptr; }
	bool IsDynamic() const;
	void Read(TorqueSim::V3& Com, TorqueSim::M3& Rot, TorqueSim::V3& Vel, TorqueSim::V3& AngVel) const;
	void AddForceTorque(const TorqueSim::V3& Force, const TorqueSim::V3& Torque) const;
	// As Unreal has it (a guest's: the host's last push as sent).
	void AddUnrealForceTorque(const FVector& Force, const FVector& Torque) const;
};
FBody BodyOf(const UPrimitiveComponent* Root);
} // namespace DIBikePhysics
