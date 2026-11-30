// Hands-off checks run from the command line, for Tools/coop_test.ps1 and frame-rate runs. Each logs
// "DI TEST PASS <step>" or "DI TEST FAILED <step>: why", then quits the game.
//
//   -DICoopTest=host    hosts; passes when a second player has joined and their character has moved
//                       at least 3 m as the host sees it; stays until the guest has gone.
//                       It also takes a loose part in its hands, puts it down on the floor beside it
//                       and passes when it lies there ("coop:part-down").
//   -DICoopTest=guest   joined to a host; passes when it has a character of its own, has walked it
//                       forward 3 m or more, and sees the host's character; and when the host's part,
//                       seen in its hands, lies on the floor for it too, not in the air
//                       ("coop:guest-sees-part-down").
//   -DIPerf=<seconds>   after 5 s settling, logs the average and worst frame over that many seconds
//                       and passes if the average is 60 fps or better.
//
// Spawned by ADIGameMode::BeginPlay (host, solo) and ADIPlayerController::BeginPlay (guest) when asked.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIAutoTest.generated.h"

class ADILoosePart;

UCLASS(NotPlaceable, Transient)
class ADIAutoTest : public AActor
{
	GENERATED_BODY()

public:
	ADIAutoTest();
	virtual void Tick(float DeltaSeconds) override;

	// Spawns one if the command line asks for a test this machine runs. Safe to call more than once.
	static void StartIfAsked(UWorld* World);

private:
	FString Role;            // "host", "guest", or "" for a perf-only run
	float PerfSeconds = 0.f;
	double Age = 0.0;
	bool bPassedCoop = false, bPerfDone = false, bFailed = false;
	// Host: where each other player's character was first seen.
	TMap<TWeakObjectPtr<APawn>, FVector> FirstSeen;
	bool bSawGuestLeave = false;
	// Guest: where our character started.
	FVector Start = FVector::ZeroVector;
	bool bHaveStart = false;
	// Guest: the way it walks, turned a quarter when something stops it (a wall, a bench).
	FVector WalkDir = FVector::ZeroVector;
	FVector LastPos = FVector::ZeroVector;
	double StuckFor = 0.0, NextNote = 30.0;
	// The part put down (host: the one it carries; guest: the one it saw carried).
	TWeakObjectPtr<ADILoosePart> TestPart;
	double SpawnAt = -1.0, PartAt = -1.0, DownFor = 0.0;
	bool bPartDown = false, bPartPassed = false;
	// Perf.
	double PerfSum = 0.0, PerfWorst = 0.0;
	int32 PerfFrames = 0;

	void Pass(const FString& Step);
	void Fail(const FString& Step, const FString& Why);
	void Quit();
	void TickHost();
	void TickHostPart();
	bool TickGuestPart(float DeltaSeconds);
	void TickGuest(float DeltaSeconds);
	void TickPerf(float DeltaSeconds);
};
