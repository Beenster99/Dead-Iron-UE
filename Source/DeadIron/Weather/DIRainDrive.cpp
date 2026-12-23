#include "Weather/DIRainDrive.h"
#include "Bike/DIRideTiming.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Weather/DIWeather.h"
#include "Weather/DISky.h"
#include "Game/DISettings.h"
#include "Misc/FileHelper.h"

#include "DeadIron.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "DynamicResolutionState.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Exhaust/DIExhaustComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Lights/DILightProfiles.h"
#include "HAL/PlatformStackWalk.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Parse.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "Sim/Vehicle/Cab.h"
#include "Sim/Vehicle/Truck.h"
#include "UnrealClient.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"

ADIRainDrive::ADIRainDrive()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIRainDrive::StartIfAsked(UWorld* World)
{
	FString Dir;
	if (!World || World->GetNetMode() == NM_Client || !FParse::Value(FCommandLine::Get(), TEXT("DIRainDrive="), Dir)) return;
	for (TActorIterator<ADIRainDrive> It(World); It; ++It) return;
	if (ADIRainDrive* D = World->SpawnActor<ADIRainDrive>())
	{
		D->Folder = Dir;
		FString K;
		if (FParse::Value(FCommandLine::Get(), TEXT("DIRainDriveKind="), K)) D->Kind = FName(*K);
		FString Try;
		if (FParse::Value(FCommandLine::Get(), TEXT("DIRainDriveTry="), Try)) Try.ParseIntoArray(D->Tries, TEXT(";"));
		UE_LOG(LogDeadIron, Display, TEXT("DI RAIN DRIVE: started, a %s, pictures to %s"), *D->Kind.ToString(), *Dir);
	}
}

void ADIRainDrive::Quit()
{
	Step = 1000;
	UE_LOG(LogDeadIron, Display, TEXT("DI RAIN DRIVE: done"));
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIRainDrive::Look(int32 V)
{
	ADITruck* T = Truck.Get();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!T || !PC) return;
	if (!Camera)
	{
		Camera = GetWorld()->SpawnActor<ACameraActor>();
		if (!Camera) return;
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		PC->SetViewTarget(Camera);
	}
	// (Her nose is her actor's -Y: Vehicle/DITruckFrame. The camera rides on her, so it never lags her.)
	const FVector Nose = -T->GetActorRightVector(), Side = T->GetActorForwardVector(), Up = T->GetActorUpVector();
	const FVector Mid = T->GetActorLocation();
	FVector Eye = Mid, At = Mid;
	float Fov = 90.f;
	const DeadIronSim::CabSeat* Seat = T->Seat();
	const FVector Driver = Seat && T->Sim() ? T->GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(Seat->Eye - T->Sim()->Kit().Com)) : Mid + Up * 120.0;
	switch (V)
	{
	case 0: Eye = Driver; At = Eye + Nose * 100.0 - Up * 12.0; break;                                         // her driver's eye
	case 1: Eye = Mid - Nose * 900.0 + Up * 330.0; At = Mid + Nose * 200.0 + Up * 60.0; break;                // the chase view
	case 2: Eye = Driver - Nose * 330.0 + Side * 130.0 + Up * 70.0; At = Driver; Fov = 70.f; break;           // her back window, from over the bed
	case 3: Eye = Driver + Nose * 330.0 + Side * 190.0 + Up * 20.0; At = Driver + Nose * 90.0 - Up * 50.0; Fov = 60.f; break;   // her bonnet and windscreen
	case 5: Eye = Driver - Side * 260.0 + Nose * 60.0 + Up * 10.0; At = Driver; Fov = 60.f; break;                // her side window, from outside
	case 6:   // her smoke by torchlight, from a few steps off
	{
		const UDIExhaustComponent* Ex = T->FindComponentByClass<UDIExhaustComponent>();
		const FVector Mouth = Ex && !Ex->StackMouth().IsZero() ? Ex->StackMouth() : Driver + Up * 130.0;
		Eye = Mouth + Side * (((Mouth - Mid) | Side) >= 0.0 ? 350.0 : -350.0) - Nose * 120.0 + Up * 40.0;
		At = Mouth + Up * 50.0;
		Fov = 75.f;
		break;
	}
	default: Eye = Mid + Nose * 420.0 + Side * 130.0; At = Eye + Nose * 160.0 - Up * 130.0; Fov = 60.f; break; // the ground in her headlamps
	}
	Camera->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Camera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
	Camera->GetCameraComponent()->SetFieldOfView(Fov);
	Camera->AttachToActor(T, FAttachmentTransformRules::KeepWorldTransform);
	if (!Torch)
	{
		Torch = NewObject<USpotLightComponent>(Camera, TEXT("Torch"));
		Torch->SetupAttachment(Camera->GetRootComponent());
		Torch->SetRelativeLocation(FVector(20.0, -25.0, -20.0));
		DILightProfiles::Apply(Torch, FName(TEXT("torch")), 400.0, true);
		Torch->RegisterComponent();
	}
	Torch->SetVisibility(V == 6);
}

