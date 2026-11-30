#include "Game/DIAutoTest.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
constexpr double CoopTimeout = 300.0;   // seconds before a co-op step counts as failed
constexpr float WalkCm = 300.f;
}

ADIAutoTest::ADIAutoTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIAutoTest::StartIfAsked(UWorld* World)
{
	if (!World || World->IsPlayInEditor()) return;
	FString Role;
	FParse::Value(FCommandLine::Get(), TEXT("DICoopTest="), Role);
	float Perf = 0.f;
	FParse::Value(FCommandLine::Get(), TEXT("DIPerf="), Perf);
	if (Role.IsEmpty() && Perf <= 0.f) return;
	// The host's part runs on the server, the guest's on the client.
	const ENetMode Mode = World->GetNetMode();
	if (Role == TEXT("host") && Mode != NM_ListenServer) return;
	if (Role == TEXT("guest") && Mode != NM_Client) return;
	for (TActorIterator<ADIAutoTest> It(World); It; ++It) return;   // already running
	ADIAutoTest* T = World->SpawnActor<ADIAutoTest>();
	if (!T) return;
	T->Role = Role;
	T->PerfSeconds = Perf;
	UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: %s%s"), Role.IsEmpty() ? TEXT("") : *(TEXT("coop ") + Role),
		Perf > 0.f ? *FString::Printf(TEXT(" perf %.0f s"), Perf) : TEXT(""));
}

void ADIAutoTest::Pass(const FString& Step)
{
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Step);
}

void ADIAutoTest::Fail(const FString& Step, const FString& Why)
{
	bFailed = true;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Step, *Why);
	Quit();
}

void ADIAutoTest::Quit()
{
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
	SetActorTickEnabled(false);
}

void ADIAutoTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (bFailed) return;
	if (PerfSeconds > 0.f && !bPerfDone) TickPerf(DeltaSeconds);
	if (Role == TEXT("host")) TickHost();
	else if (Role == TEXT("guest")) TickGuest(DeltaSeconds);
	const bool bCoopDone = Role.IsEmpty() || (Role == TEXT("host") ? bSawGuestLeave : bPassedCoop);
	if (bCoopDone && (PerfSeconds <= 0.f || bPerfDone)) Quit();
}

void ADIAutoTest::TickHost()
{
	UWorld* World = GetWorld();
	const APlayerController* Me = World->GetFirstPlayerController();
	if (!bPassedCoop)
	{
		if (Age > CoopTimeout)
		{
			const AGameStateBase* GS = World->GetGameState();
			return Fail(TEXT("coop:host"), FString::Printf(TEXT("no guest's character walked 3 m in time (%d players in the game, %d guest characters seen)"),
				GS ? GS->PlayerArray.Num() : 0, FirstSeen.Num()));
		}
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			ACharacter* C = *It;
			if (!C || C->GetController() == Me || !C->GetController()) continue;
			const TWeakObjectPtr<APawn> Key(C);
			const FVector* Was = FirstSeen.Find(Key);
			if (!Was)
			{
				FirstSeen.Add(Key, C->GetActorLocation());
				Pass(TEXT("coop:joined"));
				continue;
			}
			if (FVector::Dist2D(*Was, C->GetActorLocation()) >= WalkCm)
			{
				bPassedCoop = true;
				Pass(TEXT("coop:seen-guest-walk"));
			}
		}
		return;
	}
	// Stay until the guest has finished (it quits after its own checks), at most two more minutes.
	const AGameStateBase* GS = World->GetGameState();
	if ((GS && GS->PlayerArray.Num() <= 1) || Age > CoopTimeout + 120.0)
	{
		bSawGuestLeave = true;
		Pass(TEXT("coop:host-done"));
	}
}

void ADIAutoTest::TickGuest(float DeltaSeconds)
{
	if (bPassedCoop) return;
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	ACharacter* Mine = Cast<ACharacter>(Pawn);
	// What we have while waiting, so a failed run says why (no controller, a camera pawn, nothing).
	auto Have = [&]() {
		return FString::Printf(TEXT("net mode %d, controller %s, pawn %s, %d characters in the world"), int32(World->GetNetMode()),
			PC ? *PC->GetClass()->GetName() : TEXT("none"), Pawn ? *Pawn->GetClass()->GetName() : TEXT("none"),
			[World]() { int32 N = 0; for (TActorIterator<ACharacter> It(World); It; ++It) ++N; return N; }());
	};
	if (Age > CoopTimeout)
		return Fail(TEXT("coop:guest"), Mine ? TEXT("couldn't walk 3 m or never saw the host") : *(TEXT("never got a character (") + Have() + TEXT(")")));
	if (!Mine)
	{
		if (Age >= NextNote)
		{
			NextNote += 30.0;
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST waiting coop:have-character: %s"), *Have());
		}
		return;
	}
	if (!bHaveStart)
	{
		bHaveStart = true;
		Start = LastPos = Mine->GetActorLocation();
		WalkDir = Mine->GetActorForwardVector().GetSafeNormal2D();
		Pass(TEXT("coop:have-character"));
	}
	// Walk (as if W were held), through the character's own predicted movement. Blocked for a second
	// (a wall or a bench in front of the start), turn a quarter and try that way.
	Mine->AddMovementInput(WalkDir, 1.f);
	const FVector Now = Mine->GetActorLocation();
	StuckFor = FVector::Dist2D(Now, LastPos) < 20.f * DeltaSeconds ? StuckFor + DeltaSeconds : 0.0;
	LastPos = Now;
	if (StuckFor > 1.0)
	{
		StuckFor = 0.0;
		WalkDir = WalkDir.RotateAngleAxis(90.f, FVector::UpVector);
	}
	const bool bWalked = FVector::Dist2D(Start, Now) >= WalkCm;
	bool bSeeHost = false;
	for (TActorIterator<ACharacter> It(World); It; ++It)
		if (*It != Mine) bSeeHost = true;
	if (bWalked && bSeeHost && Age > 15.0)   // keep walking a while so the host sees it too
	{
		bPassedCoop = true;
		Pass(TEXT("coop:walked-and-see-host"));
	}
}

void ADIAutoTest::TickPerf(float DeltaSeconds)
{
	if (Age < 5.0) return;   // let shaders and streaming settle
	const double Ms = DeltaSeconds * 1000.0;
	PerfSum += Ms;
	PerfWorst = FMath::Max(PerfWorst, Ms);
	++PerfFrames;
	if (Age < 5.0 + PerfSeconds) return;
	bPerfDone = true;
	const double Avg = PerfFrames ? PerfSum / PerfFrames : 0.0;
	const double Fps = Avg > 0.0 ? 1000.0 / Avg : 0.0;
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST perf: %.1f fps average (%.2f ms), worst frame %.1f ms, %d frames"), Fps, Avg, PerfWorst, PerfFrames);
	// Half a frame per second of slack: capped at 60 (as in the co-op test) the average lands at 59.9.
	if (Fps >= 59.5) Pass(TEXT("perf:60fps"));
	else if (Role.IsEmpty()) Fail(TEXT("perf:60fps"), FString::Printf(TEXT("%.1f fps average"), Fps));
	// In a co-op run a slow frame rate is logged but doesn't quit: the guest may not have joined yet.
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED perf:60fps: %.1f fps average"), Fps); }
}
