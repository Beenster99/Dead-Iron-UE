// The local player's menus: the title when the game starts, the pause menu on Esc, the help on F1
// (Help/SDIHelpScreen.h). Alone, the pause menu and the help pause the game; in co-op the world carries
// on and only your own controls let go.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "DIPlayerController.generated.h"

class SDIHelpScreen;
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

	// F1: the help, over whatever is up (shutting it goes back to the title or the pause menu if one was).
	// Topic empty: the topic for what you're doing (in a seat, driving), else the last one read.
	void ToggleHelp();
	void OpenHelp(const FString& Topic = FString());
	void CloseHelp();
	bool IsHelpUp() const { return bHelp && Menu.IsValid(); }
	TSharedPtr<SDIHelpScreen> GetHelpScreen() const { return IsHelpUp() ? HelpScreen : TSharedPtr<SDIHelpScreen>(); }

private:
	// The ground's ruts to and from the host (Ground/GroundSyncComponent.h).
	UPROPERTY()
	TObjectPtr<UGroundSyncComponent> GroundSync;

	TSharedPtr<SWidget> Menu;
	TSharedPtr<SWidget> MenuHolder;
	bool bTitle = false;
	bool bHelp = false;
	enum class EHelpReturn : uint8 { None, Title, Pause } HelpReturn = EHelpReturn::None;
	TSharedPtr<SDIHelpScreen> HelpScreen;
	void PutUp(TSharedRef<SWidget> Widget, bool bIsTitle);
	void TakeDown();
	void ChooseMenu();
};
