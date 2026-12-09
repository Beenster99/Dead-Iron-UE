#include "Shed/DINoticeboardHands.h"
#include "Game/DIAim.h"
#include "UI/DIPrompts.h"

#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/DIKeys.h"
#include "Game/DIPlayerController.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitComponent.h"
#include "Shed/DIShedLights.h"
#include "Shed/DIShedSubsystem.h"
#include "Shed/DIBoardPages.h"
#include "Shed/SDINoticeboard.h"
#include "Shop/DIShopHands.h"
#include "Vehicle/DITruck.h"

namespace
{
const FName BoardClaim(TEXT("noticeboard"));
const FName BookClaim(TEXT("orderbook"));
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
	Book = nullptr;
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
	// (The light switch is small and sits among other things: the line from the eye must meet its own shape,
	// 0.13.0 playtest. The board and the books are big enough for the looser look.)
	for (const TWeakObjectPtr<AActor>& A : Shed->Switches())
	{
		float D = SwitchD;
		if (A.IsValid() && DIAim::Hit(A.Get(), Eye, Dir, SwitchD, 1.5f, D) && D < SwitchD)
		{
			SwitchD = D;
			Switch = A.Get();
		}
	}
	// The parts book hangs a hand's width from the board and comes first (the person, 0.7.1: the click on
	// the catalogue "often selects the noticeboard"): with the eyes on the book the board stands back.
	{
		float PartsD = Reach;
		bool bSquare = false;
		if (Board.IsValid() && UDIShopHands::BookLookedAt(this, Eye, Dir, PartsD, bSquare)) Board = nullptr;
	}
	// (The eyes right on the switch win over the board's looser look.)
	if (Board.IsValid() && Switch.IsValid()) Board = nullptr;
	// The order book hangs just under the board: of the two, the one the eyes are more squarely on.
	float BookD = Reach;
	Book = DIBoardPages::BookPages() > 0 ? LookedAt(Shed->Books(), Eye, Dir, BookD) : nullptr;
	if (Book.IsValid() && Board.IsValid()) (OnIt(Book.Get(), Eye, Dir) > OnIt(Board.Get(), Eye, Dir) ? Board : Book) = nullptr;
	if (Book.IsValid() && Switch.IsValid()) Book = nullptr;
	if (Book.IsValid())
	{
		if (K)
		{
			K->ClaimAim(BookD, BookClaim);
			if (K->ClaimedBy() != BookClaim) return;
			K->SetPrompt(FString::Printf(TEXT("%s: the order book: upgrades and reports"), *FDIPrompts::Key(EDIKey::Work)));
		}
		if (FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact)) OpenBook();
		return;
	}
	if (!Board.IsValid() && !Switch.IsValid()) return;
	if (K)
	{
		const FName Claim = Board.IsValid() ? BoardClaim : SwitchClaim;
		K->ClaimAim(Board.IsValid() ? BoardD : SwitchD, Claim);
		if (K->ClaimedBy() != Claim) return;
		const FString Keys = FDIPrompts::Key(EDIKey::Work);   // (its key or pad button, as used: UI/DIPrompts)
		if (Board.IsValid()) K->SetPrompt(FString::Printf(TEXT("%s: the noticeboard: work for the team"), *Keys));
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

float UDINoticeboardHands::OnIt(const AActor* A, const FVector& Eye, const FVector& Dir)
{
	if (!A) return -1.f;
	FVector Mid, Half;
	A->GetActorBounds(true, Mid, Half);
	return float(FVector::DotProduct((Mid - Eye).GetSafeNormal(), Dir));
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

void UDINoticeboardHands::OpenBoard(FName Page)
{
	ADIPlayerController* PC = Cast<ADIPlayerController>(LocalPC());
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	if (!PC || !Shed || PC->IsMenuUp()) return;
	// (A page kept in the order book opens there, wherever it was asked for.)
	if (!Page.IsNone() && Page != DIBoardPages::ContractsPage && Shed->Books().Num() > 0) return OpenBook(Page);
	TSharedRef<SDINoticeboard> Panel = SNew(SDINoticeboard).Hands(this).Offers(Shed->Offers()).Page(Page);
	PC->OpenPanel(Panel, Panel->FirstButton());
}

void UDINoticeboardHands::OpenBook(FName Page)
{
	ADIPlayerController* PC = Cast<ADIPlayerController>(LocalPC());
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	if (!PC || !Shed || PC->IsMenuUp()) return;
	TSharedRef<SDINoticeboard> Panel = SNew(SDINoticeboard).Hands(this).Offers(Shed->Offers()).Page(Page).Book(true);
	PC->OpenPanel(Panel, Panel->FirstButton());
}

void UDINoticeboardHands::Order(FName Kind, bool bSecondHand)
{
	if (ADIPlayerController* PC = Cast<ADIPlayerController>(LocalPC())) PC->ClosePanel();
	ServerOrder(Kind, bSecondHand);
}

bool UDINoticeboardHands::HostNearBoard() const
{
	const APawn* Who = Cast<APawn>(GetOwner());
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	if (!Who || !Shed) return false;
	for (const TWeakObjectPtr<AActor>& A : Shed->Boards())
		if (A.IsValid() && FVector::Dist(A->GetActorLocation(), Who->GetActorLocation()) < HostNear) return true;
	for (const TWeakObjectPtr<AActor>& A : Shed->Books())
		if (A.IsValid() && FVector::Dist(A->GetActorLocation(), Who->GetActorLocation()) < HostNear) return true;
	return false;
}

void UDINoticeboardHands::TakeContract(int32 Id) { ServerTakeContract(Id); }

void UDINoticeboardHands::ServerTakeContract_Implementation(int32 Id)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	if (!Who || !Con) return;
	const FDIContractView* V = Con->Find(Id);
	// (A card on the board is taken at the board; the CB's and a chance encounter's have their own hands.)
	if (V && V->Source == uint8(DeadIronContracts::Source::Board) && !HostNearBoard())
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] noticeboard: %s took contract %d from away from the board"), *Who->GetName(), Id);
		return;
	}
	const FString Title = V ? V->Title : FString();
	FString Why;
	if (Con->HostTake(Id, Who, &Why)) ClientSay(FString::Printf(TEXT("Taken: %s. It's on the team's list now"), *Title));
	else if (!Why.IsEmpty()) ClientSay(Why);
}

