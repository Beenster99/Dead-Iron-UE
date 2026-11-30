// A player on foot, first person. Moves with Unreal's character movement (the owning client predicts,
// the host corrects), so walking round the yard in co-op feels local even over the internet.
//
// Their body (Avatar/DIAvatarComponent, Docs/Avatar.md): the worker in a jacket of the player's colour,
// posed in code as they walk, crouch, look, hold a tool or sit at a truck's wheel. The others see all
// of him and his name over him; the owner sees his own body from his eyes (no head) and his shadow.
// Until the worker's mesh is imported, the old stand-in shows instead: a capsule in the player's
// colour and a head that turns with where they look.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "DICharacter.generated.h"

class UCameraComponent;
class UDIAvatarComponent;
class UDIWadeComponent;
class UDITruckRighting;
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
	// Righting a rolled truck near you (Vehicle/DITruckRighting).
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDITruckRighting> Righting;
	float WaterPace = 1.f;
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
	void PadButtons();   // each frame on the owner's machine
	// Leaning in, on the owner's machine: looking down, the eyes go forward and down along the look as far
	// as nothing is in the way (an open engine bay, over a wheel; Sim/Vehicle/BodyReach FLean).
	void Lean(float DeltaSeconds);
	FVector LeanNow = FVector::ZeroVector;   // the eyes' offset from where they stand, capsule frame (cm)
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
	UFUNCTION(Server, Reliable)
	void ServerClimb(FVector_NetQuantize To);
	bool RoomAt(const FVector& At) const;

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