bool ADIRainDrive::ShowAll(const FString& Phase, float DeltaSeconds, int32 Every)
{
	static const TCHAR* Names[Views] = {TEXT("cab"), TEXT("chase"), TEXT("window"), TEXT("bonnet"), TEXT("ground"), TEXT("side"), TEXT("smoke")};
	const ADITruck* T = Truck.Get();
	if (View < 0 || Age - ViewAt > 2.4)
	{
		if (View >= 0)
		{
			UE_LOG(LogDeadIron, Display, TEXT("DI RAIN DRIVE: %s %s: %.2f ms a frame (%.0f fps), GPU %.2f ms, at %.1f m/s, %.0f rpm"), *Phase, Names[View],
				1000.0 * FrameTime / FMath::Max(Frames, 1), Frames / FMath::Max(FrameTime, 1e-6), GpuTime / FMath::Max(Frames, 1), T->ShownSnap().Vel.Size() / 100.0, T->ShownSnap().Rpm);
		}
		// (Tried settings: the cab, from behind, her bonnet and her smoke only.)
		do ++View; while (View < Views && Every > 1 && View != 0 && View != 1 && View != 3 && View != 6);
		if (View >= Views) return true;
		ViewAt = Age;
		bShot = false;
		Frames = 0;
		FrameTime = GpuTime = 0.0;
		Look(View);
		return false;
	}
	const double In = Age - ViewAt;
	if (In > 0.6 && In < 1.9)
	{
		++Frames;
		FrameTime += DeltaSeconds;
		GpuTime += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	}
	if (In > 2.0 && !bShot)
	{
		bShot = true;
		FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s/%s_%s.png"), *Folder, *Phase, Names[View]), false, false);
	}
	return false;
}

void ADIRainDrive::SetTry(int32 I)
{
	FString Name, Value;
	Tries[I].Split(TEXT("="), &Name, &Value);
	const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(*Name);
	TryWas = V ? V->GetString() : FString();
	GetWorld()->GetFirstPlayerController()->ConsoleCommand(Name + TEXT(" ") + Value);
	UE_LOG(LogDeadIron, Display, TEXT("DI RAIN DRIVE: try%d: %s %s (was %s)"), I, *Name, *Value, V ? *TryWas : TEXT("no such variable"));
}

void ADIRainDrive::EndTry(int32 I)
{
	FString Name, Value;
	Tries[I].Split(TEXT("="), &Name, &Value);
	GetWorld()->GetFirstPlayerController()->ConsoleCommand(Name + TEXT(" ") + TryWas);
}

