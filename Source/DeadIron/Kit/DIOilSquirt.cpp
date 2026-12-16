#include "Kit/DIOilSquirt.h"

#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/DISoundReach.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Jet/DIJetFx.h"
#include "Leak/DIOilSpots.h"
#include "Sound/SoundBase.h"

namespace DIOilSquirtDetail
{
USoundBase* SoundOf(const TCHAR* Name)
{
	// /Game/Workshop/Sounds (Tools/ue_build_workshop.py imports Data/Sounds/Workshop).
	static TMap<FString, TWeakObjectPtr<USoundBase>> Cache;
	if (const TWeakObjectPtr<USoundBase>* Found = Cache.Find(Name)) return Found->Get();
	const FString Path = FString::Printf(TEXT("/Game/Workshop/Sounds/%s.%s"), Name, Name);
	USoundBase* S = Cast<USoundBase>(StaticLoadObject(USoundBase::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
	if (S) S->AddToRoot();
	Cache.Add(Name, S);
	return S;
}
} // namespace DIOilSquirtDetail
using namespace DIOilSquirtDetail;

FLinearColor FDIOilSquirt::OilColour()
{
	// Penetrating oil in the light: a clear deep amber (linear). It was the jet's default sand colour, which
	// vanished against rust.
	return FLinearColor(0.16f, 0.075f, 0.012f);
}

bool FDIOilSquirt::NozzleOf(const UDIKitComponent* Kit, FVector& OutAt, FVector& OutDir)
{
	const APawn* P = Kit ? Cast<APawn>(Kit->GetOwner()) : nullptr;
	const UStaticMeshComponent* M = Kit ? Kit->InHandMesh() : nullptr;
	if (!P || !M || !M->IsVisible() || M->bHiddenInGame || !M->GetStaticMesh()) return false;
	// Which way: where they're looking (the owner's own view; the others' as replicated).
	FVector Eye = P->GetPawnViewLocation();
	FRotator Rot = P->GetBaseAimRotation();
	if (const APlayerController* PC = Cast<APlayerController>(P->GetController()); PC && PC->IsLocalController()) PC->GetPlayerViewPoint(Eye, Rot);
	OutDir = Rot.Vector();
	if (M->DoesSocketExist(TEXT("Nozzle")))
	{
		OutAt = M->GetSocketLocation(TEXT("Nozzle"));
		return true;
	}
	// (A mesh from before the socket: the far end of the straw, which sticks out furthest along the can's
	// working end, +x, near its top.)
	const FBox B = M->GetStaticMesh()->GetBoundingBox();
	OutAt = M->GetComponentTransform().TransformPosition(FVector(B.Max.X, B.GetCenter().Y, B.Max.Z - 0.9f));
	return true;
}

void FDIOilSquirt::Tick(UDIKitComponent* Kit, bool bOn, float Dt)
{
	if (!Kit || !Kit->GetOwner()) return;
	UWorld* W = Kit->GetWorld();
	if (!W) return;
	FVector At, Dir;
	const bool bAim = NozzleOf(Kit, At, Dir);
	bOn = bOn && bAim;
	// The sound: the actuator's click and the spray catching, the spray held, the valve shutting.
	if (bOn != bWas)
	{
		UAudioComponent* L = Loop.Get();
		if (bOn)
		{
			if (USoundBase* S = SoundOf(TEXT("oil_squirt_on_0"))) DISoundReach::PlayAt(Kit, S, At, DeadIronSim::EReach::Hand);
			if (!L)
			{
				L = NewObject<UAudioComponent>(Kit->GetOwner());
				L->bAutoActivate = false;
				DISoundReach::Apply(L, DeadIronSim::EReach::Hand);
				L->SetupAttachment(Kit->GetOwner()->GetRootComponent());
				L->RegisterComponent();
				Loop = L;
			}
			if (USoundBase* S = SoundOf(TEXT("oil_squirt_0")))
			{
				L->SetSound(S);
				L->FadeIn(0.06f);
			}
		}
		else
		{
			if (L && L->IsPlaying()) L->FadeOut(0.08f, 0.f);
			if (USoundBase* S = SoundOf(TEXT("oil_squirt_off_0"))) DISoundReach::PlayAt(Kit, S, bAim ? At : Kit->GetOwner()->GetActorLocation(), DeadIronSim::EReach::Hand);
		}
		bWas = bOn;
	}
	if (UAudioComponent* L = Loop.Get(); L && bAim) L->SetWorldLocation(At);
	// The jet.
	ADIJetFx* J = Fx.Get();
	if (!J && !bOn) return;
	if (!J)
	{
		FActorSpawnParameters SP;
		SP.ObjectFlags |= RF_Transient;
		J = W->SpawnActor<ADIJetFx>(ADIJetFx::StaticClass(), FTransform(At), SP);
		Fx = J;
		if (!J) return;
	}
	FDIJetAim A;
	A.Nozzle = bAim ? At : Kit->GetOwner()->GetActorLocation();
	A.Dir = Dir;
	A.bFiring = bOn;
	A.bGrit = false;
	A.bOil = true;
	A.Colour = OilColour().ToFColor(true);
	if (bOn)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIOilSquirt), false);
		Q.AddIgnoredActor(Kit->GetOwner());
		FHitResult Hit;
		if (W->LineTraceSingleByChannel(Hit, At, At + Dir * 150.0, ECC_Visibility, Q))
		{
			A.bHit = true;
			A.At = Hit.ImpactPoint;
			A.Normal = Hit.ImpactNormal;
			// Where it lands, the part is wetted (Leak/DIOilSpots): dark, deep and glossy on rust.
			if (UDIOilSpots* Spots = UDIOilSpots::Get(W)) Spots->Land(Hit.GetComponent(), Hit.ImpactPoint, Hit.ImpactNormal, MlPerSecond * Dt);
		}
	}
	J->Feed(A, Dt);
	if (!bOn && !J->Busy())
	{
		J->Destroy();
		Fx = nullptr;
	}
}

void FDIOilSquirt::End()
{
	if (ADIJetFx* J = Fx.Get()) J->Destroy();
	Fx = nullptr;
	if (UAudioComponent* L = Loop.Get()) L->Stop();
	bWas = false;
}

int32 FDIOilSquirt::Drops() const
{
	const ADIJetFx* J = Fx.Get();
	return J ? J->InAir() : 0;
}

bool FDIOilSquirt::Sounding() const
{
	const UAudioComponent* L = Loop.Get();
	return L && L->IsPlaying() && bWas;
}
