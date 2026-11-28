// Dead Iron's proving ground (src/world/provingGround.ts) as a level: its 400 m field of heights,
// softness and surfaces (Data/Maps/Proving/ground.json and .bin, the same the truck sim's tests drive
// on), its winch posts and trees, and the three recovery jobs (Data/Maps/Proving/jobs.json) for the
// stage's first try before they go onto the estate. Placed once in /Game/Maps/Proving by
// Tools/ue_build_proving.py.
//
// On every machine it draws the ground (one procedural mesh, the sim's own grid and diagonal split, so
// the drawn ground is exactly what the wheels read; vertex colours for grass, gravel, concrete and
// mud; walked on by its collision) and the posts and trees (instanced), and tells the recovery world
// where the posts and trees are. It hands the trucks its ground (UDITruckSubsystem::SetTerrain) and
// the rut patch its survey. The host stands the jobs' trucks (and a second truck for a second player).
//
// Z-fighting: the ground is one mesh with nothing laid on it (the roads are its colours); its
// material drops it out of the rut patch's way (MF_GroundPatchHole); posts and trees stand into it.
#pragma once

#include <memory>

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Vehicle/GridTerrain.h"
#include "DIProvingGround.generated.h"

class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;

UCLASS()
class ADIProvingGround : public AActor
{
	GENERATED_BODY()

public:
	ADIProvingGround();
	virtual ~ADIProvingGround() override;

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// Under the project's folder.
	UPROPERTY(EditAnywhere, Category = "Proving")
	FString DataDir = TEXT("Data/Maps/Proving");
	// Whether the host stands the jobs' trucks.
	UPROPERTY(EditAnywhere, Category = "Proving")
	bool bJobs = true;

	static ADIProvingGround* Find(const UWorld* World);
	// Where a point of the field is (Unreal's, cm), on the ground.
	FVector OnGround(double SimX, double SimZ, double Up = 0.0) const;
	// The yaw Unreal's spawn takes (degrees, her nose along +X) for a sim heading (rad, 0 faces -z).
	static float UnrealYaw(double SimYaw);

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProceduralMeshComponent> Ground;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> Posts;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> Trunks;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> Crowns;

	std::unique_ptr<DeadIronSim::GridTerrain> Grid;
	bool bLoaded = false;
	bool bTerrainSet = false;
	void Load();
	void BuildGround();
	void BuildUprights();
	void StandJobs();
};
