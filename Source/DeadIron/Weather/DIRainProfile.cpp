#include "Weather/DIRainProfile.h"

#include "DeadIron.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RHI.h"
#include "Scalability.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "UnrealClient.h"
#include "Game/DISettings.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckMirrors.h"
#include "Vehicle/DITruckSubsystem.h"

ADIRainProfile::ADIRainProfile()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	SetReplicates(false);
}

void ADIRainProfile::StartIfAsked(UWorld* World)
{
	FString Mode;
	if (!World || World->GetNetMode() == NM_Client || !FParse::Value(FCommandLine::Get(), TEXT("DIRainProfile="), Mode)) return;
	for (TActorIterator<ADIRainProfile> It(World); It; ++It) return;
	if (ADIRainProfile* P = World->SpawnActor<ADIRainProfile>())
	{
		P->bCab = !Mode.Equals(TEXT("out"), ESearchCase::IgnoreCase);
		UE_LOG(LogDeadIron, Display, TEXT("DI RAIN PROFILE: started, camera %s"), P->bCab ? TEXT("in the Scout's cab") : TEXT("7 m off the Scout"));
	}
}

static float CVarF(const TCHAR* Name)
{
	const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
	return V ? V->GetFloat() : -1.f;
}

void ADIRainProfile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const double In = Age - StepAt;
	if (Age > 300.0 && Step < 5)
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI RAIN PROFILE: stuck at step %d"), Step);
		Step = 5;
	}
	switch (Step)
	{
	case 0:
	{
		if (In < 10.0 || !Me || !Trucks) return;
		for (; Tried < 72 && !Truck.IsValid(); ++Tried)
		{
			const int32 R = Tried / 12, I = Tried % 12;
			const float Yaw = I * 30.f;
			const FVector At = Me->GetActorLocation() + FRotator(0.f, Yaw + 90.f, 0.f).Vector() * (800.f + R * 600.f);
			if (!Trucks->ClearFor(TEXT("scout"), At, Yaw)) continue;
			Truck = Trucks->Spawn(TEXT("scout"), At + FVector(0, 0, 50.f), Yaw);
		}
		if (!Truck.IsValid()) { UE_LOG(LogDeadIron, Error, TEXT("DI RAIN PROFILE: nowhere clear for a Scout")); Step = 5; return; }
		Next();
		return;
	}
	case 1:
		if (In < 4.0) return;
		if (bCab)
		{
			// Beside her driver's door, then in.
			Me->SetActorLocation(Truck->GetActorLocation() + Truck->GetActorRightVector() * -150.f + FVector(0, 0, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
			// (The cab view whatever Settings' Driving view says; held for this run only, never saved.)
			FDISettings::Get().DrivingView = 0;
			const bool bIn = Truck->Board(Me);
			UE_LOG(LogDeadIron, Display, TEXT("DI RAIN PROFILE: %s her driver's seat"), bIn ? TEXT("in") : TEXT("could NOT get in"));
		}
		else
		{
			Camera = W->SpawnActor<ACameraActor>();
			const FVector To = Truck->GetActorLocation() + FVector(0, 0, 120.f);
			const FVector From = To - Truck->GetActorForwardVector() * 500.f + Truck->GetActorRightVector() * 450.f + FVector(0, 0, 60.f);
			Camera->SetActorLocationAndRotation(From, (To - From).Rotation());
			Camera->GetCameraComponent()->SetFieldOfView(80.f);
			Camera->GetCameraComponent()->bConstrainAspectRatio = false;
			PC->SetViewTarget(Camera);
		}
		Next();
		return;
	case 2:
		if (In < 20.0) return;   // the rain's cover picture, shaders, streaming
		FrameMs.Reset();
		GpuMs.Reset();
		Next();
		return;
	case 3:
		// (The sun's light: whether it turned or its render proxy was made again this frame, either of which
		// throws away its whole virtual shadow map cache.)
		if (!SunLight.IsValid())
			for (TActorIterator<ADirectionalLight> It(W); It; ++It)
				if (!SunLight.IsValid() || It->ActorHasTag(FName(TEXT("DISun")))) SunLight = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (const UDirectionalLightComponent* L = SunLight.Get())
		{
			if (FrameMs.Num() && L->SceneProxy != LastProxy) ++ProxyChanges;
			if (FrameMs.Num() && !L->GetComponentQuat().Equals(LastQuat, 0.0))
			{
				++Turns;
				const double Deg = FMath::RadiansToDegrees(L->GetComponentQuat().AngularDistance(LastQuat));
				TurnDeg += Deg;
				MostTurnDeg = FMath::Max(MostTurnDeg, Deg);
				if (Turns <= 6)
				{
					UE_LOG(LogDeadIron, Display, TEXT("DI RAIN PROFILE: sun turn %d: %.4f deg, now %s"), Turns, Deg, *L->GetComponentRotation().ToString());
				}
			}
			LastProxy = L->SceneProxy;
			LastQuat = L->GetComponentQuat();
		}
		FrameMs.Add(DeltaSeconds * 1000.f);
		GpuMs.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
		if (In < 15.0) return;
		{
			TArray<float> S = FrameMs;
			S.Sort([](float A, float B) { return A > B; });
			double Sum = 0, Worst1 = 0, Gpu = 0;
			for (float F : FrameMs) Sum += F;
			const int32 N1 = FMath::Max(1, S.Num() / 100);
			for (int32 I = 0; I < N1; ++I) Worst1 += S[I];
			for (float G : GpuMs) Gpu += G;
			const double Avg = Sum / FMath::Max(1, FrameMs.Num());
			const Scalability::FQualityLevels Q = Scalability::GetQualityLevels();
			const FIntPoint Res = GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport ? GEngine->GameViewport->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
			UE_LOG(LogDeadIron, Display, TEXT("DI RAIN PROFILE: %s, %dx%d: %.1f fps average (%.1f ms), 1%% low %.1f fps (%.1f ms), GPU %.1f ms average, %d frames"),
				bCab ? TEXT("cab") : TEXT("outside"), Res.X, Res.Y, 1000.0 / Avg, Avg, 1000.0 / (Worst1 / N1), Worst1 / N1, Gpu / FMath::Max(1, GpuMs.Num()), FrameMs.Num());
			UE_LOG(LogDeadIron, Display, TEXT("DI RAIN PROFILE: quality view %d aa %d shadow %d gi %d reflections %d post %d texture %d effects %d foliage %d shading %d; r.ScreenPercentage %.0f, AA method %.0f, DLSS %.0f, MegaLights %.0f, Lumen HWRT lighting mode %.0f, DynamicRes %.0f"),
				Q.ResolutionQuality > 0 ? (int32)Q.ResolutionQuality : 0, Q.AntiAliasingQuality, Q.ShadowQuality, Q.GlobalIlluminationQuality, Q.ReflectionQuality, Q.PostProcessQuality,
				Q.TextureQuality, Q.EffectsQuality, Q.FoliageQuality, Q.ShadingQuality, CVarF(TEXT("r.ScreenPercentage")), CVarF(TEXT("r.AntiAliasingMethod")),
				CVarF(TEXT("r.NGX.DLSS.Enable")), CVarF(TEXT("r.MegaLights.Allowed")), CVarF(TEXT("r.Lumen.HardwareRayTracing.LightingMode")), CVarF(TEXT("r.DynamicRes.OperationMode")));
		}
		{
			const UDITruckMirrors* Mirrors = W->GetSubsystem<UDITruckMirrors>();
			UE_LOG(LogDeadIron, Display, TEXT("DI RAIN PROFILE: view %s, %d mirrors showing"),
				Truck.IsValid() && Truck->InCabView() ? TEXT("in the cab") : TEXT("NOT the cab"), Mirrors ? Mirrors->Showing() : -1);
		}
		UE_LOG(LogDeadIron, Display, TEXT("DI RAIN PROFILE: the sun's light over %d frames: turned on %d (%.3f deg in all, %.4f at most), render proxy made again on %d"), FrameMs.Num(), Turns, TurnDeg, MostTurnDeg, ProxyChanges);
		if (PC) PC->ConsoleCommand(TEXT("ProfileGPU"));
		Next();
		return;
	case 4:
		if (In < 5.0) return;
		// -DIRainProfileShots=<path prefix>: the shadow cache's own pictures too (its stats, and which pages
		// were drawn again this frame), to see what invalidates them.
		if (FParse::Value(FCommandLine::Get(), TEXT("DIRainProfileShots="), ShotPrefix))
		{
			if (PC) PC->ConsoleCommand(TEXT("r.Shadow.Virtual.ShowStats 1"));
			Step = 10;
			StepAt = Age;
			return;
		}
		Next();
		return;
	case 10:
		if (In < 2.0) return;
		FScreenshotRequest::RequestScreenshot(ShotPrefix + TEXT("_stats.png"), false, false);
		Step = 11;
		StepAt = Age;
		return;
	case 11:
		if (In < 2.0) return;
		if (PC)
		{
			PC->ConsoleCommand(TEXT("r.Shadow.Virtual.ShowStats 0"));
			PC->ConsoleCommand(TEXT("r.Shadow.Virtual.Visualize cachedpage"));
			PC->ConsoleCommand(TEXT("ShowFlag.VisualizeVirtualShadowMap 1"));
		}
		Step = 12;
		StepAt = Age;
		return;
	case 12:
		if (In < 2.0) return;
		FScreenshotRequest::RequestScreenshot(ShotPrefix + TEXT("_cached.png"), false, false);
		Step = 13;
		StepAt = Age;
		return;
	case 13:
		if (In < 2.0) return;
		Step = 5;
		return;
	case 5:
		UE_LOG(LogDeadIron, Display, TEXT("DI RAIN PROFILE: done"));
		Step = 6;
		if (PC) PC->ConsoleCommand(TEXT("quit"));
		return;
	default:
		return;
	}
}
