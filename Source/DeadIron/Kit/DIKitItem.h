// A thing of the kit in the world (Dead Iron's ItemState with a place): a jerry can, the booster pack,
// the charged pair, a plank. Carried in someone's hands, lying where it was put down (Unreal's physics
// on the host, replicated movement), or fitted somewhere (the booster on a truck's batteries, a plank
// laid under a wheel). Its kind is a row of Data/Kit/items.json; a can keeps how much is in it.
//
// The host owns it. Other areas subclass it for a thing that needs more (Recovery's plank): the row's
// `actor` column names the class, and the hooks below are called on the host.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Physics/Breakage.h"
#include "DIKitItem.generated.h"

class APawn;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;

namespace DeadIronKit
{
struct ItemKind;
}

UCLASS()
class ADIKitItem : public AActor
{
	GENERATED_BODY()

public:
	ADIKitItem();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void OnRep_ReplicatedMovement() override;
	virtual void OnRep_AttachmentReplication() override;

	// Host: a thing of this kind (its row's `actor` class, or this one) at a place, holding Amount
	// (below 0: full, or empty for a kind that comes empty). Null if the kind is unknown.
	static ADIKitItem* SpawnKind(UWorld* World, FName Kind, const FTransform& At, float Amount = -1.f);

	// Host.
	void HostInit(FName InKind, float InAmount);
	void HostHold(APawn* Who);
	// Put down where it is now (it falls and settles), or laid at a place.
	void HostDrop();
	void HostLay(const FTransform& At);
	// Lying on a shelf's board (a shed prop tagged DIShelf just under it): there it lies at rest, not
	// simulated. AtRest: the host's, lying and not simulated.
	bool OnShelf() const;
	bool AtRest() const;
	// Fitted to a thing (a truck) at one of its places, shown at World; held there until taken.
	void HostFit(AActor* To, FName Spot, const FTransform& World);
	void HostSetAmount(float A);
	// Host: what a hard knock did to it (Physics/DILooseFate; Docs/Physics.md "Breakage"): a battery pair's case
	// cracked and charge lost, a can's seam split (it runs out). Returns what happened, in words, for the log.
	virtual FString HostKnocked(const DeadIronPhysics::BreakResult& R, const FVector& At);

	FName Kind() const { return KindId; }
	float Amount() const { return ItemAmount; }
	// Host: stood at rest with its foot at Foot (world), turned Yaw: not simulated, so it stays exactly there (a thing
	// an upgrade lays to hand on its marked spot: dropped from a hand's height, 0.11.0's rolled off it).
	void HostStandAt(const FVector& Foot, float Yaw);
	APawn* Holder() const { return HeldBy; }
	AActor* FittedTo() const { return FitTo; }
	FName FittedSpot() const { return FitSpot; }
	const DeadIronKit::ItemKind* Info() const;
	// What it weighs now (kg), its contents too.
	float Mass() const;
	// "Jerry can of diesel (14 l)".
	FString Label() const;
	UStaticMeshComponent* MeshComponent() const { return Mesh; }

	// Where a carried thing is held, from the holder's middle (cm).
	static FVector CarryOffset(float Mass);
	// Whether, carried, it says its own keys (the hoist's remote: Left mouse works the hook, so the kit's
	// "Left mouse: put it down" would be a second meaning for the same button, 0.9.0's gate).
	virtual bool OwnsCarryPrompt() const { return false; }
	// The shape a kind is drawn with until models are made: a basic mesh, its size (cm) and colour.
	static void ShapeOf(FName Kind, FString& OutMesh, FVector& OutSize, FLinearColor& OutColour);
	// A kind's real model, /Game/Tools/SM_<Kind> (the hand tools: Tools/tools/blender_hand_tools.py,
	// imported by Tools/tools/ue_import_tools.py), or null where there's none yet (ShapeOf stands in).
	static UStaticMesh* ModelOf(FName Kind);
	// Where a held model's Grip socket goes: in the holder's own view (camera space, cm), or, seen by
	// the others, from the holder's middle.
	static FTransform ViewOf(FName Kind, bool bFirstPerson);
	// The relative transform that puts Model's Grip socket (its origin if it has none) at Target.
	static FTransform GripAt(const UStaticMesh* Model, const FTransform& Target);

protected:
	// Host hooks for subclasses (after the move is made).
	virtual void OnTaken(APawn* Who) {}
	virtual void OnLaid(const FTransform& At) {}
	virtual void OnFitted(AActor* To, FName Spot) {}
	// Sets its mesh and look from its kind (both sides). A subclass with a model of its own overrides it.
	virtual void BuildShape();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Look;

private:
	UPROPERTY(ReplicatedUsing = OnRep_Kind)
	FName KindId;
	UPROPERTY(Replicated)
	float ItemAmount = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_Place)
	TObjectPtr<APawn> HeldBy;
	UPROPERTY(ReplicatedUsing = OnRep_Place)
	TObjectPtr<AActor> FitTo;
	UPROPERTY(Replicated)
	FName FitSpot;
	// Lying at rest, not simulated, on every machine (on a shelf's board, stood up): HostLay, HostStandAt.
	UPROPERTY(ReplicatedUsing = OnRep_Place)
	bool bRest = false;
	FName BuiltFor;

	UFUNCTION()
	void OnRep_Kind();
	UFUNCTION()
	void OnRep_Place();
	void SetLying(bool bLying);
	void FollowHost();
};
