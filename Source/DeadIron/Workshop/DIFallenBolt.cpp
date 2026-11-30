#include "Workshop/DIFallenBolt.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DISoundReach.h"
#include "Sound/SoundBase.h"

namespace DIBoltLook
{
UStaticMesh* Model(EModel M)
{
	static TWeakObjectPtr<UStaticMesh> Cached[5];
	static bool bTried[5] = {false, false, false, false, false};
	const int32 I = int32(M);
	if (!bTried[I])
	{
		bTried[I] = true;
		static const TCHAR* Paths[5] = {
			TEXT("/Game/Workshop/SM_BoltHead.SM_BoltHead"),
			TEXT("/Game/Workshop/SM_Bolt.SM_Bolt"),
			TEXT("/Game/Workshop/SM_ScrewHead.SM_ScrewHead"),
			TEXT("/Game/Workshop/SM_Screw.SM_Screw"),
			TEXT("/Game/Workshop/SM_WheelNut.SM_WheelNut"),
		};
		// Tools/workshop/make_bolt_heads.py (make_wheel_nut.py), imported by Tools/ue_build_workshop.py.
		Cached[I] = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, Paths[I], nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	return Cached[I].Get();
}

FVector UpOf(const UStaticMesh* M)
{
	if (!M) return FVector::UpVector;
	const FBox B = M->GetBoundingBox();
	const FVector E = B.GetExtent(), C = B.GetCenter();
	const int32 Ax = E.X <= E.Y && E.X <= E.Z ? 0 : (E.Y <= E.Z ? 1 : 2);
	FVector Up = FVector::ZeroVector;
	Up[Ax] = C[Ax] >= 0.0 ? 1.0 : -1.0;
	return Up;
}

float LiftOf(bool bScrew) { return bScrew ? 0.7f : 1.6f; }

float SpinAfter(float Seconds, bool bScrew)
{
	// Dead Iron CONFIG.motion: spanner pull 0.35 s through 60 degrees, back 0.2 s; screwdriver twist 0.3 s
	// through 90 degrees, re-grip 0.15 s. The bolt turns on the pull, eased in and out, and waits on the back.
	const float Work = bScrew ? 0.3f : 0.35f;
	const float Back = bScrew ? 0.15f : 0.2f;
	const float Arc = FMath::DegreesToRadians(bScrew ? 90.f : 60.f);
	const float Cycle = Work + Back;
	const float T = FMath::Max(0.f, Seconds);
	const float Whole = FMath::FloorToFloat(T / Cycle);
	const float P = T - Whole * Cycle;
	const float E = P < Work ? FMath::InterpEaseInOut(0.f, 1.f, P / Work, 2.f) : 1.f;
	return (Whole + E) * Arc;
}
} // namespace DIBoltLook

namespace DIFallenBoltDetail
{
// Every one lying in each world, oldest first (this machine's own).
TArray<TWeakObjectPtr<ADIFallenBolt>>& Lying()
{
	static TArray<TWeakObjectPtr<ADIFallenBolt>> All;
	return All;
}
} // namespace DIFallenBoltDetail

ADIFallenBolt::ADIFallenBolt()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	SetReplicates(false);
	Body = CreateDefaultSubobject<UBoxComponent>(TEXT("Body"));
	SetRootComponent(Body);
	// It lands on the floor or the ground (world static) and nothing else: it springs off a truck whose body
	// box it starts inside, and goes down under her, as a bolt dropped from her does.
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionObjectType(ECC_PhysicsBody);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Body->SetNotifyRigidBodyCollision(true);
	Body->SetUseCCD(true);
	Body->SetCanEverAffectNavigation(false);
	Body->SetHiddenInGame(true);
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Body);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
}

int32 ADIFallenBolt::CountIn(const UWorld* W)
{
	int32 N = 0;
	for (const TWeakObjectPtr<ADIFallenBolt>& B : DIFallenBoltDetail::Lying())
		if (B.IsValid() && B->GetWorld() == W) ++N;
	return N;
}

