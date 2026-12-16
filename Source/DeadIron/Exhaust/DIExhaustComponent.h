// A truck's exhaust smoke, radiator steam and heat haze, on every machine that draws her (Docs/Exhaust.md).
// What it looks like comes from her engine (Sim/Exhaust Look: black from the big and the old, grey from the
// newer and from cold starts, blue from burning oil, haze when she runs hot), fed each frame by her
// UDIFixComponent from what the host replicates.
//
// Drawn three ways, all cheap enough for 60 fps with several trucks in view:
//   - the puffs (Sim/Exhaust Plume) as soft billowing sprites turned to the camera, drawn by the Niagara
//     GPU system /Game/Exhaust/NS_DIExhaust (Tools/exhaust/niagara_exhaust.hlsl): the plumes' puffs as they
//     are this frame (their places, sizes, colours, opacities and seeds in arrays it reads), with fine wisps
//     of the same smoke of the GPU's own torn off the stack's mouth, rising and swirling, all wearing
//     M_DIExhaustSmokeFx: lit translucent (the sun's direction), a soft round body eaten away at the edge
//     by drifting noise, soft against the ground and the truck. (Without that system: the puffs as one
//     instanced mesh of sprites wearing M_DIExhaustSmoke, each puff's look in its custom data.)
//   - the plume's body as a few Local Fog Volumes (the engine's own volumetric fog: the sun lights them,
//     shadows fall through them, the weather's fog and the sky light mix with them), gathered from the
//     older puffs (Plume::Gather), only near the camera;
//   - heat haze: blobs of shimmer rising over her stack and her radiator, upright and turned to the
//     camera, in the same Niagara system wearing M_DIHeatHazeFx (refraction only), drawn only when she
//     runs hot. (Without the system: a pane over each wearing M_DIHeatHaze.)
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
class UNiagaraComponent;
class UNiagaraSystem;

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
	// For the exhaust test: the air going past her stack (m/s) instead of the weather's wind, as it does
	// when she drives (cleared with bOn false).
	void SetPreviewWind(bool bOn, const FVector& WindMs = FVector::ZeroVector) { bPreviewWind = bOn; PreviewWind = WindMs; }
	// What is drawn now (the tests and the log).
	const DeadIronExhaust::ExhaustLook& LookNow() const { return Look; }
	int32 PuffsShown() const;
	int32 FogVolumesShown() const { return FogShown; }
	// Why the puffs' material can't be used ("" when it can): missing, not cooked, not compiled.
	const FString& PuffProblem() const { return SmokeProblem; }
	bool PuffsDrawn() const { return bFades; }
	// Drawn by the Niagara system NS_DIExhaust (not the stand-in instanced sprites and panes).
	bool DrawnByNiagara() const { return Fx != nullptr; }
	static UNiagaraSystem* FxSystem();
	static UMaterialInterface* SmokeMaterial();
	static FString MaterialProblem(UMaterialInterface* Mat, UWorld* World);
	float HazeShown() const { return HazeNow; }
	// The stack's mouth, as last fed (world, cm).
	const FVector& StackMouth() const { return MouthAt; }

	// Puffs at most in her stack's plume and her radiator's steam; fog volumes at most for each.
	static constexpr int32 StackPuffs = 160, SteamPuffs = 24, StackFog = 4, SteamFog = 1;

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
	FVector MouthAt = FVector::ZeroVector;
	float FogUnitCm = 0.f; // a fog volume's radius at scale 1 (read off its bounds)

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Fx;
	TArray<FVector4f> FxPuffs, FxLook, FxMore, FxVel, FxHaze;
	static constexpr int32 CurlsAPuff = 5; // (niagara_exhaust.hlsl's Subs)
	bool bPreviewWind = false;
	FVector PreviewWind = FVector::ZeroVector;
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
	void ShowNiagara(const FDIExhaustFeed& F, const FVector& Wind, float Scale, float HazeFade);
	void ShowFog(const FVector& Eye, float Dist);
	void ShowHaze(UStaticMeshComponent* Pane, UMaterialInstanceDynamic* Mid, const FVector& At, float Strength, float Height, const FVector& Eye);
	bool EyeAt(FVector& Out) const;
	FVector WindNow(float& Rain) const;
};
