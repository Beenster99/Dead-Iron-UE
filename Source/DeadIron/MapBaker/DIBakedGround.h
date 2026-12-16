// A BAKED MAP'S GROUND, WATER AND BRIDGES, drawn from its pack at run time (map baker M1, Docs/Map.md
// "Drawing a baked map"). One in the level every baked map is drawn in (/Game/Maps/Baked, built by
// Tools/mapbaker/ue_build_baked.py). The estate's own level draws its ground from cooked Nanite tiles
// instead; a packaged game can't make those, so here:
//
//   - the ground in chunks of 125 cells (250 m), each built on a worker thread by DeadIronSim::
//     BuildGroundChunk, every 2 m point within 400 m of a player and coarser further off (every 4th
//     point at 800 m ... every 16th, 32 m, beyond 3.2 km), rebuilt as the players move. Only full-detail
//     chunks have collision (people walk on them; the trucks drive on the sim's ground, not on these);
//   - the ground's look: the estate's material (M_BakedGround, the same layers as M_EstateGround, its
//     weight pictures parameters), shared through ADIEstate::AdoptTerrain so the ruts and the weather's
//     wetness reach it exactly as on the estate; the weight pictures are built here from the map's classes;
//   - the bridges' decks (stone slabs at the deck's heights, with collision);
//   - the water, once UDIWaterSubsystem has the map's: the burns as ribbons on their water line, the lochs,
//     and the sea at sea level round the field.
//
// Every machine draws its own (nothing here is replicated): the map pack is the same on all of them.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HAL/ThreadSafeBool.h"
#include <array>
#include <vector>
#include "DIBakedGround.generated.h"

namespace DeadIronSim
{
class FEstateGround;
struct GroundChunkMesh;
}
class UProceduralMeshComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class URuntimeVirtualTexture;
class UTexture2D;

UCLASS()
class ADIBakedGround : public AActor
{
	GENERATED_BODY()

public:
	ADIBakedGround();
	virtual void Tick(float DeltaSeconds) override;

	/** The ground's material: M_BakedGround (Tools/mapbaker/ue_build_baked.py). */
	UPROPERTY(EditAnywhere, Category = "Baked map")
	TObjectPtr<UMaterialInterface> GroundMaterial;
	/** The bridges' stone (the estate's M_EstateStone). */
	UPROPERTY(EditAnywhere, Category = "Baked map")
	TObjectPtr<UMaterialInterface> StoneMaterial;
	/** The burns' and the sea's water (the estate's MI_Burn, MI_Sea). */
	UPROPERTY(EditAnywhere, Category = "Baked map")
	TObjectPtr<UMaterialInterface> BurnMaterial;
	UPROPERTY(EditAnywhere, Category = "Baked map")
	TObjectPtr<UMaterialInterface> SeaMaterial;
	/** The ground's virtual texture (RVT_BakedGround): the rut patch and the plants read the ground's colour from it. */
	UPROPERTY(EditAnywhere, Category = "Baked map")
	TObjectPtr<URuntimeVirtualTexture> GroundRVT;

	/** The importer's frame for the environment set's models (Tools/mapbaker/ue_build_baked.py finds it as the
	 *  estate builder does: the yaw, y mirror and scale that turn an imported model into the glb's frame).
	 *  The made map's places (places.json, Tools/mapbaker/make_places.py) are stood up with it. */
	UPROPERTY(EditAnywhere, Category = "Baked map")
	float PlacesYaw = 0.f;
	UPROPERTY(EditAnywhere, Category = "Baked map")
	float PlacesMirror = 1.f;
	UPROPERTY(EditAnywhere, Category = "Baked map")
	float PlacesScale = 1.f;
	/** The places' models stood up (the tests' and the log's). */
	int32 PlacesStood() const { return Places.Num(); }

	/** Full detail within this many metres of a player; each doubling of the distance halves it. */
	UPROPERTY(EditAnywhere, Category = "Baked map")
	float NearMetres = 400.f;
	/** The weight pictures' size (pixels over the field). */
	UPROPERTY(EditAnywhere, Category = "Baked map")
	int32 WeightPixels = 2048;
	/** A chunk keeps its detail until its distance is this many metres past the boundary (no rebuilding back
	 *  and forth as the camera swings round the player on one). */
	UPROPERTY(EditAnywhere, Category = "Baked map")
	float KeepMetres = 40.f;
	/** Only chunks nearer than this cast shadows: past it each is a 32 m mesh whose shadow the eye can't place,
	 *  and two thirds of a 10 km map's chunks, each another draw into the shadow maps (0.9.0's baked:perf). */
	UPROPERTY(EditAnywhere, Category = "Baked map")
	float ShadowMetres = 3200.f;
	/** Chunks put into the world a frame (each a few thousand triangles; more is a hitch). */
	UPROPERTY(EditAnywhere, Category = "Baked map")
	int32 ApplyPerFrame = 6;

