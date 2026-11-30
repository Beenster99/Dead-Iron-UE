// The cab dials' and driving panel's hands-off check (DIDashTest.h).
#include "Dash/DIDashTest.h"

#include "DeadIron.h"
#include "Camera/PlayerCameraManager.h"
#include "Dash/DIDashSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFixSubsystem.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

ADIDashTest::ADIDashTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIDashTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIDashTest"))) return;
	for (TActorIterator<ADIDashTest> It(World); It; ++It) return;
	if (World->SpawnActor<ADIDashTest>()) { UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: dash on %s"), *World->GetMapName()); }
}

void ADIDashTest::Pass(const FString& Name) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Name); }

void ADIDashTest::Fail(const FString& Name, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Name, *Why);
	Quit();
}

void ADIDashTest::Quit()
{
	bDone = true;
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIDashTest::Shot(const FString& Name)
{
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("DashTest");
	IFileManager::Get().MakeDirectory(*Dir, true);
	FScreenshotRequest::RequestScreenshot(Dir / (Name + TEXT(".png")), true, false);   // (with the HUD)
	UE_LOG(LogDeadIron, Display, TEXT("dash: picture %s"), *(Dir / (Name + TEXT(".png"))));
}

void ADIDashTest::Next(EStep S)
{
	Step = S;
	StepAge = 0.0;
	bShot = false;
}

bool ADIDashTest::PanelSays(const TArray<FString>& Want, FString& Why) const
{
	const UDIDashSubsystem* D = UDIDashSubsystem::Get(this);
	if (!D) { Why = TEXT("no dash subsystem"); return false; }
	const TArray<FString>& Said = D->LastCells();
	for (const FString& W : Want)
		if (!Said.Contains(W))
		{
			Why = FString::Printf(TEXT("wanted \"%s\"; it says: %s"), *W, Said.Num() ? *FString::Join(Said, TEXT(", ")) : TEXT("nothing (not drawn)"));
			return false;
		}
	return true;
}

bool ADIDashTest::PanelCentred(FString& Why) const
{
	const UDIDashSubsystem* D = UDIDashSubsystem::Get(this);
	FVector2D Size(0.0, 0.0);
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Size);
	if (!D || Size.X <= 0.0) { Why = TEXT("no viewport"); return false; }
	const FBox2D B = D->LastPanel();
	const double Mid = (B.Min.X + B.Max.X) * 0.5;
	if (!B.bIsValid || FMath::Abs(Mid - Size.X * 0.5) > Size.X * 0.01 || B.Max.Y < Size.Y * 0.8)
	{
		Why = FString::Printf(TEXT("the panel spans x %.0f..%.0f, y %.0f..%.0f on a %.0f x %.0f screen"), B.Min.X, B.Max.X, B.Min.Y, B.Max.Y, Size.X, Size.Y);
		return false;
	}
	return true;
}

void ADIDashTest::LookAtDial(int32 Dial)
{
	// In the cab the look is the controller's rotation taken relative to her nose (Vehicle/DITruck CabFrame).
	ADITruck* T = Truck.Get();
	const UDIDashSubsystem* D = UDIDashSubsystem::Get(this);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	FVector Middle, Tip;
	if (!T || !D || !PC || !PC->PlayerCameraManager || !D->NeedleWorld(T, Dial, Middle, Tip)) return;
	const FVector Dir = T->GetActorQuat().Inverse().RotateVector(Middle - PC->PlayerCameraManager->GetCameraLocation());
	const FRotator R = Dir.Rotation();
	PC->SetControlRotation(FRotator(R.Pitch, FRotator::NormalizeAxis(R.Yaw + 90.f), 0.f));
}

void ADIDashTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	if (Age > Timeout) return Fail(TEXT("dash"), FString::Printf(TEXT("timed out at step %d"), int32(Step)));
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	UDIDashSubsystem* Dash = UDIDashSubsystem::Get(this);
	if (!Dash) return Fail(TEXT("dash"), TEXT("no dash subsystem"));
	ADITruck* T = Truck.Get();
	FString Why;

	switch (Step)
	{
	case EStep::Settle:
	{
		if (StepAge < 3.0) return;
		ADICharacter* M = PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
		if (!M)
		{
			if (StepAge > 25.0) return Fail(TEXT("dash"), TEXT("no player character"));
			return;
		}
		Me = M;
		return Next(EStep::Truck);
	}
	case EStep::Truck:
	{
		ADICharacter* M = Me.Get();
		UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
		if (!M || !Trucks) return Fail(TEXT("dash:fitted"), TEXT("no character or no trucks on this map"));
		if (!T)
		{
			const FName Kind = TEXT("ranger");
			for (int32 R = 0; R < 5 && !T; ++R)
				for (int32 I = 0; I < 12 && !T; ++I)
				{
					const float Yaw = M->GetActorRotation().Yaw + I * 30.f;
					const FVector At = M->GetActorLocation() + FRotator(0.f, Yaw, 0.f).Vector() * (700.f + R * 500.f);
					if (Trucks->ClearFor(Kind, At, Yaw + 90.f)) T = Trucks->Spawn(Kind, At, Yaw + 90.f);
				}
			if (!T) return Fail(TEXT("dash:fitted"), TEXT("nowhere clear to stand a truck"));
			// (A healthy one, so she starts.)
			if (UDIFixSubsystem* F = UDIFixSubsystem::Get(this)) F->HostFitOutAs(T, TEXT("healthy"));
			Truck = T;
			return;
		}
		if (StepAge < 3.0) return;
		if (!Dash->HasDials(T, Why))
		{
			if (StepAge > 10.0) return Fail(TEXT("dash:fitted"), Why);
			return;
		}
		Pass(TEXT("dash:fitted five dials and three lamps on her dash"));
		return Next(EStep::Seat);
	}
	case EStep::Seat:
	{
		if (!T) return Fail(TEXT("dash:panel"), TEXT("the truck went"));
		if (!bShot)
		{
			if (!T->Board(Me.Get())) return Fail(TEXT("dash:panel"), TEXT("couldn't get in"));
			bShot = true;
			return;
		}
		if (StepAge < 2.0) return;
		T->TestView(true);
		return Next(EStep::Panel);
	}
	case EStep::Panel:
	{
		if (!T) return Fail(TEXT("dash:panel"), TEXT("the truck went"));
		if (StepAge < 1.5) return;
		if (!PanelSays({TEXT("GEAR N"), TEXT("RATIO HIGH"), TEXT("DRIVE 2WD"), TEXT("DIFF OPEN"), TEXT("HANDBRAKE ON")}, Why)) return Fail(TEXT("dash:panel"), Why);
		if (!PanelCentred(Why)) return Fail(TEXT("dash:panel"), Why);
		Pass(TEXT("dash:panel centred: N, HIGH, 2WD, OPEN, ON"));
		FDITruckControls& C = T->TestControls();
		C.Range = 0;
		C.bFourWD = true;
		C.bDiffLock = true;
		C.bHandbrake = false;
		return Next(EStep::Switches);
	}
	case EStep::Switches:
	{
		if (!T) return Fail(TEXT("dash:switches"), TEXT("the truck went"));
		if (StepAge < 1.5) return;
		if (!PanelSays({TEXT("RATIO LOW"), TEXT("DRIVE 4WD"), TEXT("DIFF LOCKED"), TEXT("HANDBRAKE OFF")}, Why)) return Fail(TEXT("dash:switches"), Why);
		Pass(TEXT("dash:switches LOW, 4WD, LOCKED, OFF"));
		// Back as she was, the master on.
		FDITruckControls& C = T->TestControls();
		C.Range = 1;
		C.bFourWD = false;
		C.bDiffLock = false;
		C.bHandbrake = true;
		C.bMaster = true;
		return Next(EStep::Volts);
	}
	case EStep::Volts:
	{
		if (!T) return Fail(TEXT("dash:volts"), TEXT("the truck went"));
		LookAtDial(2);
		if (StepAge < 3.0) return;
		const float V = Dash->NeedleShare(T, 2);
		if (!Dash->PanelLit(T)) return Fail(TEXT("dash:volts"), TEXT("the master switch is on but her faces aren't lit"));
		if (V < 0.35f) return Fail(TEXT("dash:volts"), FString::Printf(TEXT("the volts needle stands at %.2f of its scale (a healthy 24 V is 0.5)"), V));
		Pass(FString::Printf(TEXT("dash:volts needle at %.2f, faces lit"), V));
		T->TestControls().bStarter = true;
		return Next(EStep::Revs);
	}
	case EStep::Revs:
	{
		if (!T) return Fail(TEXT("dash:revs"), TEXT("the truck went"));
		LookAtDial(4);
		if (T->ShownRunning()) T->TestControls().bStarter = false;
		else if (StepAge > 12.0) return Fail(TEXT("dash:revs"), TEXT("she wouldn't start in 12 s"));
		if (!T->ShownRunning() || StepAge < 6.0) return;
		const float Revs = Dash->NeedleShare(T, 4), Oil = Dash->NeedleShare(T, 0);
		if (Revs < 0.1f) return Fail(TEXT("dash:revs"), FString::Printf(TEXT("running at %.0f rpm but the rev counter's needle stands at %.2f"), T->ShownRpm(), Revs));
		if (Oil < 0.05f) return Fail(TEXT("dash:revs"), FString::Printf(TEXT("running but the oil needle stands at %.2f"), Oil));
		if (!bShot)
		{
			Shot(TEXT("dash_cab"));
			bShot = true;
			return;
		}
		if (StepAge < 7.0) return;
		Pass(FString::Printf(TEXT("dash:revs rev counter at %.2f (%.0f rpm), oil at %.2f"), Revs, T->ShownRpm(), Oil));
		T->TestView(false);
		return Next(EStep::Outside);
	}
	case EStep::Outside:
	{
		if (!T) return Fail(TEXT("dash:outside"), TEXT("the truck went"));
		if (StepAge < 2.0) return;
		if (!PanelSays({TEXT("GEAR N"), TEXT("RATIO HIGH"), TEXT("HANDBRAKE ON")}, Why)) return Fail(TEXT("dash:outside"), Why);
		if (!PanelCentred(Why)) return Fail(TEXT("dash:outside"), Why);
		if (!bShot)
		{
			Shot(TEXT("dash_outside"));
			bShot = true;
			return;
		}
		if (StepAge < 3.0) return;
		Pass(TEXT("dash:outside the panel centred from behind her too"));
		Pass(TEXT("dash"));
		Step = EStep::Done;
		return Quit();
	}
	default: return;
	}
}
