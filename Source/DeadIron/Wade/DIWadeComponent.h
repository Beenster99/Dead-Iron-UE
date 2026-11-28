// Someone on foot in water (Docs/VehicleSim.md, "Water"; the rules are Sim/Wade/OnFoot.h): slowed by
// its depth at their feet, pushed by its current, swept off their feet in deep fast water.
//
// On the character (ADICharacter makes one). It runs where the character's movement runs: on the host
// and on the player's own machine, from the same water (UDIWaterSubsystem, the same on every
// machine), so the movement's prediction and the host agree and nothing extra is replicated.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sim/Wade/OnFoot.h"
#include "DIWadeComponent.generated.h"

UCLASS(ClassGroup = (DeadIron), meta = (BlueprintSpawnableComponent))
class UDIWadeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIWadeComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// What the water is doing to them now (all zero, pace 1, on dry ground).
	const DeadIronSim::WadeResult& Now() const { return Result; }
	// How deep the water is at their feet, m (0 dry).
	float Depth() const { return DepthNow; }

private:
	DeadIronSim::WadeResult Result;
	DeadIronSim::WadeTuning Tuning;
	float DepthNow = 0.f;
	float PaceSet = 1.f;
};
