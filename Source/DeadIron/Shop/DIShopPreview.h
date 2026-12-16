// The parts book's picture (Docs/Shop.md "The picture"), after Torque Shed UE's ATorqueShopPreview: what
// the book has picked, on a turntable in a little photo studio high over the level, filmed by a scene
// capture that sees only the studio (Shop/DIShopStudio: its own soft boxes on lighting channel 2, its
// own fixed exposure held by a meter). The book's page (Shop/SDIShopBook) draws the picture and works it
// with the mouse: drag to turn it and tip it, the wheel zooms, right-click stops or starts the turning.
//
// A part is shown by itself as it comes (her model's own mesh for that place), or "on her": the whole
// vehicle in plain grey with the part in its own colours, so you can see where it goes. Kit with a model
// (the hand tools) is shown too; what has no model yet has no picture, and the page says so.
//
// One per local player, made the first time the book wants it and kept (hidden, not filming) after.
// Nothing here is replicated: it is only ever on the machine of the player reading the book.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shop/DIShopStudio.h"
#include "DIShopPreview.generated.h"

class APlayerController;
class UMaterialInstanceDynamic;
class URectLightComponent;
class USceneCaptureComponent2D;
class UStaticMesh;
class UStaticMeshComponent;
class UTextureRenderTarget2D;

namespace DeadIronShop
{
struct Item;
}

UCLASS(NotPlaceable, Transient)
class ADIShopPreview : public AActor
{
	GENERATED_BODY()

public:
	ADIShopPreview();
	virtual void Tick(float DeltaSeconds) override;

	// The local player's preview, made if needed.
	static ADIShopPreview* For(APlayerController* PC);
	// Whether the book can show a picture of it at all (a part's mesh is imported, a tool has a model).
	static bool HasModel(const DeadIronShop::Item& I);

	// What to show (null: nothing). Place: which of a part's places ("": its first). bOnHer: on the whole
	// vehicle. Only rebuilds when it changes, so call it as often as you like.
	void Show(const DeadIronShop::Item* I, const FString& Place = FString(), bool bOnHer = false);
	// The picture, kept filming for a moment more each time this is asked (the page asks every frame it
	// draws); null while there is nothing to show.
	UTextureRenderTarget2D* Picture();
	bool HasPicture() const { return Shown.Num() > 0; }

	// The mouse: a drag across the picture (pixels), the wheel (+1 in, -1 out), stop or start the turning,
	// back to the start view.
	void Drag(const FVector2D& Delta);
	void Wheel(float Dir);
	void ToggleSpin() { bSpin = !bSpin; }
	void ResetView();
	bool IsTurning() const { return bSpin; }

	// For the hands-off check: what is built ("ranger/doorL@doorL", "+her" when on her), how many meshes,
	// the meter's last reading of the backdrop (0-1; -1 before the first) and whether it has settled.
	const FString& Showing() const { return Key; }
	int32 MeshCount() const { return Shown.Num(); }
	double BackdropRead() const { return Meter.LastRead; }
	bool MeterSettled() const { return Meter.bSettled; }
	double Turn() const { return Yaw; }

	static constexpr int32 PictureW = 1024, PictureH = 576;

private:
	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<USceneComponent> Pivot;        // turns (the turntable)
	UPROPERTY() TObjectPtr<USceneComponent> Holder;       // what's shown, centred on the pivot
	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Capture;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Backdrop;
	UPROPERTY() TArray<TObjectPtr<URectLightComponent>> Lights;
	UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Target;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BackdropLook;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Ghost;   // the rest of her, in plain grey
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Shown;

	DIShopStudio::FMeter Meter;
	FString Key;
	double Radius = 50.0;       // its bounding sphere (cm)
	double Yaw = 0.0, Pitch = 0.0, Zoom = 1.0;
	bool bSpin = true;
	double WantFor = 0.0;       // seconds left filming

	void Clear();
	void Framed();              // centres what's made on the pivot and sizes the view to it
	UStaticMeshComponent* Add(UStaticMesh* Mesh, const FTransform& At, bool bGhost);
	void BuildPart(const DeadIronShop::Item& I, const FString& Place, bool bOnHer);
	// The engine crane's plate (a machine stood by the shed, with no kit model): its parts as a crane
	// stood for a moment out of sight lays them, folded at rest.
	void BuildCrane();
};
