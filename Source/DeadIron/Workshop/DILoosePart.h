// A part off a truck, a thing of its own in the world (Dead Iron's LoosePart): carried in someone's hands,
// lying where it was put down (Unreal's physics: it falls, tips and rests as its mesh and mass say),
// or hung on a hook (the engine crane's, or the shed's overhead hoist's). It keeps which kind and place it came from (it goes back on only
// there, Sim/Workshop's rules) and its own paint and rust, so it can be blasted, primed and painted off
// the truck and goes back on as it was left.
//
// The host owns it: it moves by physics there and is replicated to everyone with its movement.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Workshop/DIWorkMaps.h"
#include "Workshop/DIWorkshopTypes.h"
#include "DILoosePart.generated.h"

class APawn;
class USceneComponent;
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
	virtual void OnRep_ReplicatedMovement() override;
	virtual void OnRep_AttachmentReplication() override;

	// Host: set up as Part of Kind, drawn with Mesh, weighing Mass kg, with its finish.
	void HostInit(FName InKind, FName InPart, UStaticMesh* InMesh, float InMass, const FDIPartFinish& InFinish);
	// Host: into someone's hands, put down, onto a hook (its lifting eye at HookPoint): By is what the hook
	// is on (the engine crane, the overhead hoist).
	void HostHold(APawn* Who);
	void HostDrop();
	// Host: put down with its bottom's middle at Where (its rotation the way it faces).
	void HostPutDown(const FTransform& Where);
	// bSnap: its eye brought to the hook (the engine crane's); else it stays where it is, hung from the hook
	// on a sling to its eye (the overhead hoist's, which takes hold from a little way off).
	void HostHook(AActor* By, USceneComponent* HookPoint, const FVector& EyeLocal, bool bSnap = true);
	// Host: hung on a hook in the blast or paint room (Rooms/DIRoomsSubsystem: Room, its Hook, turned
	// Turn eighths of a turn), standing still at Where. Picked up again with HostHold.
	void HostHang(int32 Room, int32 OnHook, uint8 Turn, const FTransform& Where);
	// Host: laid on a truck's or trailer's load floor (Cargo/DICargoComponent): fitted to her at World, still
	// and riding with her, until someone picks it up again (HostHold).
	void HostStow(AActor* Truck, const FTransform& World);
	// Host: a coat or blast job's result on it. False (and why) if it won't go on; OutText says what was done.
	bool HostApplyJob(const DeadIronWorkshop::Job& J, FString& OutText);
	void HostSetFinish(const FDIPartFinish& F);
	// Where on it the work was done (every machine), and the host laying a sprayer's pass on it.
	const FDIWorkMaps& WorkMaps() const { return Maps; }
	FDIWorkMaps& HostWorkMaps() { return Maps; }
	double WorkShare(DeadIronWorkshop::EAct Act) const { return Maps.Share(PartId, Act); }
	bool HostWork(const DeadIronWorkshop::Job& J, const TArray<uint16>& Idx, const TArray<uint8>& Amt, FString& OutText);
	// Host: its work map taken from the truck it came off (Part's pieces of hers), or given back to one.
	void HostTakeWork(FName FromPart, TArray<FDIWorkChunk>& FromC, TArray<FDIWorkPaint>& FromP);
	void HostGiveWork(TArray<FDIWorkChunk>& ToC, TArray<FDIWorkPaint>& ToP);

	// Host: its own record off the truck (Sim's FittedPart: its wear, 0..1, and its faults: a fouled plug).
	// A part new from the parts book has none: wear 0, nothing wrong. It goes into the truck it is fitted to.
	void HostSetRecord(float InWear, const TArray<FDIPartFault>& InFaults);
	float Wear() const { return PartWear; }
	const TArray<FDIPartFault>& Faults() const { return PartFaults; }
	// A fault it carries (0: none).
	float FaultOf(FName Fault) const;

	FName Kind() const { return PartKind; }
	FName Part() const { return PartId; }
	float Mass() const { return PartMass; }
	APawn* Holder() const { return HeldBy; }
	AActor* Hook() const { return OnHook; }
	// On a truck's or trailer's load floor (Cargo/DICargoComponent), or null.
	AActor* StowedOn() const { return OnLoad; }
	// On a room's hook: which room and hook (-1: not hung), and how far it's been turned (eighths).
	bool IsHung() const { return HangRoom >= 0 && HangHook >= 0; }
	int32 HungRoom() const { return HangRoom; }
	int32 HungHook() const { return HangHook; }
	uint8 HungTurn() const { return HangTurn; }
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
	UPROPERTY(Replicated)
	float PartWear = 0.f;
	UPROPERTY(Replicated)
	TArray<FDIPartFault> PartFaults;
	UPROPERTY(ReplicatedUsing = OnRep_Mesh)
	TObjectPtr<UStaticMesh> MeshAsset;
	UPROPERTY(ReplicatedUsing = OnRep_Finish)
	FDIPartFinish PartFinish;
	UPROPERTY(ReplicatedUsing = OnRep_Work)
	TArray<FDIWorkChunk> Work;
	UPROPERTY(ReplicatedUsing = OnRep_Work)
	TArray<FDIWorkPaint> WorkPaint;
	FDIWorkMaps Maps;
	UFUNCTION()
	void OnRep_Work();
	void ShowWork();
	UPROPERTY(ReplicatedUsing = OnRep_Held)
	TObjectPtr<APawn> HeldBy;
	UPROPERTY(ReplicatedUsing = OnRep_Held)
	TObjectPtr<AActor> OnHook;
	UPROPERTY(ReplicatedUsing = OnRep_Held)
	TObjectPtr<AActor> OnLoad;

	UPROPERTY(ReplicatedUsing = OnRep_Held)
	int8 HangRoom = -1;
	UPROPERTY(ReplicatedUsing = OnRep_Held)
	int8 HangHook = -1;
	UPROPERTY(Replicated)
	uint8 HangTurn = 0;

	UFUNCTION()
	void OnRep_Mesh();
	UFUNCTION()
	void OnRep_Finish();
	UFUNCTION()
	void OnRep_Held();
	void SetLying(bool bLying);
	void FollowHost();
};
