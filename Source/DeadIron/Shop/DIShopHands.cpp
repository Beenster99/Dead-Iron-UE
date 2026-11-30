#include "Shop/DIShopHands.h"
#include "UI/DIPrompts.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "Game/DIPlayerController.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Shed/DIShedSubsystem.h"
#include "Shop/SDIShopBook.h"

namespace
{
const FName BookClaim(TEXT("partsbook"));
}

UDIShopHands::UDIShopHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears the line other areas add to its prompt.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

UDIShopHands* UDIShopHands::Of(const AActor* Owner) { return Owner ? Owner->FindComponentByClass<UDIShopHands>() : nullptr; }

APlayerController* UDIShopHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

void UDIShopHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Book = nullptr;
	APlayerController* PC = LocalPC();
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	if (!PC || !Shop || PC->bShowMouseCursor || (K && K->PanelOpen())) return;
	if (K && (!K->HandsBusyWith().IsNone() || K->Carrying())) return;   // (hands full: put it down first)
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	float Best = Reach;
	for (const TWeakObjectPtr<AActor>& A : Shop->Books())
	{
		if (!A.IsValid()) continue;
		FVector Mid, Half;
		A->GetActorBounds(true, Mid, Half);
		const FVector To = Mid - Eye;
		const float D = float(To.Size());
		// (A tighter look than the noticeboard's beside it, so each has its own.)
		if (D >= Best || D < 1.f || FVector::DotProduct(To / D, Dir) < 0.9f) continue;
		Best = D;
		Book = A;
	}
	if (!Book.IsValid()) return;
	if (K)
	{
		K->ClaimAim(Best, BookClaim);
		if (K->ClaimedBy() != BookClaim) return;
		const FString Keys = FDIPrompts::Key(EDIKey::Work);   // (its key or pad button, as used: UI/DIPrompts)
		K->SetPrompt(FString::Printf(TEXT("%s: the parts book: order parts, kit and supplies"), *Keys));
	}
	if (FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact)) OpenBook();
}

void UDIShopHands::OpenBook()
{
	ADIPlayerController* PC = Cast<ADIPlayerController>(LocalPC());
	if (!PC) return;
	// (From the noticeboard's Parts tab the board is up: the book takes its place.)
	if (PC->IsPanelUp()) PC->ClosePanel();
	if (PC->IsMenuUp()) return;
	TSharedRef<SDIShopBook> Panel = SNew(SDIShopBook).Hands(this);
	PC->OpenPanel(Panel, Panel->FirstButton());
}

void UDIShopHands::Order(const TArray<FDIShopLine>& Lines)
{
	Ring();
	ServerOrder(Lines);
}

USoundBase* UDIShopHands::RingSound()
{
	static TWeakObjectPtr<USoundBase> Sound;
	static bool bLooked = false;
	if (!bLooked)
	{
		bLooked = true;
		USoundBase* Found = Cast<USoundBase>(StaticLoadObject(USoundBase::StaticClass(), nullptr, TEXT("/Game/Workshop/Sounds/telephone_ring_0.telephone_ring_0"), nullptr, LOAD_NoWarn | LOAD_Quiet));
		if (Found) Found->AddToRoot();
		Sound = Found;
	}
	return Sound.Get();
}

void UDIShopHands::Ring()
{
	++Rings;
	// (In your own ear only: it is the earpiece you hear.)
	if (USoundBase* Sound = RingSound()) UGameplayStatics::PlaySound2D(this, Sound);   // sound-reach: 2D, only the orderer's machine
}
void UDIShopHands::SendBack() { ServerSendBack(); }
void UDIShopHands::AskOffer() { ServerSell(false); }
void UDIShopHands::TakeOffer() { ServerSell(true); }

bool UDIShopHands::OfferStands() const
{
	const UWorld* W = GetWorld();
	return W && OfferCount > 0 && W->GetTimeSeconds() - OfferAt < OfferLasts;
}

