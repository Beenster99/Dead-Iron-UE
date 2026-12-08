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

	// Drawn along Path (world, at least two points); the buckle at Path[Buckle]'s segment's middle, its face
	// out along Out.
	void Draw(const TArray<FVector>& Path, int32 Buckle, const FVector& Out);
	void Hide();
	virtual void OnUnregister() override;

private:
	void EnsureLook();
	bool bLook = false;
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
	USplineMeshComponent* Piece(int32 i);
};
