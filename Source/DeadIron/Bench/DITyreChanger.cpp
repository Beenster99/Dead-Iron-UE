#include "Bench/DITyreChanger.h"

#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIEngineAudio.h"
#include "Game/DISoundReach.h"
#include "Net/UnrealNetwork.h"
#include "Sim/Bench/Tyres.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Workshop/DILoosePart.h"

namespace DITyreChangerDetail
{
using namespace DeadIronBench::Tyres;
const TCHAR* UpgradeId = TEXT("tyre_changer");
// Its kit points (Data/Upgrades/Models/kit_points.json tyre_changer: cm, x across, y up, z out of its front).
const FVector ChuckK(-18.0, 80.0, 0.0);
const FVector ButtonK[4] = {FVector(55.0, 107.5, 51.5), FVector(55.0, 102.5, 51.5), FVector(55.0, 97.5, 51.5), FVector(55.0, 92.5, 51.5)};
FVector Kit(const FVector& K) { return FVector(K.X, K.Z, K.Y); }
bool IsWheel(const ADILoosePart* L) { return L && L->Part().ToString().StartsWith(TEXT("wheel")); }
} // namespace DITyreChangerDetail
using namespace DITyreChangerDetail;

ADITyreChanger::ADITyreChanger()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADITyreChanger::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADITyreChanger, StepNow);
	DOREPLIFETIME(ADITyreChanger, WorkDone);
}

ADITyreChanger* ADITyreChanger::Find(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<ADITyreChanger> It(W); It; ++It) return *It;
	return nullptr;
}

ADITyreChanger* ADITyreChanger::HostEnsure(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client) return nullptr;
	if (ADITyreChanger* Have = Find(World)) return Have;
	UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(World);
	if (!Up || Up->PropsOf(UpgradeId).Num() == 0) return nullptr;
	return World->SpawnActor<ADITyreChanger>(ADITyreChanger::StaticClass(), FTransform::Identity);
}

bool ADITyreChanger::Owned(const UObject* WorldContext)
{
	const UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(WorldContext);
	return Up && Up->Owns(UpgradeId);
}

AActor* ADITyreChanger::Prop() const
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

bool ADITyreChanger::IsInUse() const
{
	const AActor* P = Prop();
	return P && !P->IsHidden();
}

FVector ADITyreChanger::OnProp(const FVector& K) const
{
	const AActor* P = Prop();
	return P ? P->GetActorTransform().TransformPosition(Kit(K)) : GetActorLocation();
}

FVector ADITyreChanger::ChuckAt() const { return OnProp(ChuckK); }
FVector ADITyreChanger::ButtonAt(int32 B) const { return OnProp(ButtonK[FMath::Clamp(B, 0, 3)]); }

FString ADITyreChanger::ButtonName(int32 B)
{
	static const TCHAR* Names[4] = {TEXT("Clamp"), TEXT("Bead"), TEXT("Turn"), TEXT("Inflate")};
	return Names[FMath::Clamp(B, 0, 3)];
}

ADILoosePart* ADITyreChanger::OnTable() const
{
	const AActor* P = Prop();
	if (!P) return nullptr;
	for (TActorIterator<ADILoosePart> It(GetWorld()); It; ++It)
		if (It->StowedOn() == P) return *It;
	return nullptr;
}

FString ADITyreChanger::Refusal(const ADILoosePart* L)
{
	if (!L) return TEXT("Carry a wheel off a truck here to lay it on the turntable");
	if (!IsWheel(L)) return FString::Printf(TEXT("Only a wheel goes on the tyre changer, not the %s"), *L->Label());
	if (L->FaultOf(TEXT("broken")) > 0.5f) return TEXT("Its rim is cracked and buckled: a new tyre won't hold. Order a new wheel from the parts book");
	return FString();
}

FString ADITyreChanger::NextWords() const
{
	FString S = UTF8_TO_TCHAR(Next(EStep(StepNow)));
	if (StepNow == int32(EStep::OldOff))
	{
		const UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
		S += FString::Printf(TEXT(" (%d pounds)"), C ? C->Dear(NewTyre) : NewTyre);
	}
	return S;
}

void ADITyreChanger::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() != NM_DedicatedServer)
		if (USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Workshop"), TEXT("washer_motor_0")))
		{
			// (Its turntable's motor and pump: the pressure washer's motor, slow and low.)
			Voice = NewObject<UAudioComponent>(this);
			Voice->bAutoActivate = false;
			Voice->SetupAttachment(GetRootComponent());
			Voice->SetSound(S);
			Voice->SetPitchMultiplier(0.55f);
			Voice->SetVolumeMultiplier(0.45f);
			DISoundReach::Apply(Voice, DeadIronSim::EReach::Tool);
			Voice->RegisterComponent();
		}
}

