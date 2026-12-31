#include "Game/DIPlayTest.h"
#include "Misc/FileHelper.h"
#include "RenderTimer.h"
#include "RHI.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/MiscTrace.h"
#include "Game/DITitlePawn.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Map/DIEstate.h"
#include "Sim/Vehicle/SimJson.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "UI/DILoadingScreen.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Weather/DIWeather.h"

bool ADIPlayTest::IsAsked() { return FParse::Param(FCommandLine::Get(), TEXT("DIPlayTest")); }

ADIPlayTest::ADIPlayTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	// (The sweep times the game paused: it goes on timing.)
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bMotionRun = FParse::Value(FCommandLine::Get(), TEXT("DIMotionVehicle="), MotionVehicle);
	if (!bMotionRun) MotionVehicle = TEXT("ranger");
	bSweep = FParse::Param(FCommandLine::Get(), TEXT("DIPlaySweep"));
	bSpawnsOnly = bSweep && FParse::Param(FCommandLine::Get(), TEXT("DIPerfSpawnsOnly"));
}

void ADIPlayTest::Pass(const FString& Step) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Step); }

void ADIPlayTest::Fail(const FString& Step, const FString& Why)
{
	bAllOk = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Step, *Why);
}

void ADIPlayTest::Quit()
{
	if (Stage == EStage::Done) return;
	Sweep.Abort();
	if (ADITruck* S = Spawned.Get()) S->Destroy();
	if (!Part.IsEmpty()) EndPart();
	Stage = EStage::Done;
	if (bAllOk) Pass(TEXT("play"));
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED play: see the lines above")); }
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIPlayTest::Go(EStage Next)
{
	Stage = Next;
	StageAt = Age;
}

void ADIPlayTest::BeginPart(const FString& Name)
{
	if (!Part.IsEmpty()) EndPart();
	Part = Name;
	PartAt = Age;
	WindowAt = Age;
	WindowMs = 0;
	WindowFrames = 0;
	FrameMs.Reset();
	FrameAt.Reset();
	WindowThreads.Reset();
	PartThreads.Reset();
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST play: %s begins"), *Part);
	// (An Insights region per part: Tools/perf_sweep.ps1 -Trace exports each one's timers.)
	TRACE_BEGIN_REGION(*(TEXT("play:") + Part));
}

void ADIPlayTest::Measure(float DeltaSeconds)
{
	if (Part.IsEmpty()) return;
	const float Ms = FApp::GetDeltaTime() * 1000.f;
	const double In = Age - PartAt;
	if (In >= Settle)
	{
		FrameMs.Add(Ms);
		FrameAt.Add(In);
        if (bMotionRun)
        if (auto* Controller = GetWorld()->GetFirstPlayerController())
        {
            FVector Eye; FRotator View;
            Controller->GetPlayerViewPoint(Eye, View);
            const auto* SimState = Truck.IsValid() ? Truck->SimState() : nullptr;
            Samples += FString::Printf(TEXT("%.5f,%.4f,%.1f,%.1f,%.1f,%.2f,%.2f,%.3f,%.2f,%.3f,%.3f,%.3f\n"), In, Ms, Eye.X, Eye.Y, Eye.Z, View.Yaw, View.Pitch, SimState ? SimState->Speed : 0., RouteMetres, FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
        }
		PartThreads.Add(Ms);
	}
	WindowMs += Ms;
	++WindowFrames;
	WindowThreads.Add(Ms);
	if (Age - WindowAt >= 10.0)
	{
		const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		const APawn* Me = PC ? PC->GetPawn() : nullptr;
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST play: %s %3.0f-%3.0f s: %.1f fps, frame %.1f ms, at %s; %s"),
			*Part, WindowAt - PartAt, Age - PartAt, 1000.0 * FMath::Max(1, WindowFrames) / FMath::Max(1.0, WindowMs),
			WindowMs / FMath::Max(1, WindowFrames), Me ? *Me->GetActorLocation().ToCompactString() : TEXT("?"), *WindowThreads.Text());
		WindowThreads.Reset();
		WindowAt = Age;
		WindowMs = 0;
		WindowFrames = 0;
	}
}

void ADIPlayTest::EndPart()
{
	const FString Step = TEXT("play:") + Part;
	const FString Name = Part;
    if (bMotionRun) FFileHelper::SaveStringToFile(Samples, *(FPaths::ProjectSavedDir() / (TEXT("Stress_") + Name + TEXT(".csv"))), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    Samples.Reset();
	TRACE_END_REGION(*Step);
	Part.Reset();
	if (FrameMs.Num() < 60)
	{
		Fail(Step, FString::Printf(TEXT("only %d frames timed"), FrameMs.Num()));
		return;
	}
	TArray<float> Sorted = FrameMs;
	Sorted.Sort();
	double Sum = 0.0;
	for (const float Ms : FrameMs) Sum += Ms;
	const int32 N = FrameMs.Num();
	const float Median = Sorted[N / 2];
	const float P99 = Sorted[FMath::Clamp(int32(N * 0.99f), 0, N - 1)];
	const float Worst = Sorted.Last();
	const double Fps = 1000.0 * N / FMath::Max(1.0, Sum);
	const double Span = FMath::Max(1.0, FrameAt.Last() - FrameAt[0]);
	// The hitches: frames well over this part's own run of frames.
	const float Over = FMath::Max(HitchMs, Median * HitchOverMedian);
	TArray<double> At;
	FString Times;
	for (int32 i = 0; i < N; i++)
	{
		if (FrameMs[i] <= Over) continue;
		At.Add(FrameAt[i]);
		if (At.Num() <= 12) Times += FString::Printf(TEXT("%s%.1f s (%.0f ms)"), Times.IsEmpty() ? TEXT("") : TEXT(", "), FrameAt[i], FrameMs[i]);
	}
	// A steady beat: the gaps between them nearly the same.
	double Beat = 0.0, Spread = 1.0;
	if (At.Num() >= 4)
	{
		TArray<double> Gaps;
		for (int32 i = 1; i < At.Num(); i++) Gaps.Add(At[i] - At[i - 1]);
		double G = 0.0;
		for (const double V : Gaps) G += V;
		Beat = G / Gaps.Num();
		double Var = 0.0;
		for (const double V : Gaps) Var += (V - Beat) * (V - Beat);
		Spread = Beat > 0.0 ? FMath::Sqrt(Var / Gaps.Num()) / Beat : 1.0;
	}
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST play: %s: %.1f fps average, median %.1f ms, 1%% low %.1f fps (%.1f ms), worst %.1f ms, %d hitches over %.0f ms in %.0f s%s%s, %d frames"),
		*Name, Fps, Median, 1000.f / FMath::Max(0.1f, P99), P99, Worst, At.Num(), Over, Span,
		At.Num() >= 4 ? *FString::Printf(TEXT(" (every %.1f s, spread %.0f%%)"), Beat, Spread * 100.0) : TEXT(""),
		Times.IsEmpty() ? TEXT("") : *(TEXT(": ") + Times), N);
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST play: %s threads: %s"), *Name, *PartThreads.Text());
	TArray<FString> Why;
	if (Worst > WorstMs) Why.Add(FString::Printf(TEXT("a %.0f ms frame"), Worst));
	if (1000.f / FMath::Max(0.1f, P99) < LowFps) Why.Add(FString::Printf(TEXT("1%% low %.1f fps"), 1000.f / P99));
	if (At.Num() > 1 && At.Num() > Span / HitchEvery) Why.Add(FString::Printf(TEXT("%d hitches in %.0f s"), At.Num(), Span));
	else if (At.Num() >= 4 && Spread < 0.35) Why.Add(FString::Printf(TEXT("a hitch every %.1f s"), Beat));
	if (Why.IsEmpty()) Pass(Step);
	else Fail(Step, FString::Join(Why, TEXT(", ")));
}

bool ADIPlayTest::FindRoute()
{
	// The estate's tracks and roads (features.json "ways", sim metres: x, z = Unreal X, Y / 100): the one passing
	// nearest the yard, from that point along its longer side, then on along whichever way starts or ends where
	// it stops, until there is about 2.5 km of it. (19 Dec, 0.20.2: driven off across country she was stuck in
	// 16 m and the drive streamed almost none of the estate in.)
	Route.Reset();
	const ADIEstate* Estate = ADIEstate::Find(this);
	if (!Estate) return false;
	DeadIronSim::Json J;
	std::string Err;
	const FString Path = Estate->DataDir() / TEXT("features.json");
	if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err)) return false;
	const DeadIronSim::Json* Ways = J.Get("ways");
	if (!Ways || !Ways->IsArray()) return false;
	TArray<TArray<FVector2D>> Lines;
	for (const DeadIronSim::Json& Way : Ways->A)
	{
		const DeadIronSim::Json* L = Way.Get("line");
		if (!L || L->Size() < 2) continue;
		TArray<FVector2D>& P = Lines.AddDefaulted_GetRef();
		for (const DeadIronSim::Json& Q : L->A) P.Add(FVector2D(Q.At(0), Q.At(1)));
	}
	const FVector2D Yard(3060.0, -1870.0);   // (Docs/Map.md)
	int32 Best = -1, BestAt = 0;
	double BestD = 300.0 * 300.0;
	for (int32 W = 0; W < Lines.Num(); ++W)
		for (int32 I = 0; I < Lines[W].Num(); ++I)
		{
			const double D = FVector2D::DistSquared(Lines[W][I], Yard);
			if (D < BestD) { BestD = D; Best = W; BestAt = I; }
		}
	if (Best < 0) return false;
	auto Length = [](const TArray<FVector2D>& P, int32 From, int32 Dir) {
		double M = 0;
		for (int32 I = From; I + Dir >= 0 && I + Dir < P.Num(); I += Dir) M += FVector2D::Distance(P[I], P[I + Dir]);
		return M;
	};
	TArray<FVector2D> Pts;
	TSet<int32> Used;
	int32 W = Best, I = BestAt, Dir = Length(Lines[W], I, +1) >= Length(Lines[W], I, -1) ? +1 : -1;
	double Metres = 0;
	while (Metres < 2500.0)
	{
		Used.Add(W);
		const TArray<FVector2D>& P = Lines[W];
		for (; I >= 0 && I < P.Num(); I += Dir)
		{
			if (Pts.Num()) Metres += FVector2D::Distance(Pts.Last(), P[I]);
			Pts.Add(P[I]);
		}
		// On along a way that starts or ends within 15 m of where this one stopped.
		const FVector2D End = Pts.Last();
		int32 Next = -1;
		for (int32 V = 0; V < Lines.Num() && Next < 0; ++V)
		{
			if (Used.Contains(V)) continue;
			if (FVector2D::Distance(Lines[V][0], End) < 15.0) { Next = V; I = 1; Dir = +1; }
			else if (FVector2D::Distance(Lines[V].Last(), End) < 15.0) { Next = V; I = Lines[V].Num() - 2; Dir = -1; }
		}
		if (Next < 0) break;
		W = Next;
	}
	for (const FVector2D& Q : Pts)
	{
		const FVector At(Q.X * 100.0, Q.Y * 100.0, 0.0);
		Route.Add(FVector(At.X, At.Y, Estate->GroundZ(At)));
	}
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST play: route of %d points, %.0f m, from the way %.0f m from the yard"), Route.Num(), Metres, FMath::Sqrt(BestD));
	return Route.Num() >= 2 && Metres > 300.0;
}

