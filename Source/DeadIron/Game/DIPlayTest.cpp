#include "Game/DIPlayTest.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "Game/DITitlePawn.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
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
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST play: %s begins"), *Part);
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
	}
	WindowMs += Ms;
	++WindowFrames;
	if (Age - WindowAt >= 10.0)
	{
		const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		const APawn* Me = PC ? PC->GetPawn() : nullptr;
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST play: %s %3.0f-%3.0f s: %.1f fps, frame %.1f ms, at %s"),
			*Part, WindowAt - PartAt, Age - PartAt, 1000.0 * FMath::Max(1, WindowFrames) / FMath::Max(1.0, WindowMs),
			WindowMs / FMath::Max(1, WindowFrames), Me ? *Me->GetActorLocation().ToCompactString() : TEXT("?"));
		WindowAt = Age;
		WindowMs = 0;
		WindowFrames = 0;
	}
}

void ADIPlayTest::EndPart()
{
	const FString Step = TEXT("play:") + Part;
	const FString Name = Part;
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
	TArray<FString> Why;
	if (Worst > WorstMs) Why.Add(FString::Printf(TEXT("a %.0f ms frame"), Worst));
	if (1000.f / FMath::Max(0.1f, P99) < LowFps) Why.Add(FString::Printf(TEXT("1%% low %.1f fps"), 1000.f / P99));
	if (At.Num() > 1 && At.Num() > Span / HitchEvery) Why.Add(FString::Printf(TEXT("%d hitches in %.0f s"), At.Num(), Span));
	else if (At.Num() >= 4 && Spread < 0.35) Why.Add(FString::Printf(TEXT("a hitch every %.1f s"), Beat));
	if (Why.IsEmpty()) Pass(Step);
	else Fail(Step, FString::Join(Why, TEXT(", ")));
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
	// Stuck (a wall, a bank, a bog): back out for 4 s with the wheel the other way, then on again.
	SlowFor = FMath::Abs(S->Speed) < 0.5 ? SlowFor + DeltaSeconds : 0.0;
	if (BackUntil < 0.0 && SlowFor > 6.0 && Age - PartAt > 8.0)
	{
		BackUntil = Age + 4.0;
		SlowFor = 0.0;
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST play: %s stuck at %s, backing out"), *Part, *T->GetActorLocation().ToCompactString());
	}
	const float Weave = 0.3f * FMath::Sin(float(Age * 2.0 * PI / 18.0));
	if (BackUntil >= 0.0)
	{
		C.Gear = -1;
		T->TestPedals(0.6f, 0.f, -0.6f);
		if (Age > BackUntil) { BackUntil = -1.0; Gear = 1; ShiftAt = Age; }
		return;
	}
	// A driver's changes: up near the top of the revs, down when she lugs.
	if (S->Engine.Running && Age - ShiftAt > 1.5)
	{
		if (S->Engine.Rpm > 0.85 * Sp.Engine.MaxRpm && Gear < Top) { Gear++; ShiftAt = Age; }
		else if (S->Engine.Rpm < 1.15 * Sp.Engine.IdleRpm && Gear > 1) { Gear--; ShiftAt = Age; }
	}
	C.Gear = int8(S->Engine.Running ? Gear : 0);
	T->TestPedals(S->Engine.Running && In > 1.0 ? 0.7f : 0.f, 0.f, Weave);
}

void ADIPlayTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Stage == EStage::Done) return;
	if (Age > Timeout)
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
		if (Wx) Wx->SetClockHour(11.0);
		Go(EStage::Shed);
		BeginPart(TEXT("shed"));
		return;
	case EStage::Shed:
	{
		// Walking about and looking round: 4 s on, 2 s still, turning all the while.
		const double In = Age - StageAt;
		if (PC) PC->SetControlRotation(PC->GetControlRotation() + FRotator(0.f, 25.f * DeltaSeconds, 0.f));
		if (Me && FMath::Fmod(In, 6.0) < 4.0) Me->AddMovementInput(Me->GetActorForwardVector(), 0.6f);
		if (In >= ShedFor) Go(EStage::Truck);
		return;
	}
	case EStage::Truck:
		if (!Truck.IsValid())
		{
			const FVector Fwd = Me ? Me->GetActorForwardVector().GetSafeNormal2D() : FVector::ForwardVector;
			const FVector From = Me ? Me->GetActorLocation() : FVector::ZeroVector;
			const float Yaw = float(Fwd.Rotation().Yaw + 90.0);   // (her nose is her -Y)
			for (float Out : {1500.f, 2500.f, 4000.f, 6000.f})
			{
				if (!Trucks->ClearFor(TEXT("ranger"), From + Fwd * Out, Yaw)) continue;
				Truck = Trucks->Spawn(TEXT("ranger"), From + Fwd * Out + FVector(0, 0, 50.f), Yaw);
				if (Truck.IsValid()) break;
			}
			if (!Truck.IsValid()) Truck = Trucks->Spawn(TEXT("ranger"), From + Fwd * 1500.f + FVector(0, 0, 100.f), Yaw);
			if (!Truck.IsValid())
			{
				Fail(TEXT("play:drive"), TEXT("no Ranger could be stood in front of the player"));
				Quit();
			}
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
		DriveFrom = Truck->GetActorLocation();
		Gear = 1;
		ShiftAt = Age;
		Go(EStage::Start);
		BeginPart(TEXT("drive"));
		return;
	case EStage::Start:
	case EStage::Drive:
	case EStage::Rain:
	case EStage::Night:
	{
		if (!Truck.IsValid())
		{
			Fail(TEXT("play:") + Part, TEXT("the Ranger went"));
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
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST play: drive ended %.0f m from where she started"), Metres);
			EndPart();
			if (Metres < 150.0) Fail(TEXT("play:drive"), FString::Printf(TEXT("she only got %.0f m from where she started, so little of the estate streamed in"), Metres));
			if (Wx) Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Heavy, 3.0, true);
			Go(EStage::Rain);
			BeginPart(TEXT("rain"));
		}
		else if (Stage == EStage::Rain && Age - PartAt >= RainFor)
		{
			if (Wx) Wx->SetClockHour(23.0);
			Go(EStage::Night);
			BeginPart(TEXT("night"));
		}
		else if (Stage == EStage::Night && Age - PartAt >= NightFor) Quit();
		return;
	}
	default:
		return;
	}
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
