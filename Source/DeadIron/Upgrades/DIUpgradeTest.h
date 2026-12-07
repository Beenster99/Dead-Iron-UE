// The shed upgrades' hands-off check (Docs/Upgrades.md), on the Yard (or the estate):
//
//   -DIUpgradeTest          alone
//   -DIUpgradeTest=host     hosting (Tools/upgrades_test.ps1 starts both)
//   -DIUpgradeTest=guest    joined to it
//
// Host (or alone): every upgrade's props are in the level and hidden; the noticeboard's page lists all
// 40; the team is paid enough (HostAward) and buys every upgrade on sale through HostBuy, in order, the
// purse going down by their prices and a second buy refused; their props show with collision, the lamps
// and floodlights light and follow the switch; the jack and the pump go faster by their props and not
// 100 m off; every kit kept to hand is laid at its spot and laid again 5 s after it's taken; the wireless
// gives the forecast; at 22:00 the stove refuses while someone is away and, with everyone at it, waits
// until 7:00; the save's text loads back the same; a roller door comes down shut and solid, goes back
// up, won't start down on the player in its doorway and goes back up when the player steps under it.
// Guest: sees every bought upgrade's props, and both roller doors, shown on its own machine. Each step logs "DI TEST PASS upgrades:<step>" or "DI TEST FAILED upgrades:<step>: why";
// the run quits when done.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIUpgradeTest.generated.h"

UCLASS(NotPlaceable, Transient)
class ADIUpgradeTest : public AActor
{
	GENERATED_BODY()

public:
	ADIUpgradeTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	FString Role;
	double Age = 0.0, StepAt = 0.0;
	int32 Step = 0;
	bool bFailed = false;
	int32 Bought = 0, PurseBefore = 0, Cost = 0;
	FName TakenKind;
	// The roller doors' step: its phase, when it started, where the player stood.
	int32 DoorPhase = 0;
	double PhaseAt = 0.0;
	FVector MeWas = FVector::ZeroVector;
	void Pass(const FString& What);
	void Fail(const FString& What, const FString& Why);
	void Next() { ++Step; StepAt = Age; }
	// The battery charger's step (after laid-again): its phase, when that began, and the pair it charges.
	int32 ChargerPhase = 0;
	double ChargerAt = 0.0;
	TWeakObjectPtr<class ADIKitItem> ChargerPair;
	// True once it has passed (or failed).
	bool ChargerStep();
	void Quit();
	void TickHost();
	void TickGuest();
};