bool UDIShopHands::HostNearBook() const
{
	const APawn* Who = Cast<APawn>(GetOwner());
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	if (!Who) return false;
	if (Shop)
		for (const TWeakObjectPtr<AActor>& A : Shop->Books())
			if (A.IsValid() && FVector::Dist(A->GetActorLocation(), Who->GetActorLocation()) < HostNear) return true;
	// (Or the noticeboard, whose Parts tab opens the book.)
	if (Shed)
		for (const TWeakObjectPtr<AActor>& A : Shed->Boards())
			if (A.IsValid() && FVector::Dist(A->GetActorLocation(), Who->GetActorLocation()) < HostNear) return true;
	return false;
}

void UDIShopHands::ServerOrder_Implementation(const TArray<FDIShopLine>& Lines)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	if (!Who || !Shop) return;
	if (!HostNearBook())
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] shop: %s ordered from away from the parts book"), *Who->GetName());
		return;
	}
	FString Say;
	const bool bOk = Shop->HostOrder(Lines, Who, Say);
	ClientSay(Say, bOk);
}

void UDIShopHands::OrderVehicle(FName Kind, FName Condition)
{
	Ring();
	ServerOrderVehicle(Kind, Condition);
}

void UDIShopHands::ServerOrderVehicle_Implementation(FName Kind, FName Condition)
{
	// A vehicle from the book's order sheet: stood out by the truck bay by the shed's own order path
	// (the free first truck, the price, the condition she comes in: Shed/DIShedSubsystem).
	// (No condition is a new one: a player's order always names one.)
	APawn* Who = Cast<APawn>(GetOwner());
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	if (!Who || !Shed) return;
	if (!HostNearBook())
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] shop: %s ordered a %s from away from the parts book"), *Who->GetName(), *Kind.ToString());
		return;
	}
	FString Say;
	Shed->HostOrderIn(Kind, Who, Say, Condition.IsNone() ? FName(TEXT("new")) : Condition);
	if (!Say.IsEmpty()) ClientSay(Say, false);
}

void UDIShopHands::ServerSendBack_Implementation()
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	if (!Who || !Shop || !HostNearBook()) return;
	FString Say;
	Shop->HostSendBack(Who, Say);
	ClientSay(Say, false);
}

void UDIShopHands::ServerSell_Implementation(bool bTake)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	if (!Who || !Shop || !HostNearBook()) return;
	FString Say;
	if (bTake)
	{
		Shop->HostSell(Who, Say);
		ClientOffer(0, 0);
	}
	else
	{
		int32 Count = 0;
		const int32 Pounds = Shop->HostOffer(Who, Count, Say);
		ClientOffer(Pounds, Count);
	}
	ClientSay(Say, false);
}

void UDIShopHands::ClientOffer_Implementation(int32 Pounds, int32 Count)
{
	OfferPounds = Pounds;
	OfferCount = Count;
	++Offers;
	if (const UWorld* W = GetWorld()) OfferAt = W->GetTimeSeconds();
}

void UDIShopHands::ClientBought_Implementation(int32 OnDay, const TArray<FString>& Keys, const TArray<int32>& Counts)
{
	if (UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this)) Shop->GuestSetBought(OnDay, Keys, Counts);
}

void UDIShopHands::ClientShelf_Implementation(const TArray<FString>& Keys, const TArray<float>& Amounts)
{
	// (The host's own player has the shelf itself.)
	if (UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this)) Shop->GuestSetShelf(Keys, Amounts);
}

void UDIShopHands::ClientSay_Implementation(const FString& S, bool bTaken)
{
	LastSaid = S;
	if (const UWorld* W = GetWorld()) LastSaidAt = W->GetTimeSeconds();
	if (bTaken) ++Taken;
	// (An offer's words stay up as long as the offer stands.)
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S, S.StartsWith(TEXT("Mr Hughes offers")) ? 12.f : 6.f);
}
