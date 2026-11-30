#include "Pad/DIPadTest.h"

#include "Game/DISettings.h"

#include "DeadIron.h"
#include "Pad/DIPlayStationPad.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/DICharacter.h"
#include "Game/DIPlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GenericPlatform/GenericApplicationMessageHandler.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/DISession.h"
#include "UI/DIMenus.h"
#include "Vehicle/DITruck.h"

namespace
{
using K = FGamepadKeyNames;
constexpr double PhaseTimeout = 4.0;

FPlatformUserId PadUser()
{
	FPlatformUserId User = IPlatformInputDeviceMapper::Get().GetPrimaryPlatformUser();
	FInputDeviceId Id = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
	IPlatformInputDeviceMapper::Get().RemapControllerIdToPlatformUserAndDevice(0, User, Id);
	return User;
}
FInputDeviceId PadDevice()
{
	FPlatformUserId User = IPlatformInputDeviceMapper::Get().GetPrimaryPlatformUser();
	FInputDeviceId Id = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
	IPlatformInputDeviceMapper::Get().RemapControllerIdToPlatformUserAndDevice(0, User, Id);
	return Id;
}

TSharedPtr<SDIFrontMenu> FrontMenu(const ADIPlayerController* PC)
{
	TSharedPtr<SWidget> W = PC ? PC->GetMenu() : nullptr;
	if (!W.IsValid() || W->GetType() != FName(TEXT("SDIFrontMenu"))) return nullptr;
	return StaticCastSharedPtr<SDIFrontMenu>(W);
}
} // namespace

// The phases, in order.
enum EPadPhase : int32
{
	PTitleWait, PTitleA, PTitleB, PPlay, PSettle, PWalk, PWalkBack, PLook, PJump, PLand, PCrouch, PStand,
	PMenu, PMenuShut, PHelp, PHelpShut, PToDoor, PBoard, PChaseLook, PPedal, PHandbrake, PGearDown, PGearUp,
	PComboLB, PComboA, PComboLetGo, POut, PDevice, PEnd
};

ADIPadTest::ADIPadTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;   // the Esc menu pauses a solo game
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIPadTest::StartIfAsked(UWorld* World, bool bTitle)
{
	if (!World || !FParse::Param(FCommandLine::Get(), TEXT("DIPadTest"))) return;
	for (TActorIterator<ADIPadTest> It(World); It; ++It) return;   // already running
	ADIPadTest* Test = World->SpawnActor<ADIPadTest>();
	if (!Test) return;
	Test->bTitle = bTitle;
	Test->Phase = bTitle ? PTitleWait : PPlay;
	UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: pad on %s (%s)"), *World->GetMapName(), bTitle ? TEXT("from the title") : TEXT("playing"));
}

void ADIPadTest::Pass(const FString& Step) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Step); }

void ADIPadTest::Fail(const FString& Step, const FString& Why)
{
	bAnyFailed = true;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Step, *Why);
}

void ADIPadTest::Next()
{
	++Phase;
	T = 0.0;
}

void ADIPadTest::Press(const FName& Key)
{
	if (!FSlateApplication::IsInitialized()) return;
	FSlateApplication::Get().OnControllerButtonPressed(Key, PadUser(), PadDevice(), false);
	Down.Add(Key);
}

void ADIPadTest::Release(const FName& Key)
{
	if (!FSlateApplication::IsInitialized() || !Down.Contains(Key)) return;
	FSlateApplication::Get().OnControllerButtonReleased(Key, PadUser(), PadDevice(), false);
	Down.Remove(Key);
}

void ADIPadTest::Tap(const FName& Key)
{
	Press(Key);
	Taps.Add(TPair<FName, int32>(Key, 3));
}

void ADIPadTest::Stick(const FName& Axis, float V)
{
	if (V == 0.f)
	{
		Sticks.Remove(Axis);
		if (FSlateApplication::IsInitialized()) FSlateApplication::Get().OnControllerAnalog(Axis, PadUser(), PadDevice(), 0.f);
	}
	else Sticks.Add(Axis, V);
}

