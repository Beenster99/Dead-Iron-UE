// Canvas as Chaos Cloth (Docs/Physics.md "Cloth"): a truck part whose canvas is cloth gets a Chaos Cloth
// component on it, made from an asset authored by hand in the editor (Content/Authored/Cloth, Docs/Authoring.md).
// The part's own model keeps its steel (hoops, straps, the front panel); the sheet over the hoops is the cloth,
// pinned where it is lashed and tied, free to belly and flap between. It moves with the truck (the cloth reads
// its part's motion) and in the weather's wind (UDIClothWind: a wind source in the level, which Chaos Cloth
// reads through the scene).
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tickable.h"
#include "DICloth.generated.h"

class UChaosClothAsset;
class UDataflow;
class UChaosClothComponent;
class UStaticMeshComponent;
class UWindDirectionalSourceComponent;
class AWindDirectionalSource;

namespace DICloth
{
// The cloth asset for her part Id, if that part's canvas is cloth (nullptr if it isn't). Its path:
// /Game/Authored/Cloth/CA_DI_<Id>_<kind>. A part named as cloth whose asset is missing is an error in the log
// (never a quiet stand-in): its canvas isn't drawn.
bool IsCloth(FName Id);
FString AssetPath(FName Id, const FString& Kind);
// Put her part's cloth on it (a child of the part's mesh, in its frame; shown and hidden with it). Returns the
// cloth, or nullptr (not a cloth part, or its asset missing).
UChaosClothComponent* Fit(AActor* Truck, UStaticMeshComponent* Part, FName Id, const FString& Kind);
// The cloth wears its part's paint: the colour and finish her paint system gave the part's 'paint' slot, on a
// dynamic copy of the cloth's own two-sided canvas material. Done when fitted, then every half second while it
// shows (UDIClothWind), so a repaint follows. False if the part has no painted slot yet.
bool Wear(UChaosClothComponent* Cloth, const UStaticMeshComponent* Part);
}

// The weather's wind for cloth: one wind source in the level, turned and strengthened as the weather's wind
// (MPC_Weather Wind, WindX, WindY, as Exhaust/DIExhaustComponent reads it).
UCLASS()
class UDIClothWind : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIClothWind, STATGROUP_Tickables); }
	// The wind now, m/s (for tests).
	FVector WindMs() const { return Wind; }
	// (Tests) the wind held at this, m/s, instead of the weather's; zero vector length < 0 to let go.
	void HoldWind(bool bHold, const FVector& Ms = FVector::ZeroVector) { bHeld = bHold; Held = Ms; }

private:
	TWeakObjectPtr<AWindDirectionalSource> Source;
	FVector Wind = FVector::ZeroVector;
	FVector Held = FVector::ZeroVector;
	bool bHeld = false;
	float Since = 1.f;
};

// Editor hooks for authoring cloth from Python (Docs/Authoring/cloth_canvas_tilt.py): the cloth asset's Dataflow
// graph evaluated into the asset, and its sim mesh's points read back to work out weight maps from.
UCLASS()
class UDIClothTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	// Evaluate the asset's Dataflow graph into it (as the cloth editor's Evaluate does). False if it can't.
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Cloth")
	static bool Rebuild(UChaosClothAsset* Asset);
	// Its sim mesh's points (cm, the asset's frame), in the order its weight maps take them (LOD 0).
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Cloth")
	static TArray<FVector> SimPoints(UChaosClothAsset* Asset);
	// What it holds, for a log line: its sim and render points and triangles, and its render LODs.
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Cloth")
	static FString Describe(UChaosClothAsset* Asset);
	// Point the asset at its Dataflow graph and the graph's terminal node (as its details panel does).
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Cloth")
	static bool SetGraph(UChaosClothAsset* Asset, UDataflow* Graph, FName Terminal);
	// Store a weight map (one value per sim point, SimPoints order) on the graph's WeightMap node as its own
	// weight list (its paint-tool snapshots cleared). False if there is no such WeightMap node.
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Cloth")
	static bool SetWeightMap(UDataflow* Graph, FName Node, const TArray<float>& Weights);
	// The graph's nodes, "name type" each (to find the ones a script sets).
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Cloth")
	static TArray<FString> Nodes(UDataflow* Graph);
	// A node's properties as text, "name = value" each (what SetDataflowNodeProperty takes back).
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Cloth")
	static TArray<FString> NodeProperties(UDataflow* Graph, FName Node);
};
