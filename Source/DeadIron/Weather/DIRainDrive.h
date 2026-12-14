// The rain seen from a truck on the move (pictures and frame times, not a pass/fail check; Docs/Weather.md "Checks"):
// -DIRainDrive=<folder> on the estate, with the weather, the hour and the settings as given (-DIWeather=heavy
// -DIClock=23 -DISettings: what a player has). A Ranger with her headlamps, cab light and wipers on is looked at from
// her driver's eye, from behind (the chase view), through her cab from close outside, over her bonnet and down at the
// ground beside her: standing, at speed, and stopped again, so what changes with her speed shows. Each view is held
// two seconds, its frames timed, then pictured: <folder>/<rest|speed|stopped>_<view>.png. Logs "DI RAIN DRIVE ...".
// -DIRainDriveKind=<kind> takes another truck. -DIRainDriveTry=cvar=value;cvar=value: at speed, the cab, the bonnet
// and the smoke again with each console variable changed in turn (and put back), to find what draws something
// (-DIRainDriveRest: parked, not at speed). -DIRainDriveWatch: at speed, the cab view again for 15 seconds, four
// pictures a second (watch_NN.png), for what only flashes now and then; then the same with each of the tries
// (watch<try>_NN.png) in place of their views.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Vehicle/DITruck.h"
#include "DIRainDrive.generated.h"

UCLASS(NotPlaceable, Transient)
class ADIRainDrive : public AActor
{
	GENERATED_BODY()

public:
	ADIRainDrive();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	static constexpr int32 Views = 7;
	int32 Step = 0, Tried = 0, View = -1, Frames = 0;
	double Age = 0.0, StepAt = 0.0, ViewAt = 0.0, FrameTime = 0.0, GpuTime = 0.0;
	bool bShot = false;
	UPROPERTY(Transient) TObjectPtr<class USpotLightComponent> Torch = nullptr;
	FString Folder;
	TArray<FString> Tries;   // cvar=value
	int32 TryAt = 0;
	FString TryWas;          // what the one being tried was
	bool bTrying = false;
	int32 Watched = -1;      // -DIRainDriveWatch's pictures so far, this setting
	int32 Watching = -1;     // which try it watches (-1 none yet: as set)
	void SetTry(int32 I);
	void EndTry(int32 I);
	FName Kind = TEXT("ranger");
	FDITruckControls Controls;
	TWeakObjectPtr<ADITruck> Truck;
	UPROPERTY(Transient) TObjectPtr<class ACameraActor> Camera;
	void Next() { ++Step; StepAt = Age; View = -1; }
	void Look(int32 V);
	/** Each view in turn; true when the last is taken. */
	bool ShowAll(const FString& Phase, float DeltaSeconds, int32 Every = 1);
	void Quit();
};
