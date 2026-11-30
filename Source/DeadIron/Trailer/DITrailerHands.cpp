#include "Trailer/DITrailerHands.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Trailer/DITrailerComponent.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DIWorkshopHands.h"

UDITrailerHands::UDITrailerHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears the line other areas add to its prompt, and before the
	// workshop looks, so its claim on the click at her drawbar is in: Docs/Kit.md, ClaimAim.)
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

APlayerController* UDITrailerHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

UDIKitComponent* UDITrailerHands::Kit() const { return UDIKitComponent::Of(GetOwner()); }

void UDITrailerHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (UDIKitComponent* K = Kit(); K && !bKitFirst)
	{
		bKitFirst = true;
		AddTickPrerequisiteComponent(K);
	}
	if (LocalPC()) Local();
}

void UDITrailerHands::Local()
{
	Aim = nullptr;
	Act = EDITrailerAct::None;
	APlayerController* PC = LocalPC();
	UDIKitComponent* K = Kit();
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const AActor* Me = GetOwner();
	// Walking her about: taken with one click of the Work key, let go with the next, as everything carried
	// or moved is (the person, 0.5.0: "All objects in hand and moved should follow the same rule").
	if (UDITrailerComponent* H = Holding.Get())
	{
		const bool bClick = PC && (FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work));
		if (!bClick && !H->Tug() && FVector::Dist2D(Me->GetActorLocation(), H->CouplingAt()) < HostNear)
		{
			if (K)
			{
				K->ClaimAim(1.f, TEXT("trailer"));
				K->SetPrompt(FString::Printf(TEXT("Walking her by the drawbar: walk to pull her, into her to push   %s: let her go"), *FDIPrompts::Key(EDIKey::Work)));
			}
			return;
		}
		if (bClick && K) K->TakeWorkPress(TEXT("trailer"));
		Holding = nullptr;
		ServerHold(H, false);
		return;
	}
	if (!PC || !K || !Trucks || !Me || PC->bShowMouseCursor || K->PanelOpen()) return;
	if (!K->HandsBusyWith().IsNone()) return; // (a loose part, the winch hook: another area's hands)
	// (A workshop part in your hands goes in by the cargo's hands: Cargo/DICargoHands.)
	if (const UDIWorkshopHands* W = Me->FindComponentByClass<UDIWorkshopHands>(); W && W->Carrying()) return;
	const FVector Feet = Me->GetActorLocation();
	// The nearest trailer's coupling or doors within reach.
	double Best = 1e18;
	for (ADITruck* T : Trucks->All())
	{
		UDITrailerComponent* C = IsValid(T) && T->IsTrailer() ? UDITrailerComponent::Of(T) : nullptr;
		if (!C) continue;
		const double DC = FVector::Dist2D(Feet, C->CouplingAt());
		if (DC < AtCoupling && DC < Best)
		{
			Best = DC;
			Aim = C;
			Act = EDITrailerAct::Hitch;
		}
		const double DD = FVector::Dist2D(Feet, C->DoorsAt());
		if (DD < AtDoors && DD < Best)
		{
			Best = DD;
			Aim = C;
			Act = K->Carrying() ? EDITrailerAct::Load : EDITrailerAct::Unload;
		}
	}
	UDITrailerComponent* C = Aim.Get();
	if (!C) return;
	FString Line;
	switch (Act)
	{
	case EDITrailerAct::Hitch:
		if (C->Tug()) Line = TEXT("J: let her go off the ball");
		else
		{
			Line = C->HookInReach() ? TEXT("J: couple her to the tow hook") : TEXT("Her coupling: back a truck's tow hook up to it slowly and she couples herself");
			// Empty-handed, looking at her drawbar: a click of the Work key takes her by it.
			FVector Eye;
			FRotator View;
			PC->GetPlayerViewPoint(Eye, View);
			const FVector To = C->CouplingAt() - Eye;
			if (K->HandsEmpty() && To.Size() < 300.f && FVector::DotProduct(To.GetSafeNormal(), View.Vector()) > 0.85f)
			{
				const FString Use = FDIPrompts::Key(EDIKey::Work);
				Line = FString::Printf(TEXT("%s: take her by the drawbar to walk her about   %s"), *Use, *Line);
				// (Nearer than her drawbar's own parts, so the workshop's hands leave the click to this.)
				K->ClaimAim(FMath::Max(1.f, float(To.Size()) - 60.f), TEXT("trailer"));
				if (FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work))
				{
					K->TakeWorkPress(TEXT("trailer"));
					Holding = C;
					ServerHold(C, true);
				}
			}
		}
		break;
	case EDITrailerAct::Load:
		Line = C->DoorsOpen() ? FString::Printf(TEXT("J: load the %s into her (%.0f of %.0f kg in her)"), *K->Carrying()->Label(), C->LoadKg(), UDITrailerComponent::MostKg)
							  : FString(TEXT("Her rear doors are shut"));
		break;
	case EDITrailerAct::Unload:
		if (!C->DoorsOpen()) Line = TEXT("Her rear doors are shut");
		else if (ADIKitItem* I = C->NearestToDoors()) Line = FString::Printf(TEXT("J: take out the %s"), *I->Label());
		else if (K->HandsEmpty()) Line = TEXT("She is empty");
		break;
	default:
		break;
	}
	if (!Line.IsEmpty()) K->SetPrompt(Line);
	if (PC->WasInputKeyJustPressed(EKeys::J)) ServerAct(C, Act);
}

void UDITrailerHands::ServerAct_Implementation(UDITrailerComponent* Trailer, EDITrailerAct What)
{
	APawn* Who = Cast<APawn>(GetOwner());
	if (!Trailer || !Who) return;
	const FVector Feet = Who->GetActorLocation();
	const FVector Place = What == EDITrailerAct::Hitch ? Trailer->CouplingAt() : Trailer->DoorsAt();
	if (FVector::Dist(Feet, Place) > HostNear)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] trailer hands: %s too far from %s (%.0f cm)"), *Who->GetName(), *Trailer->GetOwner()->GetName(), FVector::Dist(Feet, Place));
		return;
	}
	FString Why;
	switch (What)
	{
	case EDITrailerAct::Hitch: Why = Trailer->HostHitch(); break;
	case EDITrailerAct::Load: Why = Trailer->HostLoadFrom(Who); break;
	case EDITrailerAct::Unload: Why = Trailer->HostUnloadTo(Who); break;
	default: break;
	}
	if (!Why.IsEmpty()) ClientSay(Why);
}

void UDITrailerHands::ServerHold_Implementation(UDITrailerComponent* Trailer, bool bHold)
{
	APawn* Who = Cast<APawn>(GetOwner());
	if (!Trailer || !Who) return;
	if (bHold && FVector::Dist(Who->GetActorLocation(), Trailer->CouplingAt()) > HostNear) return;
	const FString Why = Trailer->HostHold(Who, bHold);
	if (!Why.IsEmpty()) ClientSay(Why);
}

void UDITrailerHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = Kit()) K->Say(S);
}
