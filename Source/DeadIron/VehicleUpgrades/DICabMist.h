// Her windows misting inside, and her heater and demister clearing them (Docs/VehicleUpgrades.md "V4").
// Every machine, each truck by herself: someone in her cab (a player possessing her) on a wet or a cold
// night breathes her glass misty, slowly (Sim/VehicleUpgrades/CabMist); with a heater and demister on her,
// its switch on and her water warm, it clears in seconds. Her glass (each part's "glass" slot, not her
// upgrades' lamp glass) is made a little cloudier and dustier by it (Sim/VehicleUpgrades/CabMist MistedPane):
// harder to see out of, never blind. Only trucks near the camera have their glass touched.
#pragma once

#include "CoreMinimal.h"
#include "Sim/VehicleUpgrades/CabMist.h"
#include "Subsystems/WorldSubsystem.h"
#include "DICabMist.generated.h"

class ADITruck;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UCLASS()
class UDICabMistSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDICabMistSubsystem* Get(const UObject* WorldContext);
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// Her mist now (0 clear .. 0.5), and whether her demister is blowing warm; for the hands-off check.
	float MistOf(const ADITruck* Truck) const;
	float DemistOf(const ADITruck* Truck) const;
	// The most opaque of her windows as the mist last drew them (a face; 0 none drawn yet, -1 not stepped).
	float PaneOpacityOf(const ADITruck* Truck) const;
	const DeadIronVehicleUpgrades::MistTuning& GetTuning() const { return Tuning; }

private:
	struct FPane
	{
		TWeakObjectPtr<UStaticMeshComponent> Part;
		int32 Slot = INDEX_NONE;
		TWeakObjectPtr<UMaterialInstanceDynamic> Look;
		float Opacity = 0.1f, Dust = 0.1f;   // as made
		float Shown = 0.f;                    // its opacity as the mist last drew it
		bool bRead = false;                   // its clean Opacity and Dust read
		bool bWindow = true;                  // see-through glass the mist clouds (not a gauze or bowl at the cap)
	};
	struct FMist
	{
		float Mist = 0.f, Heat = 0.f, Shown = -1.f;
		TArray<FPane> Panes;
		int32 PartCount = -1;
	};
	TMap<TWeakObjectPtr<ADITruck>, FMist> Trucks;
	DeadIronVehicleUpgrades::MistTuning Tuning;
	void Show(ADITruck* Truck, FMist& M);
};
