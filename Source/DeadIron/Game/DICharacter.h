// A player on foot, first person. Moves with Unreal's character movement (the owning client predicts,
// the host corrects), so walking round the yard in co-op feels local even over the internet.
//
// Their body (Avatar/DIAvatarComponent, Docs/Avatar.md): the worker in a jacket of the player's colour,
// posed in code as they walk, crouch, look, hold a tool or sit at a truck's wheel. The others see all
// of him and his name over him; the owner sees his own body from his eyes (no head) and his shadow.
// Until the worker's mesh is imported, the old stand-in shows instead: a capsule in the player's
// colour and a head that turns with where they look.
//
// Lying on their back (Docs/Lie.md, Sim/Lie): L or the pad's LB + right stick click lies them down, on the
// floor or on a creeper they look at or stand over (Lie/DICreeper); again, Jump or Crouch gets them up,
// never while they are under a truck. Lying is a crouch with the capsule shrunk to a ball round the head
// and chest (so the character movement's own prediction carries it in co-op), trucks don't stop it (her
// body is above them), and the eyes are down by the floor.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Sim/Camera/HeadMotion.h"
#include "DICharacter.generated.h"

class ADITruck;
class UCameraComponent;
class UDIAvatarComponent;
class UDIHandCompass;
class UDIWadeComponent;
class UDILiftBagHands;
class UInputAction;
class UInputMappingContext;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UTextRenderComponent;
struct FInputActionValue;

