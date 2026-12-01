#include "Workshop/DISprayFx.h"

#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "Jet/DIJetFx.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DISprayJob.h"
#include "Workshop/DIWorkshopHands.h"

UDISprayFxSubsystem* UDISprayFxSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDISprayFxSubsystem>() : nullptr;
}

bool UDISprayFxSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDISprayFxSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDISprayFxSubsystem, STATGROUP_Tickables); }

void UDISprayFxSubsystem::Tick(float DeltaTime)
{
	if (!GetWorld() || GetWorld()->GetNetMode() == NM_DedicatedServer) return;
	FeedJets(DeltaTime);
	Piles.Step(DeltaTime);
	DrawPile(DeltaTime);
}

ADIJetFx* UDISprayFxSubsystem::JetOf(const UDIWorkshopHands* H) const
{
	for (const TPair<TWeakObjectPtr<UDIWorkshopHands>, TWeakObjectPtr<ADIJetFx>>& KV : Jets)
		if (KV.Key.Get() == H) return KV.Value.Get();
	return nullptr;
}

bool UDISprayFxSubsystem::NozzleOf(const UDIWorkshopHands* H, FVector& OutNozzle, FVector& OutDir)
{
	const APawn* P = H ? Cast<APawn>(H->GetOwner()) : nullptr;
	if (!P) return false;
	FVector Eye;
	if (!H->LocalAim(Eye, OutDir))
	{
		Eye = P->GetPawnViewLocation();
		OutDir = P->GetBaseAimRotation().Vector();
	}
	// (The gun in the right hand, low and ahead of the eye.)
	const FVector Right = FVector::CrossProduct(FVector::UpVector, OutDir).GetSafeNormal();
	OutNozzle = Eye + OutDir * 42.0 + Right * 13.0 - FVector(0, 0, 14.0);
	return true;
}

void UDISprayFxSubsystem::FeedJets(float Dt)
{
	UWorld* W = GetWorld();
	TSet<TWeakObjectPtr<UDIWorkshopHands>> Seen;
	for (TActorIterator<APawn> It(W); It; ++It)
	{
		UDIWorkshopHands* H = It->FindComponentByClass<UDIWorkshopHands>();
		if (!H) continue;
		const uint8 F = H->FiringNow();
		TWeakObjectPtr<ADIJetFx>* Have = Jets.Find(H);
		if (!F && (!Have || !Have->IsValid())) continue;
		Seen.Add(H);
		FVector Nozzle, Dir;
		if (!NozzleOf(H, Nozzle, Dir)) continue;
		ADIJetFx* Fx = Have ? Have->Get() : nullptr;
		if (!Fx && F)
		{
			FActorSpawnParameters SP;
			SP.ObjectFlags |= RF_Transient;
			Fx = W->SpawnActor<ADIJetFx>(ADIJetFx::StaticClass(), FTransform(Nozzle), SP);
			Jets.Add(H, Fx);
		}
		if (!Fx) continue;
		// What it meets: the job's own hit on the sprayer's machine, else the world's (a part held up too).
		FDIJetAim A;
		A.Nozzle = Nozzle;
		A.Dir = Dir;
		A.bFiring = F != 0;
		A.bGrit = F == 2;
		A.Colour = H->JetColourNow();
		const FDISprayJob* J = H->LiveJob();
		FVector At;
		if (J && J->Hit(At))
		{
			A.bHit = true;
			A.At = At;
			A.Normal = -Dir;
		}
		else
		{
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIJetAim), false);
			Q.AddIgnoredActor(*It);
			FHitResult Hit;
			if (W->LineTraceSingleByChannel(Hit, Nozzle, Nozzle + Dir * 220.0, ECC_Visibility, Q))
			{
				A.bHit = true;
				A.At = Hit.ImpactPoint;
				A.Normal = Hit.ImpactNormal;
			}
		}
		// (The floor under it, for the dust and grit to settle on.)
		{
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIJetFloor), false);
			Q.AddIgnoredActor(*It);
			if (ADILoosePart* Up = H->WorkHolding() ? H->Carrying() : nullptr) Q.AddIgnoredActor(Up);
			const FVector From = A.bHit ? A.At : Nozzle;
			FHitResult Floor;
			if (W->LineTraceSingleByChannel(Floor, From, From - FVector(0, 0, 400.0), ECC_Visibility, Q)) A.FloorZ = Floor.ImpactPoint.Z;
		}
		Fx->Feed(A, Dt);
		// What came off: grit with the old paint and rust it took off, or a little overspray, falls under it.
		const int32 NewHits = Fx->TakeNewHits();
		if (NewHits > 0 && A.bHit && A.FloorZ > -1e8 && (Fx->IsGrit() || Fx->IsPaint()))
		{
			const DeadIronSim::V3 HitAt(A.At.X, A.At.Y, A.At.Z);
			if (Fx->IsGrit()) Piles.Drop(DeadIronJet::EPile::Grit, HitAt, A.FloorZ, NewHits, 0.62, 0.57, 0.49, 0.5);
			else
			{
				const FLinearColor C(A.Colour);
				Piles.Drop(DeadIronJet::EPile::Overspray, HitAt, A.FloorZ, NewHits, C.R, C.G, C.B);
			}
		}
	}
	// Jets whose tool has gone: let what's in the air settle, then away.
	for (auto It = Jets.CreateIterator(); It; ++It)
	{
		ADIJetFx* Fx = It.Value().Get();
		if (!Fx)
		{
			It.RemoveCurrent();
			continue;
		}
		if (!Seen.Contains(It.Key()))
		{
			FDIJetAim Off;
			Fx->Feed(Off, Dt);
		}
		if (!Fx->Busy() && (!It.Key().IsValid() || !It.Key()->FiringNow()))
		{
			Fx->Destroy();
			It.RemoveCurrent();
		}
	}
}