void ADIRainDrive::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	ADITruck* T = Truck.Get();
	const double In = Age - StepAt;
	if (Step < 1000 && (Age > 400.0 || (Step > 0 && !T)))
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI RAIN DRIVE: stuck at step %d"), Step);
		Quit();
		return;
	}
	switch (Step)
	{
	case 0:
		if (In < 10.0 || !Me || !Trucks) return;
		for (; Tried < 72 && !Truck.IsValid(); ++Tried)
		{
			const int32 R = Tried / 12, I = Tried % 12;
			const float Yaw = I * 30.f;
			const FVector At = Me->GetActorLocation() + FRotator(0.f, Yaw + 90.f, 0.f).Vector() * (2500.f + R * 800.f);
			if (!Trucks->ClearFor(Kind, At, Yaw)) continue;
			Truck = Trucks->Spawn(Kind, At + FVector(0, 0, 50.f), Yaw);
		}
		if (!Truck.IsValid())
		{
			UE_LOG(LogDeadIron, Error, TEXT("DI RAIN DRIVE: nowhere clear for her"));
			Quit();
			return;
		}
		Next();
		return;
	case 1:
		if (In < 2.0 || !T->SimState()) return;
		if (FParse::Param(FCommandLine::Get(), TEXT("DIStormBench")))
		{
			ADIWeather* Wx = ADIWeather::Get(W);
			if (!Wx) return;
			Wx->SetSource(0);
			Wx->SetDateTime(2026, 250, 1.0);
			Wx->SetTimeScale(0.f);
			Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Heavy, 6.0, true);
		}
		Controls = FDITruckControls();
		Controls.bMaster = Controls.bStarter = Controls.bHandbrake = true;
		Controls.bLights = Controls.bCabLight = Controls.bWipers = true;
		T->HostSetControls(Controls);
		Look(1);
		Next();
		return;
	case 2:
		if (T->SimState()->Engine.Running && Controls.bStarter)
		{
			Controls.bStarter = false;
			T->HostSetControls(Controls);
		}
		if (In < 18.0) return;   // (the rain's cover picture, the wet on her glass, shaders)
		Next();
		return;
	case 3:
		if (FParse::Param(FCommandLine::Get(), TEXT("DIStormBench")))
		{
			Controls.bHandbrake = false;
			Controls.bFourWD = true;
			Controls.Range = Controls.Gear = 1;
			Controls.Throttle = 1.f;
			T->HostSetControls(Controls);
			StormFrames.Reserve(512 * 1024);
			DIRideTiming::bActive = true;
			FWorldDelegates::OnWorldTickStart.AddWeakLambda(this, [this](UWorld* World, ELevelTick, float)
			{
				if (World != GetWorld()) return;
				if (StormEnd > StormStart) StormTick = (StormEnd - StormStart) * 1000.;
				StormStart = FPlatformTime::Seconds();
				DIRideTiming::Previous = DIRideTiming::Current;
				DIRideTiming::Current = {};
			});
			FWorldDelegates::OnWorldTickEnd.AddWeakLambda(this, [this](UWorld* World, ELevelTick, float)
			{
				if (World == GetWorld()) StormEnd = FPlatformTime::Seconds();
			});
			FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddWeakLambda(this, [this]() { StormGCStart = FPlatformTime::Seconds(); });
			FCoreUObjectDelegates::GetPostGarbageCollect().AddWeakLambda(this, [this]()
			{
				if (StormGCStart > 0.) StormGCms += 1000. * (FPlatformTime::Seconds() - StormGCStart);
				StormGCStart = 0.;
			});
			StormFrames = TEXT("s,ms,gpu,game,render,rhi,speed,rain,thunder,strikes,flash,day,hour,gc,view,world,rut,cover,tracks,foliage\n");
			Next();
			return;
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("DIRainDriveShow")))
		{
			PC->ConsoleCommand(TEXT("r.DynamicRes.OperationMode 2"));
			View = 0;
		}
		else if (!ShowAll(TEXT("rest"), DeltaSeconds)) return;
		if (FParse::Param(FCommandLine::Get(), TEXT("DIRainDriveRest")))   // (the settings tried parked)
		{
			Step = 5;
			StepAt = Age;
			View = -1;
			return;
		}
		Controls.bHandbrake = false;
		Controls.bFourWD = true;
		Controls.Range = 1;
		Controls.Gear = 1;
		Controls.Throttle = 1.f;
		T->HostSetControls(Controls);
		Look(1);
		Next();
		return;
	case 4:
	{
		// Into second, then round in a wide circle so she stays near.
		const int8 Want = In > 5.0 ? 2 : 1;   // (second holds on wet grass; in fourth she stalled)
		if (Want != Controls.Gear || (In > 4.0 && Controls.Steer == 0.f))
		{
			Controls.Gear = Want;
			Controls.Steer = In > 4.0 ? 0.3f : 0.f;
			T->HostSetControls(Controls);
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("DIStormBench")))
		{
			ADIWeather* Wx = ADIWeather::Get(W);
			ADISky* Sky = Wx ? Wx->GetSky() : nullptr;
			if (!Sky) { Quit(); return; }
			const bool Shots = FParse::Param(FCommandLine::Get(), TEXT("DIStormShots"));
			const int32 V = (In < (Shots ? 17. : 24.) || (Shots && In > 22.)) ? 1 : 0;
#if CPUPROFILERTRACE_ENABLED
			TRACE_CPUPROFILER_EVENT_SCOPE_TEXT(*FString::Printf(TEXT("StormView_%d_%.4f"), V, In));
#endif
			Look(V);
			const bool Regular = Frames < 24 && In > 1. + Frames * 0.85;
			const bool Strike = In > 23. && Frames >= 24 && Frames < 28 && (Frames > 24 || Sky->IsFlashVisible());
			if (Shots && (Regular || Strike))
			{
				FScreenshotRequest::RequestScreenshot(Folder / FString::Printf(TEXT("storm_%02d.png"),Frames++),false,false);
			}
			const auto& Costs = DIRideTiming::Previous;
			StormFrames += FString::Printf(TEXT("%.4f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%.0f,%.3f,%.4f,%.3f,%d,%.3f,%.3f,%.3f,%.3f,%.3f\n"),
				double(In), FApp::GetDeltaTime()*1000., FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)),
				FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime),
				FPlatformTime::ToMilliseconds(GRHIThreadTime), T->ShownSnap().Vel.Size()/100., Wx->GetSkyWeather().Rain,
				double(Sky->Now().Thunder), Sky->StrikeCount(), double(Sky->IsFlashVisible()), Wx->GetDayLight(), Wx->ClockHour(), StormGCms, V, StormTick, Costs.Rut, Costs.Cover, Costs.Tracks, Costs.Visual + Costs.Build + Costs.Retire);
			StormGCms = 0.;
			if (Shots ? (In < 47. && Frames < 28) : In < 48.) return;
			DIRideTiming::bActive = false;
			FWorldDelegates::OnWorldTickStart.RemoveAll(this);
			FWorldDelegates::OnWorldTickEnd.RemoveAll(this);
			FCoreUObjectDelegates::GetPreGarbageCollectDelegate().RemoveAll(this);
			FCoreUObjectDelegates::GetPostGarbageCollect().RemoveAll(this);
			FFileHelper::SaveStringToFile(StormFrames, *(Folder / TEXT("storm.csv")));
			int32 X=0,Y=0;
			PC->GetViewportSize(X,Y);
			const FDISettings& S = FDISettings::Get();
			FString Info = FString::Printf(TEXT("%dx%d Epic=%d mode=%d distance=%.1f\n"),X,Y,S.Quality,S.UpscaleMode,S.DrawDistance);
			for (const TCHAR* Key : {TEXT("r.ScreenPercentage"),TEXT("r.NGX.DLSS.Enable"),TEXT("r.DynamicRes.OperationMode"),TEXT("r.Streamline.DLSSG.Enable"),TEXT("sg.ShadowQuality"),TEXT("sg.GlobalIlluminationQuality"),TEXT("sg.EffectsQuality"),TEXT("sg.FoliageQuality"),TEXT("sg.ReflectionQuality"),TEXT("r.NGX.DLSS.DenoiserMode"),TEXT("r.VRS.EnableSoftware"),TEXT("r.NGX.Enable"),TEXT("r.TemporalAA.Upscaler"),TEXT("r.MegaLights.AsyncCompute.Volume"),TEXT("r.MegaLights.AsyncCompute.GenerateSamples"),TEXT("r.MegaLights.LightPowerDelta.AsyncCompute"),TEXT("r.RDG.AsyncCompute"),TEXT("r.Lumen.Reflections.TraceCompaction.GroupSizeInTraceTiles")})
				if (IConsoleVariable* Cv = IConsoleManager::Get().FindConsoleVariable(Key)) Info += FString(Key)+TEXT("=")+Cv->GetString()+TEXT("\n");
			TInlineComponentArray<USpotLightComponent*> Lights(T);
			for (auto* L : Lights) if (L->IsVisible()) Info += L->GetName()+TEXT(" ")+L->GetForwardVector().ToString()+TEXT("\n");
			FFileHelper::SaveStringToFile(Info, *(Folder / TEXT("settings.txt")));
			Quit();
			return;
		}
		if (In < 14.0) return;
		Next();
		return;
	}
	case 5:
		if (static bool bLoads = FParse::Param(FCommandLine::Get(), TEXT("DIRainDriveLoads")); bLoads)
		{
			bLoads = false;
			FCoreDelegates::OnSyncLoadPackage.AddLambda([](const FString& Name) {
				static TMap<FString, int32> Seen;
				const int32 N = ++Seen.FindOrAdd(Name);
				if (N == 1) FDebug::DumpStackTraceToLog(*FString::Printf(TEXT("DI RAIN DRIVE: loading %s"), *Name), ELogVerbosity::Display);
				if (N % 1000 == 0) { UE_LOG(LogDeadIron, Display, TEXT("DI RAIN DRIVE: loaded %d times: %s"), N, *Name); }
			});
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("DIRainDriveShow")))
		{
			// (-DIRainDriveFor=<seconds a view>, a minute if not said.)
			float For = 60.f;
			FParse::Value(FCommandLine::Get(), TEXT("DIRainDriveFor="), For);
			if (In > 2.0 * For + 1.0)
			{
				// (-DIRainDriveTimesOnly: no pictures after.)
				if (FParse::Param(FCommandLine::Get(), TEXT("DIRainDriveTimesOnly"))) { Quit(); return; }
				// (Timed: now 24 pictures a view, four a second, for what moves,
				// then the cab 48 times more with each effect in its own colour (di.Rain.Tag).)
				// (Saving them costs frames, so never while timing.)
				const int32 Shot = Watched < 0 ? 0 : Watched;
				if (Shot >= 96) { if (Age > ViewAt + 1.0) Quit(); return; }
				if (Watched < 0 || (Shot == 24 && View != 1) || (Shot == 48 && View != 0))
				{
					View = Shot == 24 ? 1 : 0;
					Look(View);
					if (Shot == 48) GetWorld()->GetFirstPlayerController()->ConsoleCommand(TEXT("di.Rain.Tag 1"));
					Watched = Shot;
					ViewAt = Age + 1.0;
				}
				if (Age < ViewAt) return;
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s/show_%s_%02d.png"), *Folder, Shot >= 48 ? TEXT("tag") : View == 0 ? TEXT("cab") : TEXT("chase"), Shot >= 48 ? Shot - 48 : Shot % 24), false, false);
				++Watched;
				ViewAt = Age + 0.25;
				return;
			}
			const int32 Want = In < For ? 0 : 1;
			if (View != Want || Frames == 0)
			{
				if (View != Want) Look(Want);
				View = Want;
				ViewAt = Age;
				FrameTime = GpuTime = GameTime = RenderTime = RhiTime = 0.0;
				Worst = 0.f;
				Frames = 1;
				return;
			}
			if (Age - ViewAt < 1.0) return;   // (the view's first second settles)
			++Frames;
			FrameTime += DeltaSeconds;
			Worst = FMath::Max(Worst, DeltaSeconds);
			GameTime += FPlatformTime::ToMilliseconds(GGameThreadTime);
			RenderTime += FPlatformTime::ToMilliseconds(GRenderThreadTime);
			RhiTime += FPlatformTime::ToMilliseconds(GRHIThreadTime);
			GpuTime += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
			if (Age - ViewAt > 11.0)
			{
				FDynamicResolutionStateInfos Res;
				GEngine->GetDynamicResolutionCurrentStateInfos(Res);
				const float Share = Res.ResolutionFractionApproximations[GDynamicPrimaryResolutionFraction];
				UE_LOG(LogDeadIron, Display, TEXT("DI RAIN DRIVE: show %s: %.2f ms a frame (%.0f fps), worst %.1f ms, GPU %.2f ms, game %.2f, render %.2f, RHI %.2f, drawn at %.0f%%, at %.1f m/s, to %.1f s"), Want == 0 ? TEXT("cab") : TEXT("chase"),
					1000.0 * FrameTime / (Frames - 1), (Frames - 1) / FMath::Max(FrameTime, 1e-6), Worst * 1000.f, GpuTime / (Frames - 1), GameTime / (Frames - 1), RenderTime / (Frames - 1), RhiTime / (Frames - 1), Share * 100.f, T->ShownSnap().Vel.Size() / 100.0, FPlatformTime::Seconds() - GStartTime);
				ViewAt = Age - 1.0;
				FrameTime = GpuTime = GameTime = RenderTime = RhiTime = 0.0;
				Worst = 0.f;
				Frames = 1;
			}
			return;
		}
		if (Watched < 0 && !bTrying && !ShowAll(TEXT("speed"), DeltaSeconds)) return;
		if (FParse::Param(FCommandLine::Get(), TEXT("DIRainDriveWatch")))
		{
			if (Watched < 0)
			{
				Look(0);
				Watched = 0;
				ViewAt = Age + 1.0;
				return;
			}
			if (Watched < 60)
			{
				if (Age < ViewAt) return;
				const FString Which = Watching < 0 ? FString() : FString::FromInt(Watching);
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s/watch%s_%02d.png"), *Folder, *Which, Watched++), false, false);
				ViewAt = Age + 0.25;
				return;
			}
			if (Age < ViewAt + 0.5) return;
			if (Watching >= 0) EndTry(Watching);
			if (++Watching < Tries.Num())
			{
				SetTry(Watching);
				Watched = 0;
				ViewAt = Age + 2.0;
				return;
			}
		}
		else
		{
			if (bTrying)
			{
				if (!ShowAll(FString::Printf(TEXT("try%d"), TryAt), DeltaSeconds, 2)) return;
				EndTry(TryAt++);
			}
			if (TryAt < Tries.Num())
			{
				SetTry(TryAt);
				bTrying = true;
				View = -1;
				return;
			}
		}
		Controls.Throttle = 0.f;
		Controls.Brake = 1.f;
		Controls.Gear = 0;
		Controls.Steer = 0.f;
		T->HostSetControls(Controls);
		Next();
		return;
	case 6:
		if (In < 7.0) return;
		Next();
		return;
	case 7:
		if (!ShowAll(TEXT("stopped"), DeltaSeconds)) return;
		Next();
		return;
	case 8:
		// What the cab view's frame went on, pass by pass (the log).
		Look(0);
		if (In < 2.0) return;
		if (!bShot || View != 99)
		{
			bShot = true;
			View = 99;
			PC->ConsoleCommand(TEXT("ProfileGPU"));
		}
		if (In > 6.0) Quit();
		return;
	default:
		return;
	}
}
