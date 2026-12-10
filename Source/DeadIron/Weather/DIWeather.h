// The weather and the clock over the estate (Docs/Weather.md): one per level, placed by the level's
// builder, or spawned by itself on the host in a level that has none (UDIWeatherSpawner).
//
// The host keeps Dead Iron's weather (Sim/Weather/EstateWeather.h: spells dealt ahead from a seed, the
// ground's two wetnesses, the burns' spate) and the game's clock, and sends all of it to everyone a few
// times a second; each machine steps its own copy between, so the sky moves smoothly and every player
// sees the same weather, the same sun and the same lightning. On each machine it then:
//  - turns the level's sun to the real sun over Saddell for the clock's date and time (and to the
//    moon once the sun's light is gone and the moon is up);
//  - hands the weather to ADISky (sun light, sky light, atmosphere, fog, clouds, stars, lightning) and
//    ADIWeatherFx (the rain round the camera), both its own and never sent;
//  - softens the estate's ground with the rain (FEstateGround::SetWetness), every game minute;
//  - sets MPC_Weather for the ground's, foliage's and water's materials.
//
// Command line (host): -DIWeather=dry|showers|steady|heavy|fog|storm (the spell now, for six game hours),
// -DIClock=<hour> (the clock now), -DITimeScale=<x> (the clock's speed, 1 = Dead Iron's 30 minute day),
// -DIDifficulty=settled|changeable|wet, -DIWeatherSeed=<n>. Console (host): di.Weather <kind> [hours],
// di.Clock <hour>, di.TimeScale <x>, di.Forecast.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "Weather/EstateWeather.h"
#include "DIWeather.generated.h"

class ADISky;
class ADIWeatherFx;
class ADirectionalLight;
class UMaterialParameterCollection;

USTRUCT()
struct FDIWeatherSpellRep
{
	GENERATED_BODY()
	UPROPERTY() uint8 Kind = 0;
	UPROPERTY() double From = 0.0;
	UPROPERTY() double To = 0.0;
};

// Everything the host sends: the whole weather state, the clock's speed, and the clouds' drift.
USTRUCT()
struct FDIWeatherRep
{
	GENERATED_BODY()
	UPROPERTY() double Hours = 0.0;
	UPROPERTY() uint8 Difficulty = 1;
	UPROPERTY() int32 Rng = 0;
	UPROPERTY() TArray<FDIWeatherSpellRep> Spells;
	UPROPERTY() double Open = 0.35;
	UPROPERTY() double Forest = 0.35;
	UPROPERTY() double Flood = 0.0;
	UPROPERTY() float TimeScale = 1.0f;
	// The clouds' drift at the low, middle and high layers, metres east and north (ADISky adds it up).
	UPROPERTY() float DriftE[3] = {0.0f, 0.0f, 0.0f};
	UPROPERTY() float DriftN[3] = {0.0f, 0.0f, 0.0f};
	UPROPERTY() bool bDrift = false;
	// The lying snow at its five heights (m), slush, ice, and the held chill (C) (Sim/Weather/Snow.h).
	UPROPERTY() float Snow[8] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
	// Frost in the ground at the same five heights (0..1; game loop L5).
	UPROPERTY() float Frost[5] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
};

UCLASS()
class ADIWeather : public AActor
{
	GENERATED_BODY()

public:
	ADIWeather();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	// The level's weather (nullptr before it has one).
	static ADIWeather* Get(const UObject* WorldContext);

