// The Shed Shop's hands-off check (Docs/Shop.md "The check"), on the Yard:
//
//   -DIShopTest          alone
//   -DIShopTest=host     hosting (Tools/shop_test.ps1 starts both)
//   -DIShopTest=guest    joined to it
//
// Host (or alone): the catalogue reads and the level has its parts book and delivery spot; the book's
// page lists the Ranger's parts, the kit and the consumables as the catalogue does, and a picked part
// says what it is; the picture films a door on the turntable with the studio's backdrop held at its grey
// (not white, not black), and the whole Ranger "on her"; the team is paid and orders a door, a wheel for
// one corner, a plank and two cans of diesel: the purse goes down by their prices, the five things lie by
// the delivery spot, what isn't sold or can't be afforded is refused with nothing charged; sent back
// unused, all the money returns; the engine crane (with its plate) and two ratchet straps on one slip: the
// crane stands by the bay and the straps lie by the spot; a door ordered again is kept by the save's text. Then the guest orders a
// plank from its own machine at the book. Guest: sees the host's door lying in its own shed, orders with
// its own hands and is told it came. Each step logs "DI TEST PASS shop:<step>" or
// "DI TEST FAILED shop:<step>: why"; the run quits when done.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIShopTest.generated.h"

class ADIShopPreview;

UCLASS(NotPlaceable, Transient)
class ADIShopTest : public AActor
{
	GENERATED_BODY()

public:
	ADIShopTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	FString Role;
	double Age = 0.0, StepAt = 0.0, TurnAt = 0.0;
	int32 Step = 0;
	int32 PurseBefore = 0, Cost = 0, OrdersBefore = 0;
	bool bAsked = false;
	// The shelves' steps: the can taken off a rack, and the board looked at to put it back on.
	TWeakObjectPtr<class ADIKitItem> ShelfCan;
	FVector ShelfAim = FVector::ZeroVector;
	// Where the can was asked to lie, where it was straight after the put-down and half a second on, and
	// the other things that came on the shelves with where they lay then (to tell a put-down that did not
	// happen from a thing thrown off its board).
	FVector ShelfLaidAt = FVector::ZeroVector, ShelfJustAfter = FVector::ZeroVector, ShelfSoonAfter = FVector::ZeroVector;
	bool bShelfSoonSeen = false;
	TArray<TWeakObjectPtr<AActor>> ShelfOthers;
	TArray<FVector> ShelfOthersAt;
	// Which thing is being put back: "shelf-place" (a can of oil), then "shelf-jerry" (a jerry can: the
	// 0.13.0 playtest, one wouldn't go back on a shelf).
	FString ShelfStep = TEXT("shelf-place");
	UPROPERTY() TObjectPtr<ADIShopPreview> View;
	void Pass(const FString& What);
	void Fail(const FString& What, const FString& Why);
	void Next() { ++Step; StepAt = Age; }
	void Quit();
	void TickHost();
	void TickGuest();
};
