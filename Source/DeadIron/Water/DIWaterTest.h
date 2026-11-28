// The water's hands-off check (Docs/Water.md "Tests"), on the estate, alone:
//   -DIWaterTest      a Ranger is stood 18 m short of the yard's ford on the ford track, started and
//                     driven through it in first gear, the player standing on the bank watching. Passes
//                     "water:ripples" when the ripples are on at the ford and a bow wave stands at her
//                     front wheels; takes Saved/Screenshots/water_ford_mid.png as she is mid-ford (and
//                     water_ford_wake.png after); then "water:perf <fps>" when 20 s watching the ford with
//                     the ripples running average 60 fps or better (worst frame logged). Then quits.
// Spawned by UDIWaterSubsystem when the command line asks. Tools/water_test.ps1 runs it and prints the lines.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWaterTest.generated.h"

class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADIWaterTest : public AActor
{
	GENERATED_BODY()

public:
	ADIWaterTest();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

private:
	void Pass(const FString& Step);
	void Fail(const FString& Step, const FString& Why);
	void Quit();
	bool FindWay();
	double PastFord(const FVector& At) const;
	void Watch();
	int32 Stage = 0;
	double Age = 0, StageAt = 0;
	FVector FordAt = FVector::ZeroVector, From = FVector::ZeroVector, To = FVector::ZeroVector;
	TWeakObjectPtr<ADITruck> Truck;
	bool bFlipped = false, bHealed = false, bShotMid = false, bShotWake = false, bPassedRipples = false;
	float BestBow = 0.f, MostBurn = 0.f;
	double MaxEnergy = 0.0, NextSay = 0.0;
	TArray<float> FrameTimes;   // s, mid-ford and watching it, in heavy rain
	void Frame(float Dt) { FrameTimes.Add(Dt); }
};
