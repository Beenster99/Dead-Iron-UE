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
//
// The shelf of supplies (stage S3, Sim/Shop/Supplies.h): blast grit, primer, colours and top coats
// ordered in the book go on one shelf the team shares, and the workshop's blaster and sprayers use it up
// (UDIWorkshopHands asks SupplyCheck before a job starts and HostTakeSupply when one is done). The host
// keeps it, saves it, and sends every guest a copy through their UDIShopHands when it changes.
//
// Second-hand parts, stock and selling (stage S4, Sim/Shop/Trade.h): a part can be ordered reconditioned
// or used when there is one that day (the contract book's clock in half hours of play), and arrives in
// the finish the page described. What has been bought today comes off the day's stock. Loose parts
// lying by the delivery spot that are not unused deliveries can be sold to Mr Hughes: the host makes an
// offer (HostOffer) and, when it is taken, pays the purse and takes the parts away (HostSell).
//
// The shelves (the person, 2026-11-30: "add shelves into the shed for consumable to be delivered to. Items
// should be placeable on these shelves"): two racks stand by the parts book from the start (Data/Shed/
// layout.json "delivery shelves" and "supplies shelves"). A consumable that comes as a thing (a jerry can,
// oil, batteries) is laid on a free board of the delivery shelves (then of the shelves upgrade's racks once
// bought: every prop tagged DIShopShelf that is shown), and only on the delivery spot when they are full.
// What is on the shelf of supplies shows on the supplies shelves: a prop tagged DIShopStock_<class> (grit,
// primer, paint, coat) stands there, on every machine, while the shelf has any of that class.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Contracts/Economy.h"
#include "Sim/Loop/Scarcity.h"
#include "Sim/Shop/Catalogue.h"
#include "Sim/Shop/Supplies.h"
#include "Sim/Shop/Trade.h"
#include "Sim/Shop/TruckSale.h"
#include "Workshop/DIWorkshopTypes.h"
#include "DIShopSubsystem.generated.h"

class APawn;
class UStaticMeshComponent;

// A line of an order as it goes to the host.
USTRUCT()
struct FDIShopLine
{
	GENERATED_BODY()
	UPROPERTY() FString Sku;
	UPROPERTY() FString Place;   // a part for several places (a road wheel): which ("": its first)
	UPROPERTY() int32 Count = 1;
	UPROPERTY() uint8 Grade = 0; // DeadIronShop::EGrade: 0 new, 1 reconditioned, 2 used (parts only)
	// (Game loop L3, Docs/RestoreOrBreak.md) A big part none of which is in new today, made or found to order:
	// paid now, on the van after its kind's wait (DeadIronShop::Item::OrderDays shop days).
	UPROPERTY() bool bToOrder = false;
};

