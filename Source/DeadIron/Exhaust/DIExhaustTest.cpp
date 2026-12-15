#include "Exhaust/DIExhaustTest.h"

#include "Camera/CameraActor.h"
#include "DeadIron.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Exhaust/DIExhaustComponent.h"
#include "Fix/DIFixComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "GameFramework/Pawn.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

namespace DIExhaustTestDetail
{
double Luma(const DeadIronExhaust::Rgb& C) { return 0.2126 * C.R + 0.7152 * C.G + 0.0722 * C.B; }

DeadIronExhaust::ExhaustIn Base()
{
	DeadIronExhaust::ExhaustIn I;
	I.Running = true;
	I.Rpm = 1200;
	I.IdleRpm = 600;
	I.MaxRpm = 2500;
	I.Rack = 0.3;
	I.Coolant = 85;
	I.Air = 10;
	I.Size = 1;
	I.Mass = 7000;
	I.Year = 1975;
	I.Thermostat = 88;
	I.BoilAt = 106;
	return I;
}
} // namespace DIExhaustTestDetail

bool ADIExhaustTest::IsAsked() { return FParse::Param(FCommandLine::Get(), TEXT("DIExhaustTest")); }

ADIExhaustTest::ADIExhaustTest()
{
	PrimaryActorTick.bCanEverTick = true;
	using namespace DIExhaustTestDetail;
	FCase Black{TEXT("black"), Base()};
	Black.In.Year = 1960;
	Black.In.Mass = 20000;
	Black.In.Size = 1.4;
	Black.In.Rpm = 1500;
	Black.In.Rack = 0.9;
	Black.In.Black = 0.6;
	Black.In.White = 0.05;
	FCase Grey{TEXT("grey"), Base()};
	Grey.In.Year = 1990;
	Grey.In.Mass = 2000;
	Grey.In.Size = 0.6;
	Grey.In.Rpm = 800;
	Grey.In.Rack = 0.2;
	Grey.In.White = 0.5;
	Grey.In.Coolant = 8;
	Grey.In.Air = 6;
	FCase Blue{TEXT("blue"), Base()};
	Blue.In.Rpm = 1500;
	Blue.In.White = 0.1;
	Blue.In.Black = 0.05;
	Blue.In.Oil = 0.7;
	FCase Hot{TEXT("hot"), Base()};
	Hot.In.Coolant = 110;
	Hot.In.Rack = 0.5;
	Hot.In.Black = 0.1;
	// Close by her pipe (the person: "a close shot from beside the pipe at idle, revving, and driving"):
	// warm idle (near clear), revving under load, and driving (the air streaming past her stack).
	FCase Idle{TEXT("idle"), Base()};
	Idle.In.Rpm = 600;
	Idle.In.Rack = 0.05;
	Idle.bClose = true;
	FCase Rev{TEXT("revving"), Base()};
	Rev.In.Rpm = 2300;
	Rev.In.Rack = 0.85;
	Rev.In.Black = 0.35;
	Rev.bClose = true;
	FCase Drive = Rev;
	Drive.Name = TEXT("driving");
	Drive.In.Rpm = 1700;
	Drive.In.Rack = 0.6;
	Drive.In.Black = 0.15;
	Cases = {Black, Grey, Blue, Hot, Idle, Rev, Drive};
}

void ADIExhaustTest::Pass(const FString& Step) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Step); }

void ADIExhaustTest::Fail(const FString& Step, const FString& Why)
{
	bAllOk = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Step, *Why);
}

