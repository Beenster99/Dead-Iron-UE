// The cab, lights and air upgrades' hands-off check (Docs/VehicleUpgrades.md, plan stage V4), alone on
// the estate (Tools/cab_kit_test.ps1):
//
//   -DICabKitTest
//
// A Ranger is ordered (she has no tyre pressure control of her own). The tyre pressure kit goes on: its
// valve is in her cab, saying it needs the compressor, and does nothing; the compressor goes on: her own
// sim has the big trucks' tyre pressure system, and from her seat, the valve at DOWN, her tyres go down.
// Air horns go on: her horn is the air horns. At night her spot lamps, flood lamps, roof bar and rear
// work lamps go on and shine on her switches (every lamp counted), her batteries run down with the engine
// off, and a picture of each set's light on the ground is saved (Saved/Screenshots/.../cabkit_night_*.png)
// beside one of her headlamps alone. Then, back in her cab on a wet night, her tilt, oil temperature and
// wading gauges go on (all three drawn on their pods, tilt near its middle, wading at nought), with the
// heater and demister (its switch in her cab, her own sim warming her cab), the wireless set (a sharper
// bearing), lockers and roof rack; her glass mists with her in it, and her heater switch reaches her.
// Each step logs "DI TEST PASS cabkit:<step>" or
// "DI TEST FAILED cabkit:<step>: why"; the run quits when done.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DICabKitTest.generated.h"

class ACameraActor;
class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADICabKitTest : public AActor
{
	GENERATED_BODY()

public:
	ADICabKitTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	double Age = 0.0, StepAt = 0.0;
	int32 Step = 0;
	int32 Shot = 0;
	double ChargeBefore = 0.0;
	TWeakObjectPtr<ADITruck> Her;
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Cam;
	void Pass(const FString& What);
	void Fail(const FString& What, const FString& Why);
	void Next() { ++Step; StepAt = Age; }
	void Quit();
	// Only these of her lamp upgrades on her (the rest taken off and their loose parts cleared away).
	void OnlyLamps(const TArray<FName>& Keep);
};
