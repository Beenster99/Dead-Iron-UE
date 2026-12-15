#include "Vehicle/DITruckPhysics.h"

#include "Chaos/ContactModification.h"
#include "Chaos/SimCallbackObject.h"
#include "Vehicle/DIDugGround.h"
#include "CollisionQueryParams.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "PhysicsProxy/SingleParticlePhysicsProxy.h"
#include "PBDRigidsSolver.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"

using DeadIronSim::Quat;
using DeadIronSim::V3;

namespace DITruckPhysicsDetail
{
std::atomic<int32> Stepping{0};
std::atomic<const AActor*> Watched{nullptr};
FCriticalSection SeenLock;
TMap<FString, DITruckPhysics::FContactSeen> Seen;

Chaos::FRigidBodyHandle_Internal* HandleOf(void* P) { return static_cast<Chaos::FRigidBodyHandle_Internal*>(P); }

// A pseudo-vector (an angular velocity, a torque) between the frames: the axis swapped as a point's
// is, and turned round, as DITruckFrame says of a rotation's axis.
FVector AxialToUnreal(const V3& A) { return -FVector(A.x, A.z, A.y); }
V3 AxialFromUnreal(const FVector& A) { return V3(-A.X, -A.Z, -A.Y); }
} // namespace DITruckPhysicsDetail
using namespace DITruckPhysicsDetail;

// The solver's hook: before each substep integrates, the trucks; and each substep's contacts, where a
// truck's body meets the terrain tiles under her dug-ground patch (the patch is her ground there).
class FDITruckSimCallback
	: public Chaos::TSimCallbackObject<Chaos::FSimCallbackNoInput, Chaos::FSimCallbackNoOutput, Chaos::ESimCallbackOptions::Presimulate | Chaos::ESimCallbackOptions::ContactModification>
{
public:
	virtual void OnContactModification_Internal(Chaos::FCollisionContactModifier& Modifier) override
	{
		if (!Owner) return;
		for (Chaos::FContactPairModifier& Pair : Modifier)
		{
			const Chaos::TVec2<Chaos::FGeometryParticleHandle*> Ps = Pair.GetParticlePair();
			for (int32 k = 0; k < 2; k++)
			{
				const UPrimitiveComponent* A = OwnerOf(Ps[k]);
				const UPrimitiveComponent* B = OwnerOf(Ps[1 - k]);
				const ADITruck* T = A ? Cast<ADITruck>(A->GetOwner()) : nullptr;
				if (!T || A != T->GetRootComponent()) continue;
				bool bOff = false;
				// A rope's bead (a winch line, a tow rope, a lead) never touches her: beads ignore trucks (UDIRopeComponent),
				// and any contact that still comes is dropped. Its ends held fast (a fairlead, a hand), a line carried round
				// her or across her bonnet was pressed into her with no limit and Chaos threw her into the air (0.15.1
				// playtest). Making her immovable to it per contact (ModifyInvMassScale 0) did not stop it: the park test's
				// winch step still threw a Ranger 5 m. What a rope pulls is the recovery sim's cable tension, not its beads.
				bool bOneWay = false;
				if (B && B->GetCollisionObjectType() == DITruckPhysics::RopeChannel)
				{
					Pair.Disable();
					bOff = true;
					bOneWay = true;
				}
				// Two trucks kept apart (a carried truck and her lorry, a truck and her trailer): never in contact.
				if (B && Cast<ADITruck>(B->GetOwner()) && Owner->AreApart(T, B->GetOwner()))
				{
					Pair.Disable();
					bOff = true;
				}
				else if (B && B->ComponentHasTag(DITruckPhysics::TerrainTag))
				{
					const ADIDugGround* D = T->DugGround();
					if (D && D->IsReady() && Pair.GetNumContacts() > 0)
					{
						Chaos::FVec3 P0, P1;
						Pair.GetWorldContactLocations(0, P0, P1);
						if (D->Covers(FVector(P0)))
						{
							Pair.Disable();
							bOff = true;
						}
					}
				}
				if (T == Watched.load())
				{
					FString Tags;
					if (B)
						for (const FName& Tg : B->ComponentTags) Tags += TEXT(" #") + Tg.ToString();
					const FString Key = B ? FString::Printf(TEXT("%s.%s (%s, %s%s)"), B->GetOwner() ? *B->GetOwner()->GetName() : TEXT("?"), *B->GetName(), *B->GetClass()->GetName(),
						*UEnum::GetValueAsString(B->GetCollisionObjectType()), *Tags) : FString(TEXT("(no component)"));
					FScopeLock Lock(&SeenLock);
					DITruckPhysics::FContactSeen& C = Seen.FindOrAdd(Key);
					C.Points += Pair.GetNumContacts();
					C.Disabled += bOff ? Pair.GetNumContacts() : 0;
					C.OneWay += bOneWay ? Pair.GetNumContacts() : 0;
					for (int32 i = 0; i < Pair.GetNumContacts(); i++)
					{
						const double Sep = double(Pair.GetSeparation(i));
						if (Sep < C.MinSeparationCm)
						{
							Chaos::FVec3 P0, P1;
							Pair.GetWorldContactLocations(i, P0, P1);
							C.MinSeparationCm = Sep;
							C.Normal = FVector(Pair.GetWorldNormal(i));
							C.Where = T->GetActorTransform().InverseTransformPosition(FVector(P0));
						}
					}
				}
				break;
			}
		}
	}

	static const UPrimitiveComponent* OwnerOf(const Chaos::FGeometryParticleHandle* P)
	{
		const IPhysicsProxyBase* Proxy = P ? P->PhysicsProxy() : nullptr;
		return Proxy ? Cast<UPrimitiveComponent>(Proxy->GetOwner()) : nullptr;
	}

	UDITruckSubsystem* Owner = nullptr; // (cleared by the game thread before the subsystem goes: UnregisterCallback)

	virtual void OnPreSimulate_Internal() override
	{
		if (!Owner) return;
		Stepping.fetch_add(1);
		Owner->PhysicsSubstep(double(GetDeltaTime_Internal()));
		Stepping.fetch_sub(1);
	}
};

