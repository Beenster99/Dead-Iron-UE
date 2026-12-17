#include "Game/DIPlayerController.h"
#include "Ping/DIPing.h"
#include "DeadIron.h"
#include "Vehicle/DITruck.h"

#include "EngineUtils.h"
#include "Compass/DIHandCompass.h"
#include "Fix/DIFixComponent.h"
#include "Game/DIAutoTest.h"
#include "Sim/Fix/Diagnosis.h"
#include "Game/DICharacter.h"
#include "Game/DIKeys.h"
#include "Game/DISettings.h"
#include "Game/DITitlePawn.h"
#include "Ground/GroundSyncComponent.h"
#include "Help/SDIHelpScreen.h"
#include "MapBaker/DIMapTransfer.h"
#include "Pad/DIPlayStationPad.h"
#include "UI/DIInputDevice.h"
#include "UI/DILoadingScreen.h"
#include "UI/DIMenus.h"
#include "VehicleUpgrades/SDITruckSheets.h"
#include "Camera/CameraComponent.h"
#include "Game/DICameraFeel.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameModeBase.h"
#include "Widgets/SWeakWidget.h"
#include "Widgets/SViewport.h"

ADIPlayerController::ADIPlayerController()
{
	// The camera's feel (Docs/Camera.md): head motion, shakes and the field of view's changes.
	PlayerCameraManagerClass = ADIPlayerCameraManager::StaticClass();
	GroundSync = CreateDefaultSubobject<UGroundSyncComponent>(TEXT("GroundSync"));
	MapTransfer = CreateDefaultSubobject<UDIMapTransfer>(TEXT("MapTransfer"));
}

void ADIPlayerController::BeginPlay()
{
	Super::BeginPlay();
	// [front end] The player's settings on this level (graphics, sound), and the view once possessed.
	if (IsLocalController())
	{
		FDISettings::Get().Apply(GetWorld());
		FDIPlayStationPad::Register();   // a DualSense or DualShock 4 plays as an Xbox pad does
		FDIInputDevice::Register();      // the prompts show the keys or buttons of what was used last
		KeysChanged = FDIKeys::OnChanged().AddUObject(this, &ADIPlayerController::ApplyView);
	}
	ChooseMenu();
	if (IsLocalController()) ADIAutoTest::StartIfAsked(GetWorld());   // a guest's test runs on its own machine
}

void ADIPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	FDIKeys::OnChanged().Remove(KeysChanged);
	TakeDown();
	Super::EndPlay(Reason);
}

void ADIPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	// Esc (or a pad's Start): the pause menu. Bound on the controller, so it works whatever the pawn.
	// It works while paused too (alone, the pause menu pauses the game).
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ADIPlayerController::TogglePause).bExecuteWhenPaused = true;
	// (A controller's Menu button is a binding, Settings > Controller > Key bindings: read in PlayerTick.)
	// Help (F1 unless rebound: Settings > Controller > Key bindings) is read in PlayerTick, so a new key
	// takes at once. (The engine's own F1 wireframe is cleared in Config/DefaultInput.ini.)
}

void ADIPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (!IsLocalController()) return;
	// Nothing but the loading splash while it's up (UI/DILoadingScreen.h).
	if (UDILoadingScreen::IsUp(this)) return;
	// A menu or panel up keeps the pointer: given back if anything took it (the mouse buttons let go first, so a
	// drag in the panel's own picture keeps its hold).
	if (Menu.IsValid())
	{
		const bool bButtons = IsInputKeyDown(EKeys::LeftMouseButton) || IsInputKeyDown(EKeys::RightMouseButton) || IsInputKeyDown(EKeys::MiddleMouseButton);
		const TSharedPtr<SViewport> Game = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetGameViewport() : nullptr;
		const bool bGameHasMouse = Game.IsValid() && Game->HasMouseCapture();
		if (!bShowMouseCursor || !bMenuHasMouse || (bGameHasMouse && !bButtons)) GiveMenuTheMouse();
	}
	// (A menu or the help screen with the keyboard takes its own Help key; this is for play.)
	if (!Menu.IsValid())
	{
		// The pad's Help and Menu are each place's own (Dead Iron's: in the seat Menu is help, LB + Menu the menu).
		const bool bDriving = Cast<ADITruck>(GetPawn()) != nullptr;
		if (FDIKeys::Just(this, EDIKey::Help) || FDIKeys::PadJust(this, EDIKey::Help, bDriving)) ToggleHelp();
		else if (FDIKeys::Just(this, EDIKey::Menu) || FDIKeys::PadJust(this, EDIKey::Menu, bDriving)) TogglePause();
		// Your trucks (Tab, LB + View): every truck's build sheet; the page shuts itself on the same key.
		else if (FDIKeys::Just(this, EDIKey::Trucks) || FDIKeys::PadJust(this, EDIKey::Trucks, bDriving)) OpenTrucks();
		// Ping (the middle mouse): the spot you look at, marked for everyone.
		else if (FDIKeys::Just(this, EDIKey::Ping))
		{
			FVector At;
			if (ADIPing::LookedAt(this, At)) ServerPing(At);
		}
	}
	// The hand compass (Compass/DIHandCompass): up in the left hand while its key (K) is held, on foot or driving; down
	// with a menu or the help up. Shown at once here; the host is told, for the others to see it.
	{
		const bool bDriving = Cast<ADITruck>(GetPawn()) != nullptr;
		const bool bCompass = !Menu.IsValid() && (FDIKeys::Down(this, EDIKey::Compass) || FDIKeys::PadDown(this, EDIKey::Compass, bDriving));
		if (UDIHandCompass* C = UDIHandCompass::Of(UDIHandCompass::WalkerOf(this))) C->SetHeldHere(bCompass);
		if (bCompass != bCompassSent)
		{
			bCompassSent = bCompass;
			ServerCompass(bCompass);
		}
	}
	// The sound settings onto every sound loaded, twice a second (DISettings.h).
	SoundVolumesIn -= DeltaTime;
	if (SoundVolumesIn <= 0.f)
	{
		SoundVolumesIn = 0.5f;
		FDISettings::KeepSoundVolumes(GetWorld());
	}
}

void ADIPlayerController::ServerPing_Implementation(FVector_NetQuantize At)
{
	// (Not more than one every half second, from anyone.)
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastPingAt < 0.5) return;
	LastPingAt = Now;
	ADIPing::HostPing(this, At);
}

void ADIPlayerController::ServerCompass_Implementation(bool bUp)
{
	if (UDIHandCompass* C = UDIHandCompass::Of(UDIHandCompass::WalkerOf(this))) C->HostSetUp(bUp);
}

void ADIPlayerController::ApplyView()
{
	// Settings > Graphics > Field of view, on the camera of whatever you are (the walker's 90, the cab's 80).
	if (!IsLocalController() || !FDISettings::AppliesThisRun()) return;
	APawn* P = GetPawn();
	if (!P) return;
	const float Base = Cast<ADICharacter>(P) ? 90.f : Cast<ADITruck>(P) ? 80.f : 0.f;
	if (Base <= 0.f) return;
	TArray<UCameraComponent*> Cameras;
	P->GetComponents<UCameraComponent>(Cameras);
	for (UCameraComponent* C : Cameras) C->SetFieldOfView(FDISettings::Get().FovFor(Base));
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
	ApplyView();
	if (Cast<ADITitlePawn>(GetPawn())) ShowTitle();
	else if (bTitle) TakeDown();   // the title's "Play solo" swapped the camera for a character
}

void ADIPlayerController::ShowTitle()
{
	if (IsTitleUp()) return;
	PutUp(SNew(SDIFrontMenu).Owner(this).Title(true), true);
}

void ADIPlayerController::TogglePause()
{
	if (UDILoadingScreen::IsUp(this)) return;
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
	PutUp(SNew(SDIFrontMenu).Owner(this).Title(false), false);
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
	// "What's wrong with her?": the truck you're in, or the nearest you stand beside, gets her own page (the
	// cheat, Sim/Fix/Diagnosis), and F1 opens at it when she has anything wrong. Docs/Diagnosis.md.
	FString Extra;
	if (const UDIFixComponent* Fix = HelpTruckFix())
	{
		Extra = Fix->HerTopicText();
		if (Start.IsEmpty() && Fix->HerTrouble()) Start = UTF8_TO_TCHAR(DeadIronFix::HerFaultsId);
	}
	if (Start.IsEmpty() && Cast<ADITruck>(GetPawn())) Start = TEXT("driving");
	TSharedRef<SDIHelpScreen> Screen = SNew(SDIHelpScreen).Owner(this).StartTopic(Start).ExtraTopic(Extra);
	PutUp(Screen, false);
	bHelp = true;
	HelpScreen = Screen;
	if (TSharedPtr<SWidget> Box = Screen->SearchBox()) FSlateApplication::Get().SetKeyboardFocus(Box);
	// Alone the world stops, as for the Esc menu; in co-op it carries on.
	if (HelpReturn == EHelpReturn::None && GetWorld() && GetWorld()->GetNetMode() == NM_Standalone) SetPause(true);
}

