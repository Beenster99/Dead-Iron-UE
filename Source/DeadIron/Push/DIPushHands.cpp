#include "Push/DIPushHands.h"

#include "Components/CapsuleComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "Game/DICharacter.h"
#include "Game/DIKeys.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Net/UnrealNetwork.h"
#include "Push/DIPushSubsystem.h"
#include "Sim/Push/Push.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"

namespace DIPushHandsDetail
{
const float Heights[] = {115.f, 90.f, 140.f};
// The owner's machine: the "P: push her" line only looking about level (not down into her engine bay).
constexpr float LevelLook = 30.f;
} // namespace DIPushHandsDetail
using namespace DIPushHandsDetail;

UDIPushHands::UDIPushHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's tick clears the prompts, as the trailer's hands: Docs/Kit.md.)
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

UDIPushHands* UDIPushHands::Of(const AActor* Owner) { return Owner ? Owner->FindComponentByClass<UDIPushHands>() : nullptr; }

void UDIPushHands::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDIPushHands, Target);
	DOREPLIFETIME(UDIPushHands, LeanByte);
	DOREPLIFETIME_CONDITION(UDIPushHands, Status, COND_OwnerOnly);
}

void UDIPushHands::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GetOwner() && GetOwner()->HasAuthority() && Target) HostPush(nullptr);
	Super::EndPlay(Reason);
}

APlayerController* UDIPushHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

ADICharacter* UDIPushHands::Character() const { return Cast<ADICharacter>(GetOwner()); }
UDIKitComponent* UDIPushHands::Kit() const { return UDIKitComponent::Of(GetOwner()); }

bool UDIPushHands::Touch(const AActor* Owner, const ADITruck* Only, FVector& OutAt, FVector& OutDir, ADITruck** OutTruck)
{
	const ACharacter* Ch = Cast<ACharacter>(Owner);
	const UCapsuleComponent* Cap = Ch ? Ch->GetCapsuleComponent() : nullptr;
	UWorld* W = Owner ? Owner->GetWorld() : nullptr;
	if (!Cap || !W) return false;
	FVector Dir = Owner->GetActorForwardVector();
	Dir.Z = 0.f;
	if (!Dir.Normalize()) return false;
	const FVector Feet = Cap->GetComponentLocation() - FVector(0, 0, Cap->GetScaledCapsuleHalfHeight());
	const float Far = Cap->GetScaledCapsuleRadius() + Reach;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPushTouch), false, Owner);
	TArray<AActor*> Held;
	Owner->GetAttachedActors(Held);
	Q.AddIgnoredActors(Held);
	for (float H : Heights)
	{
		const FVector From = Feet + FVector(0, 0, H);
		FHitResult Hit;
		if (!W->LineTraceSingleByChannel(Hit, From, From + Dir * Far, ECC_Pawn, Q)) continue;
		ADITruck* T = Cast<ADITruck>(Hit.GetActor());
		if (!T || (Only && T != Only)) continue;
		OutAt = Hit.ImpactPoint;
		OutDir = Dir;
		if (OutTruck) *OutTruck = T;
		return true;
	}
	return false;
}

void UDIPushHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwner()->HasAuthority()) HostTick(DeltaTime);
	if (LocalPC()) Local();
	// The lean the avatar shows, eased (every machine).
	const float Want = Target ? (0.35f + 0.65f * (LeanByte / 255.f)) : 0.f;
	LeanNow = FMath::FInterpTo(LeanNow, Want, DeltaTime, 6.f);
}

// ---- host ----

FString UDIPushHands::HostPush(ADITruck* Truck)
{
	ADICharacter* Me = Character();
	if (!Me) return FString();
	if (Truck)
	{
		if (!IsValid(Truck) || !Truck->Sim()) return FString();
		if (Truck->IsTrailer()) return FString::Printf(TEXT("Walk a trailer by her drawbar (%s at her coupling)"), *FDIPrompts::Key(EDIKey::Work));
		if (Me->IsLying()) return TEXT("Get up first");
		if (const UDIKitComponent* K = Kit(); K && !K->HandsEmpty()) return TEXT("Both hands free to push her: put down what you have");
		if (const DeadIronSim::TruckState* S = Truck->SimState(); S && S->Spec && DeadIronPush::Needed(*S->Spec, DeadIronPush::MassOf(*S)) == 0)
			return TEXT("She's far too heavy to push");
		FVector At, Dir;
		if (!Touch(Me, Truck, At, Dir)) return TEXT("Stand right up to her, facing her, to push");
	}
	Target = Truck;
	Away = 0.f;
	LeanByte = 0;
	Status = FDIPushShown();
	ApplyPace();
	if (UDIPushSubsystem* Sub = UDIPushSubsystem::Get(this)) Sub->HostChanged(this);
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] push: %s %s %s"), *Me->GetName(), Truck ? TEXT("leans on") : TEXT("lets go"), Truck ? *Truck->GetName() : TEXT(""));
	return FString();
}

bool UDIPushHands::HostPusher(FVector& At, FVector& Dir, float& Effort) const
{
	Effort = 0.f;
	if (!Target || !Touch(GetOwner(), Target, At, Dir)) return false;
	// How hard they walk into her: their walking along the way they face (the host has every player's from
	// their moves).
	if (const ACharacter* Ch = Cast<ACharacter>(GetOwner()))
		if (const UCharacterMovementComponent* M = Ch->GetCharacterMovement())
		{
			const FVector A = M->GetCurrentAcceleration();
			const float Most = M->GetMaxAcceleration();
			if (Most > 0.f) Effort = FMath::Clamp(float(FVector::DotProduct(A, Dir)) / Most, 0.f, 1.f);
		}
	return true;
}

