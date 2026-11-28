// THROWN MUD, drawn (Docs/Ground.md, "Thrown mud"): the clods FMudThrow (Sim/Ground/MudThrow.h)
// throws from every truck's slipping wheels, as one instanced mesh of small rough lumps (one draw
// call). One per machine that draws (not a dedicated server), spawned by UGroundMemorySubsystem;
// never replicated: each machine throws its own from what it draws of each wheel.
//
// Its material (/Game/Ground/M_MudClod) is made by Tools/ue_build_ground.py.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Ground/MudThrow.h"
#include "MudSpray.generated.h"

class UInstancedStaticMeshComponent;

UCLASS(NotPlaceable, Transient)
class AMudSpray : public AActor
{
	GENERATED_BODY()

public:
	AMudSpray();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Clods;

	DeadIronSim::FMudThrow Throw;
	/** Each clod's own turn and tumble (radians a second), kept beside the pool. */
	TArray<FQuat> Turn;
	TArray<FVector> Tumble;
	TArray<FTransform> Shown;
	bool bWasFlying = false;
};
