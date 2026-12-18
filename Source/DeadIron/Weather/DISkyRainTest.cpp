#include "Weather/DISkyRainTest.h"

#include "DeadIron.h"
#include "Weather/DIWeather.h"
#include "Weather/DISky.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

using namespace DeadIronSim;

namespace
{
constexpr double SampleEveryS = 2.0;
constexpr float Speed = 4.0f;          // the clock: a game hour in under 19 s
constexpr double BlueRaining = 0.12;   // the most blue overhead allowed while it rains here
constexpr double SunnySpell = 0.30;    // a dry frame this blue is a sunny spell

// How much of a picture looking straight up is blue sky: clearly bluer than it is red and green, and not dark.
double BlueShare(const TArray<FColor>& Colors)
{
	if (Colors.Num() == 0) return 0.0;
	int64 Blue = 0;
	for (const FColor& C : Colors)
	{
		const double R = C.R / 255.0, G = C.G / 255.0, B = C.B / 255.0;
		if (B > 0.25 && B > R * 1.25 && B > G * 1.02) ++Blue;
	}
	return double(Blue) / double(Colors.Num());
}
} // namespace

ADISkyRainTest::ADISkyRainTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ADISkyRainTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DISkyRainTest"))) return;
	for (TActorIterator<ADISkyRainTest> It(World); It; ++It) return;
	ADISkyRainTest* T = World->SpawnActor<ADISkyRainTest>();
	if (!T) return;
	FParse::Value(FCommandLine::Get(), TEXT("DISkyRainShots="), T->ShotDir);
	for (const TCHAR* Name : {TEXT("showers"), TEXT("front"), TEXT("steady"), TEXT("storm")})
	{
		FCase C;
		C.Name = Name;
		T->Cases.Add(C);
	}
	T->ShotHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(T, &ADISkyRainTest::OnShot);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] sky rain check started on %s"), *World->GetMapName());
}

void ADISkyRainTest::EndPlay(const EEndPlayReason::Type Reason)
{
	UGameViewportClient::OnScreenshotCaptured().Remove(ShotHandle);
	Super::EndPlay(Reason);
}

void ADISkyRainTest::LookUp()
{
	if (!Camera) Camera = GetWorld()->SpawnActor<ACameraActor>();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!Camera || !PC) return;
	Camera->SetActorLocationAndRotation(Spot, FRotator(89.9, 0.0, 0.0));
	Camera->GetCameraComponent()->SetFieldOfView(80.f);
	Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	PC->SetViewTarget(Camera);
}

void ADISkyRainTest::LookAt(const FVector& To)
{
	if (!Camera) Camera = GetWorld()->SpawnActor<ACameraActor>();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!Camera || !PC) return;
	FRotator R = (To - Spot).Rotation();
	R.Pitch = FMath::Clamp(R.Pitch, 2.0, 30.0);
	Camera->SetActorLocationAndRotation(Spot, R);
	Camera->GetCameraComponent()->SetFieldOfView(70.f);
	PC->SetViewTarget(Camera);
}

void ADISkyRainTest::StartCase(int32 Ix)
{
	CaseIx = Ix;
	CaseAge = 0.0;
	SampleIn = 3.0;   // (the sky settles after a change)
	ADIWeather* Wx = ADIWeather::Get(this);
	if (!Wx || !Cases.IsValidIndex(Ix)) return;
	Wx->SetClockHour(11.0);
	Wx->SetTimeScale(Speed);
	const FString& N = Cases[Ix].Name;
	if (N == TEXT("showers")) Wx->SetWeatherNow(EWeatherKind::Showers, 12.0, false);
	else if (N == TEXT("front"))
	{
		Wx->SetWeatherNow(EWeatherKind::Dry, 2.0, false);
		Wx->SetWeatherThen(EWeatherKind::Steady, 8.0);
	}
	else if (N == TEXT("steady")) Wx->SetWeatherNow(EWeatherKind::Steady, 8.0, false);
	else Wx->SetWeatherNow(EWeatherKind::Heavy, 8.0, true);
	LookUp();
}

