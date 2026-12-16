// A part off a truck, a thing of its own in the world (Dead Iron's LoosePart): carried in someone's hands,
// lying where it was put down (Unreal's physics: it falls, tips and rests as its mesh and mass say),
// or hung on a hook (the engine crane's, or the shed's overhead hoist's), or held up in someone's hands to
// blast, prime or paint (Workshop/DIWorkshopHands). It keeps which kind and place it came from (it goes back on only
// there, Sim/Workshop's rules) and its own paint and rust, so it can be blasted, primed and painted off
// the truck and goes back on as it was left.
//
// The host owns it: it moves by physics there and is replicated to everyone with its movement.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Loop/History.h"
#include "Workshop/DIWorkMaps.h"
#include "Workshop/DIWorkshopTypes.h"
#include "Sim/Physics/Breakage.h"
#include "DILoosePart.generated.h"

class APawn;
class UPhysicsConstraintComponent;
class USphereComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class ADILoosePart : public AActor
{
	GENERATED_BODY()

public:
	// What a part is made of as a Chaos body (a Data/Physics/materials.json name), by its part name.
	static FName MaterialOf(FName Part);
	ADILoosePart();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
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
	// Hung, it is a Chaos body on a joint at the hook (Docs/Physics.md "Hung loads"): it swings, twists and settles
	// under the hook as it is lifted, carried and let down, the hook point carried along by what it is on.
	void HostHook(AActor* By, USceneComponent* HookPoint, const FVector& EyeLocal, bool bSnap = true);
	// Every machine: where it sits in its holder's hands (relative to the holder), when it is held up to
	// work on (Workshop/DIWorkshopHands, Sim/Workshop/HoldPose.h) or carried again.
	void SetHeldPose(const FVector& RelLocation, const FQuat& RelRotation);
	// The middle of its mesh's box in its own frame, and the box's size (cm).
	void MeshBox(FVector& OutMid, FVector& OutSize) const;
	// Host: laid on a truck's or trailer's load floor (Cargo/DICargoComponent): fitted to her at World, still
	// and riding with her, until someone picks it up again (HostHold).
	void HostStow(AActor* Truck, const FTransform& World);
	// Host: laid on a Chaos truck's load floor loose (Docs/Cargo.md "Loose on her"): put at World and left to
	// Chaos, a body lying on her bed that slides when she brakes, corners or tips, and falls off unless strapped.
	// It counts as on her (StowedOn) until it is picked up or slides off (HostOffLoad).
	void HostStowLoose(AActor* Truck, const FTransform& World);
	// Host: no longer on her (slid off her bed): it lies wherever it is.
	void HostOffLoad();
	// On her loose (HostStowLoose), not fitted still.
	bool LooseOnLoad() const { return OnLoad && bLoadLoose; }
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
	// Host: what a hard knock did to it (Physics/DILooseFate, Sim/Physics/Breakage.h; Docs/Physics.md "Breakage"):
	// a dent where it hit (At, a world point; Into, the way in), its casing cracked (worn, and the fault breakage.json
	// names for its place: an engine that leaks oil once fitted), or its glass smashed ("smashed": it won't go back
	// on). Returns what happened, in words, for the log.
	FString HostKnocked(const DeadIronPhysics::BreakResult& R, const FVector& At, const FVector& Into);
	// Smashed glass: it can't be fitted (a new one from the parts book).
	bool IsSmashed() const { return FaultOf(TEXT("smashed")) > 0.5f; }

	// (Game loop L0, Docs/Loop.md) Who it is: the truck it came off, whether it was a wreck's own part, whether it
	// was bought new, and whether the team has worked on it (Sim/Loop/History.h PartTag). It goes into the
	// history of the truck it is fitted to. Every machine reads it; the host sets it.
	const DeadIronLoop::PartTag& Tag() const { return LoopTag; }
	void HostSetTag(const DeadIronLoop::PartTag& T);
	// "off a wreck", "new", "used" (or ""), for its words.
	FString TagWords() const;

	FName Kind() const { return PartKind; }
	FName Part() const { return PartId; }
	float Mass() const { return PartMass; }
	APawn* Holder() const { return HeldBy; }
	AActor* Hook() const { return OnHook; }
	// On a truck's or trailer's load floor (Cargo/DICargoComponent), or null.
	AActor* StowedOn() const { return OnLoad; }
	const FDIPartFinish& Finish() const { return PartFinish; }
	// Every machine: its look drawn again from its finish and work map (after a local overlay changed it).
	void RedrawLook() { OnRep_Finish(); }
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
	bool bLoadLoose = false;

	// (Host) hung: its joint to the hook, the hook it follows, and whether it still passes through trucks (taken
	// off one, it starts inside her: it meets trucks again once clear of them).
	UPROPERTY(Transient)
	TObjectPtr<UPhysicsConstraintComponent> HangJoint;
	// (A kinematic body at the hook that the joint holds to, moved with the hook each frame: a joint to the world
	// whose frame is moved doesn't move the load in Chaos, 9 Dec hoist:hang, the door stayed put as the hook rose.)
	UPROPERTY(Transient)
	TObjectPtr<USphereComponent> HangAnchor;
	TWeakObjectPtr<USceneComponent> HangFrom;
	bool bHangThroughTrucks = false;
	// (Put down where it meets a truck's body, as a roll cage set down in her cab: it rests where it was put, still
	// and passing through her, till it is picked up; simulated there, Chaos threw it out of her.)
	bool bRestInTruck = false;
	void HostUnhang(bool bFallClear = false);

	UPROPERTY(ReplicatedUsing = OnRep_Tag)
	FString TagText;
	DeadIronLoop::PartTag LoopTag;
	UFUNCTION()
	void OnRep_Tag();
	void HostMarkWorked();

	UFUNCTION()
	void OnRep_Mesh();
	UFUNCTION()
	void OnRep_Finish();
	UFUNCTION()
	void OnRep_Held();
	void SetLying(bool bLying);
	void FollowHost();
};