namespace DITruckPhysics
{
bool InStep() { return Stepping.load() > 0; }

void WatchContacts(const AActor* Truck)
{
	Watched.store(Truck);
	FScopeLock Lock(&SeenLock);
	Seen.Reset();
}

void TakeContacts(TMap<FString, FContactSeen>& Out)
{
	FScopeLock Lock(&SeenLock);
	Out = MoveTemp(Seen);
	Seen.Reset();
}

bool FBodyAccess::IsDynamic() const
{
	const Chaos::FRigidBodyHandle_Internal* H = HandleOf(Handle);
	if (!H) return false;
	const Chaos::EObjectStateType St = H->ObjectState();
	return St == Chaos::EObjectStateType::Dynamic || St == Chaos::EObjectStateType::Sleeping;
}

void FBodyAccess::Read(V3& Pos, Quat& Rot, V3& Vel, V3& AngVel) const
{
	const Chaos::FRigidBodyHandle_Internal* H = HandleOf(Handle);
	if (!H) return;
	// (Her centre of mass is her root's origin: ADITruck::ApplyMass puts it there.)
	Pos = DITruckFrame::FromUnreal(FVector(H->X()));
	Rot = DITruckFrame::FromUnreal(FQuat(H->R()));
	Vel = DITruckFrame::FromUnreal(FVector(H->V()));
	AngVel = AxialFromUnreal(FVector(H->W()));
}

void FBodyAccess::Write(const V3& Pos, const Quat& Rot, const V3& Vel, const V3& AngVel) const
{
	Chaos::FRigidBodyHandle_Internal* H = HandleOf(Handle);
	if (!H) return;
	H->SetX(DITruckFrame::ToUnreal(Pos));
	H->SetR(DITruckFrame::ToUnreal(Rot));
	H->SetV(DITruckFrame::ToUnreal(Vel));
	H->SetW(AxialToUnreal(AngVel));
}

void FBodyAccess::AddForceTorque(const V3& Force, const V3& Torque) const
{
	Chaos::FRigidBodyHandle_Internal* H = HandleOf(Handle);
	if (!H) return;
	// N into kg cm/s^2; N m into kg cm^2/s^2.
	H->AddForce(DITruckFrame::ToUnreal(Force), false);
	H->AddTorque(AxialToUnreal(Torque) * 10000.0, false);
}

bool FBodyAccess::IsSleeping() const
{
	const Chaos::FRigidBodyHandle_Internal* H = HandleOf(Handle);
	return H && H->ObjectState() == Chaos::EObjectStateType::Sleeping;
}

void FBodyAccess::Sleep() const
{
	Chaos::FRigidBodyHandle_Internal* H = HandleOf(Handle);
	if (H && H->ObjectState() == Chaos::EObjectStateType::Dynamic) H->SetObjectState(Chaos::EObjectStateType::Sleeping);
}

void FBodyAccess::Wake() const
{
	Chaos::FRigidBodyHandle_Internal* H = HandleOf(Handle);
	if (H && H->ObjectState() == Chaos::EObjectStateType::Sleeping) H->SetObjectState(Chaos::EObjectStateType::Dynamic);
}

FBodyAccess BodyOf(const ADITruck* Truck)
{
	FBodyAccess A;
	const UPrimitiveComponent* Root = Truck ? Cast<UPrimitiveComponent>(Truck->GetRootComponent()) : nullptr;
	const FBodyInstance* BI = Root ? Root->GetBodyInstance() : nullptr;
	Chaos::FSingleParticlePhysicsProxy* Proxy = BI ? BI->ActorHandle : nullptr;
	A.Handle = Proxy ? Proxy->GetPhysicsThreadAPI() : nullptr;
	return A;
}

FDITruckSimCallback* RegisterCallback(UWorld* World, UDITruckSubsystem* Owner)
{
	FPhysScene* Scene = World ? World->GetPhysicsScene() : nullptr;
	Chaos::FPhysicsSolver* Solver = Scene ? Scene->GetSolver() : nullptr;
	if (!Solver) return nullptr;
	FDITruckSimCallback* C = Solver->CreateAndRegisterSimCallbackObject_External<FDITruckSimCallback>();
	if (C) C->Owner = Owner;
	return C;
}

void UnregisterCallback(UWorld* World, FDITruckSimCallback* Callback)
{
	if (!Callback) return;
	// (Cleared first: a substep already queued then does nothing.)
	Callback->Owner = nullptr;
	FPhysScene* Scene = World ? World->GetPhysicsScene() : nullptr;
	Chaos::FPhysicsSolver* Solver = Scene ? Scene->GetSolver() : nullptr;
	if (Solver) Solver->UnregisterAndFreeSimCallbackObject_External(Callback);
}
} // namespace DITruckPhysics

