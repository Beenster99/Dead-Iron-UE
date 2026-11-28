// A player on foot, first person. Moves with Unreal's character movement (the owning client predicts,
// the host corrects), so walking round the yard in co-op feels local even over the internet.
//
// What the others see until there are proper bodies: an overall in the player's colour (a capsule),
// a head that turns with where they look, and their name over them. The owner sees none of it, only
// the view from the eyes.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "DICharacter.generated.h"

class UCameraComponent;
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