void ADIPlayTest::Drive(float DeltaSeconds, bool bLights)
{
	ADITruck* T = Truck.Get();
	const DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!T || !S || !T->Sim()) return;
	const auto& Sp = T->Sim()->Spec();
	FDITruckControls& C = T->TestControls();
	C.bMaster = true;
	C.bHandbrake = false;
	C.Range = 1;
	C.bLights = bLights;
	C.bStarter = !S->Engine.Running;
	const double In = Age - StageAt;
	const int32 Top = FMath::Clamp(int32(Sp.Gearbox.Gears.size()) - 2, 1, 4);
	const FVector At = T->GetActorLocation();
	// Along the route: past each point within 12 m, steering for the first one 15 m or more ahead.
	while (RouteAt < Route.Num() - 1 && FVector::Dist2D(At, Route[RouteAt]) < 1200.0)
	{
		RouteMetres += FVector::Dist2D(Route[RouteAt], Route[RouteAt + 1]) / 100.0;
		++RouteAt;
	}
	int32 Aim = RouteAt;
	while (Aim < Route.Num() - 1 && FVector::Dist2D(At, Route[Aim]) < 1500.0) ++Aim;
	// (Her nose is her actor's -Y: Vehicle/DITruckFrame.)
	const FVector Nose = (-T->GetActorRightVector()).GetSafeNormal2D();
	const FVector To = (Route.IsValidIndex(Aim) ? Route[Aim] - At : Nose).GetSafeNormal2D();
	const float Off = float(FMath::FindDeltaAngleDegrees(Nose.Rotation().Yaw, To.Rotation().Yaw));
	// Stuck (a bank, a bog, a gate): back out for 4 s with the wheel the other way, then on again.
	SlowFor = FMath::Abs(S->Speed) < 0.5 ? SlowFor + DeltaSeconds : 0.0;
	if (BackUntil < 0.0 && SlowFor > 6.0 && Age - PartAt > 8.0)
	{
		BackUntil = Age + 4.0;
		SlowFor = 0.0;
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST play: %s stuck at %s, %.0f m along the route, backing out"), *Part, *At.ToCompactString(), RouteMetres);
	}
	if (BackUntil >= 0.0)
	{
		C.Gear = -1;
		T->TestPedals(0.6f, 0.f, Off > 0.f ? -0.8f : 0.8f);
		if (Age > BackUntil) { BackUntil = -1.0; Gear = 1; ShiftAt = Age; }
		return;
	}
	// A driver's changes: up at 60% of the revs, down when she lugs. (Up at 85% she never left first: at the
	// check's part throttle the Ranger's revs settled near 1,900, and every play drive got 224 m in 100 s at
	// 7.5 km/h, 19 Dec, 0.20.2 and 0.21.0.)
	if (S->Engine.Running && Age - ShiftAt > 1.5)
	{
		if (S->Engine.Rpm > 0.6 * Sp.Engine.MaxRpm && Gear < Top) { Gear++; ShiftAt = Age; }
		else if (S->Engine.Rpm < 1.15 * Sp.Engine.IdleRpm && Gear > 1) { Gear--; ShiftAt = Age; }
	}
	C.Gear = int8(S->Engine.Running ? Gear : 0);
	// A track's pace: easing off for the bends and over 12 m/s.
	const float Foot = !S->Engine.Running || In < 1.0 ? 0.f : FMath::Abs(S->Speed) > 12.0 ? 0.f : FMath::Abs(Off) > 25.f ? 0.35f : 0.65f;
	T->TestPedals(Foot, FMath::Abs(S->Speed) > 14.0 ? 0.3f : 0.f, FMath::Clamp(Off / 30.f, -1.f, 1.f));
}

void ADIPlayTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Stage == EStage::Done) return;
	if (Age > Timeout + (bSweep ? 900.0 : 0.0))
	{
		Fail(TEXT("play"), FString::Printf(TEXT("timed out after %.0f s"), Timeout));
		Quit();
		return;
	}
	Measure(DeltaSeconds);
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	ADIWeather* Wx = ADIWeather::Get(this);
	switch (Stage)
	{
	case EStage::Wait:
		// Playing: on his feet, the splash down (-DILoadTest has taken the title through Start Solo).
		if (!Me || Me->IsA<ADITitlePawn>() || Me->IsA<ADITruck>() || UDILoadingScreen::IsUp(this) || !Trucks) { StageAt = Age; return; }
		if (Age - StageAt < 2.0) return;
		if (Wx) { Wx->SetClockHour(11.0); if (bMotionRun) Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Dry, 6.0, false); }
		Go(EStage::Shed);
		BeginPart(TEXT("shed"));
		return;
	case EStage::Shed:
	{
		// Walking about and looking round: 4 s on, 2 s still, turning all the while.
		const double In = Age - StageAt;
		if (PC) PC->SetControlRotation(PC->GetControlRotation() + FRotator(0.f, (bMotionRun ? 240.f : 25.f) * DeltaSeconds, 0.f));
		if (Me && FMath::Fmod(In, 6.0) < 4.0) Me->AddMovementInput(Me->GetActorForwardVector(), 0.6f);
		if (In >= (bSpawnsOnly ? 3.0 : ShedFor))
		{
			// (Judged before the check stands its own truck out: a truck made from nothing is the check's doing.
			// 0.20.2's 153 ms shed frame was that spawn.)
			EndPart();
			if (bSweep) CensusNow(TEXT("shed"));
			Go(EStage::Truck);
		}
		return;
	}
	case EStage::Truck:
		if (!Truck.IsValid())
		{
			if (!FindRoute())
			{
				Fail(TEXT("play:drive"), TEXT("no track near the yard in the map's features.json"));
				Quit();
				return;
			}
			// At the route's start (or a little along it if that's blocked), nose along it.
			for (int32 K = 0; K + 1 < Route.Num() && K < 12 && !Truck.IsValid(); ++K)
			{
				const float Yaw = float((Route[K + 1] - Route[K]).Rotation().Yaw);
				if (!Trucks->ClearFor(FName(*MotionVehicle), Route[K], Yaw)) continue;
				Truck = Trucks->Spawn(FName(*MotionVehicle), Route[K] + FVector(0, 0, 60.f), Yaw);
				RouteAt = K;
			}
			if (!Truck.IsValid())
			{
				Fail(TEXT("play:drive"), TEXT("no truck could be stood on the track near the yard"));
				Quit();
				return;
			}
			// The player walks over to her (put beside her: the drive is what's timed).
			if (Me) Me->SetActorLocation(Truck->GetActorLocation() + Truck->GetActorForwardVector() * 300.f + FVector(0, 0, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
			return;
		}
		if (Age - StageAt < 2.0) return;   // (settled on her wheels)
		if (!Truck->Board(Me))
		{
			Fail(TEXT("play:drive"), TEXT("the player couldn't be put in her seat"));
			Quit();
			return;
		}
		Go(EStage::Board);
		return;
	case EStage::Board:
		if (Age - StageAt < 1.0) return;
		if (!PC || PC->GetPawn() != Truck.Get())
		{
			Fail(TEXT("play:drive"), TEXT("the player isn't driving her"));
			Quit();
			return;
		}
		if (bSweep)
		{
			StartSweep();
			return;
		}
		DriveFrom = Truck->GetActorLocation();
		Gear = 1;
		ShiftAt = Age;
		Go(EStage::Start);
		BeginPart(TEXT("drive"));
		return;
	case EStage::Sweep:
		TickSweep(DeltaSeconds);
		return;
	case EStage::Spawns:
		TickSpawns(DeltaSeconds);
		return;
	case EStage::Start:
	case EStage::Drive:
	case EStage::Rain:
	case EStage::Night:
	{
		if (!Truck.IsValid())
		{
			Fail(TEXT("play:") + Part, TEXT("the truck went"));
			Quit();
			return;
		}
		const DeadIronSim::TruckState* S = Truck->SimState();
		if (Stage == EStage::Start)
		{
			if (S && S->Engine.Running && !S->Engine.Cranking) Go(EStage::Drive);
			else if (Age - StageAt > 20.0)
			{
				Fail(TEXT("play:drive"), TEXT("her engine didn't start within 20 s"));
				Quit();
				return;
			}
		}
		Drive(DeltaSeconds, Stage != EStage::Drive && Stage != EStage::Start);
		if (Stage == EStage::Drive && Age - PartAt >= DriveFor)
		{
			const double Metres = (Truck->GetActorLocation() - DriveFrom).Size2D() / 100.0;
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST play: drive ended %.0f m along the route, %.0f m from where she started"), RouteMetres, Metres);
			EndPart();
			if (bSweep) CensusNow(TEXT("after the drive"));
			if (RouteMetres < 300.0) Fail(TEXT("play:drive"), FString::Printf(TEXT("she only got %.0f m along the track, so little of the estate streamed in"), RouteMetres));
			if (Wx) Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Heavy, 3.0, true);
			Go(EStage::Rain);
			BeginPart(TEXT("rain"));
		}
		else if (Stage == EStage::Rain && Age - PartAt >= RainFor)
		{
			if (Wx) { Wx->SetClockHour(23.0); if (bMotionRun) Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Heavy, 6.0, true); }
			Go(EStage::Night);
			BeginPart(TEXT("night"));
		}
		else if (Stage == EStage::Night && Age - PartAt >= NightFor)
		{
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST play: %.0f m along the route in all"), RouteMetres);
			Quit();
		}
		return;
	}
	default:
		return;
	}
}

