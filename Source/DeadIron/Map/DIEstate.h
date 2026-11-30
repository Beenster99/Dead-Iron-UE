// The estate map's own actor (Docs/Map.md): one in the level, placed by Tools/map/ue_build_estate.py.
//
// At BeginPlay, on every machine, it loads the estate's ground (Data/Maps/Estate, DeadIronSim::
// FEstateGround) and hands it out:
//   - to the rut patch as its survey (UGroundMemorySubsystem::SetSurvey, an FEstateSurvey view), so the
//     ruts are cut from exactly the ground the terrain meshes draw;
//   - on the host, to the trucks (UDITruckSubsystem::SetTerrain), so their wheels read the map's own
//     heights, softness and surface instead of line traces (and the bridges' decks);
//   - to the terrain's material: one dynamic instance of M_EstateGround shared by every terrain tile
//     (components tagged "DIEstateGround"), handed to UGroundMemorySubsystem::AddGroundMaterial for the
//     mud look of the ruts.
// At EndPlay it takes them back before the ground goes.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIEstate.generated.h"

namespace DeadIronSim
{
class FEstateGround;
}
class UMaterialInstanceDynamic;
class UMaterialInterface;
class ULevel;
class UPrimitiveComponent;

UCLASS()
class ADIEstate : public AActor
{
	GENERATED_BODY()

public:
	ADIEstate();

	/** The ground's folder, project-relative. Empty (the default): the current map's pack (FDIMaps::DataDir),
	 *  Data/Maps/Estate on the estate, Saved/Maps/<id> on a baked map. */
	UPROPERTY(EditAnywhere, Category = "Estate")
	FString GroundDir;

	/** The folder the ground (and the water, which reads the same pack) loads from, absolute. */
	FString DataDir() const;

	/** Components carrying this tag are the terrain: they get the shared ground material instance. */
	UPROPERTY(EditAnywhere, Category = "Estate")
	FName TerrainTag = TEXT("DIEstateGround");

	/** The ground, once loaded (null before BeginPlay or if it failed to load). */
	const DeadIronSim::FEstateGround* Ground() const { return GroundPtr.Get(); }
	/** The same, to change: the weather sets its wetness on it (FEstateGround::SetWetness), on every machine. */
	DeadIronSim::FEstateGround* MutableGround() { return GroundPtr.Get(); }

	/** The same, shared: for work on other threads that may outlive this actor (the baked ground's chunks). */
	TSharedPtr<DeadIronSim::FEstateGround> GroundShared() const { return GroundPtr; }

	/** A terrain component made at run time (a baked map's ground chunks, ADIBakedGround): it gets the shared
	 *  ground material, its base taken from the first one if none came yet. */
	void AdoptTerrain(UPrimitiveComponent* Terrain);
	/** The shared ground material (null until the first terrain arrives). */
	UMaterialInstanceDynamic* GroundMaterial() const { return GroundMid; }

	/** The estate actor in this world, or null. */
	static ADIEstate* Find(const UObject* WorldContext);

	/** The ground's height (cm, Unreal Z) under an Unreal point, the bridges' decks included. */
	double GroundZ(const FVector& At) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void ShareGroundMaterial();
	// World Partition streams the terrain's tiles in as the players move: each cell's tiles get the shared instance too.
	void OnLevelAdded(ULevel* Level, UWorld* World);
	void ShareWith(AActor* Actor);
	FDelegateHandle LevelAddedHandle;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> GroundBase;

	TSharedPtr<DeadIronSim::FEstateGround> GroundPtr;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GroundMid;
	bool bTerrainSet = false;
};
