#include "Lights/DIWorkLightHands.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Lights/DIWorkLight.h"
#include "Lights/WorkLights.h"

const FName UDIWorkLightHands::Claim(TEXT("worklight"));

namespace DIWorkLightHandsDetail
{
FString Keys(EDIKey A)
{
	FString K = FDIKeys::Text(A);
	const FString Pad = FDIKeys::PadText(A);
	if (!Pad.IsEmpty()) K += TEXT(" / ") + Pad;
	return K;
}
} // namespace DIWorkLightHandsDetail
using namespace DIWorkLightHandsDetail;

UDIWorkLightHands::UDIWorkLightHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears the line other areas add to its prompt; as the noticeboard.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

APlayerController* UDIWorkLightHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

ADIWorkLight* UDIWorkLightHands::Pushing() const
{
	const AActor* Me = GetOwner();
	UWorld* W = GetWorld();
	if (!Me || !W) return nullptr;
	for (TActorIterator<ADIWorkLight> It(W); It; ++It)
		if (It->Pusher() == Me) return *It;
	return nullptr;
}

void UDIWorkLightHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// Host: key 1 with the hands on a light lets go of it (the kit's busy hands, Kit/DIKitComponent.h).
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
		if (K && !bBound)
		{
			bBound = true;
			K->BusyLetGo.AddWeakLambda(this, [this](FName By) {
				if (By == ADIWorkLight::BusyName) ServerLetGo_Implementation();
			});
		}
	}
	if (LocalPC()) Local();
}

ADIWorkLight* UDIWorkLightHands::LookedAt(const FVector& Eye, const FVector& Dir, float& Dist) const
{
	UWorld* W = GetWorld();
	if (!W) return nullptr;
	// What the eye's line hits first (its body or its head), within reach.
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightLook), false, GetOwner());
	FHitResult Hit;
	if (W->LineTraceSingleByChannel(Hit, Eye, Eye + Dir * Reach, ECC_Visibility, Q))
		if (ADIWorkLight* L = Cast<ADIWorkLight>(Hit.GetActor()))
		{
			Dist = float(Hit.Distance);
			return L;
		}
	// Or the nearest whose middle is nearly where you look (a thin tripod's legs are easy to look past).
	ADIWorkLight* Best = nullptr;
	float BestD = Reach;
	for (TActorIterator<ADIWorkLight> It(W); It; ++It)
	{
		FVector Mid, Half;
		It->GetActorBounds(false, Mid, Half);
		const FVector To = Mid - Eye;
		const float D = float(To.Size());
		if (D >= BestD || D < 1.f || FVector::DotProduct(To / D, Dir) < 0.94f) continue;
		// (Not through a wall.)
		if (W->LineTraceSingleByChannel(Hit, Eye, Mid, ECC_Visibility, Q) && Hit.GetActor() != *It) continue;
		BestD = D;
		Best = *It;
	}
	if (Best) Dist = BestD;
	return Best;
}

