// The local player's menus (UI/DIMenus.h): the title when the game starts, the Esc menu, the help on F1
// (Help/SDIHelpScreen.h). Alone, the pause menu and the help pause the game; in co-op the world carries
// on and only your own controls let go.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "DIPlayerController.generated.h"

class SDIHelpScreen;
class UDIFixComponent;
class SWidget;
class UGroundSyncComponent;
class UDIMapTransfer;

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
	virtual void PlayerTick(float DeltaTime) override;

	void ShowTitle();
	void TogglePause();
	void ClosePause();
	bool IsMenuUp() const { return Menu.IsValid(); }
	bool IsTitleUp() const { return bTitle && Menu.IsValid(); }
	// The loading splash has gone (UI/DILoadingScreen.h): the controls back to the menu if one is up, else to play.
	void AfterLoading();
	TSharedPtr<SWidget> GetMenu() const { return Menu; }   // what is up (a menu or the help), for the hands-off checks

	// F1: the help, over whatever is up (shutting it goes back to the title or the pause menu if one was).
	// Topic empty: the topic for what you're doing ("What's wrong with her?" at a truck with something wrong,
	// in a seat driving), else the last one read.
	void ToggleHelp();
	void OpenHelp(const FString& Topic = FString());
	void CloseHelp();
	bool IsHelpUp() const { return bHelp && Menu.IsValid(); }
	TSharedPtr<SDIHelpScreen> GetHelpScreen() const { return IsHelpUp() ? HelpScreen : TSharedPtr<SDIHelpScreen>(); }

	// Another area's panel over play (the shed's noticeboard: Shed/SDINoticeboard), with the mouse, Focus
	// given the keyboard and pad. The game carries on (it doesn't pause); Esc closes it, as ClosePanel does.
	void OpenPanel(TSharedRef<SWidget> Panel, TSharedPtr<SWidget> Focus = nullptr);
	void ClosePanel();
	// Your trucks (Tab, LB + View: VehicleUpgrades/SDITruckSheets): every truck's build sheet, as a panel.
	void OpenTrucks();
	bool IsPanelUp() const { return bPanel && Menu.IsValid(); }
	// The truck the help's "What's wrong with her?" is about: the one you're in, else the nearest within 8 m.
	const UDIFixComponent* HelpTruckFix() const;

	// Ping (Ping/DIPing.h): the host marks a spot for everyone.
	UFUNCTION(Server, Reliable)
	void ServerPing(FVector_NetQuantize At);
	// The hand compass (Compass/DIHandCompass): the Compass key (K) held or let go, for the others to see it in his hand.
	UFUNCTION(Server, Reliable)
	void ServerCompass(bool bUp);

private:
	// The ground's ruts to and from the host (Ground/GroundSyncComponent.h).
	UPROPERTY()
	TObjectPtr<UGroundSyncComponent> GroundSync;

	// A map the host made, fetched from the host when this player hasn't got it (MapBaker/DIMapTransfer.h).
	UPROPERTY()
	TObjectPtr<UDIMapTransfer> MapTransfer;

	TSharedPtr<SWidget> Menu;
	TSharedPtr<SWidget> MenuHolder;
	bool bTitle = false;
	bool bHelp = false;
	bool bPanel = false;
	bool bCompassSent = false;   // what the host was last told of the Compass key
	enum class EHelpReturn : uint8 { None, Title, Pause } HelpReturn = EHelpReturn::None;
	TSharedPtr<SDIHelpScreen> HelpScreen;
	void PutUp(TSharedRef<SWidget> Widget, bool bIsTitle);
	// The mouse to what is up: the pointer shown, the game's hold on the mouse let go, the view and walking held.
	// Again every frame it's found lost (a panel opened by the left mouse kept it for play: no pointer, and the
	// mouse still turning the view behind, 0.19.0).
	void GiveMenuTheMouse();
	bool bMenuHasMouse = false;
	// [front end] The field of view from Settings on the pawn's camera (and again when settings change).
	void ApplyView();
	FDelegateHandle KeysChanged;
	float SoundVolumesIn = 0.f;
	double LastPingAt = -10.0;
	void TakeDown();
	void ChooseMenu();
};
