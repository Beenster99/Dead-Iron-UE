// The vehicle upgrades' hands-off check (Docs/VehicleUpgrades.md, plan stage V0), on the estate:
//
//   -DIVehicleUpgradeTest          alone
//   -DIVehicleUpgradeTest=host     hosting (Tools/vehicle_upgrades_test.ps1 starts both)
//   -DIVehicleUpgradeTest=guest    joined to it
//
// Host (or alone): the upgrade list and the parts book's Vehicle upgrades chapter have the helper
// springs; a Ranger is ordered; the team is paid and buys the helper springs from the book (the purse
// down by their price, a loose part on the delivery spot); they go on her (UDITeardownComponent::HostFit)
// and her own sim's rear springs are 35 % stiffer; a Thane is told why they won't go on her; they come
// off and she is back on her kind's sim; put back on, the save's section names them on her and reads
// back. (V5) A loading crane is refused on a Scout; on the Ranger with stabiliser legs, a 560 kg engine
// on its hook at 3 m won't come up with her legs up, and comes up with them down. Guest: sees the same
// truck's springs stiffen and go back on its own machine. Each step logs
// "DI TEST PASS vupgrades:<step>" or "DI TEST FAILED vupgrades:<step>: why"; the run quits when done.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIVehicleUpgradeTest.generated.h"

class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADIVehicleUpgradeTest : public AActor
{
	GENERATED_BODY()

public:
	ADIVehicleUpgradeTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	FString Role;
	double Age = 0.0, StepAt = 0.0;
	int32 Step = 0;
	bool bFailed = false;
	int32 PurseBefore = 0;
	double BaseRear = 0.0;
	TWeakObjectPtr<ADITruck> Her;
	TWeakObjectPtr<class ADILoosePart> Lifted;
	double LiftFrom = 0.0;
	void Pass(const FString& What);
	void Fail(const FString& What, const FString& Why);
	void Next() { ++Step; StepAt = Age; }
	void Quit();
	void TickHost();
	void TickGuest();
};
