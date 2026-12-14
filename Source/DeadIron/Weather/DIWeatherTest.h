// The rain and snow's hands-off check (Docs/Weather.md "Rain and snow"), -DIRainTest on any map with
// weather (the estate for the snow on the ground). Each step logs "DI TEST PASS rain:<step>" or
// "DI TEST FAILED rain:<step>: why"; it ends "DI TEST PASS rain" and quits.
//
//   storm   a thunderstorm held: most of the near drops and the far sheets drawn, the cover picture filled
//           round the camera
//   cover   200 places within 12 m: where a line straight up meets a roof (or a truck) the cover picture
//           stops the rain above that place too, so no drop is drawn under cover (97 % or better agree)
//   fps     10 s of the storm at 60 fps or better on average
//   snow    a blizzard held with 30 cm lying: flakes (the look's snow share), the lying snow's look on,
//           snow under the player for the trucks (on the estate)
//   fps2    10 s of the blizzard at 60 fps or better
//   thaw    mild air and six game hours: the lying snow goes down
//
// -DIRainShots=<folder> instead takes the two pictures: heavy rain at night in the yard beside a truck under
// the open sky with her headlamps on (rain_night.png), and snow falling on the highest ground near (snow_hill.png), then quits.
// With -DIRainShotSet=surfaces: the lying snow with a truck's tracks and boot prints, drifted round a truck
// (snow_tracks.png), and heavy rain running off her in streams with boot prints in the mud (rain_runoff.png).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWeatherTest.generated.h"

UCLASS(NotPlaceable, Transient)
class ADIWeatherTest : public AActor
{
	GENERATED_BODY()

public:
	ADIWeatherTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double Age = 0.0, Frames = 0.0, Worst = 0.0, Before = 0.0;
	bool bDone = false, bAll = true, bShots = false;
	FString ShotDir;
	UPROPERTY() TObjectPtr<class ACameraActor> Camera;
	void TickShots(class ADIWeather* Wx, class APlayerController* PC);
	void TickSurfaceShots(class ADIWeather* Wx, class APlayerController* PC);
	class ADITruck* OpenTruck(const FVector& Eye) const;
	void TickNightDiag(class ADIWeather* Wx, class APlayerController* PC);
	bool bDiagShot = false;
	FVector OpenView(const FVector& At, const FVector& Fwd, double Dist, double Height) const;
	UPROPERTY() TObjectPtr<class ADITruck> ShotTruck;
	void Look(class APlayerController* PC, const FVector& From, const FVector& To);
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	bool Fps(const TCHAR* Name, float Dt);
};