void UDIPushHands::HostSetShown(const FDIPushShown& S)
{
	if (Status != S) Status = S;
}

void UDIPushHands::HostTick(float DeltaTime)
{
	if (!Target) return;
	ADICharacter* Me = Character();
	const UDIKitComponent* K = Kit();
	// Let go: she's gone, they got in a truck (no controller of their own now), lay down, took something in
	// hand, or walked off.
	bool bGo = !IsValid(Target) || !Me || (!Me->GetController() && !bStandIn) || Me->IsLying() || (K && !K->HandsEmpty());
	if (!bGo)
	{
		FVector At, Dir;
		if (Touch(Me, Target, At, Dir)) Away = 0.f;
		else
		{
			Away += DeltaTime;
			FVector Near;
			const float D = Target->ActorGetDistanceToCollision(Me->GetActorLocation(), ECC_Pawn, Near);
			if (Away > 1.5f && (D < 0.f || D > LetGoAt)) bGo = true;
		}
	}
	if (bGo)
	{
		HostPush(nullptr);
		return;
	}
	FVector At, Dir;
	float Effort = 0.f;
	HostPusher(At, Dir, Effort);
	const uint8 B = uint8(FMath::RoundToInt(Effort * 255.f));
	if (B != LeanByte) LeanByte = B;
}

void UDIPushHands::ApplyPace()
{
	if (ADICharacter* Me = Character()) Me->SetPushPace(Target ? Pace : 1.f);
}

void UDIPushHands::OnRep_Target()
{
	ApplyPace();
	bAsked = false;
}

void UDIPushHands::ServerPush_Implementation(ADITruck* Truck)
{
	const FString Why = HostPush(Truck);
	if (!Why.IsEmpty()) ClientSay(Why);
}

void UDIPushHands::ClientSay_Implementation(const FString& S)
{
	bAsked = false;
	if (UDIKitComponent* K = Kit()) K->Say(S);
}

// ---- the owner's machine ----

FString UDIPushHands::Line() const
{
	using DeadIronPush::EPlace;
	using DeadIronPush::EWhy;
	const FString Stop = FString::Printf(TEXT("%s: stop pushing"), *FDIPrompts::Key(EDIKey::Push));
	const FDIPushShown& S = Status;
	if (S.Why == FDIPushShown::NotTouching) return FString::Printf(TEXT("Get right up to her to push   %s"), *Stop);
	switch (EWhy(S.Why))
	{
	case EWhy::Handbrake: return FString::Printf(TEXT("Her handbrake is on: let it off in the cab first   %s"), *Stop);
	case EWhy::TooHeavy:
		return FString::Printf(TEXT("She's too heavy for %s: %d of you must push her (%d pushing)   %s"), S.Team <= 1 ? TEXT("one") : TEXT("so few"), int32(S.Want), int32(S.Team), *Stop);
	case EWhy::Never: return FString::Printf(TEXT("She's far too heavy to push   %s"), *Stop);
	default: break;
	}
	// Pushed: in gear she hardly goes; out of the shed less, on soft ground hardly at all.
	if (Target && Target->ShownControls().Gear != 0 && S.Speed < 10)
		return FString::Printf(TEXT("She's in gear: put her in neutral to push her   %s"), *Stop);
	if (EPlace(S.Place) == EPlace::Field && S.Speed < 10)
		return FString::Printf(TEXT("She hardly moves out here: push her on the shed's floor   %s"), *Stop);
	return FString::Printf(TEXT("Pushing: walk into her   %s"), *Stop);
}

void UDIPushHands::Local()
{
	APlayerController* PC = LocalPC();
	ADICharacter* Me = Character();
	UDIKitComponent* K = Kit();
	Facing = nullptr;
	if (!PC || !Me) return;
	if (bAsked)
	{
		AskedFor += GetWorld()->GetDeltaSeconds();
		if (AskedFor > 2.f) bAsked = false;
	}
	const bool bKey = !PC->bShowMouseCursor && (FDIKeys::Just(PC, EDIKey::Push) || FDIKeys::PadJust(PC, EDIKey::Push));
	if (Target)
	{
		if (K) K->SetPrompt(Line());
		if (bKey && !bAsked)
		{
			bAsked = true;
			AskedFor = 0.f;
			ServerPush(nullptr);
		}
		return;
	}
	if (Me->IsLying() || (K && K->PanelOpen())) return;
	FVector At, Dir;
	ADITruck* T = nullptr;
	if (!Touch(Me, nullptr, At, Dir, &T) || !T || T->IsTrailer())
	{
		if (bKey && K) K->Say(TEXT("Stand right up to a vehicle, facing her, to push her"));
		return;
	}
	Facing = T;
	const float Pitch = FRotator::NormalizeAxis(PC->GetControlRotation().Pitch);
	const bool bEmpty = !K || K->HandsEmpty();
	if (K && bEmpty && FMath::Abs(Pitch) < LevelLook) K->SetPrompt(FString::Printf(TEXT("%s: push her"), *FDIPrompts::Key(EDIKey::Push)));
	if (bKey && !bAsked)
	{
		if (!bEmpty)
		{
			if (K) K->Say(TEXT("Both hands free to push her: put down what you have"));
			return;
		}
		bAsked = true;
		AskedFor = 0.f;
		ServerPush(T);
	}
}