UCLASS()
class ADICharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ADICharacter();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;
	virtual void OnRep_PlayerState() override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Jump: up the side of a truck in front of you if there is a ledge to climb onto (a wing, a tyre, a
	// bumper: Sim/Vehicle/BodyReach FClimb), else an ordinary hop.
	virtual void Jump() override;
	// Where a climb up the truck in front would put them (capsule centre), false if none (the tests look).
	bool FindClimb(FVector& OutTo) const;

	// Walking and running speeds, cm/s.
	static constexpr float WalkSpeed = 450.f;
	static constexpr float RunSpeed = 700.f;
	// Wading (Wade/DIWadeComponent): their pace in water, times walking or running speed (1 on land).
	void SetWaterPace(float Pace);
	// Leaning on a vehicle to push her (Push/DIPushHands): a share of a walk (1: none). Host and owner both set it.
	void SetPushPace(float Pace);

	// Lying on their back (every machine), and the creeper they lie on (null: the floor).
	bool IsLying() const { return bLying; }
	AActor* LyingOn() const { return Creeper; }
	// The keys' action (the owner's machine; the tests call it as the key would): lie down (on the creeper
	// looked at or stood over, if any) or get up (bToCrouch: to a crouch). False if it can't (and says why).
	bool ToggleLie(bool bToCrouch = false);
	// Lie down or get up, on the host (a creeper must be free and near; getting up needs room).
	void HostLie(bool bOn, AActor* OnCreeper, bool bToCrouch = false);
	// Whether there is room to stand up where they are (not under a truck).
	bool RoomToStand() const;
	virtual void OnRep_IsCrouched() override;
	virtual void Landed(const FHitResult& Hit) override;
	// [M3] Thrown off a motorbike: the view from behind his tumbling body (Avatar/DIAvatarComponent's ragdoll), his
	// look still turning it, until he is stood up where he lies.
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	bool IsThrown() const;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;

	// The camera's feel on foot (Docs/Camera.md, Game/DICameraFeel): the stride's roll (deg) and the view
	// widening at a run (deg), each times Settings' Head motion.
	float CameraRoll() const;
	float CameraFovAdd() const;

	// Riding in a truck's passenger seat (Docs/Passengers.md): the truck (null: not riding) and the seat.
	ADITruck* RidingIn() const { return RideTruck; }
	int32 RideSeatIndex() const { return RideSeat; }
	// Host (ADITruck::HostRide / HostUnride): sat in a passenger seat, or stood up out of it (bOut: at At,
	// on the ground by her door; else only out of the seat, to sit in another).
	void HostSitIn(ADITruck* T, int32 Seat);
	void HostStandUpFrom(ADITruck* T, bool bOut, const FVector& At);

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Eyes;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Head;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTextRenderComponent> NameTag;
	// The body, posed in code (Avatar/DIAvatarComponent).
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDIAvatarComponent> Avatar;
	void ShowBody();   // the stand-in only without the body; nothing of either at a truck's door while he sits in her
	// In water: slowed and pushed by it (Wade/DIWadeComponent).
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDIWadeComponent> Wade;
	// The lifting bag in his hands: laid by a rolled truck, its hose on an exhaust or the foot pump (Recovery/DILiftBagHands).
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDILiftBagHands> LiftBagHands;
	// The compass held up in his left hand while the Compass key (K) is held, on foot or sat in a truck (Compass/DIHandCompass).
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDIHandCompass> HandCompass;
	float WaterPace = 1.f;
	float PushPace = 1.f;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BodyMaterial;

	// Enhanced Input, made in code so no input assets have to be built in the editor.
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> Mapping;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> LookAction;
	// The controller's sticks, apart from the keys and mouse: shaped as Dead Iron's (Pad/DIPad.h).
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PadMoveAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PadLookAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JumpAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> RunAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> CrouchAction;
	// F: get into the driving seat of the truck whose door you stand by (Vehicle/DITruck; Dead Iron's "board").
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> BoardAction;
	void MakeInput();
	void MapKeys();   // the keys and look speeds from Settings (again whenever they change)
	void AddMapping();

	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	bool bLookHeld = false;
	FVector2D LookHeld = FVector2D::ZeroVector;

public:
	// Something aimed with the mouse while left mouse is held on it (a work light's lamps, Lights/): the look goes
	// to it and the view stays still. TakeHeldLook: what the mouse (or the pad's stick) moved since it was last
	// taken, right and up positive.
	void HoldLook(bool bHold)
	{
		bLookHeld = bHold;
		LookHeld = FVector2D::ZeroVector;
	}
	bool LookIsHeld() const { return bLookHeld; }
	FVector2D TakeHeldLook()
	{
		const FVector2D V = LookHeld;
		LookHeld = FVector2D::ZeroVector;
		return V;
	}

private:
	void PadButtons();   // each frame on the owner's machine
	// Leaning in, on the owner's machine: looking down, the eyes go forward and down along the look as far
	// as nothing is in the way (an open engine bay, over a wheel; Sim/Vehicle/BodyReach FLean).
	void Lean(float DeltaSeconds);
	FVector LeanNow = FVector::ZeroVector;   // the eyes' offset from where they stand, capsule frame (cm)
	// The eyes walking (Sim/Camera/HeadMotion.h): the bob, the landing's dip, the crouch eased; and how fast
	// he was falling (m/s) for the landing.
	DeadIronCamera::WalkBob Bob;
	float FallSpeed = 0.f;
public:
	float LeanAmount() const { return LeanNow.Size(); }   // cm (the hands-off checks)
	FVector LeanOffset() const { return LeanNow; }        // (the avatar bends from the hips to follow it)
private:
	void PadMove(const FInputActionValue& Value);
	void PadMoveOff(const FInputActionValue& Value);
	void PadLook(const FInputActionValue& Value);
	void SetRunning(bool bOn);
	bool bPadRunning = false;   // the left stick pushed right over (not the run key)
	void RunOn(const FInputActionValue& Value);
	void RunOff(const FInputActionValue& Value);
	void ToggleCrouch(const FInputActionValue& Value);
	void Board(const FInputActionValue& Value);
	UFUNCTION(Server, Reliable)
	void ServerBoard();
	// Riding (every machine): no walking, no collision, attached to her with his eye at the seat's.
	UPROPERTY(ReplicatedUsing = OnRep_Ride)
	TObjectPtr<ADITruck> RideTruck;
	bool bRideApplied = false;
	UPROPERTY(ReplicatedUsing = OnRep_Ride)
	int32 RideSeat = -1;
	UFUNCTION()
	void OnRep_Ride();
	void ApplyRide();
	// The change-seat key while riding: her driving seat if free, else her next free passenger seat.
	UFUNCTION(Server, Reliable)
	void ServerChangeSeat();
	void RidePrompt();
	UFUNCTION(Server, Reliable)
	void ServerClimb(FVector_NetQuantize To);
	bool RoomAt(const FVector& At) const;

	// Lying (Docs/Lie.md).
	UPROPERTY(ReplicatedUsing = OnRep_Lying)
	bool bLying = false;
	UPROPERTY(ReplicatedUsing = OnRep_Lying)
	TObjectPtr<AActor> Creeper;
	UFUNCTION()
	void OnRep_Lying();
	UFUNCTION(Server, Reliable)
	void ServerLie(bool bOn, AActor* OnCreeper, bool bToCrouch);
	// The capsule, speed and trucks ignored for the state now (every machine).
	void ApplyLying(bool bToCrouch = false);
	void IgnoreTrucks(bool bIgnore);
	float NormalCrouchHalf = 40.f;
	bool bUpToCrouch = false;   // (the owner asked to get up to a crouch)
	float TrucksCheckedAt = -100.f;
	TArray<TWeakObjectPtr<AActor>> TrucksIgnored;
	void LiePrompt();
	void LieOnPadOrKey(const FInputActionValue& Value);
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> LieAction;

	UPROPERTY(ReplicatedUsing = OnRep_Running)
	bool bRunning = false;
	UFUNCTION()
	void OnRep_Running();
	UFUNCTION(Server, Reliable)
	void ServerSetRunning(bool bOn);
	void ApplyRunning();

	// The colour and name from the player state, once it has arrived.
	void RefreshLook();
	FString ShownName;
};
