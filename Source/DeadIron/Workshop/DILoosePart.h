// A part off a truck, a thing of its own in the world (Dead Iron's LoosePart): carried in someone's hands,
// lying where it was put down (Unreal's physics: it falls, tips and rests as its mesh and mass say),
// or hung on the engine crane's hook. It keeps which kind and place it came from (it goes back on only
// there, Sim/Workshop's rules) and its own paint and rust, so it can be blasted, primed and painted off
// the truck and goes back on as it was left.
//
// The host owns it: it moves by physics there and is replicated to everyone with its movement.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Workshop/DIWorkshopTypes.h"
#include "DILoosePart.generated.h"

class APawn;
class ADIEngineCrane;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class ADILoosePart : public AActor
{
	GENERATED_BODY()

public:
	ADILoosePart();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;

	// Host: set up as Part of Kind, drawn with Mesh, weighing Mass kg, with its finish.
	void HostInit(FName InKind, FName InPart, UStaticMesh* InMesh, float InMass, const FDIPartFinish& InFinish);
	// Host: into someone's hands, put down, onto a crane's hook (its lifting eye at the hook).
	void HostHold(APawn* Who);
	void HostDrop();
	void HostHook(ADIEngineCrane* Crane, const FVector& EyeLocal);
	// Host: a coat or blast job's result on it. False (and why) if it won't go on; OutText says what was done.
	bool HostApplyJob(const DeadIronWorkshop::Job& J, FString& OutText);
	void HostSetFinish(const FDIPartFinish& F);

	FName Kind() const { return PartKind; }
	FName Part() const { return PartId; }
	float Mass() const { return PartMass; }
	APawn* Holder() const { return HeldBy; }
	ADIEngineCrane* Hook() const { return OnHook; }
	const FDIPartFinish& Finish() const { return PartFinish; }
	UStaticMeshComponent* MeshComponent() const { return Mesh; }
	FString Label() const;

	// Where a held part is carried, from the holder's middle (cm).
	static FVector CarryOffset(float Mass);

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(Replicated)
	FName PartKind;
	UPROPERTY(Replicated)
	FName PartId;
	UPROPERTY(Replicated)
	float PartMass = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_Mesh)
	TObjectPtr<UStaticMesh> MeshAsset;
	UPROPERTY(ReplicatedUsing = OnRep_Finish)
	FDIPartFinish PartFinish;
	UPROPERTY(ReplicatedUsing = OnRep_Held)
	TObjectPtr<APawn> HeldBy;
	UPROPERTY(ReplicatedUsing = OnRep_Held)
	TObjectPtr<ADIEngineCrane> OnHook;

	UFUNCTION()
	void OnRep_Mesh();
	UFUNCTION()
	void OnRep_Finish();
	UFUNCTION()
	void OnRep_Held();
	void SetLying(bool bLying);
};