// ---- -DIPlaySweep (Game/DIPerfProbe) ----

void ADIPlayTest::CensusNow(const FString& Label) const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	FVector Eye = FVector::ZeroVector;
	FRotator Look;
	if (PC) PC->GetPlayerViewPoint(Eye, Look);
	DIPerfProbe::Census(GetWorld(), Eye, Label);
}

FVector ADIPlayTest::Ahead(double Metres) const
{
	if (!Route.Num()) return FVector::ZeroVector;
	double Left = Metres * 100.0;
	for (int32 I = FMath::Clamp(RouteAt, 0, Route.Num() - 1); I + 1 < Route.Num(); ++I)
	{
		const double Leg = FVector::Dist2D(Route[I], Route[I + 1]);
		if (Leg >= Left) return FMath::Lerp(Route[I], Route[I + 1], Leg > 0.0 ? Left / Leg : 0.0);
		Left -= Leg;
	}
	return Route.Last();
}

void ADIPlayTest::Idle()
{
	// Parked on the track, her engine running (the cost of a running truck is in every try), the view still.
	ADITruck* T = Truck.Get();
	const DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!T || !S) return;
	FDITruckControls& C = T->TestControls();
	C.bMaster = true;
	C.bHandbrake = true;
	C.Gear = 0;
	C.bLights = false;
	C.bStarter = !S->Engine.Running;
	T->TestPedals(0.f, 0.f, 0.f);
}

