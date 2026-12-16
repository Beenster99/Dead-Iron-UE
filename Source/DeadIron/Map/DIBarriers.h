// THE MAP'S WALLS, FENCES, GATES AND RUINS, drawn (Docs/Foliage.md "Walls, fences and ruins"). One in the
// estate's level and one in the baked maps' level, placed by Tools/map/ue_foliage.py place_barriers.
//
// From <map pack>/Barriers/barriers.json (Tools/map/make_barriers.py): dry-stone dykes laid length by length
// along OpenStreetMap's walls and the in-bye's head dyke, stock and deer fences (posts, and wire spans pitched
// from post foot to post foot), field gates swung open where a way goes through, hedges, and the estate's few
// roofless ruins. At BeginPlay, on every machine, it reads them on a worker thread, then draws them as one
// instanced (Nanite) component per model per chunk, each model to its own distance (the wire to a few
// hundred metres, the dykes to the horizon).
//
// Solid parts: the trucks meet the dykes and ruins as obstacles_barriers.json's circles in the sim (the ground
// reads every obstacles_*.json); people walk into the models' own collision, switched on only in the chunks
// near a pawn (a dyke or ruin blocks everything; a post or gate blocks people only, so a truck pushes a
// fence over). Nothing replicates: every machine reads the same file.
//
// Scanned: a model with a Scanned mesh (Megascans walls, ruins and posts: Data/Foliage/scanned.json
// "barriers", never in git) draws that instead while di.ScannedPlants is 1, fitted to the game model's size.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIBarriers.generated.h"

class UStaticMesh;
class UInstancedStaticMeshComponent;

UENUM(BlueprintType)
enum class EDIBarrierCollision : uint8
{
	None,
	/** People walk into it; vehicles and loose things pass (fence posts, gates, hedges). */
	Pawn,
	/** Blocks everything (dykes, ruins). */
	All,
};

USTRUCT(BlueprintType)
struct FDIBarrierModel
{
	GENERATED_BODY()

	/** As barriers.json "models" name (the items' model index is looked up by it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barriers") FName Name;
	/** The game's own model (the environment set's, or Data/Env/Barriers' wire spans). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barriers") TObjectPtr<UStaticMesh> Mesh = nullptr;
	/** The photo-scanned stand-in, or none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barriers") TObjectPtr<UStaticMesh> Scanned = nullptr;
	/** Scanned only: degrees about up that lay the scan's long side along the game model's +x. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barriers") float ScanYaw = 0.0f;
	/** Scanned only: the scan's scale (along, across, up) to the game model's size. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barriers") FVector ScanFit = FVector::OneVector;
	/** Scanned only: cm (the scan's own, before ScanFit) it's raised so its foot is where the game model's is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barriers") float ScanLift = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barriers") EDIBarrierCollision Collision = EDIBarrierCollision::None;
	/** Metres from the camera it's drawn to. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barriers") float DrawMetres = 1500.0f;
	/** Casts a shadow (the wire doesn't: a 2.5 mm shadow is only shimmer). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barriers") bool bShadow = true;
	/** In Lumen's distance fields and the ray tracer's scene (stone: yes; posts and wire: no). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barriers") bool bTraced = false;
};

UCLASS()
class ADIBarriers : public AActor
{
	GENERATED_BODY()

public:
	ADIBarriers();

	/** In the current map's pack (FDIMaps), or project-relative if it starts "Data/". */
	UPROPERTY(EditAnywhere, Category = "Barriers")
	FString BarriersDir = TEXT("Barriers");

	UPROPERTY(EditAnywhere, Category = "Barriers")
	TArray<FDIBarrierModel> Models;

	/** How the glTF importer turned the glb frame into Unreal's (found by the builder, as the trees'). */
	UPROPERTY(EditAnywhere, Category = "Barriers") float FrameYaw = 0.0f;
	UPROPERTY(EditAnywhere, Category = "Barriers") float FrameMirror = 1.0f;
	UPROPERTY(EditAnywhere, Category = "Barriers") float FrameScale = 1.0f;

	/** m: the chunks the pieces are drawn in. */
	UPROPERTY(EditAnywhere, Category = "Barriers", meta = (ClampMin = "100"))
	float ChunkMetres = 500.0f;

	/** cm: the collision is on in chunks within this of any pawn. 0: never. */
	UPROPERTY(EditAnywhere, Category = "Barriers")
	float CollisionReach = 30000.0f;

	/** Pieces read (the tests' and the log's), and drawn now. */
	int32 PiecesRead() const { return Items.Num(); }
	int32 PiecesDrawn() const { return Drawn; }
	bool IsBuilt() const { return bBuilt; }
	/** A piece read (0 .. PiecesRead() - 1): its model, and where and how it stands (the game's own model's). */
	const FDIBarrierModel* PieceModel(int32 K) const { return Items.IsValidIndex(K) && Models.IsValidIndex(Items[K].Model) ? &Models[Items[K].Model] : nullptr; }
	FTransform PieceTransform(int32 K) const { return Items.IsValidIndex(K) ? InstanceTransform(Items[K], false) : FTransform::Identity; }

	static ADIBarriers* Find(const UObject* WorldContext);

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FItem
	{
		int32 Model = INDEX_NONE;   // index into Models
		FVector3f Pos;				 // sim metres (x east, z south, y up)
		float Yaw = 0, Pitch = 0, Roll = 0;
		FVector3f Scale = FVector3f::OneVector;   // along, across, up (the glb frame)
	};
	struct FChunk
	{
		TArray<int32> Items;   // sorted by model
		TArray<TObjectPtr<UInstancedStaticMeshComponent>> Parts;
		FBox2D Box;
		bool bBuilt = false;
		bool bCollide = false;
	};
	void Loaded(TArray<FItem>&& InItems, double Seconds, int32 Unknown);
	void BuildChunk(FChunk& C);
	void ClearChunk(FChunk& C);
	void SetCollision(FChunk& C, bool bOn);
	FTransform InstanceTransform(const FItem& It, bool bScan) const;
	bool bScannedNow() const;

	TArray<FItem> Items;
	TArray<FChunk> Chunks;
	int32 Drawn = 0;
	int32 ScannedShown = -1;
	bool bBuilt = false;
	bool bDraw = true;
	float Clock = 0.0f;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> AllParts;
};