void ADITyreChanger::Tick(float Dt)
{
	Super::Tick(Dt);
	AActor* P = Prop();
	if (P) SetActorLocation(ChuckAt());
	const UWorld* W = GetWorld();
	const double Now = W ? W->GetTimeSeconds() : 0.0;
	if (HasAuthority())
	{
		// The wheel taken off the table (or none laid): empty again, and a held button let go loses its work.
		const ADILoosePart* On = P ? OnTable() : nullptr;
		const int32 Want = !On ? int32(EStep::Empty) : (StepNow == int32(EStep::Empty) ? int32(EStep::Laid) : StepNow);
		if (Want != StepNow)
		{
			StepNow = Want;
			WorkDone = 0.f;
			WorkButton = -1;
			ForceNetUpdate();
		}
		if (WorkDone > 0.f && Now - LastHeldAt > 0.6)
		{
			WorkDone = 0.f;
			WorkButton = -1;
			ForceNetUpdate();
		}
	}
	if (Voice)
	{
		const bool bRun = WorkDone > 0.f && P && !P->IsHidden();
		if (bRun && !Voice->IsPlaying()) Voice->Play();
		if (!bRun && Voice->IsPlaying()) Voice->FadeOut(0.25f, 0.f);
	}
}

bool ADITyreChanger::HostLay(ADILoosePart* L, FString& Why)
{
	Why = Refusal(L);
	AActor* P = Prop();
	if (!P) Why = TEXT("There's no tyre changer");
	if (Why.IsEmpty())
		if (const ADILoosePart* In = OnTable())
			if (In != L) Why = FString::Printf(TEXT("The turntable has the %s on it: take it off first"), *In->Label());
	if (!Why.IsEmpty()) return false;
	// Lying flat, its thinnest way (the wheel's axle) up, centred on the chuck.
	const UStaticMeshComponent* M = L->MeshComponent();
	const FBox Box = M && M->GetStaticMesh() ? M->GetStaticMesh()->GetBoundingBox() : FBox(FVector::ZeroVector, FVector::ZeroVector);
	const FVector Size = Box.GetSize();
	FRotator Lay = FRotator::ZeroRotator;
	if (Size.Z > FMath::Min(Size.X, Size.Y)) Lay = Size.X < Size.Y ? FRotator(90.f, 0.f, 0.f) : FRotator(0.f, 0.f, 90.f);
	const FQuat Q = P->GetActorQuat() * FQuat(Lay);
	const FBox World = Box.TransformBy(FTransform(Q));
	const FVector Foot(World.GetCenter().X, World.GetCenter().Y, World.Min.Z);
	L->HostStow(P, FTransform(Q, ChuckAt() - Foot + FVector(0, 0, 0.5)));
	StepNow = int32(EStep::Laid);
	WorkDone = 0.f;
	WorkButton = -1;
	ForceNetUpdate();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] tyre changer: the %s laid on it (tread %.2f)"), *L->Label(), L->FaultOf(TEXT("tread")));
	return true;
}

void ADITyreChanger::HostNewTyre(ADILoosePart* L)
{
	if (!L) return;
	TArray<FDIPartFault> Kept;
	for (const FDIPartFault& F : L->Faults())
		if (!NewTyreClears(TCHAR_TO_UTF8(*F.Name.ToString()))) Kept.Add(F);
	L->HostSetRecord(L->Wear(), Kept);
}

bool ADITyreChanger::HostButton(int32 Button, float Held, FString& Why)
{
	if (!HasAuthority()) return false;
	ADILoosePart* L = OnTable();
	if (!L || Button < 0 || Button > 3)
	{
		Why = TEXT("Lay a wheel off a truck on the turntable first");
		return false;
	}
	const EStep S = EStep(StepNow);
	const EButton B = EButton(Button);
	const double Need = HoldFor(S, B);
	if (Need < 0)
	{
		Why = NextWords();
		return false;
	}
	// A new tyre is paid for as it goes on (the first moment Turn is held over a bare rim).
	if (Buys(S, B) && (WorkButton != Button || WorkDone <= 0.f))
	{
		UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
		FString No;
		if (!C || !C->HostCharge(TEXT("Shed: a new tyre"), C->Dear(NewTyre), &No))
		{
			Why = No.IsEmpty() ? TEXT("The team's money isn't here") : No;
			return false;
		}
	}
	if (WorkButton != Button) WorkDone = 0.f;
	WorkButton = Button;
	LastHeldAt = GetWorld()->GetTimeSeconds();
	WorkDone = Need <= 0.0 ? 1.f : FMath::Min(1.f, WorkDone + float(FMath::Max(0.f, Held) / Need));
	if (WorkDone >= 1.f)
	{
		const EStep To = After(S, B);
		StepNow = int32(To);
		WorkDone = 0.f;
		WorkButton = -1;
		if (To == EStep::OldOff)
		{
			// (A bare rim: lifted off now, it's a wheel with no tyre.)
			TArray<FDIPartFault> F = L->Faults();
			F.RemoveAll([](const FDIPartFault& X) { return X.Name == TEXT("noTyre"); });
			FDIPartFault Bare;
			Bare.Name = TEXT("noTyre");
			Bare.Amount = 1.f;
			F.Add(Bare);
			L->HostSetRecord(L->Wear(), F);
		}
		if (To == EStep::NewOn) HostNewTyre(L);
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] tyre changer: %s done, the %s now: %hs"), *ButtonName(Button), *L->Label(), Next(To));
	}
	ForceNetUpdate();
	return true;
}