const UDIFixComponent* ADIPlayerController::HelpTruckFix() const
{
	const APawn* P = GetPawn();
	if (!P || !GetWorld()) return nullptr;
	const ADITruck* Best = Cast<ADITruck>(P);
	if (!Best)
	{
		// On foot: the nearest truck within 8 m (beside her, at her bonnet, under her).
		double BestD2 = FMath::Square(800.0);
		for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
		{
			const double D2 = FVector::DistSquared(It->GetActorLocation(), P->GetActorLocation());
			if (D2 < BestD2 && It->FindComponentByClass<UDIFixComponent>())
			{
				BestD2 = D2;
				Best = *It;
			}
		}
	}
	return Best ? Best->FindComponentByClass<UDIFixComponent>() : nullptr;
}

void ADIPlayerController::CloseHelp()
{
	if (!IsHelpUp()) return;
	const EHelpReturn Back = HelpReturn;
	HelpReturn = EHelpReturn::None;
	TakeDown();
	if (Back == EHelpReturn::Title) ShowTitle();
	else if (Back == EHelpReturn::Pause) PutUp(SNew(SDIFrontMenu).Owner(this).Title(false), false);   // still paused if it was
	else if (IsPaused()) SetPause(false);
}

void ADIPlayerController::OpenTrucks()
{
	if (!IsLocalController() || Menu.IsValid()) return;
	TSharedRef<SDITruckSheets> Page = SNew(SDITruckSheets).Owner(this);
	OpenPanel(Page, Page);
	UE_LOG(LogDeadIron, Display, TEXT("trucks: Your trucks open: %s"), *FString::Join(Page->Lines(), TEXT(" | ")));
}

void ADIPlayerController::OpenPanel(TSharedRef<SWidget> Panel, TSharedPtr<SWidget> Focus)
{
	if (!IsLocalController() || Menu.IsValid()) return;
	PutUp(Panel, false);
	bPanel = true;
	if (Focus.IsValid()) FSlateApplication::Get().SetAllUserFocus(Focus, EFocusCause::SetDirectly);
}

void ADIPlayerController::ClosePanel()
{
	if (IsPanelUp()) TakeDown();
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
	// Under the loading splash the splash keeps the keys; AfterLoading gives the menu them.
	if (UDILoadingScreen::IsUp(this)) return;
	GiveMenuTheMouse();
}

void ADIPlayerController::GiveMenuTheMouse()
{
	if (!Menu.IsValid()) return;
	// (Opened by the left mouse: the game's viewport has the mouse captured for that press, hidden and locked.
	// Let go of it now, not at the button's release, or the pointer never shows and the mouse goes on turning
	// the view behind the panel.)
	if (FSlateApplication::IsInitialized()) FSlateApplication::Get().ReleaseAllPointerCapture();
	bShowMouseCursor = true;
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(Menu);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);
	// Your character lets go of the controls while a menu is up (once: the counts are Unreal's, each on has its off).
	if (!bMenuHasMouse)
	{
		SetIgnoreMoveInput(true);
		SetIgnoreLookInput(true);
		bMenuHasMouse = true;
	}
}

void ADIPlayerController::AfterLoading()
{
	ResetIgnoreMoveInput();
	ResetIgnoreLookInput();
	bMenuHasMouse = false;
	if (Menu.IsValid())
	{
		GiveMenuTheMouse();
		return;
	}
	bShowMouseCursor = false;
	SetInputMode(FInputModeGameOnly());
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
	bPanel = false;
	bMenuHasMouse = false;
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
