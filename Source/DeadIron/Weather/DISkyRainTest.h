// The "no rain from a blue sky" check, on screen (lighting plan L4, Docs/Weather.md "The weather field").
// -DISkyRainTest on the estate (host). By day, from 40 m above the player's spot, it looks straight up every
// couple of seconds through each weather and reads the picture: wherever it is raining at the camera, the sky
// overhead must be cloud, not blue. Each case logs "DI TEST PASS skyrain:<case> (...)" or "DI TEST FAILED
// skyrain:<case>: why"; it ends "DI TEST PASS skyrain" and quits.
//
//   showers   held showers, the clock 4x: raining frames have under 12 % blue overhead, and dry frames show
//             sunny spells (some at least 30 % blue: the blue reading works and the showers do clear)
//   front     dry into steady rain: the rain arrives under a closed sky, and the high cloud came first
//   steady    held steady rain: never blue overhead
//   storm     a held thunderstorm: never blue overhead while it rains
//
// With -DISkyRainShots=<folder> it also saves a level picture toward the heaviest shower in view (showers.png),
// one up into each case's rain (<case>_up.png), and the front coming in (front.png), for the person to judge.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DISkyRainTest.generated.h"

UCLASS(NotPlaceable, Transient)
class ADISkyRainTest : public AActor
{
	GENERATED_BODY()

public:
	ADISkyRainTest();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	static void StartIfAsked(UWorld* World);

private:
	struct FCase
	{
		FString Name;
		int32 Frames = 0, Raining = 0, BlueRaining = 0, Sunny = 0, Dry = 0;
		double WorstBlue = 0.0, MostDryBlue = 0.0;
	};
	TArray<FCase> Cases;
	int32 CaseIx = -1;
	double CaseAge = 0.0, SampleIn = 0.0, WaitAge = 0.0;
	bool bWaiting = false, bDone = false, bAll = true;
	bool bRainingAtShot = false;
	FString ShotDir, PendingSave;
	int32 ShowerShots = 0;
	void DumpMaps(const FString& Name) const;
	FDelegateHandle ShotHandle;
	UPROPERTY() TObjectPtr<class ACameraActor> Camera;
	FVector Spot = FVector::ZeroVector;

	void StartCase(int32 Ix);
	void EndCase();
	void LookUp();
	void LookAt(const FVector& To);
	void OnShot(int32 Width, int32 Height, const TArray<FColor>& Colors);
	void SaveShot(const FString& Name);
	void Quit();
};
