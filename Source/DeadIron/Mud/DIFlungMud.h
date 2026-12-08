// FLUNG MUD, DRAWN (Docs/Mud.md): the globs and spray FMudFling (Sim/Mud/MudFling.h) has in the air,
// drawn by the Niagara GPU system /Game/Mud/NS_DIMudFling (Tools/mud/niagara_mud.hlsl): smooth, lumpy
// globs of three shapes, each drawn out a little along its way and rolling, droplets of spray drawn as short
// streaks along their way (what the eye sees of a fast droplet in a frame), both exactly the bits the CPU
// has in the air this frame (their places and velocities in arrays the system reads), and drips of the
// GPU's own shed off the flying globs. The CPU simulation stays the one that strikes the trucks and lays
// their coat. One per machine that draws, spawned by UDIMudSubsystem; never replicated.
//
// Meshes /Game/Mud/SM_MudGlob0..2 and SM_MudFleck, material /Game/Mud/M_MudFlung and the system are made by
// Tools/ue_build_mud.py (from Data/Mud/*.obj); without the system it draws the bits as four instanced meshes
// (its stand-in), without the meshes engine spheres in M_MudClod, and either way the packaged game's check
// (-DIPropCheck, UDIMudSubsystem) fails.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIFlungMud.generated.h"

class UInstancedStaticMeshComponent;
class UNiagaraComponent;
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
	/** Drawn by the Niagara system NS_DIMudFling (not the instanced stand-in). */
	bool DrawnByNiagara() const { return Fx != nullptr; }

private:
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Globs;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Flecks;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Fx;
	TArray<FVector4f> FxGlobAt, FxGlobVel, FxFleckAt, FxFleckVel;
	double FxLast = -1.0, DripsDue = 0.0;
	void ShowNiagara(const DeadIronSim::FMudFling& Fling, double Now);

	TArray<FTransform> GlobShown[GlobShapes];
	TArray<FTransform> FleckShown;
	bool bStandIn = false;
	TArray<FVector> Tumble; // each glob's tumble axis and rate (rad/s)
	bool bGlobsWere = false, bFlecksWere = false;
};
