#include "MapBaker/DIBakedTest.h"

#include "DeadIron.h"
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "HAL/PlatformTime.h"
#include "RHI.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Map/DIEstate.h"
#include "MapBaker/DIBakedGround.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sim/Map/EstateGround.h"
#include "UnrealClient.h"

ADIBakedTest::ADIBakedTest()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
}

bool ADIBakedTest::IsAsked()
{
	FString Id;
	return FParse::Value(FCommandLine::Get(), TEXT("DIBakedTest="), Id);
}

void ADIBakedTest::Pass(const FString& Step) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Step); }

void ADIBakedTest::Fail(const FString& Step, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Step, *Why);
	Quit();
}

void ADIBakedTest::Quit()
{
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

bool ADIBakedTest::Match()
{
	const ADIEstate* Estate = ADIEstate::Find(this);
	const DeadIronSim::FEstateGround* G = Estate ? Estate->Ground() : nullptr;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!G || !PC)
	{
		Fail(TEXT("baked:match"), TEXT("no ground or no player"));
		return false;
	}
	FVector Eye;
	FRotator Rot;
	PC->GetPlayerViewPoint(Eye, Rot);
	FRandomStream Rng(4242);
	int32 Hits = 0, Tried = 0, Off = 0;
	double Worst = 0;
	FCollisionQueryParams Q(TEXT("BakedTest"), true);
	for (int32 K = 0; K < 2000; ++K)
	{
		const double X = Eye.X / 100.0 + Rng.FRandRange(-300.0, 300.0), Z = Eye.Y / 100.0 + Rng.FRandRange(-300.0, 300.0);
		if (G->DeckAt(X, Z) || G->ClassAt(X, Z) == DeadIronSim::ClassBridge) continue;
		const double Want = G->SurveyHeight(X, Z);
		if (Want <= DeadIronSim::FEstateGround::NoGround + 1) continue;
		++Tried;
		// Only the ground's own chunks count: start just over it (so a roof or a tree isn't in the way) and
		// keep tracing down through anything that isn't tagged as terrain.
		FVector From(X * 100.0, Z * 100.0, Want * 100.0 + 150.0), To(X * 100.0, Z * 100.0, Want * 100.0 - 150.0);
		TArray<FHitResult> All, More;
		GetWorld()->LineTraceMultiByChannel(All, From, To, ECC_Visibility, Q);
		GetWorld()->LineTraceMultiByChannel(More, From, To, ECC_WorldStatic, Q);
		All.Append(More);
		const FHitResult* Ground = All.FindByPredicate([](const FHitResult& H) { return H.GetComponent() && H.GetComponent()->ComponentHasTag(TEXT("DIEstateGround")); });
		if (!Ground)
		{
			++Off;
			continue;
		}
		++Hits;
		Worst = FMath::Max(Worst, FMath::Abs(Ground->ImpactPoint.Z / 100.0 - Want));
	}
	UE_LOG(LogDeadIron, Display, TEXT("baked test: %d of %d points hit the ground's chunks, worst %.3f m off the sim's ground"), Hits, Tried, Worst);
	if (Tried < 1000) return Fail(TEXT("baked:match"), FString::Printf(TEXT("only %d points tried"), Tried)), false;
	if (Hits < Tried * 98 / 100) return Fail(TEXT("baked:match"), FString::Printf(TEXT("%d of %d points found no ground chunk under them"), Off, Tried)), false;
	if (Worst > 0.02) return Fail(TEXT("baked:match"), FString::Printf(TEXT("the drawn ground is %.3f m off the sim's"), Worst)), false;
	Pass(FString::Printf(TEXT("baked:match %d points, worst %.1f mm"), Hits, Worst * 1000.0));
	return true;
}

void ADIBakedTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const ADIBakedGround* Baked = ADIBakedGround::Find(this);
	switch (Stage)
	{
	case 0:   // ready
		if (Baked && Baked->IsReady() && GetWorld()->GetFirstPlayerController() && GetWorld()->GetFirstPlayerController()->GetPawn())
		{
			Pass(FString::Printf(TEXT("baked:ready %d chunks, %lld triangles, in %.0f s"), Baked->ChunksDrawn(), Baked->TrianglesDrawn(), Age));
			Stage = 1;
			StageAt = Age;
		}
		else if (Age > 120.0)
			Fail(TEXT("baked:ready"), Baked ? FString::Printf(TEXT("%d chunks drawn after 120 s"), Baked->ChunksDrawn()) : TEXT("no ADIBakedGround in the level"));
		return;
	case 1:   // collision cooks asynchronously: give it a few seconds
		if (Age - StageAt < 4.0) return;
		if (!Match()) return;
		GEngine->Exec(GetWorld(), TEXT("t.MaxFPS 0"));
		Stage = 2;
		StageAt = Age;
		return;
	case 2:   // perf: turn slowly round for 23 s, the first 3 settling
	{
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			FRotator R = PC->GetControlRotation();
			R.Yaw += 16.0 * DeltaSeconds;
			R.Pitch = -6.0;
			PC->SetControlRotation(R);
		}
		const double In = Age - StageAt;
		if (In < 3.0)
		{
			RebuildsAtStart = Baked ? Baked->RebuildsDone() : 0;
			return;
		}
		if (!bShot && In > 6.0)
		{
			bShot = true;
			FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("baked_yard.png"), false, false);
		}
		if (In < 23.0)
		{
			FrameTimes.Add(DeltaSeconds);
			ThreadMs.Add(FVector3f(FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime),
				FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0))));
			return;
		}
		TArray<float> Sorted = FrameTimes;
		Sorted.Sort();
		double Sum = 0;
		for (float F : Sorted) Sum += F;
		const int32 N = Sorted.Num();
		const double Avg = N / FMath::Max(Sum, 1e-6);
		const double Low1 = N > 0 ? 1.0 / FMath::Max<double>(Sorted[FMath::Clamp(FMath::FloorToInt32(N * 0.99), 0, N - 1)], 1e-6) : 0.0;
		UE_LOG(LogDeadIron, Display, TEXT("baked test: %d frames, %.1f fps average, 1%% low %.1f fps, %lld triangles drawn"), N, Avg, Low1,
			Baked ? Baked->TrianglesDrawn() : 0);
		// What the slowest 1% of frames waited on, against all of them; and how many chunks were redrawn meanwhile.
		if (FrameTimes.Num() > 0 && ThreadMs.Num() == FrameTimes.Num())
		{
			TArray<int32> Idx;
			for (int32 K = 0; K < FrameTimes.Num(); ++K) Idx.Add(K);
			Idx.Sort([this](int32 A, int32 B) { return FrameTimes[A] > FrameTimes[B]; });
			FVector3f Slow(0), All(0);
			const int32 NS = FMath::Max(1, FrameTimes.Num() / 100);
			for (int32 K = 0; K < NS && K < Idx.Num(); ++K) Slow += ThreadMs[Idx[K]];
			for (const FVector3f& T : ThreadMs) All += T;
			Slow /= float(NS);
			All /= float(FMath::Max(1, ThreadMs.Num()));
			UE_LOG(LogDeadIron, Display, TEXT("baked test: slowest 1%% of frames %.1f ms: game %.1f ms, render %.1f ms, GPU %.1f ms (all frames: %.1f, %.1f, %.1f); %d chunks redrawn while measuring"),
				1000.0 * FrameTimes[Idx[FMath::Min(NS, Idx.Num()) - 1]], Slow.X, Slow.Y, Slow.Z, All.X, All.Y, All.Z,
				Baked ? Baked->RebuildsDone() - RebuildsAtStart : 0);
		}
		if (N < 300) return Fail(TEXT("baked:perf"), FString::Printf(TEXT("only %d frames measured"), N));
		if (Low1 < 60.0) return Fail(TEXT("baked:perf"), FString::Printf(TEXT("1%% low %.1f fps (want 60), average %.1f"), Low1, Avg));
		Pass(FString::Printf(TEXT("baked:perf 1%% low %.1f fps, average %.1f"), Low1, Avg));
		Quit();
		return;
	}
	default: return;
	}
}
