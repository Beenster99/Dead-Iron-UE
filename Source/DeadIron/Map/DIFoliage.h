// THE ESTATE'S TREES, drawn (Docs/Foliage.md). One in the estate level, placed by Tools/map/ue_foliage.py.
//
// About two million trees from Data/Maps/Estate/Trees (Tools/map/make_trees.py), read by the plain C++
// DeadIronSim::FEstateTrees. At BeginPlay, on every machine, it loads them on a worker thread, then:
//   - hands their solid trunks to the trucks: ADIEstate's ground takes them as an obstacle source
//     (FEstateGround::AddObstacleSource), so a truck hits a tree, and the winch can anchor to one
//     (Trees()->AnchorsNear);
//   - draws them, one instanced component per model per 1 km chunk: the full Nanite model in the chunks
//     near the camera, the far model (a few hundred triangles of leaf masses) beyond NearDistance, and
//     a broadleaf's bare winter model while MPC_Weather's LeafDrop is past one half;
//   - gives the people on foot something to walk into: an invisible cylinder round each solid trunk in
//     the chunks near any pawn (the trucks don't need it; they read the trunks above).
// Trees don't replicate: every machine reads the same files.
//
// Performance knobs: NearDistance (or di.TreeNear, cm), FarKeep (share of the far chunks' trees drawn,
// a stable subset; di.TreeFarKeep), WpoDisableDistance (the wind stops beyond it), and no tree is in
// Lumen's distance fields or the ray tracer's scene. -DITrees=0 leaves the trees undrawn (the trunks
// still stop the trucks).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIFoliage.generated.h"

namespace DeadIronSim
{
class FEstateTrees;
}
class UStaticMesh;
class UInstancedStaticMeshComponent;
class UMaterialParameterCollection;

USTRUCT(BlueprintType)
struct FDITreeModel
{
	GENERATED_BODY()

	/** As trees.json's "models" (the files' model byte is this entry's index). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trees") FName Name;
	/** The full model (Nanite). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trees") TObjectPtr<UStaticMesh> Near = nullptr;
	/** The far model; the near one is used when empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trees") TObjectPtr<UStaticMesh> Far = nullptr;
	/** The bare winter model (broadleaves): drawn near while the leaves are down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trees") TObjectPtr<UStaticMesh> Bare = nullptr;
	/** Scanned set only: times each tree's own scale, so the scan stands as tall as the model it stands in for
	    (the builder measures both). Scans are Unreal assets: no glb frame (FrameYaw/Mirror/Scale) applies. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trees") float Fit = 1.0f;
	/** Scanned set only: cm (the scan's own, before Fit and the tree's scale) it's raised, so its foot lies where
	    the foot of the model it stands in for does, wherever each has its origin. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trees") float Lift = 0.0f;
	/** Scanned set only: degrees the scan is turned about up before the piece's own yaw, so a scanned log lies
	    along the line the game's own model does (+x). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trees") float Turn = 0.0f;
	/** Scanned set only: a patch of stony ground (scree), not a standing rock: it lies tilted to the ground's
	    slope, its middle on the ground, instead of standing upright with its foot on the lowest point. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trees") bool bHug = false;
};

UCLASS()
class ADIFoliage : public AActor
{
	GENERATED_BODY()

public:
	ADIFoliage();

	/** In the current map's pack (FDIMaps), or project-relative if it starts "Data/". */
	UPROPERTY(EditAnywhere, Category = "Trees")
	FString TreesDir = TEXT("Trees");

	UPROPERTY(EditAnywhere, Category = "Trees")
	TArray<FDITreeModel> Models;

	/** The photo-scanned set (Megaplants, Content/Authored/Trees), entry for entry with Models; an entry with
	    no Near mesh falls back to the game's own. Drawn while di.ScannedPlants is 1 (Settings > Graphics >
	    Scanned trees and plants); a far chunk with no scanned Far uses the game's own far model. */
	UPROPERTY(EditAnywhere, Category = "Trees")
	TArray<FDITreeModel> ScannedModels;

