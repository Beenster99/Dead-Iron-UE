// FLUNG MUD, DRAWN (Docs/Mud.md): the globs and spray FMudFling (Sim/Mud/MudFling.h) has in the air,
// as two instanced meshes (two draw calls): lumpy globs, each drawn out a little along its way and
// tumbling, and fine flecks drawn as short streaks along their way (what the eye sees of a fast fleck in
// a frame). One per machine that draws, spawned by UDIMudSubsystem; never replicated.
//
// Meshes /Game/Mud/SM_MudGlob and SM_MudFleck and material /Game/Mud/M_MudFlung are made by
// Tools/ue_build_mud.py (from Data/Mud/*.obj); without them it draws engine spheres in M_MudClod.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIFlungMud.generated.h"

class UInstancedStaticMeshComponent;
namespace DeadIronSim
{
class FMudFling;
}

UCLASS(NotPlaceable, Transient)
class ADIFlungMud : public AActor
{
	GENERATED_BODY()

public:
	ADIFlungMud();
	virtual void BeginPlay() override;

	/** Puts every flying bit where it is now (after the fling has been stepped this frame). */
	void Show(const DeadIronSim::FMudFling& Fling, double Now);

private:
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Globs;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Flecks;

	TArray<FTransform> GlobShown, FleckShown;
	TArray<FVector> Tumble; // each glob's tumble axis and rate (rad/s)
	bool bGlobsWere = false, bFlecksWere = false;
};
