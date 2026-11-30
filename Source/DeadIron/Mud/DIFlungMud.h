// FLUNG MUD, DRAWN (Docs/Mud.md): the globs and spray FMudFling (Sim/Mud/MudFling.h) has in the air,
// as four instanced meshes (four draw calls): smooth, lumpy globs of three shapes, each drawn out a little
// along its way and rolling, and droplets of spray drawn as short streaks along their way (what the eye
// sees of a fast droplet in a frame). One per machine that draws, spawned by UDIMudSubsystem; never replicated.
//
// Meshes /Game/Mud/SM_MudGlob0..2 and SM_MudFleck and material /Game/Mud/M_MudFlung are made by
// Tools/ue_build_mud.py (from Data/Mud/*.obj); without them it draws engine spheres in M_MudClod, and the
// packaged game's check (-DIPropCheck, UDIMudSubsystem) fails.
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

	static constexpr int32 GlobShapes = 3;
	/** For the packaged game's check: the meshes and material drawn, and whether any is a stand-in. */
	bool UsesStandIns() const { return bStandIn; }
	FString Describe() const;
	/** Triangles in glob shape 0..GlobShapes-1, or the fleck (GlobShapes). */
	int32 Triangles(int32 Which) const;

private:
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Globs;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Flecks;

	TArray<FTransform> GlobShown[GlobShapes];
	TArray<FTransform> FleckShown;
	bool bStandIn = false;
	TArray<FVector> Tumble; // each glob's tumble axis and rate (rad/s)
	bool bGlobsWere = false, bFlecksWere = false;
};
