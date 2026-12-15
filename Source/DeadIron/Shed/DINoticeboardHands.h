// A player's hands at the shed's noticeboard (Docs/Shed.md "The noticeboard"): added to every ADICharacter
// by UDIShedSubsystem. The owner's machine sees when they stand at a board looking at it, says so on the
// prompt line and opens the board's panel (Shed/SDINoticeboard) on Interact (E, or the pad's A: rebindable
// in Settings > Controller > Key bindings). A choice there goes to the host, which stands it
// (UDIShedSubsystem::HostOrderAny) and says back what happened.
// The same hands work the shed's light switch (Shed/DIShedLights): at the switch, looking at it, Interact
// asks the host to flip the lamps on or off.
// The board's other pages (Shed/DIBoardPages.h) send their own picks to the host; taking a contract goes through here.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DINoticeboardHands.generated.h"

class APlayerController;
class ADITruck;

UCLASS(ClassGroup = (DeadIron))
class UDINoticeboardHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDINoticeboardHands();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// How near (cm) your eyes are to the board to read it, and how near the host wants you to order.
	static constexpr float Reach = 260.f;
	static constexpr float HostNear = 600.f;

	// The owner's machine: the board you stand at, looking at it (null: none).
	AActor* At() const { return Board.Get(); }
	// The owner's machine: order a kind on the board (the panel's buttons).
	void Order(FName Kind, bool bSecondHand = false);
	// The owner's machine: open the board's panel (as Interact does at the board), at a page of it
	// (Shed/DIBoardPages.h; none: its first, the contracts). A page that isn't a contract opens as OpenBook.
	void OpenBoard(FName Page = NAME_None);
	// The owner's machine: the panel of every page that is not a contract (Shed/DIBoardPages.h: shed upgrades,
	// reports), at a page of it (none: its first). Opened from the parts book's contents (the old order book
	// under the board, a prop tagged DIOrderBook, was removed 15 Dec 2026; one still in a level is hidden).
	AActor* AtBook() const { return nullptr; }
	void OpenBook(FName Page = NAME_None);
	// The owner's machine: take a contract on the board's Contracts page (Contracts/SDIContractsPage).
	void TakeContract(int32 Id);
	// The host: whether this player stands near a noticeboard or a parts book (every page's server call checks it).
	bool HostNearBoard() const;
	// What the host said back last (the tests read it).
	const FString& LastSaid() const { return Said; }
	// The owner's machine: send a vehicle away for good (Your trucks, F2; UDIShedSubsystem::HostSendAway).
	void SendAway(ADITruck* T);
	// The owner's machine: sell one of the team's trucks whole (Your trucks, F2; UDIShedSubsystem::HostSellTruck):
	// not bTake, the host says what a buyer offers; bTake, it is sold for that.
	void SellTruck(ADITruck* T, bool bTake);
	// The owner's machine: the light switch you stand at, looking at it (null: none); flip it (as Interact does).
	AActor* AtSwitch() const { return Switch.Get(); }
	void FlipLights();

private:
	APlayerController* LocalPC() const;
	static void RetireOrderBooks(class UDIShedSubsystem* Shed);
	TWeakObjectPtr<AActor> Board, Switch, Book;
	// The nearest of these within Reach that the eyes are on (its middle within about 35 degrees); D: how far.
	static AActor* LookedAt(const TArray<TWeakObjectPtr<AActor>>& Of, const FVector& Eye, const FVector& Dir, float& D);
	// How squarely the eyes are on a thing's middle (1: dead on).
	static float OnIt(const AActor* A, const FVector& Eye, const FVector& Dir);

	UFUNCTION(Server, Reliable)
	void ServerOrder(FName Kind, bool bSecondHand);
	UFUNCTION(Server, Reliable)
	void ServerSwitch();
	UFUNCTION(Server, Reliable)
	void ServerSendAway(ADITruck* T);
	UFUNCTION(Server, Reliable)
	void ServerSellTruck(ADITruck* T, bool bTake);
	UFUNCTION(Server, Reliable)
	void ServerTakeContract(int32 Id);
	FString Said;
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);
};
