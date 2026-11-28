// SPRAY AND SPLASH, drawn (Docs/Water.md, W3): the drops and mist FWaterSpray (Sim/Water/Spray.h) throws
// from every truck's wheels in water, a breaking bow wave at her front, a plunge as she or a player
// arrives in the water fast, and the water dripping off her after she comes out. Two instanced meshes
// (drops as streaks, mist as soft puffs): two draw calls, none when nothing flies. One per machine that
// draws, spawned by UDIWaterSubsystem; never replicated: each machine throws its own from what it draws
// of each wheel and player. A drop falling back on the water rings the ripples (ADIWaterRipples::AddDrop).
//
// Materials: /Game/Water/M_WaterDrop, M_WaterMist (Tools/water/ue_build_water.py).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Water/Spray.h"
#include "DIWaterSpray.generated.h"

class UInstancedStaticMeshComponent;

UCLASS(NotPlaceable, Transient)
class ADIWaterSpray : public AActor
{
	GENERATED_BODY()

public:
	ADIWaterSpray();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** For the tests: drops in the air now, and the most seen. */
	int32 Flying() const { return Spray.Flying(); }
	int32 MostFlying() const { return Most; }

private:
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Drops;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> MistMesh;

	DeadIronSim::FWaterSpray Spray;
	TArray<FTransform> Shown, MistShown;
	bool bWasFlying = false;
	int32 Most = 0;

	// What each wheel and player was doing last frame: where (cm), how deep (m).
	struct FWas
	{
		TArray<FVector> Feet;
		TArray<double> Depth;
		double DryFor = 1e9;     // s since any wheel was in water
		double Deepest = 0.0;    // m, the deepest she was in, this wetting
	};
	TMap<TWeakObjectPtr<AActor>, FWas> Was;
};
