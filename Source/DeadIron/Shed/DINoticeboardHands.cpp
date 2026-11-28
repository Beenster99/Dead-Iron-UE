#include "Shed/DINoticeboardHands.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/DIKeys.h"
#include "Game/DIPlayerController.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitComponent.h"
#include "Shed/DIShedLights.h"
#include "Shed/DIShedSubsystem.h"
#include "Shed/SDINoticeboard.h"

namespace
{
const FName BoardClaim(TEXT("noticeboard"));
const FName SwitchClaim(TEXT("lightswitch"));
}

UDINoticeboardHands::UDINoticeboardHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears the line other areas add to its prompt.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

APlayerController* UDINoticeboardHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

void UDINoticeboardHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Board = nullptr;
	Switch = nullptr;
	APlayerController* PC = LocalPC();
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	if (!PC || !Shed || PC->bShowMouseCursor || (K && K->PanelOpen())) return;
	if (K && (!K->HandsBusyWith().IsNone() || K->Carrying())) return;   // (hands full: put it down first)
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	float BoardD = Reach, SwitchD = Reach;
	Board = LookedAt(Shed->Boards(), Eye, Dir, BoardD);
	Switch = LookedAt(Shed->Switches(), Eye, Dir, SwitchD);
	if (Board.IsValid() && Switch.IsValid()) (BoardD <= SwitchD ? Switch : Board) = nullptr;
	if (!Board.IsValid() && !Switch.IsValid()) return;
	if (K)
	{
		const FName Claim = Board.IsValid() ? BoardClaim : SwitchClaim;
		K->ClaimAim(Board.IsValid() ? BoardD : SwitchD, Claim);
		if (K->ClaimedBy() != Claim) return;
		FString Keys = FDIKeys::Text(EDIKey::Interact);
		const FString Pad = FDIKeys::PadText(EDIKey::Interact);
		if (!Pad.IsEmpty()) Keys += TEXT(" / ") + Pad;
		if (Board.IsValid()) K->SetPrompt(FString::Printf(TEXT("%s: the noticeboard: order a vehicle to start in"), *Keys));
		else
		{
			const ADIShedLights* L = ADIShedLights::Find(this);
			K->SetPrompt(FString::Printf(TEXT("%s: the shed's lights %s"), *Keys, L && L->IsOn() ? TEXT("off") : TEXT("on")));
		}
	}
	if (FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact))
	{
		if (Board.IsValid()) OpenBoard();
		else FlipLights();
	}
}

AActor* UDINoticeboardHands::LookedAt(const TArray<TWeakObjectPtr<AActor>>& Of, const FVector& Eye, const FVector& Dir, float& Best)
{
	AActor* Out = nullptr;
	for (const TWeakObjectPtr<AActor>& A : Of)
	{
		if (!A.IsValid()) continue;
		FVector Mid, Half;
		A->GetActorBounds(true, Mid, Half);
		const FVector To = Mid - Eye;
		const float D = float(To.Size());
		if (D >= Best || D < 1.f || FVector::DotProduct(To / D, Dir) < 0.82f) continue;
		Best = D;
		Out = A.Get();
	}
	return Out;
}

void UDINoticeboardHands::FlipLights() { ServerSwitch(); }

void UDINoticeboardHands::ServerSwitch_Implementation()
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	ADIShedLights* L = ADIShedLights::Find(this);
	if (!Who || !Shed || !L) return;
	bool bNear = false;
	for (const TWeakObjectPtr<AActor>& A : Shed->Switches())
		if (A.IsValid() && FVector::Dist(A->GetActorLocation(), Who->GetActorLocation()) < HostNear) bNear = true;
	if (!bNear) return;
	L->HostSet(!L->IsOn());
}

void UDINoticeboardHands::OpenBoard()
{
	ADIPlayerController* PC = Cast<ADIPlayerController>(LocalPC());
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	if (!PC || !Shed || PC->IsMenuUp()) return;
	TSharedRef<SDINoticeboard> Panel = SNew(SDINoticeboard).Hands(this).Offers(Shed->Offers());
	PC->OpenPanel(Panel, Panel->FirstButton());
}

void UDINoticeboardHands::Order(FName Kind)
{
	if (ADIPlayerController* PC = Cast<ADIPlayerController>(LocalPC())) PC->ClosePanel();
	ServerOrder(Kind);
}

void UDINoticeboardHands::ServerOrder_Implementation(FName Kind)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	if (!Who || !Shed) return;
	// (Near a board: the host checks, as for every other hand.)
	bool bNear = false;
	for (const TWeakObjectPtr<AActor>& A : Shed->Boards())
		if (A.IsValid() && FVector::Dist(A->GetActorLocation(), Who->GetActorLocation()) < HostNear) bNear = true;
	if (!bNear)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] noticeboard: %s ordered %s from away from the board"), *Who->GetName(), *Kind.ToString());
		return;
	}
	FString Said;
	Shed->HostOrderAny(Kind, Who, Said);
	if (!Said.IsEmpty()) ClientSay(Said);
}

void UDINoticeboardHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S, 5.f);
}
