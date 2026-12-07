#include "Bench/DIPartsWasher.h"

#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIEngineAudio.h"
#include "Game/DISoundReach.h"
#include "Net/UnrealNetwork.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Workshop/DILoosePart.h"

namespace DIPartsWasherDetail
{
const TCHAR* UpgradeId = TEXT("parts_washer");
// Its kit points (Data/Upgrades/Models/kit_points.json parts_washer: cm, x across, y up, z out of its front).
const FVector TrayK(0.0, 81.6, 0.0);
const FVector SwitchK(-49.0, 67.0, 11.9);
FVector Kit(const FVector& K) { return FVector(K.X, K.Z, K.Y); }
} // namespace DIPartsWasherDetail
using namespace DIPartsWasherDetail;

ADIPartsWasher::ADIPartsWasher()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIPartsWasher::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIPartsWasher, bPump);
}

ADIPartsWasher* ADIPartsWasher::Find(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<ADIPartsWasher> It(W); It; ++It) return *It;
	return nullptr;
}

ADIPartsWasher* ADIPartsWasher::HostEnsure(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client) return nullptr;
	if (ADIPartsWasher* Have = Find(World)) return Have;
	UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(World);
	if (!Up || Up->PropsOf(UpgradeId).Num() == 0) return nullptr;
	return World->SpawnActor<ADIPartsWasher>(ADIPartsWasher::StaticClass(), FTransform::Identity);
}

AActor* ADIPartsWasher::Prop() const
{
	UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(this);
	if (!Up || !Up->Owns(UpgradeId)) return nullptr;
	if (!PropFound.IsValid())
	{
		const TArray<AActor*> Props = Up->PropsOf(UpgradeId);
		PropFound = Props.Num() > 0 ? Props[0] : nullptr;
	}
	return PropFound.Get();
}

bool ADIPartsWasher::IsInUse() const
{
	const AActor* P = Prop();
	return P && !P->IsHidden();
}

FVector ADIPartsWasher::OnProp(const FVector& K) const
{
	const AActor* P = Prop();
	return P ? P->GetActorTransform().TransformPosition(Kit(K)) : GetActorLocation();
}

FVector ADIPartsWasher::TrayAt() const { return OnProp(TrayK); }
FVector ADIPartsWasher::SwitchAt() const { return OnProp(SwitchK); }

ADILoosePart* ADIPartsWasher::InTray() const
{
	const AActor* P = Prop();
	if (!P) return nullptr;
	for (TActorIterator<ADILoosePart> It(GetWorld()); It; ++It)
		if (It->StowedOn() == P) return *It;
	return nullptr;
}

FString ADIPartsWasher::Refusal(const ADILoosePart* L)
{
	if (!L) return TEXT("Carry a dirty part here to lay it in the tray");
	FVector Mid, Size;
	L->MeshBox(Mid, Size);
	if (Size.GetMax() > MostCm) return FString::Printf(TEXT("The %s is too big for the parts washer's tray"), *L->Label());
	return FString();
}

void ADIPartsWasher::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() != NM_DedicatedServer)
		if (USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Workshop"), TEXT("washer_motor_0")))
		{
			// (A layer of its own: the pressure washer's motor, small and high, for its little pump.)
			PumpVoice = NewObject<UAudioComponent>(this);
			PumpVoice->bAutoActivate = false;
			PumpVoice->SetupAttachment(GetRootComponent());
			PumpVoice->SetSound(S);
			PumpVoice->SetPitchMultiplier(1.6f);
			PumpVoice->SetVolumeMultiplier(0.35f);
			DISoundReach::Apply(PumpVoice, DeadIronSim::EReach::Tool);
			PumpVoice->RegisterComponent();
		}
}

void ADIPartsWasher::Tick(float Dt)
{
	Super::Tick(Dt);
	AActor* P = Prop();
	const bool bShow = P && !P->IsHidden();
	if (P) SetActorLocation(OnProp(SwitchK));
	if (HasAuthority() && !bShow && bPump)
	{
		bPump = false;
		ForceNetUpdate();
	}
	if (PumpVoice)
	{
		if (bPump && bShow && !PumpVoice->IsPlaying()) PumpVoice->Play();
		if ((!bPump || !bShow) && PumpVoice->IsPlaying()) PumpVoice->FadeOut(0.3f, 0.f);
	}
}

void ADIPartsWasher::HostSwitch()
{
	if (!HasAuthority()) return;
	bPump = !bPump;
	ForceNetUpdate();
}

bool ADIPartsWasher::HostLay(ADILoosePart* L, FString& Why)
{
	Why = Refusal(L);
	AActor* P = Prop();
	if (!P) Why = TEXT("There's no parts washer");
	if (Why.IsEmpty())
		if (const ADILoosePart* In = InTray())
			if (In != L) Why = FString::Printf(TEXT("The tray has the %s in it: take it out first"), *In->Label());
	if (!Why.IsEmpty()) return false;
	// Lying flat (its thinnest way up), its long way across the tank, its bottom on the tray.
	const UStaticMeshComponent* M = L->MeshComponent();
	const FBox Box = M && M->GetStaticMesh() ? M->GetStaticMesh()->GetBoundingBox() : FBox(FVector::ZeroVector, FVector::ZeroVector);
	const FVector Size = Box.GetSize();
	FRotator Lay = FRotator::ZeroRotator;
	if (Size.Z > FMath::Min(Size.X, Size.Y)) Lay = Size.X < Size.Y ? FRotator(0.f, 0.f, 90.f) : FRotator(90.f, 0.f, 0.f);
	const FVector TS = Box.TransformBy(FTransform(Lay)).GetSize();
	if (TS.Y > TS.X) Lay = (FQuat(FRotator(0.f, 90.f, 0.f)) * FQuat(Lay)).Rotator();
	const FQuat Q = P->GetActorQuat() * FQuat(Lay);
	const FBox World = Box.TransformBy(FTransform(Q));
	const FVector Foot(World.GetCenter().X, World.GetCenter().Y, World.Min.Z);
	L->HostStow(P, FTransform(Q, TrayAt() - Foot + FVector(0, 0, 0.5)));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] parts washer: the %s laid in its tray (grime %.2f)"), *L->Label(), L->Finish().Grime);
	return true;
}

void ADIPartsWasher::HostScrubbed(ADILoosePart* L, float Share)
{
	if (!HasAuthority() || !L || L != InTray() || Share < Finish || L->Finish().Grime <= 0.01f) return;
	FDIPartFinish F = L->Finish();
	F.Grime = 0.f;
	L->HostSetFinish(F);
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] parts washer: the %s is clean (%.0f%% scrubbed)"), *L->Label(), Share * 100.f);
}
