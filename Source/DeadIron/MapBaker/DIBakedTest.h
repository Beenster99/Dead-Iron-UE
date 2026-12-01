// The baked level's hands-off check (map baker M1, Docs/Map.md "Drawing a baked map"), on the PC:
//   /Game/Maps/Baked -DIBakedTest=estate
// draws the estate's own pack the baked map's way (run-time chunks) and checks:
//   baked:ready  every chunk drawn and the weights on, within 120 s;
//   baked:match  traced straight down at 2,000 points within 300 m of the yard, the drawn ground is the
//                sim's own (the ground contract) to 2 cm: the chunks are where the trucks drive, face up,
//                and people stand on them;
//   baked:perf   20 s turning slowly round where the players start, the 1% low at least 60 fps (the rule),
//                with Saved/Screenshots/baked_yard.png taken on the way.
// Then quits. Spawned by ADIBakedGround when the command line asks. Tools/mapbaker/baked_test.ps1 runs it.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIBakedTest.generated.h"

UCLASS(NotPlaceable, Transient)
class ADIBakedTest : public AActor
{
	GENERATED_BODY()

public:
	ADIBakedTest();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

private:
	void Pass(const FString& Step);
	void Fail(const FString& Step, const FString& Why);
	void Quit();
	bool Match();
	int32 Stage = 0;
	double Age = 0, StageAt = 0;
	bool bShot = false;
	TArray<float> FrameTimes;
	// Per measured frame: the game thread's, the render thread's and the GPU's ms (which one the slow frames wait on).
	TArray<FVector3f> ThreadMs;
	int32 RebuildsAtStart = 0;
};
