#include "Workshop/DISprayFx.h"

#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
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