void ADIPlayTest::StartSweep()
{
	Go(EStage::Sweep);
	// (Dry and held so: 19 Dec's sweep had the weather turn mid-sweep, and every try after it was against a
	// different picture.)
	if (ADIWeather* Wx = ADIWeather::Get(this)) Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Dry, 3.0, false);
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF sweep: the truck parked on the track at %s, the view from her seat"), *Truck->GetActorLocation().ToCompactString());
}

void ADIPlayTest::TickSweep(float DeltaSeconds)
{
	Idle();
	const DeadIronSim::TruckState* S = Truck.IsValid() ? Truck->SimState() : nullptr;
	// (Her engine running and 4 s settled before anything is timed; the census once, before the first try.)
	static constexpr double Before = 6.0;
	if (Age - StageAt < Before || !S || !S->Engine.Running)
	{
		if (Age - StageAt > 30.0 && (!S || !S->Engine.Running))
		{
			Fail(TEXT("play:sweep"), TEXT("her engine didn't start"));
			Quit();
		}
		return;
	}
	if (SpawnAt == 0 && SpawnKinds.Num() == 0 && !Spawned.IsValid())
	{
		// (First time here.)
		CensusNow(TEXT("parked on the track"));
		UWorld* W = GetWorld();
		if (!bSpawnsOnly && !Sweep.Begin(W, W ? W->GetFirstPlayerController() : nullptr)) Fail(TEXT("play:sweep"), TEXT("no sweep list"));
		SpawnKinds.Add(NAME_None);   // (marks the sweep begun)
	}
	if (!bSpawnsOnly && !Sweep.Tick(DeltaSeconds)) return;
	// On to the spawns: each kind with a sim and a model, twice.
	SpawnKinds.Reset();
	if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
	{
		TArray<FString> Dirs;
		IFileManager::Get().FindFiles(Dirs, *(FPaths::ProjectDir() / TEXT("Data/Vehicles/*")), false, true);
		Dirs.Sort();
		for (const FString& D : Dirs)
		{
			const FName K(*D);
			if (!FPaths::FileExists(FPaths::ProjectDir() / TEXT("Data/Vehicles") / D / TEXT("vehicle.json"))) continue;
			if (UDITruckSubsystem::IsRetiredKind(K) || !Trucks->SimOf(K)) continue;
			SpawnKinds.Add(K);
			SpawnKinds.Add(K);
		}
	}
	SpawnAt = 0;
	SpawnFrames = -1;
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF spawns: %d kinds, each stood 40 m ahead twice"), SpawnKinds.Num() / 2);
	Go(EStage::Spawns);
}

