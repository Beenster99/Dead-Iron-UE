#include "Haul/DIHaulHands.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Haul/DIHaulSubsystem.h"
#include "Haul/DITruckRamps.h"
#include "Kit/DIKitComponent.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Sim/Recovery/RecoveryTuning.h"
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
	if (PC->bShowMouseCursor || K->PanelOpen() || !K->HandsEmpty()) return;
	if (!Near)
	{
		LocalTow(PC, K);
		return;
	}
	// Looking at her control box on her side: its green UP button or its red DOWN one, whichever they look at.
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	const FVector To = Near->ControlAt() - Eye;
	if (To.Size() > 350.f || FVector::DotProduct(To.GetSafeNormal(), View.Vector()) < 0.6f) return;
	Aim = Near;
	const bool bDownButton = FVector::DotProduct((Near->ButtonAt(true) - Eye).GetSafeNormal(), View.Vector()) >
		FVector::DotProduct((Near->ButtonAt(false) - Eye).GetSafeNormal(), View.Vector());
	const FString Use = FDIPrompts::Key(EDIKey::Work);
	const float O = Near->Open();
	const bool bMoving = Near->Wanted() ? O < 0.999f : O > 0.001f;
	// (Already going that way, or there: the button does nothing.)
	const bool bThatWay = bDownButton == Near->Wanted();
	const TCHAR* How = Near->Powered() ? TEXT(" (hydraulic)") : TEXT("");
	FString Line;
	if (Near->TipsBed())
	{
		// A tilt bed on a pivot (the car transporter): its hand pump's valve lever, one way to tip the bed, the
		// other to bring it level; the skids slide out with it.
		if (bThatWay && bMoving) Line = FString::Printf(TEXT("Bed %s (%.0f %%)"), bDownButton ? TEXT("tipping DOWN") : TEXT("coming LEVEL"), O * 100.f);
		else if (bThatWay) Line = FString::Printf(TEXT("Bed %s"), bDownButton ? TEXT("tipped down, skids out") : TEXT("level"));
		else Line = FString::Printf(TEXT("%s: pump the bed %s (hand pump)"), *Use, bDownButton ? TEXT("down") : TEXT("level"));
		if (Near->Wanted() && !bMoving && !Near->Loaded())
			Line += TEXT("\nDrive a car or small truck slowly up the skids, stop with its handbrake on, then strap its wheels to the rings (or wind it up on the hand winch)");
	}
	else
	{
		if (bThatWay && bMoving) Line = FString::Printf(TEXT("Ramps %s (%.0f %%)"), bDownButton ? TEXT("going DOWN") : TEXT("going UP"), O * 100.f);
		else if (bThatWay) Line = FString::Printf(TEXT("Ramps %s   (the %s button: ramps %s)"), bDownButton ? TEXT("down") : TEXT("up"), bDownButton ? TEXT("green") : TEXT("red"), bDownButton ? TEXT("UP") : TEXT("DOWN"));
		else Line = FString::Printf(TEXT("%s: %s button, ramps %s%s"), *Use, bDownButton ? TEXT("red DOWN") : TEXT("green UP"), bDownButton ? TEXT("down") : TEXT("up"), How);
		if (Near->Wanted() && !bMoving && !Near->Loaded()) Line += TEXT("\nWinch a truck up: her winch hook on the truck's front tow point, at the ramps' foot, then wind in");
	}
	K->ClaimAim(FMath::Max(1.f, float(To.Size()) - 40.f), TEXT("ramps"));
	K->SetPrompt(Line);
	if (FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work))
	{
		K->TakeWorkPress(TEXT("ramps"));
		if (!bThatWay) ServerToggle(Near);
	}
}

bool UDIHaulHands::LocalTow(APlayerController* PC, UDIKitComponent* K)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
	if (!Trucks || !Rec) return false;
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	const FVector Feet = GetOwner()->GetActorLocation();
	// The truck whose front (between her front tow points) they stand at and look at.
	ADITruck* Best = nullptr;
	FVector BestAt = FVector::ZeroVector;
	double BestD = AtControl;
	for (ADITruck* T : Trucks->All())
	{
		if (!IsValid(T) || T->IsTrailer()) continue;
		const DeadIronSim::RecoverySpec* S = Rec->SpecFor(T);
		if (!S) continue;
		FVector A, B;
		const int32 Pa = S->Point("front"), Pb = S->Point("frontLeft");
		const bool bA = Pa >= 0 && Rec->TowPoint(T, Pa, A), bB = Pb >= 0 && Rec->TowPoint(T, Pb, B);
		if (!bA && !bB) continue;
		const FVector At = bA && bB ? (A + B) * 0.5 : (bA ? A : B);
		const double D = FVector::Dist2D(Feet, At);
		if (D < BestD)
		{
			BestD = D;
			Best = T;
			BestAt = At;
		}
	}
	if (!Best) return false;
	const FVector To = BestAt - Eye;
	if (To.Size() > 350.f || FVector::DotProduct(To.GetSafeNormal(), View.Vector()) < 0.6f) return false;
	ADITruck* Tug = Trucks->TowKitNear(Best, 1200.f);
	if (!Tug) return false;
	const FString Use = FDIPrompts::Key(EDIKey::Work);
	K->ClaimAim(FMath::Max(1.f, float(To.Size()) - 40.f), TEXT("tow"));
	K->SetPrompt(FString::Printf(TEXT("%s: put her on the tow truck's underlift or winch bar, or let her down off it"), *Use));
	if (FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work))
	{
		K->TakeWorkPress(TEXT("tow"));
		ServerTow(Best);
	}
	return true;
}

void UDIHaulHands::ServerTow_Implementation(ADITruck* Truck)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Who || !IsValid(Truck) || !Trucks) return;
	// (Near her: within her length of her middle.)
	if (FVector::Dist(Who->GetActorLocation(), Truck->GetActorLocation()) > 900.f)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] haul hands: %s too far from %s to tow her"), *Who->GetName(), *Truck->GetName());
		return;
	}
	const FString Why = Trucks->ToggleTow(Truck);
	ClientSay(Why.IsEmpty() ? (Truck->Hitch.IsTowed ? FString(TEXT("On the tow truck. Drive off gently.")) : FString(TEXT("Let down: her handbrake is on."))) : Why);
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
