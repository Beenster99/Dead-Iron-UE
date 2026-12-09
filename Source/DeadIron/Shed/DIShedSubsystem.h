// The shed's noticeboard in the world (Docs/Shed.md "The noticeboard"). A lonely shed, as in Dead Iron: the
// players start in it with an empty yard, walk up to the noticeboard (a shed prop tagged DINoticeboard,
// placed by Tools/shed/ue_shed.py) and order the vehicle they start in, the box trailer or the engine crane.
//
// The host gives every player on foot their hands at the board (UDINoticeboardHands: E, or the pad's A,
// opens it; Shed/SDINoticeboard is its panel) and stands what's ordered: a vehicle at the level's truck bay
// (the actor tagged DITruckBay) or, with that taken, on the first clear place beside, ahead of or behind it
// (Sim/Shed/Orders.h SpotsRound), at most DeadIronShed::MostOrdered at once.
//
// A level with no noticeboard yet (its shed not dressed since this came in) keeps the old start: the
// Ranger stands in the truck bay (UDITruckSubsystem). Hands-off test runs keep it too, except the spawn
// and start checks (-DISpawnTest, -DIStartTest), which order their truck through HostOrder as a player would.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Shed/Orders.h"
#include "DIShedSubsystem.generated.h"

class ADITruck;
class APawn;

UCLASS()
class UDIShedSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIShedSubsystem* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// The noticeboard's tag (Data/Shed/layout.json "tags").
	static const FName BoardTag;
	// Whether the level has a noticeboard.
	static bool HasBoard(UWorld* World);
	// Whether this level starts with an empty yard (no start truck): it has a noticeboard, and this isn't
	// a hands-off test that wants the old start truck. UDITruckSubsystem asks at BeginPlay.
	static bool StartsEmpty(UWorld* World);

	// Every machine: the noticeboards in the level (looked for again while there are none).
	const TArray<TWeakObjectPtr<AActor>>& Boards();
	// Every machine: the order books (props tagged DIOrderBook): where the pages that are not contracts
	// are kept, now the board is for contracts (Shed/DIBoardPages.h).
	static const FName BookTag;
	const TArray<TWeakObjectPtr<AActor>>& Books();
	// Every machine: the shed's light switches (props tagged DILightSwitch; Shed/DIShedLights).
	const TArray<TWeakObjectPtr<AActor>>& Switches();
	// Every machine: what the board offers (Data/Vehicles/index.json, the kinds the truck sim drives).
	const std::vector<DeadIronShed::Offer>& Offers();

	// Host: stands a vehicle of a kind ordered at the board (the truck bay, or the first clear place round
	// it), as the board's button does, and returns her; null if there's no such kind, no room or the yard
	// is full (Why says which, in words for the player). For: who ordered (their name goes in the log).
	static ADITruck* HostOrder(const UObject* WorldContext, FName Kind, APawn* For = nullptr, FString* Why = nullptr);
	// Host: anything on the board, the engine crane too. Said: what the board tells the player.
	// bSecondHand (Shed Shop stage S5, Docs/Shop.md): a truck from Mr Hughes's yard for a share of the
	// board's price (UsedPriceOf): older and rustier, and found with one of the yard's faults whatever the
	// Gameplay setting. Never the free first truck, a trailer or the crane.
	bool HostOrderAny(FName Kind, APawn* For, FString& Said, bool bSecondHand = false);
	// Host: a vehicle in the condition picked on the parts book's order sheet (the person, 2026-11-30:
	// the condition is chosen when she is ordered, not in Settings): an id of
	// UDIShopSubsystem::TradeRules().Conditions ("new", "rough", "dead", "wreck"). She costs that
	// condition's share of the list price (PriceIn; the first truck of a game is free in any of them),
	// and comes at its age with her engine found in its state. A trailer and the crane only come new.
	// None: as HostOrderAny without second-hand (the list price, fitted out as the yard stands a truck:
	// the hands-off tests' way in).
	bool HostOrderIn(FName Kind, APawn* For, FString& Said, FName Condition);
	// Host: the truck a new game starts with (the Economy setting's start Scout, Contracts/Economy.h), stood
	// as HostOrderIn would in Condition, for nothing, its engine found in Fix (a Sim/Fix condition).
	bool HostStandStart(FName Kind, APawn* For, FName Condition, const FString& Fix, FString& Said);
	// Every machine: what a kind costs now in a condition (0: free, or nothing is charged).
	int32 PriceIn(FName Kind, FName Condition);
	// Host: the vehicle the board stood last (null: none, or she is gone).
	static ADITruck* LastStood(const UObject* WorldContext);
	// Every machine: what a second-hand one of a kind costs now (0: none offered).
	int32 UsedPriceOf(FName Kind);
	// Host: a vehicle sent away for good, to clear room in the shed (the person, 3 Dec 2026: "Add the
	// ability to unspawn vehicles (to clear room in the shed)"; Your trucks, F2: Send away). Refused, with
	// Said saying why, while someone sits in it, it hangs on the hoist, or it is hitched to another.
	bool HostSendAway(class ADITruck* T, APawn* For, FString& Said);
	// Host: one of the team's own trucks (tagged ADITruck::OwnedTag) sold whole (the economy plan, 9 Dec 2026;
	// Your trucks, F2: Sell). Not bTake: what a buyer offers, said in Said (UDIShopSubsystem::HostTruckOffer).
	// bTake: sold for that, the purse paid and the truck gone. Refused as Send away is, and for a truck that
	// isn't the team's (a customer's or a call-in's wreck). The pounds offered or paid; 0 refused.
	int32 HostSellTruck(class ADITruck* T, APawn* For, bool bTake, FString& Said);
	// Host: a saved game's truck stood again (Vehicle/DITruckSaves): one of the yard's ordered ones, as it was.
	void HostAdopt(class ADITruck* T);

private:
	// Whether a truck may leave the yard now (Send away, Sell): nobody in it, off the hoist, not hitched.
	bool CanLetGo(class ADITruck* T, FString& Said);
	TArray<TWeakObjectPtr<AActor>> BoardList, SwitchList, BookList;
	double BoardsLookedAt = -1.0, SwitchesLookedAt = -1.0, BooksLookedAt = -1.0;
	// The level's actors tagged Tag, looked for again every 2 s while there are none.
	void Tagged(FName Tag, TArray<TWeakObjectPtr<AActor>>& List, double& LookedAt);
	std::vector<DeadIronShed::Offer> OfferList;
	bool bOffersRead = false;
	TArray<TWeakObjectPtr<ADITruck>> Ordered;
	TWeakObjectPtr<ADITruck> LastOrdered;
	// (HostStandStart: the next HostOrderIn stands its truck free, its engine found in StartFix.)
	bool bStartGift = false;
	FString StartFix;
	// Host: who arrived since the last tick (fitted out a tick later, once spawned).
	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;

	// The bay (place, yaw); false if the level has none (then in front of For, or the first player start).
	bool Bay(APawn* For, FVector& At, float& Yaw) const;
	// A place's ground near a height (cm): traced down from 3 m over it, so a shed's roof isn't ground.
	bool GroundNear(const FVector& At, FVector& Out) const;
	const DeadIronShed::Offer* Find(FName Kind);
};