void ADIPlayTest::TickSpawns(float DeltaSeconds)
{
	Idle();
	const float Ms = FApp::GetDeltaTime() * 1000.f;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (SpawnFrames >= 0)
	{
		// Watching the frames after one.
		SpawnWorst = FMath::Max(SpawnWorst, Ms);
		if (++SpawnFrames < 30) return;
		const FName K = SpawnKinds[SpawnAt];
		const bool bAgain = SpawnAt > 0 && SpawnKinds[SpawnAt - 1] == K;
		UE_LOG(LogDeadIron, Display, TEXT("DI PERF spawn %s (%s): the spawn itself %.1f ms, worst of the 30 frames after %.1f ms"),
			*K.ToString(), bAgain ? TEXT("again") : TEXT("first"), SpawnCallMs, SpawnWorst);
		TRACE_END_REGION(*SpawnRegion);
		if (ADITruck* T = Spawned.Get()) T->Destroy();
		Spawned.Reset();
		SpawnFrames = -1;
		++SpawnAt;
		StageAt = Age;
		return;
	}
	if (Age - StageAt < 1.5) return;   // (settled after the last one went)
	if (!Trucks || SpawnAt >= SpawnKinds.Num())
	{
		UE_LOG(LogDeadIron, Display, TEXT("DI PERF spawns: done"));
		if (bSpawnsOnly)
		{
			Pass(TEXT("play:spawns"));
			Quit();
			return;
		}
		DriveFrom = Truck.IsValid() ? Truck->GetActorLocation() : FVector::ZeroVector;
		Gear = 1;
		ShiftAt = Age;
		Go(EStage::Start);
		BeginPart(TEXT("drive"));
		return;
	}
	const FName K = SpawnKinds[SpawnAt];
	for (const double M : {40.0, 55.0, 70.0, 90.0})
	{
		const FVector At = Ahead(M), Next = Ahead(M + 5.0);
		const float Yaw = float((Next - At).Rotation().Yaw);
		if (!Trucks->ClearFor(K, At, Yaw)) continue;
		SpawnRegion = FString::Printf(TEXT("spawn:%s:%s"), *K.ToString(), SpawnAt > 0 && SpawnKinds[SpawnAt - 1] == K ? TEXT("again") : TEXT("first"));
		TRACE_BEGIN_REGION(*SpawnRegion);
		const double T0 = FPlatformTime::Seconds();
		Spawned = Trucks->Spawn(K, At + FVector(0, 0, 60.f), Yaw);
		SpawnCallMs = (FPlatformTime::Seconds() - T0) * 1000.0;
		break;
	}
	if (!Spawned.IsValid())
	{
		UE_LOG(LogDeadIron, Warning, TEXT("DI PERF spawn %s: nowhere clear ahead"), *K.ToString());
		++SpawnAt;
		StageAt = Age;
		return;
	}
	SpawnWorst = 0.f;
	SpawnFrames = 0;
}

void UDIPlayTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!ADIPlayTest::IsAsked() || InWorld.GetNetMode() == NM_Client) return;
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	InWorld.SpawnActor<ADIPlayTest>(ADIPlayTest::StaticClass(), FTransform::Identity, P);
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: play on %s"), *InWorld.GetMapName());
}

bool UDIPlayTestSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
