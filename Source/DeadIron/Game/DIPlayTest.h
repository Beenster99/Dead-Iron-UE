// The real-play release gate (Tools/play_test.ps1, Docs/Releases.md "The play check"): the packaged game at the
// player's own settings (-DISettings, Epic, 4K by default), started from the title as a player starts it
// (-DILoadTest takes it through Start Solo), then about four and a half minutes of play, every frame timed:
//   play:shed    on foot in the shed and yard by day, walking and looking round (70 s)
//   play:drive   a Ranger stood on the estate track nearest the yard (features.json "ways"), the player in her
//                seat, started and driven along it, on to the ways it joins, steering for a point 15 m ahead (100 s)
//   play:rain    heavy rain and thunder on the ground she's churning, her lamps on, still driving (60 s; the
//                ruts' patches remade in rain cost a 480 ms frame on 19 Dec)
//   play:night   the clock put to 23:00, still raining, still driving (60 s)
// The first 3 s of each part (after the clock or the seat changes) settle and aren't judged. Each part fails on
// a frame over 100 ms, a 1% low under 40 fps, or repeating hitches: frames over 33 ms and 2.5x the part's median
// coming more than once every 12 s, or 4 or more that come round at a steady beat (0.20.1 shipped a hitch every
// 4 s that the one-minute loading check at 1080p called a warning). Logs "DI TEST play: ..." lines (each 10 s
// window, each part's numbers, the hitches' times), "DI TEST PASS play:<part>" or "DI TEST FAILED play:<part>:
// why", then "DI TEST PASS play" or "DI TEST FAILED play", and quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIPlayTest.generated.h"

class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADIPlayTest : public AActor
{
	GENERATED_BODY()

public:
	ADIPlayTest();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

	static constexpr double Settle = 3.0, ShedFor = 70.0, DriveFor = 100.0, RainFor = 60.0, NightFor = 60.0, Timeout = 900.0;
	static constexpr float WorstMs = 100.f, LowFps = 40.f, HitchMs = 33.f, HitchOverMedian = 2.5f;
	static constexpr double HitchEvery = 12.0;   // more often than one per this many seconds fails

private:
	enum class EStage : uint8 { Wait, Shed, Truck, Board, Start, Drive, Rain, Night, Done };
	EStage Stage = EStage::Wait;
	double Age = 0, StageAt = 0, PartAt = 0, WindowAt = 0;
	bool bAllOk = true;
	FString Part;
	TArray<float> FrameMs;
	TArray<double> FrameAt;
	double WindowMs = 0;
	int32 WindowFrames = 0;
	TWeakObjectPtr<ADITruck> Truck;
	FVector DriveFrom = FVector::ZeroVector;
	TArray<FVector> Route;      // the ways' line from the yard, world cm, on the ground
	int32 RouteAt = 0;          // the next route point not yet passed
	double RouteMetres = 0;     // how far along it she has got
	int32 Gear = 1;
	double ShiftAt = -10, SlowFor = 0, BackUntil = -1;

	void Go(EStage Next);
	void BeginPart(const FString& Name);
	void EndPart();
	void Measure(float DeltaSeconds);
	void Drive(float DeltaSeconds, bool bLights);
	bool FindRoute();
	void Pass(const FString& Step);
	void Fail(const FString& Step, const FString& Why);
	void Quit();
};

// Spawns the check when the command line asks for it.
UCLASS()
class UDIPlayTestSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
};