void UDINoticeboardHands::ServerOrder_Implementation(FName Kind, bool bSecondHand)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	if (!Who || !Shed) return;
	// (Near a board: the host checks, as for every other hand.)
	const bool bNear = HostNearBoard();
	if (!bNear)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] noticeboard: %s ordered %s from away from the board"), *Who->GetName(), *Kind.ToString());
		return;
	}
	FString Reply;
	Shed->HostOrderAny(Kind, Who, Reply, bSecondHand);
	if (!Reply.IsEmpty()) ClientSay(Reply);
}

void UDINoticeboardHands::SendAway(ADITruck* T)
{
	if (T) ServerSendAway(T);
}

void UDINoticeboardHands::ServerSendAway_Implementation(ADITruck* T)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	if (!Who || !Shed) return;
	FString Reply;
	Shed->HostSendAway(T, Who, Reply);
	if (!Reply.IsEmpty()) ClientSay(Reply);
}

void UDINoticeboardHands::SellTruck(ADITruck* T, bool bTake)
{
	if (T) ServerSellTruck(T, bTake);
}

void UDINoticeboardHands::ServerSellTruck_Implementation(ADITruck* T, bool bTake)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	if (!Who || !Shed) return;
	FString Reply;
	Shed->HostSellTruck(T, Who, bTake, Reply);
	if (!Reply.IsEmpty()) ClientSay(Reply);
}

void UDINoticeboardHands::ClientSay_Implementation(const FString& S)
{
	Said = S;
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S, 5.f);
}
