// The rain's frame cost, measured (not a pass/fail check): -DIRainProfile=cab|out on the estate, with the
// weather and scalability as given (-DIWeather=heavy, -DIWeather=heavy -DICold=8 -DISnow=10 for snow; the
// game's own settings). A Scout is stood near the player under the open sky; "cab" puts the player in her
// driver's seat, "out" looks at her from 7 m off. After 20 s to settle it measures 15 s of frames (average,
// 1% low, GPU ms), runs ProfileGPU once (the passes go to the log), logs "DI RAIN PROFILE ..." lines and quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIRainProfile.generated.h"

UCLASS(NotPlaceable, Transient)
class ADIRainProfile : public AActor
{
	GENERATED_BODY()

public:
	ADIRainProfile();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0, Tried = 0;
	double Age = 0.0, StepAt = 0.0;
	bool bCab = true;
	FString ShotPrefix;
	TWeakObjectPtr<class UDirectionalLightComponent> SunLight;
	const void* LastProxy = nullptr;
	FQuat LastQuat = FQuat::Identity;
	int32 Turns = 0, ProxyChanges = 0;
	double TurnDeg = 0.0, MostTurnDeg = 0.0;
	TArray<float> FrameMs, GpuMs;
	TWeakObjectPtr<class ADITruck> Truck;
	UPROPERTY() TObjectPtr<class ACameraActor> Camera;
	void Next() { ++Step; StepAt = Age; }
};
