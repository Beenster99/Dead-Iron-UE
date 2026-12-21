// The player's body (Docs/Avatar.md): the worker (/Game/Avatar/SK_Worker, made by Tools/avatar) posed in
// code every frame by Sim/Avatar (FPoser, FCabHands) from what every machine already has of a player:
// their speed, crouch and look, the truck they sit in and her controls, the tool in their hand. No
// animation assets and nothing more sent over the network.
//
// Two copies of the one pose:
//   Body  the whole man, for everyone else (and his shadow for himself).
//   Self  for his own eyes: the same body with the head folded away (so the camera is not inside it),
//         nudged so its eye is at the camera's, casting no shadow (Body does that).
// In the cab: sat at her seat's eye (Data/Vehicles/cabs.json) with his hands on her wheel, levers and
// switches as her controls move, his feet on her floor (Data/Avatar/seats.json) and pedals.
//
// Until SK_Worker is imported (Tools/avatar/ue_import_avatar.py) it shows nothing and IsReady() says why;
// the character keeps its placeholder shapes then.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "Avatar/AvatarPose.h"
#include "Avatar/CabHands.h"
#include "Avatar/Ragdoll.h"

#include "DIAvatarComponent.generated.h"

class ADITruck;
class ADIBike;
class UMaterialInstanceDynamic;
class UPoseableMeshComponent;
class UStaticMeshComponent;

UCLASS(ClassGroup = (DeadIron))
class UDIAvatarComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIAvatarComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	static UDIAvatarComponent* Of(const AActor* Owner);

	// The body is drawn (its mesh imported and its bones found). Why: what is missing.
	bool IsReady() const { return bReady; }
	const FString& WhyNot() const { return Why; }
	// Their player's colour on the jacket.
	void SetJacket(const FLinearColor& Colour);
	// Sat in a truck's seat now (the truck they are in).
	bool IsSeated() const { return Truck.IsValid(); }
	ADITruck* SeatedIn() const { return Truck.Get(); }
	// The view is his own (the Self copy is drawn, Body only as a shadow).
	bool IsFirstPerson() const { return bFirstPerson; }
	// [M3] Thrown off a motorbike (Docs/Bikes.md "Rider and crashes (M3)"): on every machine, from his last pose on it
	// and the speed it was going, he is drawn as a ragdoll (Sim/Avatar/Ragdoll) that tumbles and comes to rest, until
	// his capsule is stood up where he lies (ADICharacter, host and owner), he gets back on, or 8 s pass.
	bool IsThrown() const { return bThrown; }
	// Where his middle is (world cm), and whether he has stopped (or long enough has gone) to be stood up there.
	FVector ThrownAt() const;
	bool ReadyToStand() const;

	// For the hands-off test (Avatar/DIAvatarTest).
	const DeadIronAvatar::FPose& Pose() const { return Posed; }
	const DeadIronAvatar::FAvatarIn& PoseIn() const { return In; }
	const DeadIronAvatar::FCabHands& CabHands() const { return Hands; }
	const DeadIronAvatar::FPoser* Poser() const { return Poser_.Get(); }
	// His body frame in the world (cm; x his nose, y his right, z up) and where his eye is drawn.
	const FTransform& BodyFrame() const { return Frame; }
	FVector WorldEye() const;
	// How far the mesh's own rest bones sit from avatar.json's (cm): 0 if the import kept them.
	float RestFit() const { return RestMiss; }
	// The time the last pose took (ms), and the Self copy's nudge to the camera (cm).
	double LastCostMs() const { return CostMs; }
	// Someone else's character: how far his body was moved to the floor from this machine's copy of his
	// capsule (cm, + up; 0 when it stands right). The co-op crouch check reads it.
	double FloorOffset() const { return FloorFix; }
	FVector SelfNudge() const { return Nudge; }
	UPoseableMeshComponent* BodyMesh() const { return Body; }
	UPoseableMeshComponent* SelfMesh() const { return Self; }

