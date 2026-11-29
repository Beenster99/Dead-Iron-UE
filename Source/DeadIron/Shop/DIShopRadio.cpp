#include "Shop/DIShopRadio.h"

#include "DeadIron.h"
#include "Director/DIDirectorSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

UDIShopRadio::UDIShopRadio()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

UDIShopRadio* UDIShopRadio::Of(const APlayerController* PC) { return PC ? PC->FindComponentByClass<UDIShopRadio>() : nullptr; }

void UDIShopRadio::Order(const TArray<FDIShopLine>& Lines) { ServerOrder(Lines); }

void UDIShopRadio::ServerOrder_Implementation(const TArray<FDIShopLine>& Lines)
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	APawn* Who = PC ? PC->GetPawn() : nullptr;
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	const UDIDirectorSubsystem* Director = UDIDirectorSubsystem::Get(this);
	if (!Who || !Shop) return;
	// (At a CB: in any truck's seat, or by the shed's set. The host checks, as for every other hand.)
	if (!Director || !Director->AtSet(Who))
	{
		ClientSay(TEXT("You need to be at a CB to order by radio: in a cab, or by the shed's set."), false);
		return;
	}
	FString Say;
	const bool bOk = Shop->HostOrder(Lines, Who, Say, true);
	ClientSay(Say, bOk);
}

void UDIShopRadio::ClientSay_Implementation(const FString& S, bool bTaken)
{
	LastSaid = S;
	if (const UWorld* W = GetWorld()) LastSaidAt = W->GetTimeSeconds();
	if (bTaken) ++Taken;
}
