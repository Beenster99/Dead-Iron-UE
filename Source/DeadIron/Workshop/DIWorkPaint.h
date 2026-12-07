// The fine work mask on the GPU (Sim/Workshop/FinePaint: what has been blasted, primed and painted, about a
// millimetre at a time; the person, 1 Dec 2026: "fine spray ... beautiful surface being revealed").
//
// A part being worked gets a render target laid over it by its own unwrap (UV channel 3): r bare, g
// primer, b paint. Each frame a jet is on it, M_WorkBrush (Tools/ue_build_workshop.py) adds that frame's
// soft spot to it, ping-ponging between two targets, and the part's M_DIVehiclePaint instances draw it
// (FineMask, FineOn) in place of the 2 cm work map. Where the brush is on a texel comes from two small
// textures made once a part (FinePaint::UvRaster, on a worker thread): the point of the part each texel
// covers and which way it faces.
//
// Only the look: the work map (DIWorkMaps) stays the rules. The mask starts from the part's work map when
// it is first brushed (anything done before) and takes whole layers from it when the map fills (a part
// finished at 80 % shows done all over, on every machine). Every machine paints its own from the jets it
// draws (UDISprayFxSubsystem::FeedJets: the replicated firing, aim and UDIWorkshopHands::JetMeshNow).
// A few parts at once at most: the one left alone longest goes (its look falls back to the work map).
#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Math/Float16.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/StrongObjectPtr.h"
#include "DIWorkPaint.generated.h"

class UStaticMeshComponent;
class UTexture2D;
class UTextureRenderTarget2D;
class UMaterialInstanceDynamic;
class UMaterialInterface;
struct FDIWorkDraw;

UCLASS()
class UDIWorkPaintSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIWorkPaintSubsystem* Get(const UObject* WorldContext);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;

	// One frame of a jet on C (world nozzle and unit direction; Firing as UDIWorkshopHands::FiringNow:
	// 1 paint, 2 blast, 3 primer). The first brush on a part starts its mask (ready a moment later).
	void Brush(UStaticMeshComponent* C, const FVector& Nozzle, const FVector& Dir, uint8 Firing, float Dt);
	// DIWorkshopLook::Apply drew C again (Work: its work map now, or null): its mask is put back on its
	// paint instances, and any layer the map has just filled is taken all over.
	static void Bind(UStaticMeshComponent* C, const FDIWorkDraw* Work);

	// For the checks: whether C has a mask now, ready, and its size.
	bool HasMask(const UStaticMeshComponent* C, int32* OutRes = nullptr) const;
	// True once C's mask was found not taking the jet (BrushProof s brushed close to, nothing on it: build 26's
	// rebuilt wing said 32 % bare and showed nothing). Its look falls back to the 2 cm work map.
	bool IsBroken(const UStaticMeshComponent* C) const;
	int32 MasksNow() const { return Fines.Num(); }
	// For the checks: the share of C's surface texels Act (0 blast, 1 prime, 2 paint) reaches at least
	// Least on (read back from the GPU: slow, checks only). -1 if it has no ready mask.
	double ShareNow(const UStaticMeshComponent* C, int32 Act, float Least = 0.5f) const;

	static constexpr int32 MaxParts = 3;
	static constexpr double IdleGone = 300.0;   // s a mask is kept after its part was last brushed
	static constexpr double BrushProof = 4.0;   // s of jet close on a part before its mask is checked once
	static constexpr double ProofReach = 150.0; // cm: the nozzle this near the part counts towards it

private:
	struct FRaster
	{
		int32 Res = 0;
		FVector Centre = FVector::ZeroVector;
		TArray<FFloat16> Pos;   // RGBA: point - Centre, on
		TArray<uint8> Nrm;      // BGRA: n * 0.5 + 0.5
	};
	struct FFine
	{
		TWeakObjectPtr<UStaticMeshComponent> C;
		int32 Res = 0;
		FVector Centre = FVector::ZeroVector;
		TStrongObjectPtr<UTexture2D> Pos, Nrm;
		TStrongObjectPtr<UTextureRenderTarget2D> RT[2];
		TStrongObjectPtr<UMaterialInstanceDynamic> Mid;
		int32 Cur = 0;
		double LastUsed = 0;
		bool bFull[3] = {false, false, false};
		bool bReady = false;
		double Brushed = 0;      // s of jet close on it, until it was checked
		bool bProven = false;    // checked once: the brush shows on it
		TBitArray<> On;   // the texels on its surface (raster grown past the charts included)
		TFuture<TSharedPtr<FRaster>> Pending;
	};
	TArray<TSharedPtr<FFine>> Fines;
	// The last work map each part was drawn with (for a mask's start, and the layers it takes).
	struct FLastWork
	{
		TWeakObjectPtr<UTexture2D> Tex;
		FVector Origin = FVector::ZeroVector;
		FIntVector Dims = FIntVector(1, 1, 1);
		int32 Grid = 1;
		FIntPoint Size = FIntPoint(1, 1);
		float Voxel = 3.f;
		bool bFull[3] = {false, false, false};
	};
	TMap<TWeakObjectPtr<UStaticMeshComponent>, FLastWork> LastWork;
	// Parts whose mask didn't take the jet (left on the 2 cm work map from then on).
	TSet<TWeakObjectPtr<UStaticMeshComponent>> Broken;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> BrushBase;
	bool bBaseTried = false;
	int32 Frame = 0;

	FFine* Find(const UStaticMeshComponent* C) const;
	FFine* Start(UStaticMeshComponent* C);
	void Finish(FFine& F, const FRaster& R);
	// Draws the brush material once into the other target (Mode 0 brush, 1 start from the work map, 2
	// take whole layers), and points C's paint instances at it.
	void Pass(FFine& F, int32 Mode, const FVector& NozzleL, const FVector& DirL, int32 Act, double Tan, double Rate, float Dt, const FLinearColor& Take);
	void SetWork(FFine& F) const;
	void Show(FFine& F, bool bOn) const;
	void Drop(int32 Index);
};