void ADIExhaustTest::Quit()
{
	bDone = true;
	if (bAllOk) Pass(TEXT("exhaust"));
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED exhaust: see the lines above")); }
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

bool ADIExhaustTest::FindTruck()
{
	// Her own Ranger stood out in the open in front of the player (the estate's start has no truck parked).
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Me = PC ? PC->GetPawn() : nullptr;
	if (!Own.IsValid() && Me)
		if (UDITruckSubsystem* S = UDITruckSubsystem::Get(this))
		{
			const FVector Fwd = Me->GetActorForwardVector().GetSafeNormal2D();
			for (float Out : {1500.f, 2500.f, 4000.f, 6000.f})
			{
				const FVector At = Me->GetActorLocation() + Fwd * Out;
				if (!S->ClearFor(TEXT("ranger"), At, float(Fwd.Rotation().Yaw + 90.0))) continue;
				Own = S->Spawn(TEXT("ranger"), At + FVector(0, 0, 50.f), float(Fwd.Rotation().Yaw + 90.0));
				if (Own.IsValid()) break;
			}
			if (!Own.IsValid()) Own = S->Spawn(TEXT("ranger"), Me->GetActorLocation() + Fwd * 1500.f + FVector(0, 0, 100.f), float(Fwd.Rotation().Yaw + 90.0));
			if (Own.IsValid()) { UE_LOG(LogDeadIron, Display, TEXT("exhaust test: stood a Ranger at %s"), *Own->GetActorLocation().ToString()); }
		}
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
	{
		if (Own.IsValid() && (*It != Own.Get() || Own->GetGameTimeSinceCreation() < 2.f)) continue; // (settled on her wheels first)
		UDIExhaustComponent* E = It->FindComponentByClass<UDIExhaustComponent>();
		UDIFixComponent* F = It->FindComponentByClass<UDIFixComponent>();
		if (!E || !F || !F->KindFix()) continue;
		Truck = *It;
		Exhaust = E;
		const FVector Stack = F->ExhaustAt();
		StackAt = Stack;
		SideDir = It->GetActorRightVector();
		AheadDir = It->GetActorForwardVector();
		PlaceCamera(false);
		UE_LOG(LogDeadIron, Display, TEXT("exhaust test: %s (%s), stack at %s"), *It->GetName(), *It->Kind.ToString(), *Stack.ToString());
		return true;
	}
	return false;
}

void ADIExhaustTest::PlaceCamera(bool bClose)
{
	// Far: 8 m off her side, a little below the stack, looking up at the plume. Close: 2.5 m off her
	// side, level with the pipe, looking a little above it.
	const FVector Eye = bClose ? StackAt + SideDir * 250.f + FVector(0, 0, 20.f) : StackAt + SideDir * 800.f + FVector(0, 0, -120.f);
	const FVector Look = bClose ? StackAt + FVector(0, 0, 70.f) : StackAt + FVector(0, 0, 150.f);
	if (!Camera)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Eye, (Look - Eye).Rotation(), P);
	}
	else
	{
		Camera->SetActorLocationAndRotation(Eye, (Look - Eye).Rotation());
	}
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		if (Camera) PC->SetViewTargetWithBlend(Camera, 0.f);
}

double ADIExhaustTest::Mean(const TArray<float>& T)
{
	if (T.Num() == 0) return 0;
	double S = 0;
	for (float V : T) S += V;
	return S / T.Num();
}

double ADIExhaustTest::Worst(TArray<float> T)
{
	if (T.Num() == 0) return 0;
	T.Sort();
	// The worst 1% (one bad frame from a shader compiling doesn't fail it).
	return T[FMath::Clamp(int32(T.Num() * 0.99), 0, T.Num() - 1)];
}

void ADIExhaustTest::Judge(const FCase& C)
{
	using namespace DIExhaustTestDetail;
	const UDIExhaustComponent* E = Exhaust.Get();
	if (!E) return;
	const DeadIronExhaust::ExhaustLook& L = E->LookNow();
	const FString Step = TEXT("exhaust:") + C.Name;
	UE_LOG(LogDeadIron, Display, TEXT("exhaust test: %s colour %.3f %.3f %.3f opacity %.2f, %d puffs, %d fog volumes, haze %.2f, steam %.2f, %.2f ms a frame"),
		*C.Name, L.Colour.R, L.Colour.G, L.Colour.B, L.Opacity, MostPuffs, MostFog, MostHaze, L.Steam, Mean(Times) * 1000.0);
	const double Y = Luma(L.Colour);
	if (C.bClose)
	{
		// Near clear at warm idle; under load and driving a real plume, thicker than idle's.
		if (C.Name == TEXT("idle") && L.Opacity > 0.3) return Fail(Step, FString::Printf(TEXT("not near clear at warm idle (opacity %.2f)"), L.Opacity));
		if (C.Name != TEXT("idle") && (MostPuffs < 10 || L.Opacity < 0.15)) return Fail(Step, FString::Printf(TEXT("%d puffs, opacity %.2f"), MostPuffs, L.Opacity));
		Pass(Step);
		return;
	}
	if (MostPuffs < 10) return Fail(Step, FString::Printf(TEXT("only %d puffs"), MostPuffs));
	// (The fog volumes are only the stand-in's: di.ExhaustFog.)
	if (MostFog < 1 && !E->DrawnByNiagara()) return Fail(Step, TEXT("no fog volumes lit in (no Local Fog Volume component, or the plume too thin)"));
	if (C.Name == TEXT("black") && (Y > 0.08 || L.Opacity < 0.5)) return Fail(Step, FString::Printf(TEXT("not black enough (luma %.3f, opacity %.2f)"), Y, L.Opacity));
	if (C.Name == TEXT("grey") && (Y < 0.25 || FMath::Abs(L.Colour.B - L.Colour.R) > 0.06)) return Fail(Step, FString::Printf(TEXT("not a pale grey (luma %.3f)"), Y));
	if (C.Name == TEXT("blue") && L.Colour.B < L.Colour.R * 1.3) return Fail(Step, TEXT("not bluish"));
	if (C.Name == TEXT("hot") && (MostHaze < 0.3 || L.Steam < 0.2)) return Fail(Step, FString::Printf(TEXT("haze %.2f, steam %.2f"), MostHaze, L.Steam));
	Pass(Step);
}

void ADIExhaustTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	if (Age > Timeout)
	{
		Fail(TEXT("exhaust"), TEXT("timed out"));
		return Quit();
	}
	if (!Truck.IsValid())
	{
		if (Age > 3.0 && FindTruck())
		{
			// Her puffs must be drawn with their own material (never the engine's checker-board).
			if (Exhaust->PuffsDrawn())
			{
				Pass(TEXT("exhaust:material"));
				// Drawn by the Niagara GPU system, not its stand-in (the instanced sprites and panes).
				if (Exhaust->DrawnByNiagara()) Pass(TEXT("exhaust:niagara"));
				else Fail(TEXT("exhaust:niagara"), TEXT("no NS_DIExhaust (run Tools/ue_build_exhaust.py): drawn by the instanced stand-in"));
			}
			else if (Age > 30.0) Fail(TEXT("exhaust:material"), TEXT("M_DIExhaustSmoke is ") + Exhaust->PuffProblem());
			else
			{
				Truck = nullptr; // (editor: its shaders may still be compiling; look again)
				return;
			}
			Case = 0;
			CaseAt = Age;
			Exhaust->SetPreview(true, Cases[0].In);
		}
		else if (Age > 60.0)
		{
			Fail(TEXT("exhaust"), TEXT("no truck with an exhaust in this level"));
			Quit();
		}
		return;
	}
	UDIExhaustComponent* E = Exhaust.Get();
	if (!E) return;
	const double In = Age - CaseAt;
	if (Case < Cases.Num())
	{
		if (In > Settle)
		{
			Times.Add(DeltaSeconds);
			MostPuffs = FMath::Max(MostPuffs, E->PuffsShown());
			MostFog = FMath::Max(MostFog, E->FogVolumesShown());
			MostHaze = FMath::Max(MostHaze, E->HazeShown());
		}
		if (!bShot && In > Each - 1.0)
		{
			bShot = true;
			FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / FString::Printf(TEXT("exhaust_%s.png"), *Cases[Case].Name), false, false);
		}
		if (In < Each) return;
		Judge(Cases[Case]);
		Times.Reset();
		MostPuffs = MostFog = 0;
		MostHaze = 0.f;
		bShot = false;
		CaseAt = Age;
		if (++Case < Cases.Num())
		{
			E->SetPreview(true, Cases[Case].In);
			E->SetPreviewWind(Cases[Case].bClose && Cases[Case].Name == TEXT("driving"), -AheadDir * 8.0); // (30 km/h)
			PlaceCamera(Cases[Case].bClose);
			return;
		}
		E->SetPreviewWind(false);
		PlaceCamera(false);
		// The cost: uncapped, none at all and then black smoke, a few seconds each.
		// (VSync off too, as the water's check does: with it on a frame waits for the screen and every
		// frame reads as 60 fps, whatever the smoke costs.)
		GEngine->Exec(GetWorld(), TEXT("r.VSync 0"));
		GEngine->Exec(GetWorld(), TEXT("t.MaxFPS 0"));
		DeadIronExhaust::ExhaustIn Off = DIExhaustTestDetail::Base();
		Off.Running = false;
		Off.Rpm = 0;
		Off.Coolant = 20;
		E->SetPreview(true, Off);
		PerfStage = 0;
		return;
	}
	// ---- perf ----
	if (In > Settle) Times.Add(DeltaSeconds);
	if (In < Each) return;
	if (PerfStage == 0)
	{
		OffMs = Mean(Times) * 1000.0;
		Times.Reset();
		CaseAt = Age;
		PerfStage = 1;
		E->SetPreview(true, Cases[0].In);
		return;
	}
	OnMs = Mean(Times) * 1000.0;
	OnWorst = Worst(Times) * 1000.0;
	E->SetPreview(false);
	const double Cost = OnMs - OffMs;
	UE_LOG(LogDeadIron, Display, TEXT("exhaust test: perf %.2f ms a frame without smoke, %.2f ms with (worst 1%% %.2f ms): costs %.2f ms, %.0f fps"),
		OffMs, OnMs, OnWorst, Cost, OnMs > 0 ? 1000.0 / OnMs : 0.0);
	// Under 58 fps fails (as the mud's check: a frame held to the screen's 60 reads 59.x, and that is not
	// the smoke). The smoke's own cost is judged against the same view with none.
	if (OnMs > 1000.0 / MinFps)
		Fail(TEXT("exhaust:perf"), FString::Printf(TEXT("%.1f fps with the smoke (%.1f without, the smoke costs %.2f ms)"), 1000.0 / OnMs, OffMs > 0 ? 1000.0 / OffMs : 0.0, Cost));
	else if (Cost > MaxCostMs) Fail(TEXT("exhaust:perf"), FString::Printf(TEXT("the smoke costs %.2f ms a frame"), Cost));
	else Pass(FString::Printf(TEXT("exhaust:perf %.0f fps"), 1000.0 / OnMs));
	Quit();
}

void UDIExhaustSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!ADIExhaustTest::IsAsked() || InWorld.GetNetMode() == NM_Client) return;
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	InWorld.SpawnActor<ADIExhaustTest>(ADIExhaustTest::StaticClass(), FTransform::Identity, P);
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: exhaust on %s"), *InWorld.GetMapName());
}

bool UDIExhaustSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
