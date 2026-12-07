// Working rear-view mirrors (the person, build 26 playtest, 7 Dec 2026: "rear view mirrors on Scout should work").
//
// For the truck the local player drives, from the cab view: each of her door mirrors (parts mirrorL and mirrorR,
// on her and drawn) shows what is behind, as a mirror does. A scene capture stands at the driver's eye reflected
// in the mirror's glass, looking at the glass, clipped at the glass's plane; its picture goes on a quad laid on
// the glass (Data/Mirrors/glass.json, Tools/vehicles/mirror_glass.py, in Dead Iron's look and the rebuilt one),
// each corner's texture point where the capture sees it, so the picture lines up for the eye that looks.
// Two small captures, taken in turn (about 30 a second between them). Out of the cab view, or in no truck,
// there are none. Material: /Game/Vehicles/M_DIMirror (Tools/vehicles/ue_build_mirror.py).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DITruckMirrors.generated.h"

class ADITruck;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class USceneCaptureComponent2D;
class UStaticMeshComponent;
class UTextureRenderTarget2D;

UCLASS()
class UDITruckMirrors : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// The checks: how many mirrors are showing now.
	int32 Showing() const;

	// The glass of one mirror, in its part's own frame (vehicle.json's: metres, about the pivot).
	struct FGlass
	{
		FVector Mid = FVector::ZeroVector, Out = FVector::ZeroVector, Across = FVector::ZeroVector, Up = FVector::ZeroVector;
		FVector2D Half = FVector2D::ZeroVector;
	};

private:
	struct FMirror
	{
		TWeakObjectPtr<UStaticMeshComponent> Part;
		TWeakObjectPtr<UProceduralMeshComponent> Quad;
		TWeakObjectPtr<USceneCaptureComponent2D> Capture;
		TWeakObjectPtr<UMaterialInstanceDynamic> Look;
		FGlass Glass;
	};
	TWeakObjectPtr<ADITruck> For;
	TArray<FMirror> Mirrors;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextureRenderTarget2D>> Targets;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> Material;
	// Glass by look ("old", "rebuild"), kind and part.
	TMap<FString, FGlass> GlassOf;
	int32 Turn = 0;
	bool bWarned = false;

	void Clear();
	void Build(ADITruck* T);
	void Show(FMirror& M, const FVector& Eye, bool bCapture);
};