void UDISprayFxSubsystem::DrawPile(float Dt)
{
	PileWait -= Dt;
	if (!Piles.Changed() || PileWait > 0.f) return;
	PileWait = 0.25f;
	UWorld* W = GetWorld();
	if (!PileMesh && !bPileTried)
	{
		bPileTried = true;
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rooms/M_JetPile.M_JetPile"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh || !Mat)
		{
			UE_LOG(LogTemp, Warning, TEXT("[DeadIron] spray: /Game/Rooms/M_JetPile missing (run Tools/jet/ue_jet.py): what comes off the work isn't drawn"));
			return;
		}
		FActorSpawnParameters SP;
		SP.ObjectFlags |= RF_Transient;
		PileActor = W->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SP);
		if (!PileActor) return;
		PileActor->Tags.Add(TEXT("DINotGround"));
		PileMesh = NewObject<UInstancedStaticMeshComponent>(PileActor, TEXT("Piles"));
		PileMesh->SetMobility(EComponentMobility::Movable);
		PileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PileMesh->SetCastShadow(false);
		PileMesh->NumCustomDataFloats = 4;
		PileMesh->ComponentTags.Add(TEXT("DINotGround"));
		PileMesh->SetStaticMesh(Mesh);
		PileMesh->SetMaterial(0, Mat);
		PileActor->SetRootComponent(PileMesh);
		PileMesh->RegisterComponent();
		PileMesh->SetWorldTransform(FTransform::Identity);
	}
	if (!PileMesh) return;
	Piles.Taken();
	// One flat disc a heap (the engine's 1 m plane), just over the floor; the material draws it as
	// specks DeadIronJet::Pile::Speck across, as many as its cover (custom data 3), thinning to its rim.
	// (Each a hair higher than the last, so overlapping discs never fight.)
	const std::vector<DeadIronJet::Heap>& Heaps = Piles.Heaps();
	TArray<FTransform> Xf;
	Xf.Reserve(int32(Heaps.size()));
	for (int32 I = 0; I < int32(Heaps.size()); ++I)
	{
		const DeadIronJet::Heap& H = Heaps[size_t(I)];
		const double D = 2.0 * H.Radius() / 100.0;
		const double Z = H.At.z + DeadIronJet::Pile::DrawLift + 0.002 * (I % 25);
		Xf.Add(FTransform(FQuat::Identity, FVector(H.At.x, H.At.y, Z), FVector(D, D, 1.0)));
	}
	PileMesh->ClearInstances();
	if (Xf.Num() > 0) PileMesh->AddInstances(Xf, false, true);
	for (int32 I = 0; I < Xf.Num(); ++I)
	{
		const DeadIronJet::Heap& H = Heaps[size_t(I)];
		PileMesh->SetCustomDataValue(I, 0, float(H.R), false);
		PileMesh->SetCustomDataValue(I, 1, float(H.G), false);
		PileMesh->SetCustomDataValue(I, 2, float(H.B), false);
		PileMesh->SetCustomDataValue(I, 3, float(H.Cover()), I + 1 == Xf.Num());
	}
	PileMesh->SetVisibility(Xf.Num() > 0);
	Drawn = Xf.Num();
}
