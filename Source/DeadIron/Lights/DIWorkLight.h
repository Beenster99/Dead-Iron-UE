// A portable work light in the shed (Docs/Lights.md; the person, 2026-11-28: "a couple of portable working
// lights which can be moved about to help with working late, also one which can be slid under the
// vehicle. These can be pushed about the shed and turned on and off").
//
// Its kind is a row of Data/Lights/lights.json (tripod, trolley, under). It is drawn from three meshes
// made in Blender (Tools/lights/blender_work_lights.py, imported by Tools/lights/ue_import_lights.py to
// /Game/Lights): the body that stands on the floor (it collides, and is what a push sweeps), the head
// that tilts about the body's Pivot socket, and the lens that glows when it's on. The light itself is a
// movable spot (Lumen), its shadows kept to the kind's reach (the 60 fps budget, Sim/Lights).
//
// The host owns it and it replicates: whether it's on, the head's tilt, who pushes it and how far out
// (the under light slides). Pushed, it rolls to stay in front of whoever has it, turned their way, on the
// floor, swept against the walls and props; the under light passes under trucks.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWorkLight.generated.h"

class APawn;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;
class USceneComponent;
class USpotLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

namespace DeadIronLights
{
struct Kind;
struct Table;
}

UCLASS(NotPlaceable)
class ADIWorkLight : public AActor
{
	GENERATED_BODY()

public:
	ADIWorkLight();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// The kinds (Data/Lights/lights.json), read once.
	static const DeadIronLights::Table& Kinds();
	// A kind's mesh: Piece is Body, Head or Lens (/Game/Lights/SM_<Kind><Piece>); null if not imported.
	static UStaticMesh* MeshOf(FName Kind, const TCHAR* Piece);

	// Host: a light of a kind standing on the floor at At (its origin), its beam heading Yaw. Null if
	// the kind is unknown.
	static ADIWorkLight* SpawnKind(UWorld* World, FName Kind, const FVector& At, float Yaw, bool bOn = false);

	FName Kind() const { return KindId; }
	const DeadIronLights::Kind* Info() const;
	FString Label() const;   // "tripod work light"
	bool IsOn() const { return bOn; }
	float TiltDeg() const { return Tilt; }
	float ReachCm() const { return Reach; }
	APawn* Pusher() const { return PushedBy; }
	bool Slides() const;
	// What a player looks at to use it (its body and head).
	bool IsPart(const UPrimitiveComponent* C) const;
	// The tests look at these.
	USpotLightComponent* Lamp() const { return Spot; }
	UStaticMeshComponent* BodyMesh() const { return Body; }
	UStaticMeshComponent* HeadMesh() const { return Head; }
	UStaticMeshComponent* LensMesh() const { return Lens; }
	float LensGlow() const;

	// Host.
	void HostSwitch(bool bNewOn);
	void HostAdjust(int32 Notches);   // the mouse wheel: tilts the head (slides the under light while pushed)
	bool HostPush(APawn* Who);
	void HostLetGo();
	// Laid at a place (the tests; also how a stuck one is let go of where it is).
	void HostLay(const FVector& At, float Yaw);

	// What the kit is told has the hands busy while someone pushes one.
	static const FName BusyName;
	// How far over the floor its origin is kept (cm): its collision's feet never touch the floor's plane,
	// so a push's sweep slides clear of it.
	static constexpr float FloorLift = 0.5f;
	// How bright the lens glows when on (emissive, in the lens material's units).
	static constexpr float GlowOn = 24.f;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Pivot;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Tilter;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Head;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Lens;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> Spot;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LensLook;

	UPROPERTY(ReplicatedUsing = OnRep_Kind)
	FName KindId;
	UPROPERTY(ReplicatedUsing = OnRep_Look)
	bool bOn = false;
	UPROPERTY(ReplicatedUsing = OnRep_Look)
	float Tilt = 0.f;
	UPROPERTY(Replicated)
	TObjectPtr<APawn> PushedBy;
	UPROPERTY(Replicated)
	float Reach = 90.f;

	FName BuiltFor;
	float StuckFor = 0.f;

	UFUNCTION()
	void OnRep_Kind();
	UFUNCTION()
	void OnRep_Look();
	// Meshes, sockets and the lamp's settings from its kind (every machine).
	void Build();
	// Tilt and on/off shown.
	void ApplyLook();
	// The floor's height under a point (cm), or Fallback; traced down past this light and any trucks.
	float FloorAt(const FVector& At, float Fallback) const;
	void IgnoreWhileMoving(AActor* Other, bool bIgnore);
};
