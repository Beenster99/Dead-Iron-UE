#include "Haul/DIHaulHands.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Haul/DIHaulSubsystem.h"
#include "Haul/DITruckRamps.h"
#include "Kit/DIKitComponent.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

UDIHaulHands::UDIHaulHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears the line other areas add to its prompt, and before the
	// workshop looks, so its claim on the click at her tail is in: Docs/Kit.md, ClaimAim.)
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

APlayerController* UDIHaulHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

UDIKitComponent* UDIHaulHands::Kit() const { return UDIKitComponent::Of(GetOwner()); }

void UDIHaulHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (UDIKitComponent* K = Kit(); K && !bKitFirst)
	{
		bKitFirst = true;
		AddTickPrerequisiteComponent(K);
	}
	if (LocalPC()) Local();
}

void UDIHaulHands::Local()
{
	Aim = nullptr;
	APlayerController* PC = LocalPC();
	UDIKitComponent* K = Kit();
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const AActor* Me = GetOwner();
	if (!PC || !K || !Trucks || !Me) return;
	const FVector Feet = Me->GetActorLocation();
	// What each deck near them has said since they last heard it.
	double Best = 1e18;
	UDITruckRamps* Near = nullptr;
	for (ADITruck* T : Trucks->All())
	{
		UDITruckRamps* R = IsValid(T) ? UDITruckRamps::Of(T) : nullptr;
		if (!R) continue;
		const TWeakObjectPtr<UDITruckRamps> Key(R);
		int32& Seen = Heard.FindOrAdd(Key, R->LineCount());
		if (Seen != R->LineCount())
		{
			Seen = R->LineCount();
			if (FVector::Dist(Feet, T->GetActorLocation()) < Hear && !R->Line().IsEmpty()) K->Say(R->Line(), 4.f);
		}
		const double D = FVector::Dist2D(Feet, R->ControlAt());
		if (D < AtControl && D < Best)
		{
			Best = D;
			Near = R;
		}
	}
	if (!Near || PC->bShowMouseCursor || K->PanelOpen() || !K->HandsEmpty()) return;
	// Looking at her tail's corner (the crank or the hydraulic lever).
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	const FVector To = Near->ControlAt() - Eye;
	if (To.Size() > 350.f || FVector::DotProduct(To.GetSafeNormal(), View.Vector()) < 0.6f) return;
	Aim = Near;
	const FString Use = FDIPrompts::Key(EDIKey::Work);
	const float O = Near->Open();
	const bool bMoving = Near->Wanted() ? O < 0.999f : O > 0.001f;
	FString Line;
	if (bMoving) Line = FString::Printf(TEXT("Her ramps are %s (%.0f %%)   %s: %s"), Near->Wanted() ? TEXT("going down") : TEXT("folding up"), O * 100.f, *Use, Near->Wanted() ? TEXT("fold them up") : TEXT("let them down"));
	else if (Near->Wanted()) Line = FString::Printf(TEXT("%s: fold her ramps up%s"), *Use, Near->Powered() ? TEXT(" (hydraulic)") : TEXT(" (wind the crank)"));
	else Line = FString::Printf(TEXT("%s: let her ramps down%s"), *Use, Near->Powered() ? TEXT(" (hydraulic)") : TEXT(" (wind the crank)"));
	if (Near->Wanted() && !bMoving && !Near->Loaded()) Line += TEXT("\nWinch a truck up: her winch hook on the truck's front tow point, at the ramps' foot, then wind in");
	K->ClaimAim(FMath::Max(1.f, float(To.Size()) - 40.f), TEXT("ramps"));
	K->SetPrompt(Line);
	if (FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work))
	{
		K->TakeWorkPress(TEXT("ramps"));
		ServerToggle(Near);
	}
}

void UDIHaulHands::ServerToggle_Implementation(UDITruckRamps* Ramps)
{
	APawn* Who = Cast<APawn>(GetOwner());
	ADITruck* T = Ramps ? Cast<ADITruck>(Ramps->GetOwner()) : nullptr;
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	if (!Who || !T || !Haul) return;
	if (FVector::Dist(Who->GetActorLocation(), Ramps->ControlAt()) > HostNear)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] haul hands: %s too far from %s's ramps"), *Who->GetName(), *T->GetName());
		return;
	}
	const FString Why = Haul->HostToggleRamps(T);
	if (!Why.IsEmpty()) ClientSay(Why);
}

void UDIHaulHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = Kit()) K->Say(S);
}
