#include "Game/DIAutoTest.h"

#include "DeadIron.h"
#include "Avatar/DIAvatarComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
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
constexpr double CrouchHold = 2.0;   // seconds crouched, then stood, three times
constexpr double CrouchMostOff = 5.0;   // cm a stood body may be off the floor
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
	if (bFailed) return;
	if (bPassedCoop && CrouchState < 2) TickCrouch();
	if (bFailed) return;
	const bool bCoopDone = Role.IsEmpty() || (Role == TEXT("host") ? (bSawGuestLeave && CrouchState == 2) : (bPassedCoop && CrouchState == 2));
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

void ADIAutoTest::TickCrouch()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	ACharacter* Mine = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	if (!Mine) return;
	if (CrouchState == 0)
	{
		CrouchState = 1;
		CrouchStart = Age;
		CrouchFlips = 0;
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST coop:crouch start (%s)"), *Role);
	}
	// Down, up, three times, CrouchHold seconds each, then a last CrouchHold stood.
	const int32 Want = FMath::Min(6, int32((Age - CrouchStart) / CrouchHold));
	while (CrouchFlips < Want)
	{
		++CrouchFlips;
		if (CrouchFlips % 2) Mine->Crouch();
		else Mine->UnCrouch();
	}
	// Every character in the game, stood up on the ground for a second since it last changed.
	for (TActorIterator<ACharacter> It(World); It; ++It)
	{
		ACharacter* C = *It;
		const UCapsuleComponent* Cap = C ? C->GetCapsuleComponent() : nullptr;
		const UCharacterMovementComponent* Move = C ? C->GetCharacterMovement() : nullptr;
		const UDIAvatarComponent* A = UDIAvatarComponent::Of(C);
		if (!Cap || !Move || !A || C->GetAttachParentActor()) continue;
		FGaps& G = Gaps.FindOrAdd(TWeakObjectPtr<ACharacter>(C));
		if (G.bWasCrouched != C->bIsCrouched) { G.bWasCrouched = C->bIsCrouched; G.Changed = Age; }
		if (C->bIsCrouched || !Move->IsMovingOnGround() || Age - G.Changed < 1.0) continue;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DITestFloor), false, C);
		for (TActorIterator<ACharacter> Other(World); Other; ++Other) Q.AddIgnoredActor(*Other);
		const FVector Mid = Cap->GetComponentLocation();
		const double Half = Cap->GetScaledCapsuleHalfHeight();
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, Mid, Mid - FVector(0, 0, Half + 100.0), ECC_WorldStatic, Q) || Hit.bStartPenetrating) continue;
		const double CapGap = (Mid.Z - Half) - Hit.ImpactPoint.Z;
		const double BodyGap = A->BodyFrame().GetLocation().Z - Hit.ImpactPoint.Z;
		if (FMath::Abs(CapGap) > FMath::Abs(G.Capsule)) G.Capsule = CapGap;
		if (FMath::Abs(BodyGap) > FMath::Abs(G.Body)) G.Body = BodyGap;
		++G.Seen;
	}
	if (Age - CrouchStart < CrouchHold * 7.0) return;
	Mine->UnCrouch();
	CrouchState = 2;
	FString Worst;
	bool bBad = false;
	int32 Others = 0;
	for (const auto& [Who, G] : Gaps)
	{
		if (!Who.IsValid()) continue;
		const bool bMine = Who.Get() == Mine;
		Others += bMine ? 0 : 1;
		const FString Line = FString::Printf(TEXT("%s (%s): capsule %+.1f cm, body %+.1f cm off the floor stood up (%d looks)"), *GetNameSafe(Who.Get()),
			bMine ? TEXT("mine") : (Who->IsLocallyControlled() ? TEXT("local") : TEXT("the other player's")), G.Capsule, G.Body, G.Seen);
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST coop:crouch %s"), *Line);
		if (G.Seen == 0 || FMath::Abs(G.Body) > CrouchMostOff) { bBad = true; Worst = Line; }
	}
	if (Others == 0) return Fail(TEXT("coop:crouch"), TEXT("never saw the other player's character stood up"));
	if (bBad) return Fail(TEXT("coop:crouch"), Worst);
	Pass(TEXT("coop:crouch"));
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
