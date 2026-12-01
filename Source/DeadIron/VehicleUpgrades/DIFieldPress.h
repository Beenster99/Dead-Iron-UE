// (Vehicle upgrades V5, Docs/VehicleUpgrades.md) The field press in the box trailer's workshop fit-out:
// the shed's bench press's work away from the shed. Its model is the fit-out's own (upg_workshopFitOut);
// this is what the hands find and the repair rules use: an invisible box over its bed, tagged
// DIBodyPress (UDIRepairSubsystem::IsPress), so a bent part is laid in it and pumped straight there as in
// the shed's press (UDIRepairHands' click, UDIRepairSubsystem::HostLayInPress / HostPumpPress).
//
// The host makes one for each fit-out that works on a trailer (UDIVehicleUpgradeSubsystem), riding on
// her (attached to her), and takes it away when the fit-out comes off or wears out; it is replicated, so
// a guest's hands find it too.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIFieldPress.generated.h"

class UBoxComponent;

UCLASS()
class ADIFieldPress : public AActor
{
	GENERATED_BODY()

public:
	ADIFieldPress();

	// Its box: across her (Unreal X) wider than along her (Y), so the press's bed lies along her
	// (UDIRepairSubsystem::BedOf takes a press's narrower level way as the way a part lies).
	static constexpr float HalfAcross = 34.f, HalfAlong = 20.f;
	// (The shed press's: its bed this far above its place, UDIRepairSubsystem::BedOf.)
	static constexpr float BedHeight = 100.6f;
	// Its box's top over the bed (over the drawn press's cross head and uprights) and half its height (from
	// 6 cm under the bed).
	static constexpr float BoxTop = 64.f, BoxHalfUp = 35.f;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Box;
};
