#include "Hoist/DIHoistHands.h"

#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Hoist/DIHoistRemote.h"
#include "Hoist/DIOverheadHoist.h"
#include "Kit/DIKitComponent.h"
#include "UI/DIPrompts.h"
#include "Upgrades/DIUpgradeSubsystem.h"

// [front end] Keys from Settings > Controller > Key bindings (Game/DIKeys.h), either slot, or the action's
// controller button by Dead Iron's LB rules (Docs/Controller.md).
#define DI_PRESSED(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Pressed(InKey); }) || FDIKeys::PadJust(LocalPC(), EDIKey::A))
#define DI_DOWN(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Down(InKey); }) || FDIKeys::PadDown(LocalPC(), EDIKey::A))

namespace DIHoistHandsDetail
{
const FName By(TEXT("hoist"));
constexpr double Resend = 0.15;   // s between the held buttons' reminders to the host
} // namespace DIHoistHandsDetail
using namespace DIHoistHandsDetail;

UDIHoistHands::UDIHoistHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (Before the workshop and fix hands look: the remote in hand claims the aim, Docs/Kit.md ClaimAim.)
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

APawn* UDIHoistHands::Pawn() const { return Cast<APawn>(GetOwner()); }

APlayerController* UDIHoistHands::LocalPC() const
{
	const APawn* P = Pawn();
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

bool UDIHoistHands::Pressed(const FKey& K) const
{
	const APlayerController* P = LocalPC();
	return P && P->WasInputKeyJustPressed(K);
}

bool UDIHoistHands::Down(const FKey& K) const
{
	const APlayerController* P = LocalPC();
	return P && P->IsInputKeyDown(K);
}

ADIHoistRemote* UDIHoistHands::RemoteInHand() const
{
	const UDIKitComponent* Kit = UDIKitComponent::Of(GetOwner());
	return Kit ? Cast<ADIHoistRemote>(Kit->Carrying()) : nullptr;
}

void UDIHoistHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (LocalPC()) Local(DeltaTime);
}

void UDIHoistHands::Local(float Dt)
{
	Prompt.Reset();
	SaidAge += Dt;
	SendAge += Dt;
	APlayerController* PC = LocalPC();
	APawn* P = Pawn();
	ADIHoistRemote* R = RemoteInHand();
	ADIOverheadHoist* H = R ? R->Hoist() : nullptr;
	if (!PC || !P || !H)
	{
		if (SentTravel || SentLift)
		{
			SentTravel = SentLift = 0;
		}
		return;
	}
	if (UDIKitComponent* Kit = UDIKitComponent::Of(P)) Kit->ClaimAim(0.f, By);

	// The look: which way along the beam is "your right".
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	const FVector Right = FRotationMatrix(View).GetUnitAxis(EAxis::Y);
	const double Side = FVector::DotProduct(Right.GetSafeNormal2D(), H->RailDir());
	const int8 Toward = Side >= 0.0 ? 1 : -1;
	const int8 Travel = int8((DI_DOWN(HoistRight) ? Toward : 0) - (DI_DOWN(HoistLeft) ? Toward : 0));
	// (On a pad the trolley is LB + a trigger: while LB is held the triggers run the trolley, not the hook.
	// A trigger is never a combo by itself, so the plain one is left out here.)
	const bool bPadTravel = FDIKeys::PadDown(PC, EDIKey::HoistRight) || FDIKeys::PadDown(PC, EDIKey::HoistLeft);
	auto LiftDown = [&](EDIKey A) {
		return FDIKeys::Any(A, [this](const FKey& InKey) { return Down(InKey); }) || (!bPadTravel && FDIKeys::PadDown(PC, A));
	};
	const int8 Lift = int8((LiftDown(EDIKey::HoistUp) ? 1 : 0) - (LiftDown(EDIKey::HoistDown) ? 1 : 0));
	if (Travel != SentTravel || Lift != SentLift || ((Travel || Lift) && SendAge >= Resend))
	{
		ServerControl(H, Travel, Lift);
		SentTravel = Travel;
		SentLift = Lift;
		SendAge = 0.0;
	}

	// Its cradle, if you look at it near enough: left mouse hangs it back (the person, 2026-11-29: "I
	// should be able to put it back in its housing with a left click").
	AActor* Cradle = R->Cradle();
	bool bAtCradle = false;
	if (Cradle)
	{
		const FVector To = Cradle->GetActorLocation() - Eye;
		bAtCradle = To.Size() < CradleReach && FVector::DotProduct(To.GetSafeNormal(), View.Vector()) > 0.8;
	}
	UDIKitComponent* Kit = UDIKitComponent::Of(P);
	if (bAtCradle && (DI_PRESSED(Work) || DI_PRESSED(Interact)))
	{
		if (Kit) Kit->TakeWorkPress(By);
		ServerStow(R);
		return;
	}

	const FDIHoistOffer O = H->Offer();
	const bool bNear = FVector::Dist(H->HookWorld(), P->GetActorLocation()) <= UseReach;
	const bool bCan = O.What != FDIHoistOffer::EWhat::Nothing && bNear;
	if (bCan && DI_PRESSED(Work))
	{
		if (Kit) Kit->TakeWorkPress(By);
		ServerUse(H);
	}

	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("Hoist remote   %s / %s: hook up / down   %s / %s: trolley left / right"), *FDIPrompts::Key(EDIKey::HoistUp),
		*FDIPrompts::Key(EDIKey::HoistDown), *FDIPrompts::Key(EDIKey::HoistLeft), *FDIPrompts::Key(EDIKey::HoistRight)));
	const float Kg = H->LoadKg();
	FString Load = Kg >= 1000.f ? FString::Printf(TEXT("On the hook: %.1f t of its %.0f t"), Kg / 1000.f, H->RatingKg() / 1000.f)
								: (Kg > 1.f ? FString::Printf(TEXT("On the hook: %.0f kg"), Kg) : FString());
	if (H->Overloaded()) Load = FString::Printf(TEXT("OVERLOAD: %.1f t is over its %.0f t, it won't lift (it will let down)"), Kg / 1000.f, H->RatingKg() / 1000.f);
	if (!Load.IsEmpty()) Lines.Add(Load);
	if (!bNear) Lines.Add(TEXT("Walk over to the hook to hook or unhook"));
	else if (bCan) Lines.Add(FString::Printf(TEXT("%s: %s"), *FDIPrompts::Key(EDIKey::Work), *O.Text));
	else if (O.bMiss && O.What == FDIHoistOffer::EWhat::Nothing)
	{
		// How to bring it there: the trolley to your left or right as you look, the hook up or down, and
		// whether she (or the part) must be moved to be under the beam at all.
		TArray<FString> Do;
		if (FMath::Abs(O.Miss.X) >= 10.f)
			Do.Add(FString::Printf(TEXT("trolley %.1f m %s"), FMath::Abs(O.Miss.X) / 100.f, (O.Miss.X * Toward > 0.f) ? TEXT("right") : TEXT("left")));
		if (FMath::Abs(O.Miss.Z) >= 5.f) Do.Add(FString::Printf(TEXT("hook %.1f m %s"), FMath::Abs(O.Miss.Z) / 100.f, O.Miss.Z > 0.f ? TEXT("up") : TEXT("down")));
		if (O.Miss.Y > 0.f)
			Do.Add(FString::Printf(TEXT("it's %.1f m too far from under the beam: move %s under it"), O.Miss.Y / 100.f, O.Target.Contains(TEXT("her ")) ? TEXT("her") : TEXT("it")));
		Lines.Add(FString::Printf(TEXT("The hook to %s: %s"), *O.Target, *FString::Join(Do, TEXT(", "))));
	}
	else if (!O.Text.IsEmpty()) Lines.Add(FString::Printf(TEXT("The hook: %s"), *O.Text));
	if (bAtCradle) Lines.Add(FString::Printf(TEXT("%s: hang the remote back in its cradle"), *FDIPrompts::Key(EDIKey::Work)));
	else if (!bCan) Lines.Add(FString::Printf(TEXT("%s or %s: put the remote down at the square   Wheel: further / nearer"), *FDIPrompts::Key(EDIKey::Work), *FDIPrompts::Key(EDIKey::Drop)));
	Prompt = FString::Join(Lines, TEXT("\n"));
	FDIPrompts::Add(Prompt);
	if (SaidAge < 3.0 && !Said.IsEmpty()) FDIPrompts::Said(Said);
}