	/** How the glTF importer turned the glb frame into Unreal's (found by the builder). */
	UPROPERTY(EditAnywhere, Category = "Trees") float FrameYaw = 0.0f;
	UPROPERTY(EditAnywhere, Category = "Trees") float FrameMirror = 1.0f;
	UPROPERTY(EditAnywhere, Category = "Trees") float FrameScale = 1.0f;

	/** cm: a chunk nearer the camera than this (its nearest point) draws the full models. */
	UPROPERTY(EditAnywhere, Category = "Trees", meta = (ClampMin = "0"))
	float NearDistance = 140000.0f;

	/** Share of the far chunks' trees drawn (a stable subset), 0..1. */
	UPROPERTY(EditAnywhere, Category = "Trees", meta = (ClampMin = "0", ClampMax = "1"))
	float FarKeep = 1.0f;

	/** cm: beyond this the wind stops moving the trees (saves their vertex work and shadow redraws). */
	UPROPERTY(EditAnywhere, Category = "Trees")
	int32 WpoDisableDistance = 8000;

	/** The trunk colliders for people on foot: in chunks within this of any pawn (cm). 0: none. */
	UPROPERTY(EditAnywhere, Category = "Trees")
	float CollisionReach = 30000.0f;

	/** The colliders' mesh (a 1 m cylinder, base at its middle: the engine's basic shape). */
	UPROPERTY(EditAnywhere, Category = "Trees")
	TObjectPtr<UStaticMesh> TrunkCollider = nullptr;

	/** A collider as tall as its model (rocks: the boulders' own height, the "trunk" as their half width)
	 *  instead of 4 m of trunk. */
	UPROPERTY(EditAnywhere, Category = "Trees")
	bool bColliderFitsHeight = false;

	/** The estate's trees (Find, the winch's anchors, the director, the jobs). false for another set drawn the
	 *  same way from its own folder (TreesDir "Rocks": Tools/map/make_rocks.py). */
	UPROPERTY(EditAnywhere, Category = "Trees")
	bool bIsTrees = true;

	/** The weather's collection (LeafDrop): /Game/Weather/MPC_Weather. */
	UPROPERTY(EditAnywhere, Category = "Trees")
	TObjectPtr<UMaterialParameterCollection> Weather = nullptr;

	/** The trees, once loaded (null before), for the winch and the tests. */
	const DeadIronSim::FEstateTrees* Trees() const { return TreesPtr.Get(); }

	/** The trees actor in this world, or null. */
	static ADIFoliage* Find(const UObject* WorldContext);

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	enum class EChunkLook : uint8 { None, Near, Far, NearBare };
	struct FChunk
	{
		EChunkLook Look = EChunkLook::None;
		TArray<TObjectPtr<UInstancedStaticMeshComponent>> Parts;
		TObjectPtr<UInstancedStaticMeshComponent> Colliders = nullptr;
		TArray<FTransform> PendingBodies;
		int32 NextBody = 0;
		bool bTraced = false;   // (Q2) its trees in the ray tracer's scene and Lumen's (near the camera)
	};
	// (Q2) Sets a chunk's trees in or out of the ray-traced scene (Lumen's reflections, GI and MegaLights shadows).
	void SetTraced(FChunk& C, bool bOn);
	void Loaded(TSharedPtr<DeadIronSim::FEstateTrees> InTrees, double Seconds);
	void HookObstacles();
	void Update();
	void BuildChunk(int32 I, int32 J, EChunkLook Look);
	void ClearChunk(FChunk& C);
	void BuildColliders(int32 I, int32 J, bool bOn, bool bPrepare);
	int32 AppendBodies(FChunk& C, int32 Limit);
	bool ViewPoint(FVector& Out) const;
	UInstancedStaticMeshComponent* NewPart(UStaticMesh* Mesh, bool bShadow);

	TSharedPtr<DeadIronSim::FEstateTrees> TreesPtr;
	TArray<FChunk> Chunks;
	bool bObstaclesHooked = false;
	bool bDraw = true;
	bool bLeavesDown = false;
	int32 ScannedShown = -1;   // di.ScannedPlants as the chunks were built
	float UpdateClock = 0.0f;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> AllParts;
};
