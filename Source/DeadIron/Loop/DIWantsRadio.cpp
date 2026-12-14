#include "Loop/DIWantsRadio.h"

#include "Director/DIDirectorSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Loop/DIStoresSubsystem.h"

UDIWantsRadio::UDIWantsRadio()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

UDIWantsRadio* UDIWantsRadio::Of(const APlayerController* PC) { return PC ? PC->FindComponentByClass<UDIWantsRadio>() : nullptr; }

APawn* UDIWantsRadio::AtSet()
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	APawn* Who = PC ? PC->GetPawn() : nullptr;
	const UDIDirectorSubsystem* Director = UDIDirectorSubsystem::Get(this);
	// (At a CB: in any truck's seat, or by the shed's set. The host checks, as for every other hand.)
	if (!Who || !Director || !Director->AtSet(Who))
	{
		ClientSay(TEXT("You need to be at a CB for that: in a cab, or by the shed's set."));
		return nullptr;
	}
	return Who;
}

void UDIWantsRadio::ServerSell_Implementation(int32 WantId)
{
	UDIStoresSubsystem* St = UDIStoresSubsystem::Get(this);
	APawn* Who = AtSet();
	if (!St || !Who) return;
	FString Say;
	St->HostSellToWant(WantId, Who, Say);
	ClientSay(Say);
}

void UDIWantsRadio::ServerAsk_Implementation(const FString& Kind, const FString& Place)
{
	UDIStoresSubsystem* St = UDIStoresSubsystem::Get(this);
	APawn* Who = AtSet();
	if (!St || !Who) return;
	FString Say;
	St->HostAsk(Kind, Place, Who, Say);
	ClientSay(Say);
}

void UDIWantsRadio::ServerBuy_Implementation(int32 AskId)
{
	UDIStoresSubsystem* St = UDIStoresSubsystem::Get(this);
	APawn* Who = AtSet();
	if (!St || !Who) return;
	FString Say;
	St->HostBuyFound(AskId, Who, Say);
	ClientSay(Say);
}

void UDIWantsRadio::ClientSay_Implementation(const FString& S)
{
	LastSaid = S;
	if (const UWorld* W = GetWorld()) LastSaidAt = W->GetTimeSeconds();
}

void UDIWantsRadio::ClientWants_Implementation(int32 Day, const TArray<FString>& Lines)
{
	// (The host keeps its own: only a guest's machine takes these.)
	if (const UWorld* W = GetWorld(); W && W->GetNetMode() == NM_Client)
		if (UDIStoresSubsystem* St = UDIStoresSubsystem::Get(this)) St->GuestSet(Day, Lines);
}
