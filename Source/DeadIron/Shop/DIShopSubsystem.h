// The Shed Shop in the game (Docs/Shop.md). The person's ask (2026-11-28): "a shop of products and goods
// that we can buy for our work. All parts from all vehicles should be available and we should be able to
// view the part in 3D and understand its attributes as well as prices... We need to be able to buy
// consumables too."
//
// Every machine: reads the catalogue (Sim/Shop/Catalogue: every part of every vehicle, the kit and the
// consumables, with Data/Shop/prices.json), finds the parts book in the level (the shed prop tagged
// DIShopBook: the book on its shelf with the telephone over it, Tools/shop/make_shop_models.py) and the
// delivery spot (the marker tagged DIShopDelivery), and adds a Parts tab to the noticeboard that opens
// the book too. The book's page is Shop/SDIShopBook; its picture Shop/DIShopPreview.
//
// Host: gives every player on foot their hands at the book (UDIShopHands), takes an order (HostOrder:
// the catalogue's rules, then the contract core's purse through HostCharge), lays what was ordered on the
// delivery spot at once (a part as an ADILoosePart that fits her like one taken off; kit and consumables
// as ADIKitItems), takes back what is still lying there unused for all of its money (HostSendBack), and
// keeps what was delivered and not yet fitted in the save's "shop" section.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Shop/Catalogue.h"
#include "Workshop/DIWorkshopTypes.h"
#include "DIShopSubsystem.generated.h"

class APawn;

// A line of an order as it goes to the host.
USTRUCT()
struct FDIShopLine
{
	GENERATED_BODY()
	UPROPERTY() FString Sku;
	UPROPERTY() FString Place;   // a part for several places (a road wheel): which ("": its first)
	UPROPERTY() int32 Count = 1;
};

UCLASS()
class UDIShopSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIShopSubsystem* Get(const UObject* WorldContext);
	// The catalogue, read once from Data/ (empty, and an error logged, if it doesn't hold together).
	static const DeadIronShop::Catalogue& Catalogue();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	static const FName BookTag, DeliveryTag;
	// Every machine: the parts books in the level (looked for again while there are none), the delivery
	// spot (false: the level has none), and the team's money (the contract core's purse; 0 without one).
	const TArray<TWeakObjectPtr<AActor>>& Books();
	bool DeliverySpot(FTransform& Out);
	int32 Purse() const;
	// Whether a thing of the catalogue can be laid in the shed when bought (a part's mesh is imported, a
	// thing of the kit is known), and why not, in words.
	static bool CanDeliver(const DeadIronShop::Item& I, FString* Why = nullptr);

	// Host: an order. False and Say why if it can't be had (nothing is charged); else the purse pays and
	// everything is laid on the delivery spot (or, in a level with none, in front of By).
	bool HostOrder(const TArray<FDIShopLine>& Lines, APawn* By, FString& Say);
	// Host: sends back what was delivered and still lies unused by the delivery spot, for all that was
	// paid for it. The pounds that came back (0: nothing to send, Say says so).
	int32 HostSendBack(APawn* By, FString& Say);
	// Host: what was delivered and is still its own thing in the world (not yet fitted or used up).
	struct FGoods
	{
		TWeakObjectPtr<AActor> Thing;
		FString Sku, Place;
		int32 Paid = 0;
		float Amount = -1.f;      // kit: how much was in it as it came
		FDIPartFinish Was;        // a part: its finish as it came
	};
	const TArray<FGoods>& Delivered();
	int32 Orders() const { return OrderCount; }
	FString SaveText();
	void HostLoad(const FString& Text);

private:
	TArray<TWeakObjectPtr<AActor>> BookList, SpotList;
	double BooksLookedAt = -1.0, SpotLookedAt = -1.0, HandsClock = 0.0;
	TArray<FGoods> Goods;
	int32 OrderCount = 0, NextSlot = 0;

	void Tagged(FName Tag, TArray<TWeakObjectPtr<AActor>>& List, double& LookedAt);
	bool IsHost() const;
	// Lays one of an item at a place; null if it couldn't be made.
	AActor* HostMake(const DeadIronShop::Item& I, const FString& Place, const FTransform& At, bool bSettle);
	// Where the next delivered thing goes.
	FTransform NextPlace(APawn* By);
	// Whether a delivered thing is lying loose (not in hands, on a hook, on a load floor or fitted).
	static bool Lying(const AActor* A);
};
