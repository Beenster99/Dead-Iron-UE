// (Vehicle upgrades V5, Docs/VehicleUpgrades.md) The generator in the box trailer's workshop fit-out. Its
// model is the fit-out's own (upg_workshopFitOut); this is what the work lights' power (Lights/ADIWorkPower)
// takes as a generator: an invisible box round it, tagged DIGenerator, so it is started and stopped with
// a left click, filled with petrol and has work lights plugged into it, as the shed's portable generator.
// Its tank comes empty (no free petrol); its oil is in.
//
// The host makes one for each fit-out that works on a trailer (UDIVehicleUpgradeSubsystem), riding on her,
// and takes it away when the fit-out comes off or wears out. Replicated; its Key (the same on every machine,
// "fitgen_<her name>") is what the power keeps its tank and running by, and what the save names it by.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIFitGenerator.generated.h"

class UBoxComponent;

UCLASS()
class ADIFitGenerator : public AActor
{
	GENERATED_BODY()

public:
	ADIFitGenerator();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Its half size (cm): across her (X), along her (Y), and its height (it stands on its place).
	static constexpr float HalfAcross = 23.f, HalfAlong = 20.f, Height = 45.f;

	UPROPERTY(Replicated)
	FName Key;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Box;
};