UCLASS()
class UDIShopSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIShopSubsystem* Get(const UObject* WorldContext);
	// The catalogue, read once from Data/ (empty, and an error logged, if it doesn't hold together).
	static const DeadIronShop::Catalogue& Catalogue();
	// (Game loop L3) Which parts are scarce: Data/Loop/scarcity.json, with Data/Vehicles/kinds.json over it, read once.
	static const DeadIronLoop::ScarcityTuning& ScarcityRules();
	// One of an item as the van would bring it, new, for the placeholder check (Props/DIPropCheck: every
	// thing the shop sells must arrive as its real model, never an engine box). The caller destroys it.
	// Null for what is never made as a thing (the shelf's tins) or what couldn't be made.
	AActor* HostMakeSample(const DeadIronShop::Item& I, const FTransform& At);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	// Every machine: hide the kinds the team hasn't discovered from the parts book (Docs/Discovery.md).
	// Twice a second from Tick; the discovery check calls it to look straight away.
	void KeepBookToKnown();
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	static const FName BookTag, DeliveryTag, ShelfTag, FirstShelfTag;
	static const TCHAR* StockTagStart;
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
	// bByRadio (stage S5: the CB's "Parts order" page, Shop/DIShopRadio): charged the same, but the van
	// brings it to the delivery spot after TradeRules().RadioWait seconds of the contract book's clock.
	bool HostOrder(const TArray<FDIShopLine>& Lines, APawn* By, FString& Say, bool bByRadio = false);
	// (Game loop L3) Every machine: whether a part can be ordered in now that the makers have none (a big part,
	// new, none in today), and when it would come (whole shop days, and in seconds of the contract book).
	bool CanOrderIn(const DeadIronShop::Item& I) const;
	double OrderInSeconds(const DeadIronShop::Item& I) const;
	// Host: what has been ordered by radio and is not here yet; and the van's round: lays everything due
	// by Now (the contract book's clock; Tick passes its own) on the delivery spot. How many it brought.
	int32 OnOrder() const { return Due.Num(); }
	// (Game loop L3) Host: one of an item put on the van, already paid for (Paid, given back if it can't be made),
	// in a grade as on Day, to reach the delivery spot at At on the contract book's clock (a part found on the CB).
	void HostAddDue(const DeadIronShop::Item& I, const FString& Place, DeadIronShop::EGrade G, int32 Paid, int32 OnDay, double At);
	int32 HostDeliverDue(double Now);
	// Host: sends back what was delivered and still lies unused by the delivery spot, for all that was
	// paid for it. The pounds that came back (0: nothing to send, Say says so).
	int32 HostSendBack(APawn* By, FString& Say);
	// Host: the van's driver takes the waste away when he calls (Docs/Fix.md "Oil changes and coolant
	// flushes"): every waste oil drum standing by the delivery spot is emptied. The litres taken.
	float HostVanTakesWaste();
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

	// ---- the shelf of supplies ----
	// How much a square metre takes and what a new game starts with (shop.json "supplies"), read once.
	static const DeadIronShop::SupplyTuning& SupplyRules();
	// Every machine: what is on the shelf (the host's own; a guest's is the copy the host last sent),
	// and a number that goes up whenever it changes here.
	const DeadIronShop::Shelf& Supplies() const { return OnShelf; }
	int32 ShelfSerial() const { return ShelfCount; }
	// A part's size for this (m2), from its mesh's own box.
	static double AreaOf(const UStaticMeshComponent* Part);
	// Every machine: "" if the shelf has enough for this job on that part, else what to say on the
	// prompt line (what is short and that the parts book sells it). "" too where there is no shop.
	static FString SupplyCheck(const UObject* WorldContext, const UStaticMeshComponent* Part, const DeadIronWorkshop::Job& J);
	// Host: a job on that part was done; what it used comes off the shelf. Words for it ("" if nothing
	// to say), e.g. "That's the last of the red paint."
	static FString HostTakeSupply(const UObject* WorldContext, const UStaticMeshComponent* Part, const DeadIronWorkshop::Job& J);
	// Host: puts an amount on the shelf (an order does this; a test may).
	void HostSetSupply(const FString& Key, double Amount);
	// A guest's machine: the host's shelf, as sent.
	void GuestSetShelf(const TArray<FString>& Keys, const TArray<float>& Amounts);

	// ---- the shelves deliveries go on ----
	// Every machine: the shed's racks a delivery may be laid on that are shown now (the delivery shelves
	// first, then the shelves upgrade's once bought).
	TArray<AActor*> Racks();
	// Host: a free place on a board of those racks for a thing Size big (cm): where the middle of its bottom
	// goes and the rack's turn. False: no rack here, or no room on them.
	bool ShelfPlace(const FVector& Size, FVector& OutFoot, FQuat& OutTurn);
	// Host: lays a thing of the kit on the shelves. False (and it stays where it is) with no room.
	bool HostShelve(class ADIKitItem* Item);
	// Every machine: the stock props on the supplies shelves (tagged DIShopStock_<class>), and how many
	// of them show now.
	int32 StockProps();
	int32 StockShown();

	// ---- second-hand parts, stock and selling ----
	static const DeadIronShop::TradeTuning& TradeRules();
	// Every machine: the catalogue's prices and the trade on a game's Economy level (UDIContractSubsystem
	// calls it as a game begins or loads, and on a guest when the host's level arrives).
	static void UseEconomy(const DeadIronContracts::EconomyLevel& L);
	// Every machine: the shop's day (the contract book's clock; 0 without one).
	int32 Day() const;
	// Every machine: how many of it there are in a grade now (DeadIronShop::Plenty: new, in stock):
	// the day's stock less what the team has bought today.
	int32 StockNow(const DeadIronShop::Item& I, DeadIronShop::EGrade G) const;
	// Host: what Mr Hughes would give for the loose parts lying by the delivery spot (not unused
	// deliveries: those go back for all they cost). Pounds, how many parts, and the words for it.
	int32 HostOffer(APawn* By, int32& OutCount, FString& Say);
	// Host: takes that offer: the purse is paid and the parts go. The pounds paid.
	int32 HostSell(APawn* By, FString& Say);

	// ---- selling a whole truck (Sim/Shop/TruckSale.h, Docs/Shop.md "Selling a truck") ----
	static const DeadIronShop::SaleTuning& SaleRules();
	// The game's Economy level's truckSale (UseEconomy), times what buyers pay.
	static double TruckSaleLever;
	// Every machine: what the board lists a kind at refurbished (Data/Contracts/prices.json "kinds", whatever
	// the free first truck), 0 for none.
	static int32 ListPrice(FName Kind);
	// Host: what a buyer offers for her as she stands now (her parts by the survey's rules, parts gone from
	// her, the faults she has), and the words for it ("A buyer offers 1,840 pounds for the Scout: ...").
	// 0 if she has no list price or no parts register.
	int32 HostTruckOffer(class ADITruck* T, FString& Say) const;
	// A guest's machine: what the team has bought today, as the host sent it.
	void GuestSetBought(int32 OnDay, const TArray<FString>& Keys, const TArray<int32>& Counts);

