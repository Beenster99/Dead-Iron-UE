// A player's parts orders over the CB (Shed Shop stage S5, Docs/Shop.md): added to every player
// controller by the host's UDIShopSubsystem, so it is with the player in a seat as on foot (as the CB's
// own UDIRadioHands is). The CB's "Parts order" page (Shop/SDIShopRadioPage, put on the radio through
// Radio/DIRadioPages) sends an order here; the host checks the player is at a set
// (UDIDirectorSubsystem::AtSet), charges the purse as the parts book does, and the goods reach the shed's
// delivery spot after the van's wait (UDIShopSubsystem::HostOrder, bByRadio).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Shop/DIShopSubsystem.h"
#include "DIShopRadio.generated.h"

class APlayerController;

UCLASS(ClassGroup = (DeadIron))
class UDIShopRadio : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIShopRadio();
	static UDIShopRadio* Of(const APlayerController* PC);

	// The owner's machine: order over the CB.
	void Order(const TArray<FDIShopLine>& Lines);
	// What the host said back last and when, and how many of this player's radio orders it has taken.
	FString LastSaid;
	double LastSaidAt = -100.0;
	int32 Taken = 0;

private:
	UFUNCTION(Server, Reliable)
	void ServerOrder(const TArray<FDIShopLine>& Lines);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S, bool bTaken);
};