void ADISkyRainTest::DumpMaps(const FString& Name) const
{
	// What the clouds are drawn from: the weather field round the camera (its lowest low cloud, where it
	// rains) and the map the cloud material wears (saved as a picture: red the low cloud, green the
	// middle, blue the rain, so a hole in the sky can be found in the weather or in the drawing).
	const ADIWeather* Wx = ADIWeather::Get(GetWorld());
	if (Wx && Wx->FieldNear().Valid())
	{
		const TorqueWeather::Grid& G = Wx->FieldNear();
		double Lowest = 1.0, LowestRaining = 1.0, Mean = 0.0;
		int32 Raining = 0;
		for (const TorqueWeather::State& P : G.Points)
		{
			Lowest = FMath::Min(Lowest, P.LowCloud);
			Mean += P.LowCloud / G.Points.size();
			if (P.Rain > 0.0) { ++Raining; LowestRaining = FMath::Min(LowestRaining, P.LowCloud); }
		}
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] sky rain check %s: field %dx%d at %.0f m, low cloud lowest %.2f mean %.2f, raining at %d points (lowest low cloud there %.2f), %d showers"),
			*Name, G.N, G.N, G.StepM, Lowest, Mean, Raining, LowestRaining, (int32)Wx->ShowersNow().size());
	}
	ADISky* Sky = nullptr;
	for (TActorIterator<ADISky> It(GetWorld()); It; ++It) { Sky = *It; break; }
	if (!Sky) return;
	const std::vector<unsigned char>& M = Sky->ShownWeatherMap();
	const int32 Px = FMath::RoundToInt(FMath::Sqrt((double)M.size() / 4.0));
	if (Px < 2) return;
	double Lowest = 1.0, CapeMost = 0.0, CapeMean = 0.0;
	int32 Towers = 0;
	TArray<FColor> Colors, Capes;
	Colors.SetNum(Px * Px);
	Capes.SetNum(Px * Px);
	for (int32 I = 0; I < Px * Px; ++I)
	{
		const unsigned char* T = &M[(size_t)I * 4];
		Colors[I] = FColor(T[2], T[1], T[0], 255);
		Capes[I] = FColor(T[3], T[3], T[3], 255);
		Lowest = FMath::Min(Lowest, T[2] / 255.0);
		CapeMost = FMath::Max(CapeMost, T[3] / 255.0);
		CapeMean += T[3] / 255.0 / (Px * Px);
		// (where M_DICloud lifts the cloud into a tower: unstable and closed)
		Towers += (T[3] / 255.0 * 8.0 > 0.5 && T[2] / 255.0 > 0.85);
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] sky rain check %s: cloud map %d px, low cloud lowest %.2f, CAPE share most %.2f mean %.3f, tower texels %d; layer %.0f-%.0f m, low top %.2f, towers from %.2f + %.2f x CAPE share, most %.2f"),
		*Name, Px, Lowest, CapeMost, CapeMean, Towers, Sky->DrawnBaseAsl, Sky->DrawnTopAsl, Sky->DrawnLowTop, Sky->DrawnCellBase, Sky->DrawnCellPerA, Sky->DrawnCellMax);
	if (ShotDir.IsEmpty()) return;
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(Px, Px, Colors, Png);
	FFileHelper::SaveArrayToFile(Png, *FPaths::Combine(ShotDir, Name + TEXT("_map.png")));
	TArray64<uint8> CapePng;
	FImageUtils::PNGCompressImageArray(Px, Px, Capes, CapePng);
	FFileHelper::SaveArrayToFile(CapePng, *FPaths::Combine(ShotDir, Name + TEXT("_cape.png")));
}

void ADISkyRainTest::EndCase()
{
	FCase& C = Cases[CaseIx];
	DumpMaps(C.Name);
	const FString Got = FString::Printf(TEXT("%d frames, raining in %d (worst %.0f%% blue overhead, %d over %.0f%%), %d dry (%d sunny, bluest %.0f%%)"),
		C.Frames, C.Raining, C.WorstBlue * 100.0, C.BlueRaining, BlueRaining * 100.0, C.Dry, C.Sunny, C.MostDryBlue * 100.0);
	FString Why;
	if (C.Frames < 10) Why = TEXT("too few pictures");
	else if (C.BlueRaining > 0) Why = TEXT("it rained from a blue sky");
	else if (C.Raining == 0) Why = TEXT("it never rained here");
	else if (C.Name == TEXT("showers") && C.Sunny == 0) Why = TEXT("no sunny spell between the showers (or the blue reading is wrong)");
	if (Why.IsEmpty())
	{
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS skyrain:%s (%s)"), *C.Name, *Got);
	}
	else
	{
		bAll = false;
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED skyrain:%s: %s (%s)"), *C.Name, *Why, *Got);
	}
}

void ADISkyRainTest::SaveShot(const FString& Name)
{
	// (taken through the same capture: the next picture is written instead of read)
	if (ShotDir.IsEmpty()) return;
	PendingSave = FPaths::Combine(ShotDir, Name + TEXT(".png"));
	FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("skyrain_capture.png"), false, false);
	bWaiting = true;
	WaitAge = 0.0;
}

