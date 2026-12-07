// A truck's exhaust smoke, radiator steam and heat haze, on every machine that draws her (Docs/Exhaust.md).
// What it looks like comes from her engine (Sim/Exhaust Look: black from the big and the old, grey from the
// newer and from cold starts, blue from burning oil, haze when she runs hot), fed each frame by her
// UDIFixComponent from what the host replicates.
//
// Drawn three ways, all cheap enough for 60 fps with several trucks in view:
//   - the puffs (Sim/Exhaust Plume) as soft billowing sprites turned to the camera, one instanced mesh
//     for both plumes (one draw), wearing /Game/Exhaust/M_DIExhaustSmoke: lit translucent (the sun's
//     direction), a soft round body eaten away at the edge by drifting noise, soft against the ground and
//     the truck, each puff's colour, opacity and seed in its custom data;
//   - the plume's body as a few Local Fog Volumes (the engine's own volumetric fog: the sun lights them,
//     shadows fall through them, the weather's fog and the sky light mix with them), gathered from the
//     older puffs (Plume::Gather), only near the camera;
//   - heat haze: camera-facing panes over her stack and her radiator wearing /Game/Exhaust/M_DIHeatHaze
//     (refraction only), shown only when she runs hot.
// Without its material (not built, not cooked, or not compiled) the puffs are hidden, never drawn as
// checker-board shapes: the smoke is then its fog volumes alone, and the log and the check say why.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sim/Exhaust/Exhaust.h"
#include "DIExhaustComponent.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class USceneComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;

namespace DeadIronExhaust
{
class Plume;
}

// What her fixing tells the exhaust each frame.
struct FDIExhaustFeed
{
	FVector Stack = FVector::ZeroVector;    // the stack's mouth (world, cm)
	FVector Out = FVector::UpVector;        // the way it points (world, unit)
	FVector Radiator = FVector::ZeroVector; // over her radiator (world, cm)
	bool bRadiator = false;                 // she has a radiator on her
	FVector Velocity = FVector::ZeroVector; // hers (cm/s)
	DeadIronExhaust::ExhaustIn In;
};

UCLASS(ClassGroup = (DeadIron))
class UDIExhaustComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIExhaustComponent();
	UDIExhaustComponent(FVTableHelper& Helper);
	~UDIExhaustComponent();

	virtual void OnRegister() override;
	virtual void OnUnregister() override;

	void Feed(const FDIExhaustFeed& F, float Dt);

	// The numbers (Data/Exhaust/exhaust.json), loaded once.
	static const DeadIronExhaust::LookSpec& Spec();

	// For the exhaust test: draw this instead of what she feeds (cleared with bOn false).
	void SetPreview(bool bOn, const DeadIronExhaust::ExhaustIn& In = DeadIronExhaust::ExhaustIn());
	// What is drawn now (the tests and the log).
	const DeadIronExhaust::ExhaustLook& LookNow() const { return Look; }
	int32 PuffsShown() const;
	int32 FogVolumesShown() const { return FogShown; }
	// Why the puffs' material can't be used ("" when it can): missing, not cooked, not compiled.
	const FString& PuffProblem() const { return SmokeProblem; }
	bool PuffsDrawn() const { return bFades; }
	static UMaterialInterface* SmokeMaterial();
	static FString MaterialProblem(UMaterialInterface* Mat, UWorld* World);
	float HazeShown() const { return HazeNow; }

	// Puffs at most in her stack's plume and her radiator's steam; fog volumes at most for each.
	static constexpr int32 StackPuffs = 80, SteamPuffs = 24, StackFog = 4, SteamFog = 1;

private:
	TUniquePtr<DeadIronExhaust::Plume> Stack, Steam;
	DeadIronExhaust::ExhaustLook Look;
	bool bPreview = false;
	DeadIronExhaust::ExhaustIn PreviewIn;
	bool bFades = false;
	FString SmokeProblem;
	float RecheckIn = 2.f;
	// A roof over the stack (a shed's): its height (cm, world) or below -1e8 for open sky, looked for now and then.
	float RoofIn = 0.f;
	double RoofZ = -1e9;
	void LookForRoof(const FVector& Stack, float Dt);
	int32 FogShown = 0;
	float HazeNow = 0.f;
	float FogUnitCm = 0.f; // a fog volume's radius at scale 1 (read off its bounds)

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Puffs;
	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> Fog;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> HazeStack;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> HazeRadiator;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> HazeMids;

	void MakeParts();
	void ShowPuffs(const FVector& Eye);
	void ShowFog(const FVector& Eye, float Dist);
	void ShowHaze(UStaticMeshComponent* Pane, UMaterialInstanceDynamic* Mid, const FVector& At, float Strength, float Height, const FVector& Eye);
	bool EyeAt(FVector& Out) const;
	FVector WindNow(float& Rain) const;
};