bool UDIHoistHands::Bought() const
{
	// The hoist is a shed upgrade (Docs/Upgrades.md); with no upgrades in this world it works as before.
	const UDIUpgradeSubsystem* U = UDIUpgradeSubsystem::Get(this);
	return !U || U->Owns(TEXT("overhead_hoist"));
}

void UDIHoistHands::ServerControl_Implementation(ADIOverheadHoist* Hoist, int8 Travel, int8 Lift)
{
	// Only whoever holds its remote works it.
	const ADIHoistRemote* R = RemoteInHand();
	if (!Hoist || !R || R->Hoist() != Hoist || !Bought()) return;
	Hoist->HostControl(Travel, Lift);
}

void UDIHoistHands::ServerUse_Implementation(ADIOverheadHoist* Hoist)
{
	const ADIHoistRemote* R = RemoteInHand();
	const APawn* P = Pawn();
	if (!Hoist || !R || !P || R->Hoist() != Hoist || FVector::Dist(Hoist->HookWorld(), P->GetActorLocation()) > UseReach * 1.2f) return;
	if (!Bought())
	{
		ClientSay(TEXT("The shed has no hoist yet: buy it on the Upgrades page"));
		return;
	}
	const FString S = Hoist->HostUse();
	if (!S.IsEmpty()) ClientSay(S);
}

void UDIHoistHands::ServerStow_Implementation(ADIHoistRemote* Remote)
{
	UDIKitComponent* Kit = UDIKitComponent::Of(GetOwner());
	const APawn* P = Pawn();
	if (!Kit || !Remote || !P || Kit->Carrying() != Remote || !Remote->Cradle()) return;
	if (FVector::Dist(Remote->Cradle()->GetActorLocation(), P->GetActorLocation()) > CradleReach * 2.f) return;
	Kit->HostReleaseCarried();
	Remote->HostStow();
	ClientSay(TEXT("The remote's back in its cradle"));
}

void UDIHoistHands::ClientSay_Implementation(const FString& S)
{
	Said = S;
	SaidAge = 0.0;
}
