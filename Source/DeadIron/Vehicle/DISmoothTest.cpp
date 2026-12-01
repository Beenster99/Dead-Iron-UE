#include "Vehicle/DISmoothTest.h"

#include "Camera/PlayerCameraManager.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "Game/DISettings.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformProcess.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

bool ADISmoothTest::IsAsked() { return FParse::Param(FCommandLine::Get(), TEXT("DISmoothTest")); }

ADISmoothTest::ADISmoothTest()
{
	PrimaryActorTick.bCanEverTick = true;
	Looks = {{TEXT("cab"), true, false}, {TEXT("cab-uneven"), true, true}, {TEXT("chase"), false, false}, {TEXT("chase-uneven"), false, true}};
}

void ADISmoothTest::Pass(const FString& Step) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Step); }

void ADISmoothTest::Fail(const FString& Step, const FString& Why)
{
	bAllOk = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Step, *Why);
}

void ADISmoothTest::Quit()
{
	if (Stage == EStage::Done) return;
	Stage = EStage::Done;
	if (EndFrameHandle.IsValid()) FCoreDelegates::OnEndFrame.Remove(EndFrameHandle);
	EndFrameHandle.Reset();
	if (Truck.IsValid()) Truck->StopGlide();
	if (bAllOk) Pass(TEXT("smooth"));
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED smooth: see the lines above")); }
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADISmoothTest::EndPlay(const EEndPlayReason::Type Reason)
{
	if (EndFrameHandle.IsValid()) FCoreDelegates::OnEndFrame.Remove(EndFrameHandle);
	EndFrameHandle.Reset();
	Super::EndPlay(Reason);
}

void ADISmoothTest::Go(EStage Next)
{
	Stage = Next;
	StageAt = Age;
}

double ADISmoothTest::Rand()
{
	Seed = Seed * 1664525u + 1013904223u;
	return double(Seed >> 8) / double(1u << 24);
}

void ADISmoothTest::NextLook()
{
	Look++;
	Frames.clear();
	LookAt = Age;
	if (!Looks.IsValidIndex(Look))
	{
		Quit();
		return;
	}
	// Her driver's view, as Settings > Controller > Driving view sets it (the truck applies it on her tick).
	FDISettings::Get().DrivingView = Looks[Look].bCab ? 0 : 1;
	UE_LOG(LogDeadIron, Display, TEXT("smooth test: %s"), *Looks[Look].Name);
}

void ADISmoothTest::OnEndFrame()
{
	// The frame's end: she is drawn and the camera has taken its view, both as they go to the screen.
	if (Stage != EStage::Run || !Looks.IsValidIndex(Look) || Age - LookAt < Settle) return;
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!Truck.IsValid() || !PC || !PC->PlayerCameraManager) return;
	const FVector Her = Truck->GetActorLocation();
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const FQuat Look_ = PC->PlayerCameraManager->GetCameraRotation().Quaternion();
	const FVector Seen = Look_.UnrotateVector(Her - Eye);
	DeadIronSmooth::Frame F;
	F.Dt = W->GetDeltaSeconds();
	F.Truck = DeadIronSmooth::V3(Her.X, Her.Y, Her.Z);
	F.InView = DeadIronSmooth::V3(Seen.X, Seen.Y, Seen.Z);
	Frames.push_back(F);
}

void ADISmoothTest::Judge()
{
	const FLook& L = Looks[Look];
	const FString Step = TEXT("smooth:") + L.Name;
	const FVector V = FVector(SpeedCms, 0.0, 0.0);
	const DeadIronSmooth::Judgement J = DeadIronSmooth::Judge(Frames, DeadIronSmooth::V3(V.X, V.Y, V.Z));
	const double ViewTol = L.bCab ? CabTolCm : ChaseTolCm;
	const FString Numbers = FString::Printf(TEXT("%d frames, %.1f-%.1f ms (%.0f fps): her step off by %.2f cm at worst; she moved %.2f cm at worst in the camera's view, %.2f cm rms"),
		J.Frames, J.DtMin * 1000.0, J.DtMax * 1000.0, J.DtMean > 0 ? 1.0 / J.DtMean : 0.0, J.StepErrMax, J.ViewJumpMax, J.ViewJumpRms);
	UE_LOG(LogDeadIron, Display, TEXT("smooth test: %s: %s"), *L.Name, *Numbers);
	if (J.Frames < 60) Fail(Step, FString::Printf(TEXT("only %d frames kept"), J.Frames));
	else if (Truck.IsValid() && Truck->InCabView() != L.bCab) Fail(Step, FString::Printf(TEXT("the view was %s, not %s"), Truck->InCabView() ? TEXT("the cab") : TEXT("behind her"), L.bCab ? TEXT("the cab") : TEXT("behind her")));
	else if (J.StepErrMax > StepTolCm) Fail(Step, FString::Printf(TEXT("she was drawn moving unevenly: %s"), *Numbers));
	else if (J.ViewJumpMax > ViewTol) Fail(Step, FString::Printf(TEXT("she shook in the camera's view (over %.1f cm a frame): %s"), ViewTol, *Numbers));
	else Pass(Step + TEXT(" (") + Numbers + TEXT(")"));
}

void ADISmoothTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Stage == EStage::Done) return;
	if (Age > Timeout)
	{
		Fail(TEXT("smooth"), FString::Printf(TEXT("timed out after %.0f s"), Timeout));
		Quit();
		return;
	}
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	switch (Stage)
	{
	case EStage::Wait:
		// The player on his feet and the world settled round him.
		if (Me && Trucks && !Me->IsA<ADITruck>() && Age - StageAt > 3.0) Go(EStage::Truck);
		return;
	case EStage::Truck:
		if (!Truck.IsValid())
		{
			const FVector Fwd = Me ? Me->GetActorForwardVector().GetSafeNormal2D() : FVector::ForwardVector;
			const FVector From = Me ? Me->GetActorLocation() : FVector::ZeroVector;
			for (float Out : {1500.f, 2500.f, 4000.f, 6000.f})
			{
				const FVector At = From + Fwd * Out;
				if (!Trucks->ClearFor(TEXT("ranger"), At, float(Fwd.Rotation().Yaw + 90.0))) continue;
				Truck = Trucks->Spawn(TEXT("ranger"), At + FVector(0, 0, 50.f), float(Fwd.Rotation().Yaw + 90.0));
				if (Truck.IsValid()) break;
			}
			if (!Truck.IsValid()) Truck = Trucks->Spawn(TEXT("ranger"), From + Fwd * 1500.f + FVector(0, 0, 100.f), float(Fwd.Rotation().Yaw + 90.0));
			if (!Truck.IsValid())
			{
				Fail(TEXT("smooth"), TEXT("no Ranger could be stood in front of the player"));
				Quit();
			}
			return;
		}
		if (Age - StageAt < 2.0) return;   // (settled on her wheels)
		if (!Truck->Board(Me))
		{
			Fail(TEXT("smooth"), TEXT("the player couldn't be put in her seat"));
			Quit();
			return;
		}
		Go(EStage::Board);
		return;
	case EStage::Board:
	{
		if (Age - StageAt < 1.0) return;
		if (PC->GetPawn() != Truck.Get())
		{
			Fail(TEXT("smooth"), TEXT("the player isn't driving her"));
			Quit();
			return;
		}
		// Off along a line 60 m up, east (Unreal +X: the estate's sea side), nose first (her nose is her -Y).
		const FVector From = Truck->GetActorLocation() + FVector(0.0, 0.0, 6000.0);
		Truck->TestGlide(From, FVector(SpeedCms, 0.0, 0.0), 90.f);
		UE_LOG(LogDeadIron, Display, TEXT("smooth test: %s gliding from %s at %.0f km/h"), *Truck->GetName(), *From.ToString(), SpeedCms * 0.036);
		EndFrameHandle = FCoreDelegates::OnEndFrame.AddUObject(this, &ADISmoothTest::OnEndFrame);
		Go(EStage::Run);
		NextLook();
		return;
	}
	case EStage::Run:
		if (!Truck.IsValid())
		{
			Fail(TEXT("smooth"), TEXT("she went"));
			Quit();
			return;
		}
		if (Age - LookAt >= Settle + Each)
		{
			Judge();
			NextLook();
			return;
		}
		// Uneven frames: this one held back 0-9 ms, and a 30 ms hitch every 50 or so.
		if (Looks[Look].bUneven)
		{
			FrameNo++;
			FPlatformProcess::Sleep(float((FrameNo % 50 == 25) ? 0.030 : 0.009 * Rand()));
		}
		return;
	default:
		return;
	}
}

void UDISmoothTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!ADISmoothTest::IsAsked() || InWorld.GetNetMode() == NM_Client) return;
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	InWorld.SpawnActor<ADISmoothTest>(ADISmoothTest::StaticClass(), FTransform::Identity, P);
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: smooth on %s"), *InWorld.GetMapName());
}

bool UDISmoothTestSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
