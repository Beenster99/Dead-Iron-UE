// THE MAP'S WILDLIFE, drawn (environment plan E7, Docs/Wildlife.md). One in the estate level and in the baked maps'
// level, placed by Tools/map/ue_wildlife.py (from Tools/map/ue_foliage.py's place()).
//
// At BeginPlay, on every machine, it reads the map pack's Wildlife/wildlife.json (Tools/map/make_wildlife.py) into the
// plain C++ DeadIronSim::FWildlife, then each frame:
//   - hands it everyone about (every player's pawn, on foot or driving, and how fast), the ground (ADIEstate's heights
//     and types), the weather and the clock (ADIWeather), and this machine's camera;
//   - draws what it says: one instanced component per model and pose (Tools/wildlife/make_beasts.py, make_birds.py,
//     imported to /Game/Wildlife), made the first time one is wanted, every instance put where its animal is this frame,
//     its fade (per-instance custom data 0) dithered in M_DIWildlife, so nothing pops in or out and nothing is ever seen
//     nearer than its kind's fade (the person: "maybe only seen at distance");
//   - and the midges (/Game/Wildlife/NS_DIMidges): a cloud over each midge spot near the camera when the evening is
//     still, damp and warm (FWildlife::MidgeLevel), and one round whoever stands still by a burn or on the bog.
// Nothing replicates: every machine runs its own from the same pack and the server's clock.
//
// -DIWildlife=0 (or di.Wildlife 0) leaves it all undrawn. Every 30 s the log says what is about ("[DeadIron] wildlife:").
#pragma once

#include <memory>

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWildlife.generated.h"

namespace DeadIronSim
{
class FWildlife;
}
class UStaticMesh;
class UInstancedStaticMeshComponent;
class UNiagaraComponent;
class UNiagaraSystem;

USTRUCT(BlueprintType)
struct FDIWildlifeModel
{
	GENERATED_BODY()

	/** The glb's name: SM_Beast_<kind>_<pose>[_<variant>] or SM_Bird_<species>_<pose> (its LOD1 and LOD2 are its LODs). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife") FName Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife") TObjectPtr<UStaticMesh> Mesh = nullptr;
};

UCLASS()
class ADIWildlife : public AActor
{
	GENERATED_BODY()

public:
	ADIWildlife();
	virtual void Tick(float DeltaSeconds) override;

	/** The models (Tools/map/ue_wildlife.py fills this). */
	UPROPERTY(EditAnywhere, Category = "Wildlife") TArray<FDIWildlifeModel> Models;
	/** The midges' cloud (/Game/Wildlife/NS_DIMidges). */
	UPROPERTY(EditAnywhere, Category = "Wildlife") TObjectPtr<UNiagaraSystem> Midges = nullptr;
	/** The pack's file, relative to the map's pack (FDIMaps::DataFile). */
	UPROPERTY(EditAnywhere, Category = "Wildlife") FString WildlifeFile = TEXT("Wildlife/wildlife.json");
	/** The importer's frame (yaw, mirror y, scale) that turns a model into Unreal's (100 x, 100 z, 100 y) of its glb. */
	UPROPERTY(EditAnywhere, Category = "Wildlife") float FrameYaw = 0.0f;
	UPROPERTY(EditAnywhere, Category = "Wildlife") float FrameMirror = 1.0f;
	UPROPERTY(EditAnywhere, Category = "Wildlife") float FrameScale = 1.0f;
	/** The beasts and birds cast shadows (small, and they move: their shadow pages redraw where they are). */
	UPROPERTY(EditAnywhere, Category = "Wildlife") bool bShadows = true;

	/** For the tests and the log. */
	int32 DrawnNow() const { return Drawn; }
	float NearestDrawnMetres() const { return Nearest; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	std::shared_ptr<DeadIronSim::FWildlife> Sim;
	TMap<FName, int32> ModelIndex;                // name -> Models index
	TMap<int32, int32> PartOf;                    // (model, pose, variant) key -> Parts index (or -1: none)
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Parts;
	TArray<TArray<FTransform>> PartXf;
	TArray<TArray<float>> PartFade;
	UPROPERTY(Transient) TArray<TObjectPtr<UNiagaraComponent>> Clouds;
	TArray<FVector> CloudAt;                      // where each cloud is now (cm), ZeroVector when free
	TMap<TWeakObjectPtr<AActor>, FVector> LastPos;
	double StillSince = -1.0;
	double CloudsAt = -1e9;
	double LogAt = 0.0;
	int32 Drawn = 0;
	float Nearest = 1e9f;
	bool bOn = true;

	int32 PartFor(int32 Model, int32 Pose, int32 Variant);
	UInstancedStaticMeshComponent* MakePart(UStaticMesh* Mesh);
	void UpdateMidges(double Now, float Dt, const FVector& Cam, const FVector& LocalFeet, float LocalSpeed, double Level, const FVector& Wind);
};