	/** Every chunk drawn at least once, the weights on the ground: the map is ready to play on. */
	bool IsReady() const;
	/** Chunks drawn now, and the triangles in them (the tests' and the perf log's). */
	int32 ChunksDrawn() const;
	int64 TrianglesDrawn() const { return Triangles; }
	/** Chunks redrawn at another detail since the start (the perf test's). */
	int32 RebuildsDone() const { return Rebuilds; }

	static ADIBakedGround* Find(const UObject* WorldContext);

	/** Actors tagged this (the player starts, the truck bay, the title's camera; later the shed) are placed
	 *  round the estate's yard in the level and carried to the map's yard at load (Sim/Map/YardRig). */
	static const FName YardRigTag;

	/** The host's map, for joiners (map baker M4): its id, name, fingerprint and size. A joiner without it
	 *  fetches it (UDIMapTransfer) and joins again. Set on the host. */
	UPROPERTY(ReplicatedUsing = OnRep_HostMap)
	FString HostMapId;
	UPROPERTY(Replicated)
	FString HostMapName;
	UPROPERTY(Replicated)
	FString HostFingerprint;
	UPROPERTY(Replicated)
	int64 HostBytes = 0;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UFUNCTION()
	void OnRep_HostMap();

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FChunk
	{
		int32 I0 = 0, J0 = 0;
		double MinX = 0, MinZ = 0, MaxX = 0, MaxZ = 0;   // sim metres
		int32 Step = 0;	   // drawn at (0: not yet)
		int32 Want = 0;
		bool bBuilding = false;
		UProceduralMeshComponent* Comp = nullptr;
	};
	struct FBuilt
	{
		int32 Chunk = 0;
		int32 Step = 0;
		TSharedPtr<DeadIronSim::GroundChunkMesh> Mesh;
	};

	bool Start();
	// Before anyone logs in: the yard rig from the estate's yard to this map's (Sim/Map/YardRig).
	void CarryYardRig();
	void Plan();
	void Apply(const FBuilt& B);
	void BuildWeights();
	void ApplyWeights();
	void BuildBridges();
	// A made map's few places and finds (ruins, fanks, lone buildings, an old car by a track): places.json's
	// models, each its own static mesh with its own collision (people walk into them; the trucks meet them
	// as obstacles_places.json's circles in the sim). Nothing simulates: the same on every machine.
	void BuildPlaces();
	void BuildWater();
	TArray<FVector> Viewers() const;

	TSharedPtr<DeadIronSim::FEstateGround> Ground;
	TArray<FChunk> Chunks;
	// Where no ground is drawn (sim metres: the shed's inspection pit), handed to each chunk's build.
	std::vector<std::array<double, 4>> Holes;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> Held;   // (kept from garbage collection)
	TSharedPtr<FCriticalSection, ESPMode::ThreadSafe> Lock;
	TSharedPtr<TArray<FBuilt>, ESPMode::ThreadSafe> Done;
	TSharedPtr<int32, ESPMode::ThreadSafe> InFlight;
	TSharedPtr<TArray<uint8>, ESPMode::ThreadSafe> WeightsA, WeightsB;
	TSharedPtr<FThreadSafeBool, ESPMode::ThreadSafe> bWeightsBuilt;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> WeightTexA;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> WeightTexB;
	// The pack's macro picture (Macro.png), and the pictures' sizes (X weights, Y macro: 0 none; Z 1 when the weights are the pack's), set by the worker.
	TSharedPtr<TArray<uint8>, ESPMode::ThreadSafe> MacroBytes;
	TSharedPtr<FIntVector, ESPMode::ThreadSafe> Pixels;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> MacroTex;
	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Bridges;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Places;
	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Water;
	bool bStarted = false;
	bool bWeightsOn = false;
	bool bWaterDrawn = false;
	bool bDraw = true;
	bool bHostMapPending = false;
	bool bReadyLogged = false;
	float SincePlan = 0.f;
	int64 Triangles = 0;
	int32 Rebuilds = 0;
	double StartTime = 0;
};
