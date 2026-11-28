// The rain you see round you (Docs/Weather.md), one per machine, spawned by ADIWeather: torque-shed-ue's
// ATorqueWeatherFx (Source/TorqueShedProto/Weather/TorqueWeatherFx.h at 456b80e), moved to Dead Iron UE
// without its bikes' tyre spray. Falling rain round the camera, slanting with the wind and streaking past
// as you drive, and drops splashing on the ground; under a roof (the shed, a bridge) it stops.
//
// Camera-facing sprites on two instanced meshes wearing /Game/Weather/M_DIRainSprite (each sprite's
// colour, opacity, softness and seed in its custom data). How many streaks: -DIRainDrops=<n> (2000).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWeatherFx.generated.h"

class UInstancedStaticMeshComponent;

UCLASS(NotPlaceable, Transient)
class ADIWeatherFx : public AActor
{
	GENERATED_BODY()

public:
	ADIWeatherFx();
	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;

	// For the log and the tests: drops falling now, splashes in the air.
	int32 DropsShown() const { return Shown; }
	int32 BitsShown() const { return Bits.Num(); }
	// 0 under a roof .. 1 out under the sky (eased).
	float OpenToSky() const { return Open; }

private:
	// Rain: a fixed pool of streaks in a box round the camera, each wrapping round as it leaves the box.
	struct FDrop
	{
		FVector Pos = FVector::ZeroVector;
		float Fall = 900.0f;   // cm/s
		float Seed = 0.0f;
	};
	TArray<FDrop> Drops;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Streaks = nullptr;
	int32 Shown = 0;
	bool bStreaksHidden = true;

	// Splashes: short-lived droplets, simulated here, drawn back to front.
	struct FBit
	{
		FVector Pos = FVector::ZeroVector, Vel = FVector::ZeroVector;
		float Age = 0.0f, Life = 0.5f, Size0 = 5.0f, Size1 = 10.0f, Alpha = 0.2f, Seed = 0.0f, Gravity = 980.0f;
	};
	TArray<FBit> Bits;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Puffs = nullptr;
	int32 PuffPool = 0, PuffsDrawn = 0;
	double SplashDebt = 0.0;

	// Where the camera is and how it's moving; and how open to the sky it is.
	FVector Eye = FVector::ZeroVector, EyeVel = FVector::ZeroVector, LastEye = FVector::ZeroVector;
	bool bHaveEye = false;
	float Open = 1.0f, OpenTarget = 1.0f;
	double ShelterCheckIn = 0.0;

	void Make();
	bool bMade = false;
	void TickRain(float Dt, double Show, const FVector& Wind);
	void TickSplashes(float Dt, double Show);
	void SimulateBits(float Dt);
	void DrawBits();
	bool GroundBelow(const FVector& At, FVector& Hit) const;
};