void ADIPadTest::SendHeld()
{
	if (!FSlateApplication::IsInitialized()) return;
	// A real pad sends a held stick every frame.
	for (const TPair<FName, float>& S : Sticks) FSlateApplication::Get().OnControllerAnalog(S.Key, PadUser(), PadDevice(), S.Value);
	for (int32 I = Taps.Num() - 1; I >= 0; --I)
		if (--Taps[I].Value <= 0)
		{
			Release(Taps[I].Key);
			Taps.RemoveAt(I);
		}
}

void ADIPadTest::LetGoAll()
{
	TArray<FName> Axes;
	Sticks.GetKeys(Axes);
	for (const FName& A : Axes) Stick(A, 0.f);
	for (const FName& Key : Down.Array()) Release(Key);
	Taps.Reset();
}

void ADIPadTest::EndPlay(const EEndPlayReason::Type Reason)
{
	LetGoAll();
	Super::EndPlay(Reason);
}

void ADIPadTest::Finish()
{
	LetGoAll();
	bDone = true;
	if (bAnyFailed) { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED pad: see the steps above")); }
	else { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS pad")); }
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIPadTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	// (Real seconds: the Esc menu pauses the world's clock.)
	const float Dt = FMath::Min(FApp::GetDeltaTime(), 0.1);
	Age += Dt;
	T += Dt;
	SendHeld();
	UWorld* W = GetWorld();
	ADIPlayerController* PC = Cast<ADIPlayerController>(W->GetFirstPlayerController());
	ACharacter* Me = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	ADITruck* InTruck = PC ? Cast<ADITruck>(PC->GetPawn()) : nullptr;
	if (Age > 240.0)
	{
		Fail(TEXT("pad"), FString::Printf(TEXT("ran out of time in phase %d"), Phase));
		return Finish();
	}
	// A phase waits up to PhaseTimeout for what it looks for, then fails and goes on.
	// (Failing goes on to the phase To, so the next step starts from a known state.)
	auto Waited = [&](const TCHAR* Step, const FString& Why, int32 To) {
		if (T < PhaseTimeout) return false;
		Fail(Step, Why);
		LetGoAll();
		Phase = To;
		T = 0.0;
		return true;
	};

	switch (Phase)
	{
	case PTitleWait:
	{
		TSharedPtr<SDIFrontMenu> M = FrontMenu(PC);
		if (!M.IsValid() || !PC->IsTitleUp())
		{
			if (T > 30.0)
			{
				Fail(TEXT("pad:title"), TEXT("no title menu"));
				Phase = PPlay;
				T = 0.0;
			}
			return;
		}
		if (T < 2.0) return;
		TitlePage = M->PageTitle();
		Tap(K::FaceButtonBottom);   // A: the row the menu starts on
		Next();
		return;
	}
	case PTitleA:
	{
		TSharedPtr<SDIFrontMenu> M = FrontMenu(PC);
		if (!M.IsValid() || !PC->IsTitleUp())
		{
			// (It was Continue: a saved game started. The check carries on there.)
			Pass(TEXT("pad:title"));
			Phase = PPlay;
			T = 0.0;
			return;
		}
		if (M->PageTitle() != TitlePage)
		{
			Pass(TEXT("pad:title"));
			Tap(K::FaceButtonRight);   // B: back
			Next();
			return;
		}
		if (Waited(TEXT("pad:title"), FString::Printf(TEXT("A on the title (%s) did nothing"), *TitlePage), PPlay))
			if (UDISession* S = UDISession::Get(this)) S->PlaySolo();
		return;
	}
	case PTitleB:
	{
		TSharedPtr<SDIFrontMenu> M = FrontMenu(PC);
		if (M.IsValid() && M->PageTitle() == TitlePage)
		{
			Pass(TEXT("pad:title-back"));
			// Into the game: Start Solo on this map, as the spawn check does.
			if (UDISession* S = UDISession::Get(this))
			{
				S->StartMap = UWorld::RemovePIEPrefix(W->GetOutermost()->GetName());
				S->PlaySolo();
			}
			Next();
			return;
		}
		if (Waited(TEXT("pad:title-back"), TEXT("B on the title's page did not go back"), PPlay))
			if (UDISession* S = UDISession::Get(this)) S->PlaySolo();
		return;
	}
	case PPlay:
		if (Me)
		{
			Next();
			return;
		}
		if (T > 90.0)
		{
			Fail(TEXT("pad:play"), TEXT("no character to play"));
			Finish();
		}
		return;
	case PSettle:
		if (T > 3.0 && PC && !PC->IsMenuUp())
		{
			MaxSpeed = 0.f;
			Stick(K::LeftAnalogY, 1.f);
			Next();
		}
		return;
	case PWalk:
	case PWalkBack:
		if (!Me) return;
		MaxSpeed = FMath::Max(MaxSpeed, float(Me->GetVelocity().Size2D()));
		if (T < 1.5) return;
		if (MaxSpeed < 150.f && Phase == PWalk)
		{
			// (A wall in front, maybe: back the other way.)
			Stick(K::LeftAnalogY, -1.f);
			Next();
			return;
		}
		Stick(K::LeftAnalogY, 0.f);
		if (MaxSpeed >= 150.f) Pass(TEXT("pad:walk"));
		else Fail(TEXT("pad:walk"), FString::Printf(TEXT("the left stick right over moved her at %.0f cm/s at most"), MaxSpeed));
		if (MaxSpeed > ADICharacter::WalkSpeed * 1.1f) Pass(TEXT("pad:run"));
		else Fail(TEXT("pad:run"), FString::Printf(TEXT("right over should run (over %.0f cm/s); %.0f"), ADICharacter::WalkSpeed * 1.1f, MaxSpeed));
		Phase = PLook;
		T = 0.0;
		Yaw0 = PC->GetControlRotation().Yaw;
		Pitch0 = FRotator::NormalizeAxis(PC->GetControlRotation().Pitch);
		Stick(K::RightAnalogX, 1.f);
		Stick(K::RightAnalogY, 0.4f);   // and a little up: through her eyes, up looks up
		return;
	case PLook:
		if (T < 1.0) return;
		{
			Stick(K::RightAnalogX, 0.f);
			Stick(K::RightAnalogY, 0.f);
			const float Turned = FMath::Abs(FRotator::NormalizeAxis(PC->GetControlRotation().Yaw - Yaw0));
			const float Raised = FRotator::NormalizeAxis(PC->GetControlRotation().Pitch) - Pitch0;
			if (Turned > 45.f) Pass(TEXT("pad:look"));
			else Fail(TEXT("pad:look"), FString::Printf(TEXT("a second of the right stick turned %.0f degrees"), Turned));
			if (Raised > 3.f) Pass(TEXT("pad:look-up"));
			else Fail(TEXT("pad:look-up"), FString::Printf(TEXT("the right stick up should look up on foot; the look moved %.1f degrees (%.1f to %.1f, look scale y %.2f)"),
				Raised, Pitch0, FRotator::NormalizeAxis(PC->GetControlRotation().Pitch), float(FDISettings::Get().LookScale(true).Y)));
		}
		Tap(K::FaceButtonLeft);   // X
		Next();
		return;
	case PJump:
		if (Me && Me->GetCharacterMovement()->IsFalling())
		{
			Pass(TEXT("pad:jump"));
			Next();
			return;
		}
		Waited(TEXT("pad:jump"), TEXT("X did not leave the ground"), PLand);
		return;
	case PLand:
		if (T > 1.5 && Me && !Me->GetCharacterMovement()->IsFalling())
		{
			Tap(K::RightThumb);
			Next();
		}
		return;
	case PCrouch:
		if (Me && Me->bIsCrouched)
		{
			Tap(K::RightThumb);
			Next();
			return;
		}
		if (Waited(TEXT("pad:crouch"), TEXT("the right stick's click did not crouch"), PMenu)) Tap(K::SpecialRight);
		return;
	case PStand:
		if (Me && !Me->bIsCrouched && T > 0.3)
		{
			Pass(TEXT("pad:crouch"));
			Tap(K::SpecialRight);   // Menu
			Next();
			return;
		}
		if (Waited(TEXT("pad:crouch"), TEXT("the right stick's click again did not stand"), PMenu)) Tap(K::SpecialRight);
		return;
	case PMenu:
		if (PC && PC->IsMenuUp() && !PC->IsHelpUp() && T > 0.5)
		{
			Tap(K::FaceButtonRight);   // B
			Next();
			return;
		}
		if (Waited(TEXT("pad:menu"), TEXT("Menu did not open the Esc menu"), PHelp)) Tap(K::DPadUp);
		return;
	case PMenuShut:
		if (PC && !PC->IsMenuUp() && T > 0.3)
		{
			Pass(TEXT("pad:menu"));
			Tap(K::DPadUp);
			Next();
			return;
		}
		if (Waited(TEXT("pad:menu"), TEXT("B did not shut the Esc menu"), PHelp))
		{
			if (PC) PC->ClosePause();
			Tap(K::DPadUp);
		}
		return;
	case PHelp:
		if (PC && PC->IsHelpUp() && T > 0.5)
		{
			Tap(K::FaceButtonRight);
			Next();
			return;
		}
		Waited(TEXT("pad:help"), TEXT("D-pad up did not open the help"), PToDoor);
		return;
	case PHelpShut:
		if (PC && !PC->IsMenuUp() && T > 0.3)
		{
			Pass(TEXT("pad:help"));
			Next();
			return;
		}
		if (Waited(TEXT("pad:help"), TEXT("B did not shut the help"), PToDoor) && PC) PC->CloseHelp();
		return;
	case PToDoor:
	{
		// The nearest truck within 100 m (trailers aside).
		ADITruck* Best = nullptr;
		double BestD = 10000.0;
		for (TActorIterator<ADITruck> It(W); It && Me; ++It)
		{
			if (It->IsTrailer()) continue;
			const double D = FVector::Dist2D(It->GetActorLocation(), Me->GetActorLocation());
			if (D < BestD) { Best = *It; BestD = D; }
		}
		if (!Best || !Me)
		{
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST skipped pad:board ... pad:out: no truck within 100 m"));
			Phase = PDevice;
			T = 0.0;
			return;
		}
		Truck = Best;
		Me->SetActorLocation(Best->DoorPoint() + FVector(0, 0, 100), false, nullptr, ETeleportType::TeleportPhysics);
		Next();
		return;
	}
	case PBoard:
		if (T > 0.8 && T - Dt <= 0.8) Tap(K::FaceButtonTop);   // Y, once she has settled
		if (InTruck)
		{
			Pass(TEXT("pad:board"));
			// The chase camera round her, whichever view the player keeps (put back after).
			bCab0 = InTruck->InCabView();
			InTruck->TestView(false);
			Next();
			return;
		}
		if (T > 4.0)
		{
			Fail(TEXT("pad:board"), TEXT("Y at her door did not get in"));
			Phase = PDevice;
			T = 0.0;
		}
		return;
	case PChaseLook:
		// Up on the stick lifts the chase camera over her, looking down (0.3.0-b5 had it the other way).
		if (!InTruck) return;
		if (T > 0.5 && T - Dt <= 0.5)
		{
			Pitch0 = FRotator::NormalizeAxis(PC->GetControlRotation().Pitch);
			Stick(K::RightAnalogY, 0.6f);
		}
		if (T < 1.3) return;
		{
			Stick(K::RightAnalogY, 0.f);
			const float Lowered = Pitch0 - FRotator::NormalizeAxis(PC->GetControlRotation().Pitch);
			if (Lowered > 3.f) Pass(TEXT("pad:chase-look"));
			else Fail(TEXT("pad:chase-look"), FString::Printf(TEXT("the right stick up should lift the chase camera and look down; the look moved %.1f degrees down (%.1f to %.1f, look scale y %.2f)"),
				Lowered, Pitch0, FRotator::NormalizeAxis(PC->GetControlRotation().Pitch), float(FDISettings::Get().LookScale(true).Y)));
			InTruck->TestView(bCab0);
		}
		Stick(K::RightTriggerAnalog, 1.f);
		Press(K::RightTriggerThreshold);
		Next();
		return;
	case PPedal:
		if (InTruck && InTruck->TestControls().Throttle > 0.5f)
		{
			Pass(TEXT("pad:pedal"));
			Stick(K::RightTriggerAnalog, 0.f);
			Release(K::RightTriggerThreshold);
			bHand0 = InTruck->TestControls().bHandbrake;
			Tap(K::FaceButtonRight);   // B
			Next();
			return;
		}
		if (Waited(TEXT("pad:pedal"), TEXT("RT did not press the accelerator"), PHandbrake) && InTruck)
		{
			bHand0 = InTruck->TestControls().bHandbrake;
			Tap(K::FaceButtonRight);
		}
		return;
	case PHandbrake:
		if (InTruck && InTruck->TestControls().bHandbrake != bHand0)
		{
			Pass(TEXT("pad:handbrake"));
			Gear0 = InTruck->TestControls().Gear;
			Tap(K::LeftShoulder);   // LB on its own: a tap
			Next();
			return;
		}
		if (Waited(TEXT("pad:handbrake"), TEXT("B did not work the handbrake"), PGearDown) && InTruck)
		{
			Gear0 = InTruck->TestControls().Gear;
			Tap(K::LeftShoulder);
		}
		return;
	case PGearDown:
		if (InTruck && InTruck->TestControls().Gear == Gear0 - 1 && T > 0.2)
		{
			Tap(K::RightShoulder);
			Next();
			return;
		}
		if (Waited(TEXT("pad:gears"), TEXT("LB tapped did not change down"), PComboLB)) Press(K::LeftShoulder);
		return;
	case PGearUp:
		if (InTruck && InTruck->TestControls().Gear == Gear0 && T > 0.2)
		{
			Pass(TEXT("pad:gears"));
			Press(K::LeftShoulder);   // LB held...
			Next();
			return;
		}
		if (Waited(TEXT("pad:gears"), TEXT("RB did not change up"), PComboLB)) Press(K::LeftShoulder);
		return;
	case PComboLB:
		if (T > 0.15)
		{
			if (InTruck) Gear0 = InTruck->TestControls().Gear;
			bSawStarter = false;
			Press(K::FaceButtonBottom);   // ...with A
			Next();
		}
		return;
	case PComboA:
		if (InTruck && InTruck->TestControls().bStarter) bSawStarter = true;
		if (T > 0.6)
		{
			Release(K::FaceButtonBottom);
			Release(K::LeftShoulder);
			Next();
		}
		return;
	case PComboLetGo:
		if (T < 0.5) return;
		if (!bSawStarter) Fail(TEXT("pad:lb-combo"), TEXT("LB + A held did not work the starter"));
		else if (InTruck && InTruck->TestControls().bStarter) Fail(TEXT("pad:lb-combo"), TEXT("the starter stayed on after A was let go"));
		else if (InTruck && InTruck->TestControls().Gear != Gear0) Fail(TEXT("pad:lb-combo"), TEXT("LB in a combo also changed gear"));
		else Pass(TEXT("pad:lb-combo"));
		Tap(K::FaceButtonTop);   // Y: out
		Next();
		return;
	case POut:
		if (Me)
		{
			Pass(TEXT("pad:out"));
			Next();
			return;
		}
		Waited(TEXT("pad:out"), TEXT("Y did not get out"), PDevice);
		return;
	case PDevice:
	{
		// The real pad, if one is plugged in: its reports are being read.
		const FDIPlayStationPad::FStatus S = FDIPlayStationPad::Status();
		if (S.Name.IsEmpty())
		{
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST skipped pad:playstation: no DualSense or DualShock 4 plugged in (an Xbox pad is read by Unreal itself)"));
		}
		else if (S.Reports > 10)
			Pass(FString::Printf(TEXT("pad:playstation (%s on %s, %lld reports read)"), *S.Name, *S.Link, S.Reports));
		else
			Fail(TEXT("pad:playstation"), FString::Printf(TEXT("%s on %s is open but sends nothing (%lld reports)"), *S.Name, *S.Link, S.Reports));
		Next();
		return;
	}
	default:
		Finish();
		return;
	}
}