	// --- What everything reads ---
	const DeadIronSim::FWeatherState& GetState() const { return W; }
	DeadIronSim::FWeatherNow GetNow() const { return DeadIronSim::WeatherNow(&W); }
	DeadIronSim::FEstateClock GetClock() const { DeadIronSim::FEstateClock C; C.Hours = W.Hours; return C; }
	// The clock's hour (0..24), local time.
	double ClockHour() const;
	// The full weather for the sky (torque-shed-ue's State), as last worked out.
	const TorqueWeather::State& GetSkyWeather() const { return Sky; }
	// The sun now: degrees up, and bearing from north.
	double SunElevation() const { return SunE; }
	double SunBearing() const { return SunB; }
	// 0 night .. 1 day (the sky model's day light: lamps, exposure).
	float GetDayLight() const { return DayLight; }
	// Metres the burns stand above their designed level now (Dead Iron water.ts: flood x rise), and how
	// much wider they run (metres) when up at all.
	float FloodRiseMetres() const;
	float FloodWidenMetres() const;
	// The yard radio's forecast (Dead Iron's forecastCard).
	DeadIronSim::FForecastCard GetForecast() const { return DeadIronSim::ForecastCard(W, ClockHour()); }
	FString ForecastText() const;
	// The server's seconds (the same on every machine): lightning and meteors come from it.
	double ServerSeconds() const;
	// For the log and the tests.
	FString Describe() const;

	// --- The host's controls (ignored on a client) ---
	// The weather now is this kind for Hours game hours (then Dead Iron's dealing carries on).
	// Storm: heavy rain that is a thunderstorm.
	void SetWeatherNow(DeadIronSim::EWeatherKind Kind, double Hours = 3.0, bool bStorm = false);
	void SetClockHour(double Hour);
	void SetTimeScale(float Scale);
	void SetDifficulty(DeadIronSim::EWeatherDifficulty D);
	// [front end] Settings > Gameplay and saved games (Docs/Menus.md):
	// The clock to this local date and hour at Saddell, the weather now carried over unchanged (its
	// spells move with the clock), so the sun, the season and the leaves are for that day.
	void SetDateTime(int32 Year, int32 DayOfYear, double Hour);
	// A saved game's weather and clock put back as they were, and the clock's speed.
	void RestoreState(const DeadIronSim::FWeatherState& State, float Scale);
	float GetTimeScale() const { return TimeScale; }
	// [snow] A held chill (C off the air: the cold presets and tests) and snow laid now (m, at every height).
	void SetChill(double Degrees);
	void LaySnow(double Metres);
	// Host: snow lying at least this deep (m) everywhere it can lie (deeper snow already there is kept).
	void LaySnowAtLeast(double Metres);
	// The snow that has fallen here in the last few hours (m): the tracks in lying snow fill in with it.
	double FreshSnow() const { return Fresh; }

	// --- ADISky's drift sharing ---
	void ShareDrift(int32 Layer, double E, double N);
	bool SharedDrift(int32 Layer, double& E, double& N) const;

	ADISky* GetSky() const { return SkyActor; }
	ADIWeatherFx* GetFx() const { return FxActor; }

private:
	UPROPERTY(ReplicatedUsing = OnRep_Weather)
	FDIWeatherRep Rep;
	UFUNCTION()
	void OnRep_Weather();

	DeadIronSim::FWeatherState W;
	float TimeScale = 1.0f;
	bool bHaveState = false;
	void ToRep();
	void FromRep();

	UPROPERTY(Transient) TObjectPtr<ADISky> SkyActor = nullptr;
	UPROPERTY(Transient) TObjectPtr<ADIWeatherFx> FxActor = nullptr;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> WeatherMpc = nullptr;

	TorqueWeather::State Sky;
	double SunE = 30.0, SunB = 180.0;
	float DayLight = 1.0f;
	double ApplyIn = 0.0, GroundIn = 0.0, SendIn = 0.0;
	double GroundAtHours = -1.0;
	double Fresh = 0.0;
	FString LastKindLogged;

	TWeakObjectPtr<ADirectionalLight> SunActor;
	void ApplySun();
	void ApplySky();
	void ApplyMpc();
	void DriveGround();
	void ReadCommandLine();
};

// Spawns an ADIWeather on the host in any game level that has a sun and no weather of its own (the yard),
// so every level gets day, night and weather.
UCLASS()
class UDIWeatherSpawner : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& World) override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
};