void ADISkyRainTest::OnShot(int32 Width, int32 Height, const TArray<FColor>& Colors)
{
	bWaiting = false;
	if (!PendingSave.IsEmpty())
	{
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Width, Height, Colors, Png);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(PendingSave), true);
		FFileHelper::SaveArrayToFile(Png, *PendingSave);
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] sky rain check: %s"), *PendingSave);
		PendingSave.Reset();
		return;
	}
	if (!Cases.IsValidIndex(CaseIx)) return;
	FCase& C = Cases[CaseIx];
	const double Blue = BlueShare(Colors);
	++C.Frames;
	if (bRainingAtShot)
	{
		++C.Raining;
		C.WorstBlue = FMath::Max(C.WorstBlue, Blue);
		if (Blue > BlueRaining) ++C.BlueRaining;
	}
	else
	{
		++C.Dry;
		C.MostDryBlue = FMath::Max(C.MostDryBlue, Blue);
		if (Blue >= SunnySpell) ++C.Sunny;
	}
}

void ADISkyRainTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	UWorld* World = GetWorld();
	ADIWeather* Wx = ADIWeather::Get(this);
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!Wx || !PC || !PC->PlayerCameraManager) return;
	if (CaseIx < 0)
	{
		// 40 m above where the player stands (over the trees and roofs), once the level has settled.
		if (World->GetTimeSeconds() < 5.0) return;
		Spot = PC->PlayerCameraManager->GetCameraLocation() + FVector(0, 0, 4000.0);
		StartCase(0);
		return;
	}
	if (bWaiting)
	{
		// (a picture that never came back is let go after a few seconds)
		if ((WaitAge += DeltaSeconds) < 6.0) return;
		bWaiting = false;
		PendingSave.Reset();
	}
	CaseAge += DeltaSeconds;
	const FString& Name = Cases[CaseIx].Name;
	const double Length = Name == TEXT("showers") ? 120.0 : Name == TEXT("front") ? 70.0 : 40.0;
	if (CaseAge >= Length)
	{
		EndCase();
		if (CaseIx + 1 < Cases.Num()) StartCase(CaseIx + 1);
		else Quit();
		return;
	}
	if ((SampleIn -= DeltaSeconds) > 0.0) return;
	SampleIn = SampleEveryS;
	// The pictures for the person, at set moments.
	if (!ShotDir.IsEmpty())
	{
		if (Name == TEXT("showers") && ShowerShots < 2 && CaseAge > 30.0 + 40.0 * ShowerShots
			&& (Wx->WeatherAt(Spot).LowCloud < 0.7 || CaseAge > 100.0))
		{
			// Level, toward the heaviest shower between 6 and 25 km, from a sunny spell where one can be had
			// (a shower is seen as a tower from outside it).
			++ShowerShots;
			const FShowerCell* Best = nullptr;
			const double CamE = Spot.X / 100.0, CamN = -Spot.Y / 100.0;
			for (const FShowerCell& S : Wx->ShowersNow())
			{
				const double D = FMath::Sqrt(FMath::Square(S.East - CamE) + FMath::Square(S.North - CamN));
				if (D > 6000.0 && D < 25000.0 && (!Best || S.Rain > Best->Rain)) Best = &S;
			}
			if (Best) LookAt(FVector(Best->East * 100.0, -Best->North * 100.0, Spot.Z + 150000.0 * 0.05));
			SaveShot(ShowerShots == 1 ? TEXT("showers") : TEXT("showers2"));
			return;
		}
		if (Name == TEXT("front") && CaseAge > 20.0 && CaseAge < 20.0 + SampleEveryS)
		{
			// Toward where the weather comes from, as the front's cloud comes over.
			const TorqueWeather::State& S = Wx->GetSkyWeather();
			const double From = FMath::DegreesToRadians(S.Wind850 > 0.0 ? S.Wind850From : S.WindFrom);
			LookAt(Spot + FVector(FMath::Sin(From), -FMath::Cos(From), 0.12) * 1000000.0);
			SaveShot(TEXT("front"));
			return;
		}
		if (CaseAge > Length - 10.0 && CaseAge < Length - 10.0 + SampleEveryS && Wx->RainAt(Spot) > 0.0)
		{
			LookUp();
			SaveShot(Name + TEXT("_up"));
			return;
		}
	}
	LookUp();
	// (raining as drawn: the sky and the drops wear the weather as last applied to the camera, a moment
	// behind the field; a front's first drops are judged with the cloud they fall from)
	bRainingAtShot = Wx->GetSkyWeather().Rain > 0.0;
	FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("skyrain_capture.png"), false, false);
	bWaiting = true;
	WaitAge = 0.0;
}

void ADISkyRainTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (bAll)
	{
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS skyrain"));
	}
	else
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED skyrain"));
	}
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}
