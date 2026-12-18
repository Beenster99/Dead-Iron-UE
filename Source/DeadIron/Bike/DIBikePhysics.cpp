#include "Bike/DIBikePhysics.h"

#include "Bike/DIBikeFrame.h"
#include "Bike/DIBikeSubsystem.h"
#include "Chaos/SimCallbackObject.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "PhysicsProxy/SingleParticlePhysicsProxy.h"
#include "PBDRigidsSolver.h"

class FDIBikeSimCallback : public Chaos::TSimCallbackObject<Chaos::FSimCallbackNoInput, Chaos::FSimCallbackNoOutput, Chaos::ESimCallbackOptions::Presimulate>
{
public:
	UDIBikeSubsystem* Owner = nullptr;   // (cleared by the game thread before the subsystem goes)
	virtual void OnPreSimulate_Internal() override
	{
		if (Owner) Owner->PhysicsSubstep(double(GetDeltaTime_Internal()));
	}
};

namespace DIBikePhysics
{
namespace
{
Chaos::FRigidBodyHandle_Internal* H(void* P) { return static_cast<Chaos::FRigidBodyHandle_Internal*>(P); }
}

FDIBikeSimCallback* RegisterCallback(UWorld* World, UDIBikeSubsystem* Owner)
{
	FPhysScene* Scene = World ? World->GetPhysicsScene() : nullptr;
	Chaos::FPhysicsSolver* Solver = Scene ? Scene->GetSolver() : nullptr;
	if (!Solver) return nullptr;
	FDIBikeSimCallback* C = Solver->CreateAndRegisterSimCallbackObject_External<FDIBikeSimCallback>();
	if (C) C->Owner = Owner;
	return C;
}

void UnregisterCallback(UWorld* World, FDIBikeSimCallback* Callback)
{
	if (!Callback) return;
	Callback->Owner = nullptr;
	FPhysScene* Scene = World ? World->GetPhysicsScene() : nullptr;
	Chaos::FPhysicsSolver* Solver = Scene ? Scene->GetSolver() : nullptr;
	if (Solver) Solver->UnregisterAndFreeSimCallbackObject_External(Callback);
}

bool FBody::IsDynamic() const
{
	const Chaos::FRigidBodyHandle_Internal* B = H(Handle);
	if (!B) return false;
	const Chaos::EObjectStateType St = B->ObjectState();
	return St == Chaos::EObjectStateType::Dynamic || St == Chaos::EObjectStateType::Sleeping;
}

void FBody::Read(TorqueSim::V3& Com, TorqueSim::M3& Rot, TorqueSim::V3& Vel, TorqueSim::V3& AngVel) const
{
	const Chaos::FRigidBodyHandle_Internal* B = H(Handle);
	if (!B) return;
	Com = DIBikeFrame::FromUnreal(FVector(B->X()));
	Rot = DIBikeFrame::BasisFromUnreal(FQuat(B->R()));
	Vel = DIBikeFrame::FromUnreal(FVector(B->V()));
	AngVel = DIBikeFrame::AxialFromUnreal(FVector(B->W()));
}

void FBody::AddForceTorque(const TorqueSim::V3& Force, const TorqueSim::V3& Torque) const
{
	// N into kg cm/s^2; N m into kg cm^2/s^2.
	AddUnrealForceTorque(DIBikeFrame::ToUnreal(Force), DIBikeFrame::AxialToUnreal(Torque) * 10000.0);
}

void FBody::AddUnrealForceTorque(const FVector& Force, const FVector& Torque) const
{
	Chaos::FRigidBodyHandle_Internal* B = H(Handle);
	if (!B) return;
	if (B->ObjectState() == Chaos::EObjectStateType::Sleeping) B->SetObjectState(Chaos::EObjectStateType::Dynamic);
	B->AddForce(Force, false);
	B->AddTorque(Torque, false);
}

FBody BodyOf(const UPrimitiveComponent* Root)
{
	FBody A;
	const FBodyInstance* BI = Root ? Root->GetBodyInstance() : nullptr;
	Chaos::FSingleParticlePhysicsProxy* Proxy = BI ? BI->ActorHandle : nullptr;
	A.Handle = Proxy ? Proxy->GetPhysicsThreadAPI() : nullptr;
	return A;
}
} // namespace DIBikePhysics
