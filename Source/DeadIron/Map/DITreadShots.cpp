#include "Map/DITreadShots.h"

#include "Camera/CameraActor.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HighResScreenshot.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Map/DIEstate.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Weather/DIWeather.h"

namespace
{
constexpr double SettleS = 12.0;   // after moving: tread marks, streaming, Lumen
constexpr double ShotS = 3.0;      // for the screenshot to be written
bool TreadShotsArg(FString& Out) { return FParse::Value(FCommandLine::Get(), TEXT("DITreadShots="), Out, false); }
} // namespace

ADITreadShots::ADITreadShots()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

bool ADITreadShots::IsAsked()
{
	FString S;
	return TreadShotsArg(S);
}

void ADITreadShots::Quit()
{
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADITreadShots::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const ADIEstate* Estate = ADIEstate::Find(this);
	if (ReadyAt < 0)
	{
		if (Estate && Estate->Ground() && PC && PC->GetPawn())
		{
			ReadyAt = Age;
			FString Arg;
			TreadShotsArg(Arg);
			Arg.ReplaceInline(TEXT("\""), TEXT(""));
			TArray<FString> Parts;
			Arg.ParseIntoArray(Parts, TEXT(";"));
			for (const FString& P : Parts)
			{
				TArray<FString> N;
				P.ParseIntoArray(N, TEXT(","));
				if (N.Num() == 4) Spots.Add(FVector4d(FCString::Atod(*N[0]), FCString::Atod(*N[1]), FCString::Atod(*N[2]), FCString::Atod(*N[3])));
			}
			if (ADIWeather* Wx = ADIWeather::Get(this))
			{
				Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Dry, 6.0);
				Wx->SetClockHour(14.0);
				Wx->SetTimeScale(0.f);
			}
			Camera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity);
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS treadshots:ready %d spots after %.0f s"), Spots.Num(), Age);
			if (Spots.Num() == 0 || !Camera)
			{
				UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED treadshots: no spots (give -DITreadShots=\"x,z,tx,tz;...\") or no camera"));
				Quit();
			}
		}
		else if (Age > 240.0)
		{
			UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED treadshots: the estate wasn't ready after 240 s"));
			Quit();
		}
		return;
	}
	if (Shot < 0 || (Stage == 1 && Age - StageAt > ShotS))
	{
		++Shot;
		Stage = 0;
		if (Shot >= Spots.Num())
		{
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS treadshots"));
			Quit();
			return;
		}
		// The spot (sim metres x, z: Unreal cm x, y), the way it is looked at, the eye 3 m back and 1.8 m up.
		const FVector4d& S = Spots[Shot];
		const FVector At(S.X * 100.0, S.Y * 100.0, 0.0);
		FVector Dir(S.Z * 100.0 - At.X, S.W * 100.0 - At.Y, 0.0);
		Dir = Dir.GetSafeNormal();
		if (Dir.IsNearlyZero()) Dir = FVector(1, 0, 0);
		const FVector Ground(At.X, At.Y, Estate->GroundZ(At));
		FVector EyeXY = Ground - Dir * 300.0;
		const FVector Eye(EyeXY.X, EyeXY.Y, Estate->GroundZ(EyeXY) + 180.0);
		Camera->SetActorLocationAndRotation(Eye, (Ground - Eye).Rotation());
		if (APawn* Pawn = PC->GetPawn()) Pawn->SetActorLocation(FVector(Eye.X, Eye.Y, Estate->GroundZ(Eye) + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
		PC->SetViewTarget(Camera);
		StageAt = Age;
		return;
	}
	if (Stage == 0 && Age - StageAt > SettleS)
	{
		PC->SetViewTarget(Camera);
		const FString File = FPaths::ProjectSavedDir() / TEXT("TreadShots") / FString::Printf(TEXT("shot_%d.png"), Shot);
		FScreenshotRequest::RequestScreenshot(File, false, false);
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS treadshots:%d %s"), Shot, *File);
		Stage = 1;
		StageAt = Age;
	}
}
