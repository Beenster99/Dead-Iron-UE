// Tread pictures (Docs/Ground.md "Worn ways"), hands off, for judging the ways' worn tracks by eye against the
// person's reference photos (/mnt/project-files/refs/tyre-tracks-reference*.png):
//   Estate -DITreadShots="x,z,tx,tz;x,z,tx,tz;..."     (sim metres: where to look, and a point it looks toward)
// Once the estate is loaded, for each spot: a dry day at 2 pm, the player stood under a camera 1.8 m over the
// ground, 3 m back from the spot, looking at it along (tx, tz); after it settles (tread marks laid round the
// eye, ground streamed, light settled), a screenshot to Saved/TreadShots/shot_<n>.png. Logs
//   DI TEST PASS treadshots:<n> <file>   and at the end   DI TEST PASS treadshots, then quits.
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

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;
	TArray<FVector4d> Spots;
	double Age = 0, ReadyAt = -1, StageAt = 0;
	int32 Shot = -1;
	int32 Stage = 0;
};
