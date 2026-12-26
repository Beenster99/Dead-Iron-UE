// Tread pictures (Docs/Ground.md "Worn ways"), hands off, for judging the ways' worn tracks by eye against the
// person's reference photos (/mnt/project-files/refs/tyre-tracks-reference*.png):
//   Estate -DITreadShots="x,z,tx,tz;x,z,tx,tz;..."     (sim metres: where to look, and a point it looks toward)
// Once the estate is loaded, for each spot: a dry day at 2 pm, the player stood under a camera 1.8 m over the
// ground, 3 m back from the spot, looking at it along (tx, tz); after it settles (tread marks laid round the
// eye, ground streamed, light settled), a screenshot to Saved/TreadShots/shot_<n>.png. Logs
//   DI TEST PASS treadshots:<n> <file>   and at the end   DI TEST PASS treadshots, then quits.
// With -DITreadWeather="kind:hours;kind:hours;..." (Docs/Wet.md "Puddles"; kinds as di.Weather's: dry, showers,
// steady, heavy, fog) the spots are shot again after each: that weather for that many game hours, one after
// another, the clock put back to 2 pm for the light. The pictures are shot_w<step>_<n>.png (step 0 the dry start),
// and each shot logs the ground's wetness and the frame time over its last seconds.
// Spawned by ADIEstate at BeginPlay when asked.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DITreadShots.generated.h"

class ACameraActor;

UCLASS(NotPlaceable, Transient)
class ADITreadShots : public AActor
{
	GENERATED_BODY()

public:
	ADITreadShots();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

private:
	void Quit();
	/** The next weather step's hours gone by, and the spots from the first again. False when there are none left. */
	bool NextWeather();

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;
	TArray<FVector4d> Spots;
	double Age = 0, ReadyAt = -1, StageAt = 0;
	int32 Shot = -1;
	int32 Stage = 0;
	TArray<TPair<FString, double>> Weathers; // (the weather's steps, and how long each lasts)
	int32 Step = 0;
	int32 StartDay = 1;
	double FrameSum = 0;
	int32 FrameN = 0;
};
