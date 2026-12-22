// THE RUT PATCH: ruts as real shapes round where you are, and the rut picture that shades them beyond
// (Docs/Ground.md, "Drawing the ruts"). One per machine that draws (not a dedicated server), spawned by
// UGroundMemorySubsystem, following the local view. Never replicated: every machine draws its own map.
//
//   - ChangeTex (RGBA16F, 2048 square, 12.5 cm texels: 256 m; THE RUT PICTURE): R the dig map's change of
//     height, berm less depth (m); G 1 + how well the ground holds water where the base ground is drawn
//     (IGroundSurvey::Drawn; the patch clips where 0); B the rut's shade (Sim/Ground/RutShade.h) and A
//     the hollow, the deepest press within two texels (m), which puddles fill (Sim/Wet/Puddle.h), read by
//     MF_GroundRuts on the patch and on the base ground (UGroundMemorySubsystem::AddGroundMaterial).
//     On its own grid; toroidal, so only new rows and changes are uploaded (FRutWindow).
//   - SurveyTex (R32F, same grid but texel (i, j) is the point (i, j) x 12.5 cm): the surveyed ground.
//   - The mesh: one flat grid, 12.5 cm cells, built once and moved in whole base-ground cells
//     (FPatchPlacer); its material's World Position Offset lifts each vertex to survey + change, the
//     change faded out toward the rim. The base ground's vertices inside the hole drop 1.5 m
//     (MF_GroundPatchHole, from MPC_Ground), so the two never share a plane (no z-fighting).
//
// Materials (/Game/Ground/...) are made by Tools/ue_build_ground.py.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Ground/RutWindow.h"
#include "RutPatch.generated.h"

class UMaterialInstanceDynamic;
class UMaterialParameterCollection;
class UProceduralMeshComponent;
class UTexture2D;

UCLASS(NotPlaceable, Transient)
class ARutPatch : public AActor
{
	GENERATED_BODY()

public:
	ARutPatch();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** The patch's width (m) and the depth the base ground under it drops (m): more than any rut and berm. */
	static constexpr double SpanM = 48.0;
	static constexpr double DropM = 1.5;
	/** The change is faded to nothing over this far in from the rim (m), so the rim is the survey's own line. */
	static constexpr double FadeM = 3.0;
	/** Texels a side of the two textures. */
	static constexpr int32 TexSize = 2048; // 256 m: ruts drawn out to about 110-120 m (7 Dec 2026, was 1024)

	/** What the patch is drawn with (null when M_GroundPatch is missing and the patch is never shown): the
	 *  pit test (Shed/DIPitTest.h) checks it can leave holes, as it must over the shed's pit. */
	const UMaterialInstanceDynamic* PatchMaterial() const { return Material; }

private:
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY()
	TObjectPtr<UTexture2D> ChangeTex;
	UPROPERTY()
	TObjectPtr<UTexture2D> SurveyTex;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Material;
	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> Collection;

	DeadIronSim::FRutWindow Window{TexSize};
	TUniquePtr<DeadIronSim::FPatchPlacer> Placer;
	double PlacerCell = 0.0;

	bool ViewPoint(FVector& Out) const;
	void BuildGrid();
	bool bUploadSurvey = false;
	void Upload(const TArray<DeadIronSim::FRutRegion>& Regions);
	void SetCollection(const DeadIronSim::FPatchPlace& Place, bool bShown);
};
