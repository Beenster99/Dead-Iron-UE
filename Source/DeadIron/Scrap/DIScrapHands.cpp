#include "Scrap/DIScrapHands.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Scrap/DIScrapSkip.h"
#include "Sim/Scrap/Skip.h"
#include "UI/DIPrompts.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIWorkshopHands.h"

namespace
{
const FName ScrapClaim(TEXT("scrap"));
FString Cash(int32 Pence) { return UTF8_TO_TCHAR(DeadIronScrap::Money(Pence).c_str()); }
} // namespace

UDIScrapHands::UDIScrapHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;   // (after the kit clears its prompt)
	SetIsReplicatedByDefault(true);
}

UDIScrapHands* UDIScrapHands::Of(const AActor* Owner) { return Owner ? Owner->FindComponentByClass<UDIScrapHands>() : nullptr; }

APlayerController* UDIScrapHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

double UDIScrapHands::Now() const
{
	const UWorld* W = GetWorld();
	return W ? W->GetTimeSeconds() : 0.0;
}

void UDIScrapHands::Say(const FString& S, float For)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S, For);
}

bool UDIScrapHands::OnLorry(const ADILoosePart* L, FString* Words)
{
	const ADIScrapSkip* Skip = L ? ADIScrapSkip::Find(L) : nullptr;
	if (!Skip || !Skip->Locked(L)) return false;
	if (Words) *Words = FString::Printf(TEXT("The %s: in Mr Hughes's skip, going to his yard"), *L->Label());
	return true;
}

FString UDIScrapHands::ScrapLine(ADILoosePart* L, bool bAltPressed)
{
	ADIScrapSkip* Skip = L ? ADIScrapSkip::Find(this) : nullptr;
	const APawn* Me = Cast<APawn>(GetOwner());
	if (!Skip || !L || L->Hook() || (L->Holder() && L->Holder() != Me) || Skip->Locked(L)) return FString();
	const FString Key = FDIPrompts::Key(EDIKey::AltWork);
	const bool bArmed = Armed.Get() == L && Now() < ArmedUntil;
	// In the skip already: it can come out again (until the lorry has it).
	if (Skip->InSkip(L))
	{
		if (Skip->Busy()) return FString();
		if (bAltPressed)
		{
			Armed.Reset();
			ServerTakeOut(L);
		}
		return FString::Printf(TEXT("%s: take it out of the skip"), *Key);
	}
	if (Skip->Busy()) return FString::Printf(TEXT("(The skip is away: no scrap until it's back)"));
	const FString Worth = Cash(ADIScrapSkip::PenceFor(L));
	if (bAltPressed)
	{
		if (bArmed)
		{
			Armed.Reset();
			ServerScrap(L);
			return FString::Printf(TEXT("The %s: into the skip"), *L->Label());
		}
		Armed = L;
		ArmedUntil = Now() + ConfirmFor;
		Say(FString::Printf(TEXT("Scrap the %s? %.0f kg at Mr Hughes's price: %s. %s again to scrap it"), *L->Label(), L->Mass(), *Worth, *Key), ConfirmFor);
		return FString::Printf(TEXT("%s again: scrap the %s for %s"), *Key, *L->Label(), *Worth);
	}
	if (bArmed) return FString::Printf(TEXT("%s again: scrap the %s for %s"), *Key, *L->Label(), *Worth);
	return FString::Printf(TEXT("%s: scrap it (%s)"), *Key, *Worth);
}

void UDIScrapHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Looking.Reset();
	APlayerController* PC = LocalPC();
	ADIScrapSkip* Skip = ADIScrapSkip::Find(this);
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	if (!PC || !Skip || PC->bShowMouseCursor || (K && K->PanelOpen())) return;
	// (Hands full: a part carried goes in with the left click at the square, or right click Scrap.)
	if (K && (!K->HandsBusyWith().IsNone() || K->Carrying())) return;
	if (const UDIWorkshopHands* WH = GetOwner()->FindComponentByClass<UDIWorkshopHands>())
		if (WH->Carrying()) return;
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	float Cm = Reach;
	if (!Skip->LookedAt(Eye, Look.Vector(), Reach, Cm)) return;
	if (K)
	{
		K->ClaimAim(Cm, ScrapClaim);
		if (K->ClaimedBy() != ScrapClaim) return;
	}
	Looking = Skip;
	const FString Key = FDIPrompts::Key(EDIKey::Work);
	FString Line = Skip->StatusWords();
	const bool bArmed = Now() < CallArmedUntil;
	const bool bPress = FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work);
	if (!Skip->Busy() && Skip->ContentsKg() > 0.0)
	{
		if (bPress)
		{
			if (K) K->TakeWorkPress(ScrapClaim);
			if (bArmed)
			{
				CallArmedUntil = -100.0;
				ServerCall();
			}
			else
			{
				CallArmedUntil = Now() + ConfirmFor;
				Say(FString::Printf(TEXT("%s. %s again: call Mr Hughes to collect it"), *Skip->ListWords(), *Key), ConfirmFor);
			}
		}
		Line += bArmed || bPress ? FString::Printf(TEXT("   %s again: call Mr Hughes to collect it (%s)"), *Key, *Cash(Skip->ContentsPence()))
		                         : FString::Printf(TEXT("   %s: what's in it, and call for collection"), *Key);
	}
	else if (bPress)
	{
		if (K) K->TakeWorkPress(ScrapClaim);
		Say(Skip->Busy() ? Skip->StatusWords() : Skip->ListWords());
	}
	if (K) K->SetPrompt(Line);
}

bool UDIScrapHands::HostNearTo(const FVector& At, float Cm) const
{
	const AActor* O = GetOwner();
	return O && FVector::Dist(O->GetActorLocation(), At) <= Cm;
}

void UDIScrapHands::ServerScrap_Implementation(ADILoosePart* L)
{
	APawn* By = Cast<APawn>(GetOwner());
	ADIScrapSkip* Skip = ADIScrapSkip::Find(this);
	if (!By || !Skip || !IsValid(L)) return;
	// In their hands, or within their reach of it.
	if (L->Holder() ? L->Holder() != By : !HostNearTo(L->GetActorLocation(), HostNear)) return;
	FString Words;
	Skip->HostScrap(L, By, Words);
	if (!Words.IsEmpty()) ClientSay(Words);
}

void UDIScrapHands::ServerTakeOut_Implementation(ADILoosePart* L)
{
	APawn* By = Cast<APawn>(GetOwner());
	ADIScrapSkip* Skip = ADIScrapSkip::Find(this);
	if (!By || !Skip || !IsValid(L) || L->Holder() || !HostNearTo(L->GetActorLocation(), HostNear)) return;
	FString Words;
	Skip->HostTakeOut(L, By, Words);
	if (!Words.IsEmpty()) ClientSay(Words);
}

void UDIScrapHands::ServerCall_Implementation()
{
	APawn* By = Cast<APawn>(GetOwner());
	ADIScrapSkip* Skip = ADIScrapSkip::Find(this);
	if (!By || !Skip || !HostNearTo(Skip->GetActorLocation(), Reach + 400.f)) return;
	FString Words;
	Skip->HostCall(By, Words);
	if (!Words.IsEmpty()) ClientSay(Words);
}

void UDIScrapHands::ClientSay_Implementation(const FString& S)
{
	LastSaid = S;
	LastSaidAt = Now();
	Say(S, 6.f);
}
