// A player's hands at the Shed Shop's parts book (Docs/Shop.md): added to every ADICharacter by the
// host's UDIShopSubsystem. The owner's machine sees when they stand at the book looking at it, says so on
// the prompt line and opens the book (Shop/SDIShopBook) on Interact (E, or the pad's A: rebindable in
// Settings > Controller > Key bindings). An order made there goes to the host, which checks it, charges
// the team's purse, lays the goods on the delivery spot and says back what happened.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Shop/DIShopSubsystem.h"
#include "DIShopHands.generated.h"

class APlayerController;

UCLASS(ClassGroup = (DeadIron))
class UDIShopHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIShopHands();
	static UDIShopHands* Of(const AActor* Owner);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// How near (cm) your eyes are to the book to read it, and how near the host wants you to order.
	static constexpr float Reach = 260.f;
	static constexpr float HostNear = 600.f;

	// The owner's machine: the book you stand at, looking at it (null: none); open it (as Interact does).
	AActor* At() const { return Book.Get(); }
	void OpenBook();
	// The owner's machine: order a basket; send back what's unused on the delivery spot.
	void Order(const TArray<FDIShopLine>& Lines);
	void SendBack();
	// What the host said back last and when, and how many orders of this player's it has taken (the page
	// empties its basket when this goes up).
	FString LastSaid;
	double LastSaidAt = -100.0;
	int32 Taken = 0;
	// Host: the shelf of supplies as this player's machine was last sent it (UDIShopSubsystem::ShelfSerial).
	int32 ShelfSent = -1;
	UFUNCTION(Client, Reliable)
	void ClientShelf(const TArray<FString>& Keys, const TArray<float>& Amounts);

private:
	APlayerController* LocalPC() const;
	TWeakObjectPtr<AActor> Book;
	bool HostNearBook() const;

	UFUNCTION(Server, Reliable)
	void ServerOrder(const TArray<FDIShopLine>& Lines);
	UFUNCTION(Server, Reliable)
	void ServerSendBack();
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S, bool bTaken);
};