ADIFallenBolt* ADIFallenBolt::Drop(UWorld* W, DIBoltLook::EModel Model, const FTransform& Seat, float Scale)
{
	UStaticMesh* M = DIBoltLook::Model(Model);
	// (The whole bolt or screw once it is out; a head alone if they weren't imported with their shanks.)
	if (!M && Model == DIBoltLook::EModel::Bolt) M = DIBoltLook::Model(DIBoltLook::EModel::BoltHead);
	if (!M && Model == DIBoltLook::EModel::Screw) M = DIBoltLook::Model(DIBoltLook::EModel::ScrewHead);
	if (!W || !M || W->GetNetMode() == NM_DedicatedServer) return nullptr;
	TArray<TWeakObjectPtr<ADIFallenBolt>>& All = DIFallenBoltDetail::Lying();
	All.RemoveAll([](const TWeakObjectPtr<ADIFallenBolt>& B) { return !B.IsValid(); });
	while (CountIn(W) >= MostLying)
	{
		for (int32 I = 0; I < All.Num(); ++I)
			if (All[I]->GetWorld() == W)
			{
				All[I]->Destroy();
				All.RemoveAt(I);
				break;
			}
	}
	const FVector Out = Seat.GetRotation().RotateVector(FVector::UpVector);
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// (Its root's up is the bolt's axis; the model is turned to stand along it.)
	ADIFallenBolt* B = W->SpawnActor<ADIFallenBolt>(ADIFallenBolt::StaticClass(), FTransform(Seat.GetRotation(), Seat.GetLocation() + Out * 2.0), SP);
	if (!B) return nullptr;
	const FVector Up = DIBoltLook::UpOf(DIBoltLook::Model(Model == DIBoltLook::EModel::Bolt ? DIBoltLook::EModel::BoltHead
		: (Model == DIBoltLook::EModel::Screw ? DIBoltLook::EModel::ScrewHead : Model)));
	const FQuat Stand = FQuat::FindBetweenNormals(Up, FVector::UpVector);
	B->Mesh->SetStaticMesh(M);
	B->Mesh->SetRelativeTransform(FTransform(Stand, FVector::ZeroVector, FVector(Scale)));
	// Its box: the model's bounds as it stands (at least 6 mm a side, so it doesn't slip through the floor).
	const FBox Box = M->GetBoundingBox().TransformBy(FTransform(Stand, FVector::ZeroVector, FVector(Scale)));
	B->Body->SetBoxExtent(Box.GetExtent().ComponentMax(FVector(0.3)), false);
	B->Mesh->AddRelativeLocation(-Box.GetCenter());
	B->Body->SetMassOverrideInKg(NAME_None, 0.06f, true);
	B->Body->SetLinearDamping(0.15f);
	B->Body->SetAngularDamping(0.6f);
	B->Body->SetSimulatePhysics(true);
	// Off its hole along the way out and up, tumbling.
	B->Body->SetPhysicsLinearVelocity(Out * 50.f + FVector(0.f, 0.f, 60.f) + FMath::VRand() * 8.f);
	B->Body->SetPhysicsAngularVelocityInRadians(FVector(FMath::FRandRange(-7.f, 7.f), FMath::FRandRange(-7.f, 7.f), 9.f));
	B->Body->OnComponentHit.AddDynamic(B, &ADIFallenBolt::OnHit);
	B->StartAt = Seat.GetLocation();
	B->Born = W->GetTimeSeconds();
	All.Add(B);
	return B;
}

void ADIFallenBolt::OnHit(UPrimitiveComponent*, AActor*, UPrimitiveComponent*, FVector, const FHitResult& Hit)
{
	// A tink on the floor as it lands, and once more on the bounce (Dead Iron's 'tink' when one came free).
	if (Tinks >= 2 || !Body) return;
	const float Speed = Body->GetPhysicsLinearVelocity().Size();
	if (Speed < 40.f) return;
	++Tinks;
	static TWeakObjectPtr<USoundBase> Clinks[8];
	const int32 K = FMath::RandRange(0, 7);
	if (!Clinks[K].IsValid())
	{
		const FString Path = FString::Printf(TEXT("/Game/Workshop/Sounds/clink_A_%02d.clink_A_%02d"), K, K);
		Clinks[K] = Cast<USoundBase>(StaticLoadObject(USoundBase::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	if (USoundBase* S = Clinks[K].Get())
		DISoundReach::PlayAt(this, S, Hit.ImpactPoint, DeadIronSim::EReach::Hand, Tinks == 1 ? 0.55f : 0.3f, FMath::FRandRange(1.35f, 1.6f));
}

void ADIFallenBolt::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Body || bResting) return;
	const double Age = GetWorld()->GetTimeSeconds() - Born;
	// Fell through the world (nothing static under it): gone.
	if (GetActorLocation().Z < StartAt.Z - 3000.0 || (Age > 20.0 && !Body->IsAnyRigidBodyAwake() && GetActorLocation().Z < StartAt.Z - 2000.0))
	{
		Destroy();
		return;
	}
	// Come to rest: it lies there, its physics put to sleep for good (it costs nothing lying about).
	const bool bStill = Body->GetPhysicsLinearVelocity().SizeSquared() < 4.0 && Body->GetPhysicsAngularVelocityInRadians().SizeSquared() < 0.25;
	Still = bStill ? Still + DeltaSeconds : 0.f;
	if ((Still > 0.5f && Age > 0.4) || (Age > 0.4 && !Body->IsAnyRigidBodyAwake()) || Age > 12.0)
	{
		bResting = true;
		Body->SetSimulatePhysics(false);
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SetActorTickEnabled(false);
	}
}
