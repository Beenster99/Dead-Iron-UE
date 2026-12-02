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
	// The parts book a look from Eye along Dir is on, by the wall's aim rule (Sim/Shop/Aim.h: the book's
	// click box is the whole of it and a hand's width round it, and it comes before the noticeboard
	// beside it). Dist: how far along the look. bSquare: the look passes through the click box itself.
	// Null: none. The noticeboard's hands ask this too, and stand back when it answers.
	static AActor* BookLookedAt(const UObject* Context, const FVector& Eye, const FVector& Dir, float& Dist, bool& bSquare);
	// The owner's machine: whether the book looked at is lit up (a gold glow over it: M_FitGlow, the
	// workshop's, Tools/ue_build_workshop.py), so it is plain what a click will open.
	bool BookLit() const;
	// Light Which up (null: none). The tick does this each frame; the shop's test calls it too.
	void LightBook(AActor* Which);
	void OpenBook();
	// The owner's machine: order a basket; send back what's unused on the delivery spot.
	void Order(const TArray<FDIShopLine>& Lines);
	// A vehicle from the book's order sheet (new, or second-hand from Mr Hughes): the host stands her by the bay.
	// Condition: an id of UDIShopSubsystem::TradeRules().Conditions ("new", "rough", "dead", "wreck").
	void OrderVehicle(FName Kind, FName Condition);
	void SendBack();
	// The owner's machine: the telephone over the book, as heard in its earpiece when an order goes in (the
	// person, 2026-11-30: "it should make a ringing tone (old style telephone)"): the handset's click, the
	// old ringing tone twice, the far end picking up (/Game/Workshop/Sounds/telephone_ring_0, made by
	// Tools/shop/make_shop_sounds.py). How many times it has rung here; its sound (null: not in this build).
	void Ring();
	int32 Rings = 0;
	static class USoundBase* RingSound();
	// The owner's machine: ask what Mr Hughes would give for the parts lying by the delivery spot; and,
	// while his offer stands (OfferStands), take it.
	void AskOffer();
	void TakeOffer();
	bool OfferStands() const;
	int32 OfferPounds = 0, OfferCount = 0, Offers = 0;
	double OfferAt = -100.0;
	static constexpr double OfferLasts = 30.0;   // seconds an offer stands
	// What the host said back last and when, and how many orders of this player's it has taken (the page
	// empties its basket when this goes up).
	FString LastSaid;
	double LastSaidAt = -100.0;
	int32 Taken = 0;
	// Host: the shelf of supplies as this player's machine was last sent it (UDIShopSubsystem::ShelfSerial).
	int32 ShelfSent = -1;
	// Host: says something to this player on their prompt line (the van has been).
	void HostTell(const FString& S) { ClientSay(S, false); }
	UFUNCTION(Client, Reliable)
	void ClientShelf(const TArray<FString>& Keys, const TArray<float>& Amounts);
	UFUNCTION(Client, Reliable)
	void ClientBought(int32 OnDay, const TArray<FString>& Keys, const TArray<int32>& Counts);

private:
	APlayerController* LocalPC() const;
	TWeakObjectPtr<AActor> Book;
	UPROPERTY(Transient)
	TObjectPtr<class UStaticMeshComponent> Glow;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> GlowMid;
	bool HostNearBook() const;

	UFUNCTION(Server, Reliable)
	void ServerOrder(const TArray<FDIShopLine>& Lines);
	UFUNCTION(Server, Reliable)
	void ServerSendBack();
	UFUNCTION(Server, Reliable)
	void ServerOrderVehicle(FName Kind, FName Condition);
	UFUNCTION(Server, Reliable)
	void ServerSell(bool bTake);
	UFUNCTION(Client, Reliable)
	void ClientOffer(int32 Pounds, int32 Count);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S, bool bTaken);
};