bool FDITruckWheelProbe::Probe(int Wheel, const V3& From, const V3& Dir, double MaxLen, double Radius, double Width, DeadIronSim::WheelHit& Out) const
{
	(void)Width;
	if (bFromCache && Cache)
	{
		if (!Cache->IsValidIndex(Wheel) || !(*Cache)[Wheel].IsSet()) return false;
		Out = (*Cache)[Wheel].GetValue();
		return true;
	}
	if (Cache)
	{
		if (Cache->Num() <= Wheel) Cache->SetNum(Wheel + 1);
		(*Cache)[Wheel].Reset();
	}
	UWorld* W = World.Get();
	if (!W || MaxLen <= 0) return false;
	const FVector Start = DITruckFrame::ToUnreal(From);
	const FVector End = Start + DITruckFrame::DirToUnreal(Dir) * (MaxLen * 100.0);
	FCollisionObjectQueryParams Types;
	Types.AddObjectTypesToQuery(DITruckPhysics::TruckChannel);
	Types.AddObjectTypesToQuery(ECC_PhysicsBody);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DITruckWheel), false);
	for (const AActor* A : Ignore) Params.AddIgnoredActor(A);
	FHitResult Hit;
	// (Small loose things, a fallen wheel nut, a spanner, a can: not something a wheel stands on. Her tyre's
	// hull meets them through Chaos and shoves them aside. 15 Dec: undoing a wheel nut with her on the jack,
	// the falling nut passed under the hanging wheel and her spring took it for the ground: she jumped. A
	// small thing jittering under a tyre made a parked Scout bob.)
	// (By size, a cached field: this runs on the physics thread, where a body's mass can't be read safely.)
	constexpr float SmallestCm = 30.f;
	bool bHit = false;
	for (int32 Tries = 0; Tries < 4; Tries++)
	{
		bHit = W->SweepSingleByObjectType(Hit, Start, End, FQuat::Identity, Types, FCollisionShape::MakeSphere(float(Radius * 100.0)), Params);
		const UPrimitiveComponent* C = bHit ? Hit.GetComponent() : nullptr;
		if (!C || C->Bounds.SphereRadius >= SmallestCm || C->GetCollisionObjectType() == DITruckPhysics::TruckChannel) break;
		Params.AddIgnoredComponent(C);
		bHit = false;
	}
	if (!bHit) return false;
	// (Already inside it as she stands: not something to stand on now; Chaos pushes her bodies apart.)
	if (Hit.bStartPenetrating) return false;
	// (A face steeper than 60 degrees to her "down" is a side, not a top: another truck's flank or a deck's
	// edge. Her wheel's own hull meets it through Chaos; taken as ground, her springs lifted her nose up
	// onto a parked truck she was pushing, 8 Dec.)
	if (FVector::DotProduct(Hit.ImpactNormal, -DITruckFrame::DirToUnreal(Dir).GetSafeNormal()) < 0.5) return false;
	Out.Dist = double(Hit.Distance) / 100.0;
	Out.Point = DITruckFrame::FromUnreal(Hit.ImpactPoint);
	const FVector N = Hit.ImpactNormal;
	Out.Normal = V3(N.X, N.Z, N.Y);
	Out.Ground = false;
	if (Cache) (*Cache)[Wheel] = Out;
	return true;
}
