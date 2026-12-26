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
#include "Weather/WeatherRecords.h"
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
	// [L5] Where the weather comes from (0 made up, 1 the place's records, 2 live), the save's record-year offset,
	// and the live feed's hours (FWeatherRecords::Raw16, from LiveBase, seconds since 1970) with the host's real
	// time now (so every machine reads the same live hour).
	UPROPERTY() uint8 Source = 0;
	UPROPERTY() int32 RecordYear = 0;
	UPROPERTY() double LiveBase = 0.0;
	UPROPERTY() double LiveNow = 0.0;
	UPROPERTY() TArray<int16> Live;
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
	// [L4] The spell now carries on to its end, then this kind for Hours (then Dead Iron deals the rest): a
	// change of weather that comes in as weather does (the -DISkyRainTest's front).
	void SetWeatherThen(DeadIronSim::EWeatherKind Kind, double Hours);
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

	// --- [L4] One weather over the map (Sim/Weather/WeatherField.h, Docs/Weather.md "The weather field") ---
	// The field and the regime it lays out (the spells now; real records or the live feed in L5).
	const DeadIronSim::FWeatherField& GetField() const { return Field; }
	DeadIronSim::FRegimeAt Regime() const;
	// The weather at a place in the level (cm), as the field has it (before the cold and snow: ColdSky).
	TorqueWeather::State WeatherAt(const FVector& At) const;
	// Rain falling at a place, mm an hour, and on Dead Iron's 0..1 scale (steady rain about 0.45, heavy 1).
	double RainAt(const FVector& At) const;
	double Rain01At(const FVector& At) const { return Rain01Of(RainAt(At)); }
	// The rain falling where this machine's camera is (0..1): the eye's and the ear's.
	double Rain01Here() const { return Rain01Of(Sky.Rain); }
	static double Rain01Of(double MmPerHour) { return MmPerHour > 0.0 ? 1.0 - FMath::Exp(-MmPerHour / 2.5) : 0.0; }
	// The field painted round the camera for the sky (the weather map on the clouds, the rain shafts, the
	// storms): a near grid the size of the weather map and a wide one past it. Generation: bumped each time
	// a fresh painting is swapped in.
	const TorqueWeather::Grid& FieldNear() const { return NearGrid; }
	const TorqueWeather::Grid& FieldWide() const { return WideGrid; }
	int32 FieldGeneration() const { return FieldGen; }
	const std::vector<DeadIronSim::FShowerCell>& ShowersNow() const { return CellsNow; }

	// --- [L5] Real weather: the place's records (default) or the live feed (Docs/Weather.md "Real weather records") ---
	// Host: where the weather comes from (FrontRules EWeatherSourceKind). Records or live without data fall
	// back to Dead Iron's made-up dealing.
	void SetSource(int32 InSource);
	int32 GetSource() const { return W.Source; }
	// True when the weather now really comes from the records or the live feed.
	bool RealWeatherOn() const;
	const DeadIronSim::FWeatherRecords& GetRecords() const { return Records; }
	// For the menus and the log: "real weather: Saddell's records, 1976" / "live, fetched 12 min ago" / "made up".
	FString SourceText() const;
	// The record hour for a game hour (records mode).
	double RecordIndexAt(double GameHours) const;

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
	bool bNightDirection = false;
	float DayLight = 1.0f;
	double ApplyIn = 0.0, GroundIn = 0.0, SendIn = 0.0;
	double GroundAtHours = -1.0;
	double Fresh = 0.0;
	FString LastKindLogged;

	// [L4] The field, its showers now (refreshed a few times a second) and its painting, a few rows a frame.
	DeadIronSim::FWeatherField Field;
	std::vector<DeadIronSim::FShowerCell> CellsNow;
	double CellsAtHours = -1e9;
	TorqueWeather::Grid NearGrid, WideGrid, NearBack;
	int32 PaintRow = -1;
	double PaintE = 0.0, PaintN = 0.0, PaintH = 0.0;
	int32 FieldGen = 0;
	double MiddleLat = 55.53, MiddleLon = -5.55;
	void TickField();
	// [L5]
	DeadIronSim::FWeatherRecords Records, LiveRecords;
	FString RecordsWhy;
	double LiveNowLocal = 0.0;       // the live feed's real time now on this machine (host's, stepped between sends)
	double LiveFetchIn = 0.0, LiveFetchedAt = -1.0;
	bool bLiveFetching = false;
	double SpellsAtHours = -1e9;
	void LoadRecords();
	void TickSource(float Dt);
	void FetchLive();
	void SpellsFromReal();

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
