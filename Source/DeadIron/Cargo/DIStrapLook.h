// A ratchet strap drawn over a load on a truck's bed (Docs/Cargo.md "Ratchet straps"): the webbing from her
// floor beside it, up over its top and down the far side, with its ratchet buckle on the near side. Drawn as
// the strap's webbing model (Data/Physics/ropes.json "ratchetStrap", Tools/physics/make_rope_models.py) laid
// along that path as spline meshes, redrawn as the load moves. What holds the load is a Chaos joint
// (Cargo/DICargoComponent); this is only its look, on every machine.
#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DIStrapLook.generated.h"

class UMaterialInstanceDynamic;
class USplineMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS(ClassGroup = (DeadIron))
class UDIStrapLook : public USceneComponent
{
	GENERATED_BODY()

public:
	UDIStrapLook();

	// Drawn along Path (world, at least two points: from the near anchor on the truck's rail, over the load, to
	// the far one), wrapped round Around (the axis along the truck) about Centre (the load's middle): each piece's
	// flat face out from the load. The buckle on Path[Buckle]'s segment, a J hook at each end on its rail.
	void Draw(const TArray<FVector>& Path, int32 Buckle, const FVector& Around, const FVector& Centre);
	void Hide();
	// What it drew last (the cargo test checks a strap is seen): webbing pieces, and its buckle.
	int32 Drawn() const { return DrawnPieces; }
	bool HasBuckle() const;
	// Where its ends were hooked when last drawn (world), e 0 the near end, 1 the far one.
	FVector EndAt(int32 e) const { return Ends[e ? 1 : 0]; }
	virtual void OnUnregister() override;

private:
	void EnsureLook();
	bool bLook = false;
	bool bFlatStandIn = false;   // the engine's cube stands in for the webbing model
	int32 DrawnPieces = 0;
	FVector Ends[2] = {FVector::ZeroVector, FVector::ZeroVector};
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Model;
	int32 ModelAxis = 0;
	float ModelLong = 100.f;
	float ModelWide = 5.f;
	float WideCm = 5.f;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Look;
	UPROPERTY(Transient)
	TArray<TObjectPtr<USplineMeshComponent>> Pieces;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Buckle;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Hooks;
	UStaticMeshComponent* Fitting(UStaticMesh* M);
	USplineMeshComponent* Piece(int32 i);
};