private:
	UPROPERTY(Transient)
	TObjectPtr<UPoseableMeshComponent> Body;
	UPROPERTY(Transient)
	TObjectPtr<UPoseableMeshComponent> Self;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;
	// [M3] The motocross helmet (Tools/bikes/make_helmet.py, /Game/Bikes/Rider/SM_Helmet) on his head while he rides
	// a motorbike: on his head bone as posed, its mesh turned from Blender's axes by its AxisX/Y/Z sockets. None
	// until imported (Tools/bikes/ue_import_bikes.py): he rides bare-headed.
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Helmet;
	FQuat HelmetTurn = FQuat::Identity;
	int32 HeadBody = -1;
	void SetupHelmet();
	void PlaceHelmet();

	bool bReady = false;
	FString Why;
	TUniquePtr<DeadIronAvatar::FPoser> Poser_;
	DeadIronAvatar::FCabHands Hands;
	DeadIronAvatar::FAvatarIn In;
	DeadIronAvatar::FPose Posed;
	TWeakObjectPtr<ADITruck> Truck;
	TWeakObjectPtr<ADIBike> Bike;   // (sat on a motorbike: Bike/DIBike, Docs/Bikes.md)
	float FootOut[2] = {0.f, 0.f};  // [M3] on a motorbike, each foot off its peg: 0 on it .. 1 out (a turn) or down (stopped)
	bool bFirstPerson = false;
	// [M3] Thrown: the ragdoll, and what it starts from (his last pose on the bike, its frame, the speed he rode at).
	TUniquePtr<DeadIronAvatar::FRagdoll> Rag;
	bool bThrown = false;
	float ThrownFor = 0.f, OffBikeFor = 0.f;
	TWeakObjectPtr<ADIBike> LastBike;
	DeadIronAvatar::FPose BikePose;
	FTransform BikeFrame;
	FVector RideVel = FVector::ZeroVector;
	bool bRode = false;
	void StartThrow();
	bool StepThrown(float Dt);
	FTransform Frame;
	FVector Nudge = FVector::ZeroVector;
	FLinearColor Jacket = FLinearColor(0.09f, 0.17f, 0.32f);
	double CostMs = 0.0;
	double FloorFix = 0.0;
	float RestMiss = 0.f;
	float Skipped = 0.f;   // far away: posed less often, the time saved up

	// The mesh: each body bone's mesh bone, the mesh's rest bones in its component space, and the turn
	// and scale from his body frame into it.
	TArray<int32> MeshOf;         // per FBody bone
	TArray<int32> BodyOf;         // per mesh bone (-1: not one the pose drives)
	TArray<FTransform> MeshRest;  // per mesh bone, component space
	TArray<FTransform> CS, Local; // per mesh bone, this frame's
	int32 HeadBone = INDEX_NONE;
	int32 FootBody[2] = {-1, -1};
	FQuat ToMesh = FQuat::Identity;
	FVector MeshOffset = FVector::ZeroVector;   // his body frame's origin in mesh space
	double MeshScale = 1.0;

	bool Setup();
	bool FindFrame();
	void Gather(float Dt);
	// Seat: her driver's (-1) or a passenger seat's (ADITruck::Riders).
	void GatherSeated(ADITruck* T, float Dt, int32 Seat = -1);
	void GatherOnBike(ADIBike* B, float Dt);
	void HandToTool();
	void LeftHandToTorch();
	// The hand compass held up (Compass/DIHandCompass, the Compass key): his left hand round it, before his eyes or in
	// front of his chest. Seated: let go of her wheel to hold it.
	void LeftHandToCompass(bool bSeated);
	// His left hand round a thing whose grip (X its working end, Z its top) is L in his body frame, held as Hold's
	// right-hand hold mirrored (Sim/Avatar/ToolGrip).
	void LeftHandHold(const FTransform& L, const char* Hold);
	// Leaning on a vehicle to push her (Push/DIPushHands): the lean, both palms on her.
	void HandsToPush();
	void Place();
	void Apply(UPoseableMeshComponent* M, bool bNoHead);
};