private:
	TArray<TWeakObjectPtr<AActor>> BookList, SpotList;
	double BooksLookedAt = -1.0, SpotLookedAt = -1.0, HandsClock = 0.0, KnownClock = 0.0;
	TArray<FGoods> Goods;
	int32 OrderCount = 0, NextSlot = 0;
	TArray<TWeakObjectPtr<AActor>> RackList, StockList;
	double RacksLookedAt = -1.0, StockLookedAt = -1.0;
	int32 StockFor = -1, StockSeen = -1;
	// Where things were shelved this frame (a thing just made may not be in the way of a query yet).
	TArray<FVector> ShelvedNow;
	uint64 ShelvedFrame = 0;
	void ShowStock();
	// Whether a lying thing is by the delivery spot (Near) or on one of the racks.
	bool ByDelivery(const AActor* A, const FVector& Near);
	DeadIronShop::Shelf OnShelf;
	int32 ShelfCount = 0;
	void StartShelf();

	void Tagged(FName Tag, TArray<TWeakObjectPtr<AActor>>& List, double& LookedAt);
	bool IsHost() const;
	// Lays one of an item at a place (a part in that finish); null if it couldn't be made.
	// Grade (game loop L0, a part's tag): 0 new, 1 reconditioned (both go on a truck as renewed), 2 used (as off another
	// truck); -1 not known (goods back from a save): new if its finish is a new part's.
	AActor* HostMake(const DeadIronShop::Item& I, const FString& Place, const FTransform& At, bool bSettle, const FDIPartFinish& Finish = FDIPartFinish(), int32 Grade = 0);
	// What the team has bought today, by "sku|grade", and which day that is.
	// Ordered by radio, on its way.
	struct FDue
	{
		FString Sku, Place;
		uint8 Grade = 0;
		int32 Paid = 0, Day = 0;
		double At = 0.0;
	};
	TArray<FDue> Due;
	TMap<FString, int32> Bought;
	int32 BoughtDay = 0;
	static FString BoughtKey(const std::string& Sku, DeadIronShop::EGrade G);
	// The loose parts Mr Hughes would take, lying by the delivery spot (or by By where there is none).
	void Sellable(APawn* By, TArray<class ADILoosePart*>& Out);
	// Where the next delivered thing goes.
	FTransform NextPlace(APawn* By);
	// Whether a delivered thing is lying loose (not in hands, on a hook, on a load floor or fitted).
	static bool Lying(const AActor* A);
};
