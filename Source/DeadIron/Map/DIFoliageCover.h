// THE ESTATE'S GROUND PLANTS, drawn around the camera (Docs/Foliage.md). One in the estate level, placed by
// Tools/map/ue_foliage.py.
//
// The map says what grows on every 2 m (Data/Maps/Estate/Foliage, Tools/map/make_foliage.py); the plain
// C++ DeadIronSim::FGroundCover scatters the plants of any square from stable hashes. This actor keeps
// the squares (CellSize, 64 m) within reach of the camera filled: each layer (mats, clumps, rushes,
// heather, ferns, brash, ...) out to its own reach, scattered on worker threads, a few squares a frame,
// nearest first; squares left behind are dropped. Each square holds one instanced component per species
// per distance band (a species thins out between its cull distance and CullSpread times it instead of
// stopping at one line). Every machine scatters the same plants; nothing replicates. Not on a dedicated
// server. Plants stand on the ground exactly as drawn (ADIEstate's FEstateGround::SurveyHeight).
//
// Performance knobs: Density (or di.FoliageDensity, or -DIFoliage=0.5 on the command line; 0 turns the
// plants off), CullScale (di.FoliageCull: every species' draw distance), WpoDisableDistance (the wind
// stops beyond it); only the taller plants cast shadows, which don't redraw as they sway; no plant is
// in Lumen's distance fields or the ray tracer's scene.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Foliage/GroundCover.h"
#include "DIFoliageCover.generated.h"

class UStaticMesh;
class UMaterialInterface;
class UInstancedStaticMeshComponent;

USTRUCT(BlueprintType)
struct FDICoverSpecies
{
	GENERATED_BODY()

	/** As foliage.json's "species" (the cover's species index is this entry's index). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Foliage") FName Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Foliage") TObjectPtr<UStaticMesh> Mesh = nullptr;
	/** Optional: the mesh's own material when empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Foliage") TObjectPtr<UMaterialInterface> Material = nullptr;
	/** The photo-scanned plant (Megaplants, Content/Authored/Foliage) drawn instead while di.ScannedPlants is 1;
	    an Unreal asset, so no glb frame applies; Fit scales it to the game's own plant's height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Foliage") TObjectPtr<UStaticMesh> Scanned = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Foliage") float Fit = 1.0f;
	/** More scanned variants of the same plant (a pack's other plants), each with its own Fit: every plant picks
	    Scanned or one of these by a stable hash of where it stands, so a patch isn't one plant over and over. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Foliage") TArray<TObjectPtr<UStaticMesh>> ScannedMore;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Foliage") TArray<float> FitMore;

	/** The scanned variants drawn: Scanned and the valid ScannedMore. */
	int32 NumScanned() const { return Scanned ? 1 + ScannedMore.Num() : 0; }
	UStaticMesh* ScannedAt(int32 I) const { return I <= 0 ? Scanned.Get() : (ScannedMore.IsValidIndex(I - 1) ? ScannedMore[I - 1].Get() : nullptr); }
	float FitAt(int32 I) const { return I <= 0 ? Fit : (FitMore.IsValidIndex(I - 1) ? FitMore[I - 1] : Fit); }
};

UCLASS()
class ADIFoliageCover : public AActor
{
	GENERATED_BODY()

public:
	ADIFoliageCover();

	/** In the current map's pack (FDIMaps), or project-relative if it starts "Data/". */
	UPROPERTY(EditAnywhere, Category = "Foliage")
	FString FoliageDir = TEXT("Foliage");

	UPROPERTY(EditAnywhere, Category = "Foliage")
	TArray<FDICoverSpecies> Species;

	/** How the glTF importer turned the glb frame into Unreal's (found by the builder). */
	UPROPERTY(EditAnywhere, Category = "Foliage") float FrameYaw = 0.0f;
	UPROPERTY(EditAnywhere, Category = "Foliage") float FrameMirror = 1.0f;
	UPROPERTY(EditAnywhere, Category = "Foliage") float FrameScale = 1.0f;

	/** Share of the plants kept, 0..1 (a stable subset). */
	UPROPERTY(EditAnywhere, Category = "Foliage", meta = (ClampMin = "0", ClampMax = "1"))
	float Density = 1.0f;

	/** Multiplies every species' draw distance (and how far out the plants are scattered). */
	UPROPERTY(EditAnywhere, Category = "Foliage", meta = (ClampMin = "0.1", ClampMax = "3"))
	float CullScale = 1.0f;

	/** m: the squares the plants are scattered and drawn in. */
	UPROPERTY(EditAnywhere, Category = "Foliage", meta = (ClampMin = "16", ClampMax = "256"))
	float CellSize = 64.0f;

	/** cm: beyond this the wind stops moving the plants. */
	UPROPERTY(EditAnywhere, Category = "Foliage")
	int32 WpoDisableDistance = 2500;

	/** Squares scattered at once on worker threads, and built into components per frame. */
	UPROPERTY(EditAnywhere, Category = "Foliage", meta = (ClampMin = "1"))
	int32 MaxInFlight = 4;

	virtual void Tick(float DeltaSeconds) override;

	/** Plants and components drawn now (for the log and the perf test). */
	int32 NumPlants() const { return Plants; }
	int32 NumParts() const { return Parts; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FCell
	{
		int32 Layers = 0;   // bit per layer already installed
		bool bPending = false;
		bool bDiscardPending = false;
		int32 NumPlants = 0;
		TArray<TPair<int32, UInstancedStaticMeshComponent*>> Comps;
	};
	struct FResult
	{
		FIntPoint Key;
		int32 Layers = 0;
		TArray<DeadIronSim::FPlant> Plants;
	};
	void Loaded(TSharedPtr<DeadIronSim::FGroundCover> InCover, double Seconds);
	bool ViewPoint(FVector& Out) const;
	void Update();
	void Build(FResult& R);
	void Drop(FCell& C);
	int32 LayersFor(float DistM) const;
	static bool ScannedOn();

	TSharedPtr<DeadIronSim::FGroundCover> Cover;
	TMap<FIntPoint, FCell> Cells;
	TArray<TSharedPtr<FResult, ESPMode::ThreadSafe>> Done;
	FCriticalSection DoneLock;
	TSharedPtr<int32, ESPMode::ThreadSafe> InFlight;
	TArray<float> LayerReachM;   // each layer's reach (m), CullScale in
	float KeepDensity = 1.0f;
	float CullMul = 1.0f;
	bool bOff = false;
	bool bScannedShown = true;   // di.ScannedPlants as the squares were built
	int32 Plants = 0;
	int32 Parts = 0;
	double LastLog = 0.0;
	// Empty, registered components by species/band/variant. AllComps owns active and spare entries.
	TMap<int32, TArray<UInstancedStaticMeshComponent*>> Spare;
	UPROPERTY(Transient) TSet<TObjectPtr<UInstancedStaticMeshComponent>> AllComps;
	void ReleaseSpare();
};
