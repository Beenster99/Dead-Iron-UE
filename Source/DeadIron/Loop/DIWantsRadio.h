// A player's side of the CB's "Parts wanted" page (game loop L3, Docs/RestoreOrBreak.md): added to every player
// controller by the host's UDIStoresSubsystem, as the shop's UDIShopRadio is. The page (Loop/SDIWantsPage) sends
// what the player picks here; the host checks the player is at a CB (UDIDirectorSubsystem::AtSet) and does it
// (UDIStoresSubsystem). The host sends each player the yards' wants and the team's asks (ClientWants).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIWantsRadio.generated.h"

class APlayerController;

UCLASS(ClassGroup = (DeadIron))
class UDIWantsRadio : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIWantsRadio();
	static UDIWantsRadio* Of(const APlayerController* PC);

	// The owner's machine: sell a stored part to a yard's want, ask around for a part, buy what was found.
	void SellToWant(int32 WantId) { ServerSell(WantId); }
	void Ask(const FString& Kind, const FString& Place) { ServerAsk(Kind, Place); }
	void BuyFound(int32 AskId) { ServerBuy(AskId); }
	// What the host said back last and when.
	FString LastSaid;
	double LastSaidAt = -100.0;

	// Host: the page's lines to this player.
	void HostSend(int32 Day, const TArray<FString>& Lines) { ClientWants(Day, Lines); }
	// Host: words to this player.
	void HostTell(const FString& S) { ClientSay(S); }

private:
	UFUNCTION(Server, Reliable)
	void ServerSell(int32 WantId);
	UFUNCTION(Server, Reliable)
	void ServerAsk(const FString& Kind, const FString& Place);
	UFUNCTION(Server, Reliable)
	void ServerBuy(int32 AskId);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);
	UFUNCTION(Client, Reliable)
	void ClientWants(int32 Day, const TArray<FString>& Lines);
	// The pawn of the owner, if it is at a CB (else tells the owner and returns null).
	APawn* AtSet();
};
