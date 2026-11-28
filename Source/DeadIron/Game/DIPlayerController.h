// The local player's menus: the title when the game starts, the pause menu on Esc. Alone, the pause
// menu pauses the game; in co-op the world carries on and only your own controls let go.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "DIPlayerController.generated.h"

class SWidget;
class UGroundSyncComponent;

UCLASS()
class ADIPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ADIPlayerController();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void SetupInputComponent() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnRep_Pawn() override;
	// Leaving from a truck's seat: back on foot first, so the truck stays in the world (Vehicle/DITruck).
	virtual void PawnLeavingGame() override;

	void ShowTitle();
	void TogglePause();
	void ClosePause();
	bool IsMenuUp() const { return Menu.IsValid(); }
	bool IsTitleUp() const { return bTitle && Menu.IsValid(); }

private:
	// The ground's ruts to and from the host (Ground/GroundSyncComponent.h).
	UPROPERTY()
	TObjectPtr<UGroundSyncComponent> GroundSync;

	TSharedPtr<SWidget> Menu;
	TSharedPtr<SWidget> MenuHolder;
	bool bTitle = false;
	void PutUp(TSharedRef<SWidget> Widget, bool bIsTitle);
	void TakeDown();
	void ChooseMenu();
};