void UDIWorkLightHands::Local()
{
	Aim = nullptr;
	APlayerController* PC = LocalPC();
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	if (!PC || PC->bShowMouseCursor || (K && K->PanelOpen())) return;
	const bool bInteractJust = FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact);
	const bool bWorkJust = FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work);
	const bool bWorkDown = FDIKeys::Down(PC, EDIKey::Work) || FDIKeys::PadDown(PC, EDIKey::Work);
	// The wheel, or the pad's D-pad right/left (the AdjustUp/AdjustDown pad rows).
	const bool bUp = FDIKeys::Just(PC, EDIKey::AdjustUp) || FDIKeys::PadJust(PC, EDIKey::AdjustUp);
	const bool bDown = FDIKeys::Just(PC, EDIKey::AdjustDown) || FDIKeys::PadJust(PC, EDIKey::AdjustDown);
	const int32 Wheel = (bUp ? 1 : 0) - (bDown ? 1 : 0);
	// Pushing one (left mouse held): say how to leave it and what the wheel does; nothing else is looked at.
	if (ADIWorkLight* Held = Pushing())
	{
		if (K)
		{
			K->ClaimAim(0.f, Claim);
			K->SetPrompt(FString::Printf(TEXT("Pushing the %s   Let go of %s: leave it here   Wheel / D-pad left-right: push it further or nearer (%.1f m)"),
				*Held->Label(), *FDIKeys::Text(EDIKey::Work), Held->ReachCm() / 100.f));
		}
		if (!bWorkDown || FDIKeys::Just(PC, EDIKey::Drop) || FDIKeys::PadJust(PC, EDIKey::Drop)) LetGo();
		else if (Wheel != 0) Adjust(Held, Wheel);
		return;
	}
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	float Dist = Reach;
	ADIWorkLight* L = LookedAt(Eye, Look.Vector(), Dist);
	if (!L)
	{
		PressedAt = nullptr;
		return;
	}
	if (K)
	{
		K->ClaimAim(Dist, Claim);
		if (K->ClaimedBy() != Claim) return;
	}
	Aim = L;
	const bool bFree = !K || K->HandsEmpty();
	if (K)
		K->SetPrompt(FString::Printf(TEXT("%s: switch the %s %s   %s   Wheel / D-pad left-right: tilt the lamp"), *Keys(EDIKey::Interact), *L->Label(),
			L->IsOn() ? TEXT("off") : TEXT("on"),
			bFree ? *FString::Printf(TEXT("Hold %s: push it"), *FDIKeys::Text(EDIKey::Work)) : TEXT("(empty your hands with 1 to push it)")));
	// On a pad Work and Interact are both A: a tap of it switches, a hold (a third of a second) pushes.
	const bool bShared = bInteractJust && bWorkJust;
	if (PressedAt.IsValid())
	{
		if (PressedAt.Get() != L) PressedAt = nullptr;
		else if (!bWorkDown)
		{
			PressedAt = nullptr;
			Switch(L);
		}
		else if (GetWorld()->GetRealTimeSeconds() - PressedTime >= DeadIronLights::HoldSeconds)
		{
			PressedAt = nullptr;
			if (bFree) Push(L);
			else if (K) K->Say(TEXT("Empty your hands first (1) to push it"));
		}
	}
	else if (bShared)
	{
		if (K) K->TakeWorkPress(Claim);
		PressedAt = L;
		PressedTime = GetWorld()->GetRealTimeSeconds();
	}
	else
	{
		if (bInteractJust) Switch(L);
		// Hold left mouse to push it (the person, 2026-11-29: "this should be hold left mouse"); E only switches.
		if (bWorkJust && !(K && K->WorkPressTaken()))
		{
			if (K) K->TakeWorkPress(Claim);
			if (bFree) Push(L);
			else if (K) K->Say(TEXT("Empty your hands first (1) to push it"));
		}
	}
	if (Wheel != 0) Adjust(L, Wheel);
}

void UDIWorkLightHands::Switch(ADIWorkLight* L) { ServerSwitch(L); }
void UDIWorkLightHands::Push(ADIWorkLight* L) { ServerPush(L); }
void UDIWorkLightHands::LetGo() { ServerLetGo(); }
void UDIWorkLightHands::Adjust(ADIWorkLight* L, int32 Notches) { ServerAdjust(L, Notches); }

bool UDIWorkLightHands::HostNearTo(const ADIWorkLight* L) const
{
	const AActor* Me = GetOwner();
	if (!Me || !L) return false;
	const float D = float(FVector::Dist(Me->GetActorLocation(), L->GetActorLocation()));
	if (D > HostNear)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] work lights: %s too far from %s (%.0f cm)"), *Me->GetName(), *L->GetName(), D);
		return false;
	}
	return true;
}

void UDIWorkLightHands::ServerSwitch_Implementation(ADIWorkLight* L)
{
	if (!HostNearTo(L)) return;
	L->HostSwitch(!L->IsOn());
}

void UDIWorkLightHands::ServerPush_Implementation(ADIWorkLight* L)
{
	APawn* Who = Cast<APawn>(GetOwner());
	if (!Who || !HostNearTo(L)) return;
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	if (K && !K->HandsEmpty())
	{
		ClientSay(TEXT("Empty your hands first (1) to push it"));
		return;
	}
	if (L->Pusher())
	{
		ClientSay(TEXT("Someone else has hold of it"));
		return;
	}
	// One at a time.
	if (ADIWorkLight* Had = Pushing()) Had->HostLetGo();
	L->HostPush(Who);
}

void UDIWorkLightHands::ServerLetGo_Implementation()
{
	if (ADIWorkLight* L = Pushing()) L->HostLetGo();
}

void UDIWorkLightHands::ServerAdjust_Implementation(ADIWorkLight* L, int32 Notches)
{
	if (!HostNearTo(L)) return;
	// (Sliding the under light out is only for the one pushing it.)
	if (L->Pusher() && L->Pusher() != GetOwner()) return;
	L->HostAdjust(FMath::Clamp(Notches, -5, 5));
}

void UDIWorkLightHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S);
}
