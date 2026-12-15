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
#include "EngineUtils.h"
#include "Vehicle/DITruck.h"
#include "VehicleUpgrades/DITruckCrane.h"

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
		if (SentTravel || SentLift || SentTurn || SentLuff)
		{
			SentTravel = SentLift = SentTurn = SentLuff = 0;
		}
		// (Empty hands: a truck's own legs' buttons.)
		if (PC && P && !R)
		{
			LocalLegs(PC, P, UDIKitComponent::Of(P));
			if (SaidAge < 3.0 && !Said.IsEmpty()) FDIPrompts::Said(Said);
		}
		return;
	}
	if (UDIKitComponent* Kit = UDIKitComponent::Of(P)) Kit->ClaimAim(0.f, By);

	// The look: which way along the beam is "your right".
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	const FVector Right = FRotationMatrix(View).GetUnitAxis(EAxis::Y);
	const bool bCrane = H->IsCrane();
	// (A truck crane: Left / Right turn it, the hook toward that side as you look; its boom runs out and in.)
	const double Side = FVector::DotProduct(Right.GetSafeNormal2D(), bCrane ? H->TurnDir() : H->RailDir());
	const int8 Toward = Side >= 0.0 ? 1 : -1;
	const int8 Sideways = int8((DI_DOWN(HoistRight) ? Toward : 0) - (DI_DOWN(HoistLeft) ? Toward : 0));
	const int8 Travel = bCrane ? int8((DI_DOWN(CraneOut) ? 1 : 0) - (DI_DOWN(CraneIn) ? 1 : 0)) : Sideways;
	// (The shed's bridge: Up runs it forward along the shed, away from you, Down back toward you; the same
	// buttons as a truck crane's boom out and in.)
	const bool bBridge = !bCrane && H->HasBridge();
	const int8 Away = FVector::DotProduct(View.Vector().GetSafeNormal2D(), H->BridgeDir()) >= 0.0 ? 1 : -1;
	const int8 Turn = bCrane ? Sideways : (bBridge ? int8((DI_DOWN(CraneOut) ? Away : 0) - (DI_DOWN(CraneIn) ? Away : 0)) : 0);
	// (On a pad the trolley is LB + a trigger: while LB is held the triggers run the trolley, not the hook.
	// A trigger is never a combo by itself, so the plain one is left out here.)
	const bool bPadTravel = FDIKeys::PadDown(PC, EDIKey::HoistRight) || FDIKeys::PadDown(PC, EDIKey::HoistLeft);
	// (The wheel has no "held": each notch runs the hook a moment, and scrolled steadily it runs on.)
	auto IsWheel = [](const FKey& K) { return K == EKeys::MouseScrollUp || K == EKeys::MouseScrollDown; };
	auto LiftDown = [&](EDIKey A) {
		return FDIKeys::Any(A, [this, &IsWheel](const FKey& InKey) { return !IsWheel(InKey) && Down(InKey); }) || (!bPadTravel && FDIKeys::PadDown(PC, A));
	};
	auto Notch = [&](EDIKey A) { return FDIKeys::Any(A, [this, &IsWheel](const FKey& InKey) { return IsWheel(InKey) && Pressed(InKey); }); };
	const int32 Notches = (Notch(EDIKey::HoistUp) ? 1 : 0) - (Notch(EDIKey::HoistDown) ? 1 : 0);
	if (Notches != 0)
	{
		if (Notches * WheelLift < 0.0) WheelLift = 0.0;
		WheelLift = FMath::Clamp(WheelLift + Notches * NotchRun, -NotchMost, NotchMost);
	}
	else WheelLift = WheelLift > 0.0 ? FMath::Max(0.0, WheelLift - Dt) : FMath::Min(0.0, WheelLift + Dt);
	int8 Lift = int8((LiftDown(EDIKey::HoistUp) ? 1 : 0) - (LiftDown(EDIKey::HoistDown) ? 1 : 0));
	if (Lift == 0 && WheelLift != 0.0) Lift = WheelLift > 0.0 ? 1 : -1;
	if (Travel != SentTravel || Lift != SentLift || Turn != SentTurn || ((Travel || Lift || Turn) && SendAge >= Resend))
	{
		ServerControl(H, Travel, Lift, Turn);
		SentTravel = Travel;
		SentLift = Lift;
		SentTurn = Turn;
		SendAge = 0.0;
	}
	// (A truck crane whose boom luffs: its boom up / down, held.)
	ADITruckCrane* Luffer = Cast<ADITruckCrane>(H);
	if (Luffer && !Luffer->Luffs()) Luffer = nullptr;
	if (Luffer)
	{
		const int8 Luff = int8((DI_DOWN(CraneRaise) ? 1 : 0) - (DI_DOWN(CraneLower) ? 1 : 0));
		LuffSendAge += Dt;
		if (Luff != SentLuff || (Luff && LuffSendAge >= Resend))
		{
			ServerLuff(Luffer, Luff);
			SentLuff = Luff;
			LuffSendAge = 0.0;
		}
	}

	// Its cradle, if you look at it near enough: left mouse hangs it back (the person, 2026-11-29: "I
	// should be able to put it back in its housing with a left click").
	AActor* Cradle = R->Cradle();
	bool bAtCradle = false;
	if (Cradle)
	{
		// (A truck crane's controls rest on her by its base, not at her middle.)
		FTransform Rest;
		const FVector To = (H->RemoteRest(Rest) ? Rest.GetLocation() : Cradle->GetActorLocation()) - Eye;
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
	const float Kg = H->LoadKg();
	FString Load;
	if (bCrane)
	{
		Lines.Add(FString::Printf(TEXT("Crane controls   %s / %s: hook up / down   %s / %s: turn it left / right   %s / %s: boom out / in"), *FDIPrompts::Key(EDIKey::HoistUp),
			*FDIPrompts::Key(EDIKey::HoistDown), *FDIPrompts::Key(EDIKey::HoistLeft), *FDIPrompts::Key(EDIKey::HoistRight), *FDIPrompts::Key(EDIKey::CraneOut),
			*FDIPrompts::Key(EDIKey::CraneIn)));
		if (Luffer)
			Lines.Add(FString::Printf(TEXT("%s / %s: boom up / down (%+.0f deg)"), *FDIPrompts::Key(EDIKey::CraneRaise), *FDIPrompts::Key(EDIKey::CraneLower), Luffer->LuffDeg()));
		// (What it lifts falls off with reach: said at the reach the hook is at.)
		const float Reach = H->TrolleyX() / 100.f;
		Load = FString::Printf(TEXT("At %.1f m it lifts %.0f kg%s"), Reach, H->RatingKg(), Kg > 1.f ? *FString::Printf(TEXT("; on the hook: %.0f kg"), Kg) : TEXT(""));
		if (H->Overloaded()) Load = FString::Printf(TEXT("OVERLOAD: %.0f kg is over the %.0f kg it lifts at %.1f m: it won't lift (bring the boom in, or its legs down)"), Kg, H->RatingKg(), Reach);
	}
	else
	{
		FString Keys = TEXT("Hoist remote");
		if (bBridge) Keys += FString::Printf(TEXT("   %s / %s: bridge away / toward you"), *FDIPrompts::Key(EDIKey::CraneOut), *FDIPrompts::Key(EDIKey::CraneIn));
		Keys += FString::Printf(TEXT("   %s / %s: trolley left / right   %s / %s: hook up / down"), *FDIPrompts::Key(EDIKey::HoistLeft), *FDIPrompts::Key(EDIKey::HoistRight),
			*FDIPrompts::Key(EDIKey::HoistUp), *FDIPrompts::Key(EDIKey::HoistDown));
		Lines.Add(Keys);
		Load = Kg >= 1000.f ? FString::Printf(TEXT("On the hook: %.1f t of its %.0f t"), Kg / 1000.f, H->RatingKg() / 1000.f)
							: (Kg > 1.f ? FString::Printf(TEXT("On the hook: %.0f kg"), Kg) : FString());
		if (H->Overloaded()) Load = FString::Printf(TEXT("OVERLOAD: %.1f t is over its %.0f t, it won't lift (it will let down)"), Kg / 1000.f, H->RatingKg() / 1000.f);
	}
	if (!Load.IsEmpty()) Lines.Add(Load);
	if (!bNear) Lines.Add(TEXT("Walk over to the hook to hook or unhook"));
	else if (bCan) Lines.Add(FString::Printf(TEXT("%s: %s"), *FDIPrompts::Key(EDIKey::Work), *O.Text));
	else if (O.bMiss && O.What == FDIHoistOffer::EWhat::Nothing)
	{
		// How to bring it there: the bridge away from you or toward you, the trolley to your left or right as
		// you look, the hook up or down, and whether she (or the part) must be moved to be under it at all.
		TArray<FString> Do;
		if (bBridge && FMath::Abs(O.Side) >= 10.f && O.Miss.Y <= 0.f)
			Do.Add(FString::Printf(TEXT("bridge %.1f m %s"), FMath::Abs(O.Side) / 100.f, (O.Side * Away > 0.f) ? TEXT("away from you") : TEXT("toward you")));
		if (FMath::Abs(O.Miss.X) >= 10.f)
		{
			if (bCrane) Do.Add(FString::Printf(TEXT("boom %.1f m %s"), FMath::Abs(O.Miss.X) / 100.f, O.Miss.X > 0.f ? TEXT("out") : TEXT("in")));
			else Do.Add(FString::Printf(TEXT("trolley %.1f m %s"), FMath::Abs(O.Miss.X) / 100.f, (O.Miss.X * Toward > 0.f) ? TEXT("right") : TEXT("left")));
		}
		if (FMath::Abs(O.Miss.Z) >= 5.f) Do.Add(FString::Printf(TEXT("hook %.1f m %s"), FMath::Abs(O.Miss.Z) / 100.f, O.Miss.Z > 0.f ? TEXT("up") : TEXT("down")));
		if (O.Miss.Y > 0.f)
			Do.Add(bCrane ? FString::Printf(TEXT("turn the crane toward it (%.1f m off the boom's line)"), O.Miss.Y / 100.f)
						  : (bBridge ? FString::Printf(TEXT("it's %.1f m past where the bridge runs: move %s nearer"), O.Miss.Y / 100.f, O.Target.Contains(TEXT("her ")) ? TEXT("her") : TEXT("it"))
									 : FString::Printf(TEXT("it's %.1f m too far from under the beam: move %s under it"), O.Miss.Y / 100.f, O.Target.Contains(TEXT("her ")) ? TEXT("her") : TEXT("it"))));
		Lines.Add(FString::Printf(TEXT("The hook to %s: %s"), *O.Target, *FString::Join(Do, TEXT(", "))));
	}
	else if (!O.Text.IsEmpty()) Lines.Add(FString::Printf(TEXT("The hook: %s"), *O.Text));
	if (bAtCradle)
	{
		// (A truck's own legs stay as their buttons left them: they don't come up with the controls.)
		const ADITruckCrane* Own = Cast<ADITruckCrane>(H);
		if (!bCrane) Lines.Add(FString::Printf(TEXT("%s: hang the remote back in its cradle"), *FDIPrompts::Key(EDIKey::Work)));
		else if (Own && Own->HasOwnLegs()) Lines.Add(FString::Printf(TEXT("%s: put the crane's controls back in their holder"), *FDIPrompts::Key(EDIKey::Work)));
		else Lines.Add(FString::Printf(TEXT("%s: put the crane's controls back in their rest (its legs come up)"), *FDIPrompts::Key(EDIKey::Work)));
	}
	// (The wheel works the hook, so the remote goes down at a fixed reach.)
	else if (!bCan) Lines.Add(FString::Printf(TEXT("%s: put the remote down at the square"), *FDIPrompts::Key(EDIKey::Work)));
	// (Left mouse works the hook here, so only the drop key puts the remote down: one meaning a button.)
	else Lines.Add(FString::Printf(TEXT("%s: put the remote down at the square"), *FDIPrompts::Key(EDIKey::Drop)));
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

void UDIHoistHands::ServerControl_Implementation(ADIOverheadHoist* Hoist, int8 Travel, int8 Lift, int8 Turn)
{
	// Only whoever holds its remote works it. (A truck's crane is hers, not the shed's: never bought.)
	const ADIHoistRemote* R = RemoteInHand();
	if (!Hoist || !R || R->Hoist() != Hoist || (!Hoist->IsCrane() && !Bought())) return;
	Hoist->HostControl(Travel, Lift, Turn);
}

void UDIHoistHands::ServerUse_Implementation(ADIOverheadHoist* Hoist)
{
	const ADIHoistRemote* R = RemoteInHand();
	const APawn* P = Pawn();
	if (!Hoist || !R || !P || R->Hoist() != Hoist || FVector::Dist(Hoist->HookWorld(), P->GetActorLocation()) > UseReach * 1.2f) return;
	if (!Hoist->IsCrane() && !Bought())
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
	FTransform Rest;
	const ADIOverheadHoist* H = Remote->Hoist();
	const FVector At = H && H->RemoteRest(Rest) ? Rest.GetLocation() : Remote->Cradle()->GetActorLocation();
	if (FVector::Dist(At, P->GetActorLocation()) > CradleReach * 2.f) return;
	Kit->HostReleaseCarried();
	Remote->HostStow();
	ClientSay(H && H->IsCrane() ? TEXT("The crane's controls are back in their rest") : TEXT("The remote's back in its cradle"));
}

void UDIHoistHands::LocalLegs(APlayerController* PC, APawn* P, UDIKitComponent* Kit)
{
	// A truck's own legs (VehicleUpgrades/DITruckCrane: the Drover's): their control boxes either side of her,
	// a green UP button over a red DOWN one. With empty hands, looking at one, the left click presses it.
	if (!Kit || !Kit->HandsEmpty() || Kit->PanelOpen() || PC->bShowMouseCursor || !GetWorld()) return;
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	const FVector Look = View.Vector();
	ADITruckCrane* Best = nullptr;
	bool bBestDown = false;
	float BestDot = 0.97f, BestDist = 0.f;
	for (TActorIterator<ADITruckCrane> It(GetWorld()); It; ++It)
	{
		ADITruckCrane* C = *It;
		if (!C->Truck() || FVector::DistSquared(C->Truck()->GetActorLocation(), Eye) > FMath::Square(1200.f)) continue;
		for (int32 I = 0; I < C->LegButtonCount(); ++I)
			for (const bool bDown : {false, true})
			{
				FVector At;
				if (!C->LegButton(I, bDown, At)) continue;
				const FVector To = At - Eye;
				const float Dot = float(FVector::DotProduct(To.GetSafeNormal(), Look));
				if (To.Size() > ButtonReach || Dot <= BestDot) continue;
				Best = C;
				bBestDown = bDown;
				BestDot = Dot;
				BestDist = float(To.Size());
			}
	}
	if (!Best) return;
	const FString Use = FDIPrompts::Key(EDIKey::Work);
	const float Out = Best->LegsOut();
	const bool bWanted = Best->OwnLegsWanted();
	FString Line;
	if (bWanted == bBestDown)
	{
		// (Already going that way, or there: the button does nothing.)
		if (bBestDown && Out < 0.999f) Line = FString::Printf(TEXT("Legs going DOWN (%.0f %%)"), Out * 100.f);
		else if (bBestDown) Line = Best->LiftShare() < 0.999f ? FString::Printf(TEXT("Legs down, lifting the truck (%.0f %%)"), Best->LiftShare() * 100.f)
															 : TEXT("Legs down, the truck lifted on them: ready for a heavy lift");
		else if (Out > 0.001f) Line = Best->LiftShare() > 0.001f ? TEXT("Letting the truck down onto its wheels") : FString::Printf(TEXT("Legs coming UP (%.0f %%)"), (1.f - Out) * 100.f);
		else Line = TEXT("Legs up and stowed");
	}
	else
		Line = bBestDown ? FString::Printf(TEXT("%s: red DOWN button, legs out, down and the truck lifted on them (stand clear)"), *Use)
						 : FString::Printf(TEXT("%s: green UP button, the truck let down and its legs stowed"), *Use);
	Kit->ClaimAim(FMath::Max(1.f, BestDist - 10.f), TEXT("legs"));
	Kit->SetPrompt(Line);
	if (DI_PRESSED(Work))
	{
		Kit->TakeWorkPress(TEXT("legs"));
		if (bWanted != bBestDown) ServerLegs(Best, bBestDown);
	}
}

void UDIHoistHands::ServerLuff_Implementation(ADITruckCrane* Crane, int8 Dir)
{
	// Only whoever holds its controls luffs it.
	const ADIHoistRemote* R = RemoteInHand();
	if (!Crane || !R || R->Hoist() != Crane) return;
	Crane->HostLuff(Dir);
}

void UDIHoistHands::ServerLegs_Implementation(ADITruckCrane* Crane, bool bDown)
{
	const APawn* P = Pawn();
	if (!Crane || !P) return;
	// (At the box: near one of its buttons.)
	bool bNear = false;
	for (int32 I = 0; I < Crane->LegButtonCount() && !bNear; ++I)
	{
		FVector At;
		if (Crane->LegButton(I, bDown, At)) bNear = FVector::Dist(At, P->GetActorLocation()) < ButtonReach * 2.f;
	}
	if (!bNear) return;
	const FString Why = Crane->HostLegsButton(bDown);
	if (!Why.IsEmpty()) ClientSay(Why);
}

void UDIHoistHands::ClientSay_Implementation(const FString& S)
{
	Said = S;
	SaidAge = 0.0;
}
