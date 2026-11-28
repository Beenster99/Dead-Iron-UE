#include "Game/DIPlayerController.h"
#include "Vehicle/DITruck.h"

#include "Game/DIAutoTest.h"
#include "Game/DITitlePawn.h"
#include "Ground/GroundSyncComponent.h"
#include "Help/SDIHelpScreen.h"
#include "UI/DIMenus.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameModeBase.h"
#include "Widgets/SWeakWidget.h"

ADIPlayerController::ADIPlayerController()
{
	GroundSync = CreateDefaultSubobject<UGroundSyncComponent>(TEXT("GroundSync"));
}

void ADIPlayerController::BeginPlay()
{
	Super::BeginPlay();
	ChooseMenu();
	if (IsLocalController()) ADIAutoTest::StartIfAsked(GetWorld());   // a guest's test runs on its own machine
}

void ADIPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	TakeDown();
	Super::EndPlay(Reason);
}

void ADIPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	// Esc (or a pad's Start): the pause menu. Bound on the controller, so it works whatever the pawn.
	// It works while paused too (alone, the pause menu pauses the game).
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ADIPlayerController::TogglePause).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::Gamepad_Special_Right, IE_Pressed, this, &ADIPlayerController::TogglePause).bExecuteWhenPaused = true;
	// F1: the help (the engine's own F1 wireframe is cleared in Config/DefaultInput.ini).
	InputComponent->BindKey(EKeys::F1, IE_Pressed, this, &ADIPlayerController::ToggleHelp).bExecuteWhenPaused = true;
}

void ADIPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	ChooseMenu();   // the host's own controller (and a solo game)
}

void ADIPlayerController::OnRep_Pawn()
{
	Super::OnRep_Pawn();
	ChooseMenu();   // a joined player's
}

void ADIPlayerController::ChooseMenu()
{
	if (!IsLocalController()) return;
	if (Cast<ADITitlePawn>(GetPawn())) ShowTitle();
	else if (bTitle) TakeDown();   // the title's "Play solo" swapped the camera for a character
}

void ADIPlayerController::ShowTitle()
{
	if (IsTitleUp()) return;
	PutUp(SNew(SDITitleMenu).Owner(this), true);
}

void ADIPlayerController::TogglePause()
{
	if (IsHelpUp())
	{
		CloseHelp();
		return;
	}
	if (bTitle && Menu.IsValid()) return;   // the title has no "back"
	if (Menu.IsValid())
	{
		ClosePause();
		return;
	}
	PutUp(SNew(SDIPauseMenu).Owner(this), false);
	// Alone the world stops; in co-op it carries on.
	if (GetWorld() && GetWorld()->GetNetMode() == NM_Standalone) SetPause(true);
}

void ADIPlayerController::ClosePause()
{
	if (bTitle) return;
	TakeDown();
	if (IsPaused()) SetPause(false);
}

void ADIPlayerController::ToggleHelp()
{
	if (IsHelpUp()) CloseHelp();
	else OpenHelp();
}

void ADIPlayerController::OpenHelp(const FString& Topic)
{
	if (!IsLocalController()) return;
	if (IsHelpUp())
	{
		if (!Topic.IsEmpty() && HelpScreen.IsValid()) HelpScreen->ShowTopic(Topic);
		return;
	}
	HelpReturn = IsTitleUp() ? EHelpReturn::Title : (Menu.IsValid() ? EHelpReturn::Pause : EHelpReturn::None);
	FString Start = Topic;
	if (Start.IsEmpty() && Cast<ADITruck>(GetPawn())) Start = TEXT("driving");
	TSharedRef<SDIHelpScreen> Screen = SNew(SDIHelpScreen).Owner(this).StartTopic(Start);
	PutUp(Screen, false);
	bHelp = true;
	HelpScreen = Screen;
	if (TSharedPtr<SWidget> Box = Screen->SearchBox()) FSlateApplication::Get().SetKeyboardFocus(Box);
	// Alone the world stops, as for the Esc menu; in co-op it carries on.
	if (HelpReturn == EHelpReturn::None && GetWorld() && GetWorld()->GetNetMode() == NM_Standalone) SetPause(true);
}

void ADIPlayerController::CloseHelp()
{
	if (!IsHelpUp()) return;
	const EHelpReturn Back = HelpReturn;
	HelpReturn = EHelpReturn::None;
	TakeDown();
	if (Back == EHelpReturn::Title) ShowTitle();
	else if (Back == EHelpReturn::Pause) PutUp(SNew(SDIPauseMenu).Owner(this), false);   // still paused if it was
	else if (IsPaused()) SetPause(false);
}

void ADIPlayerController::PutUp(TSharedRef<SWidget> Widget, bool bIsTitle)
{
	TakeDown();
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!Viewport) return;
	Menu = Widget;
	bTitle = bIsTitle;
	MenuHolder = SNew(SWeakWidget).PossiblyNullContent(Widget);
	Viewport->AddViewportWidgetContent(MenuHolder.ToSharedRef(), 10);
	bShowMouseCursor = true;
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(Widget);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);
	// Your character lets go of the controls while a menu is up.
	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);
}

void ADIPlayerController::TakeDown()
{
	if (MenuHolder.IsValid())
		if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
			Viewport->RemoveViewportWidgetContent(MenuHolder.ToSharedRef());
	const bool bWasUp = Menu.IsValid();
	Menu.Reset();
	MenuHolder.Reset();
	HelpScreen.Reset();
	bTitle = false;
	bHelp = false;
	if (!bWasUp) return;
	bShowMouseCursor = false;
	SetInputMode(FInputModeGameOnly());
	ResetIgnoreMoveInput();
	ResetIgnoreLookInput();
}

void ADIPlayerController::PawnLeavingGame()
{
	if (ADITruck* Truck = Cast<ADITruck>(GetPawn())) Truck->DriverLeavesGame();
	Super::PawnLeavingGame();
}
