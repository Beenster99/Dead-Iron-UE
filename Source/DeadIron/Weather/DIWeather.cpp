#include "Weather/DIWeather.h"
#include "Bike/DIRideTiming.h"

#include "Front/FrontRules.h"

#include "DeadIron.h"
#include "Weather/DISky.h"
#include "Weather/DIWeatherFx.h"
#include "Weather/Snow.h"
#include "Weather/DIWeatherTest.h"
#include "Weather/DISkyRainTest.h"
#include "Map/DIMaps.h"
#include "Dom/JsonObject.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/DateTime.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Weather/DIRainDrive.h"
#include "Weather/DIRainProfile.h"
#include "Weather/Torque/SkyModel.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"

#include <limits>

// The estate's ground (the map thread's): softened by the rain on every machine. Built only once the map's
// actor is in the code.
#if __has_include("Map/DIEstate.h")
#include "Map/DIEstate.h"
#include "Sim/Map/EstateGround.h"
#define DI_WEATHER_HAS_ESTATE 1
#else
#define DI_WEATHER_HAS_ESTATE 0
#endif

using namespace DeadIronSim;

namespace
{
// How hard the wind drifts the lying snow, 0 still .. 1 a gale (SnowGround.h WindDrift, MPC_Weather Wind, as the materials work it).
double SnowWindOf(const TorqueWeather::State& S)
{
	return FMath::Clamp((TorqueWeather::SwayFromWind(S) - 0.3) / 1.5, 0.0, 1.0);
}
// The light's yaw for a bearing (degrees from north): the levels have x east and y south, and the light
// shines away from the sun (torque-shed-ue's LightYaw).
double LightYaw(double Bearing)
{
	const double B = FMath::DegreesToRadians(Bearing);
	return FMath::RadiansToDegrees(FMath::Atan2(FMath::Cos(B), -FMath::Sin(B)));
}

bool KindFromText(const FString& Text, EWeatherKind& Kind, bool& bStorm)
{
	bStorm = Text.Equals(TEXT("storm"), ESearchCase::IgnoreCase) || Text.Equals(TEXT("thunder"), ESearchCase::IgnoreCase);
	if (bStorm)
	{
		Kind = EWeatherKind::Heavy;
		return true;
	}
	return WeatherFromKey(std::string(TCHAR_TO_UTF8(*Text.ToLower())), Kind);
}

// A heavy spell's start, moved by under a game minute until the hash makes it a thunderstorm (or not).
double StormFrom(double From, bool bStorm)
{
	for (int32 I = 0; I < 2000; ++I)
	{
		const FSpell S{EWeatherKind::Heavy, From + I * 0.0001, From + 1.0};
		if (IsThunderSpell(S) == bStorm) return S.From;
	}
	return From;
}

ADIWeather* HostWeather(UWorld* World)
{
	ADIWeather* Wx = World ? ADIWeather::Get(World) : nullptr;
	return Wx && Wx->HasAuthority() ? Wx : nullptr;
}

FAutoConsoleCommandWithWorldAndArgs CmdWeather(TEXT("di.Weather"),
	TEXT("di.Weather <dry|showers|steady|heavy|fog|storm> [hours]: the weather now (host)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
		ADIWeather* Wx = HostWeather(World);
		EWeatherKind Kind = EWeatherKind::Dry;
		bool bStorm = false;
		if (!Wx || Args.Num() < 1 || !KindFromText(Args[0], Kind, bStorm))
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: di.Weather <dry|showers|steady|heavy|fog|storm> [hours], on the host"));
			return;
		}
		Wx->SetWeatherNow(Kind, Args.Num() > 1 ? FCString::Atod(*Args[1]) : 3.0, bStorm);
	}));
FAutoConsoleCommandWithWorldAndArgs CmdClock(TEXT("di.Clock"), TEXT("di.Clock <hour>: the clock now, 0..24 (host)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
		if (ADIWeather* Wx = HostWeather(World); Wx && Args.Num() > 0) Wx->SetClockHour(FCString::Atod(*Args[0]));
	}));
// (For pictures of the seasons: the leaves, the sun and the snow follow the date.)
FAutoConsoleCommandWithWorldAndArgs CmdDate(TEXT("di.Date"), TEXT("di.Date <day of year 1..366> [year]: the date now, the hour kept (host)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
		ADIWeather* Wx = HostWeather(World);
		if (!Wx || Args.Num() < 1)
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: di.Date <day of year> [year], on the host"));
			return;
		}
		const int32 Year = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : Wx->GetClock().Year(EstateCalendar());
		Wx->SetDateTime(Year, FMath::Clamp(FCString::Atoi(*Args[0]), 1, DeadIronFront::IsLeap(Year) ? 366 : 365), Wx->ClockHour());
	}));
FAutoConsoleCommandWithWorldAndArgs CmdScale(TEXT("di.TimeScale"), TEXT("di.TimeScale <x>: the clock's speed, 1 = a 30 minute day (host)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
		if (ADIWeather* Wx = HostWeather(World); Wx && Args.Num() > 0) Wx->SetTimeScale((float)FCString::Atod(*Args[0]));
	}));
FAutoConsoleCommandWithWorld CmdForecast(TEXT("di.Forecast"), TEXT("di.Forecast: the yard radio's forecast and the sky's numbers, to the log"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World) {
		if (ADIWeather* Wx = ADIWeather::Get(World))
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: %s"), *Wx->ForecastText());
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: %s"), *Wx->Describe());
		}
	}));
} // namespace

ADIWeather::ADIWeather()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(2.0f);
	SetMinNetUpdateFrequency(0.5f);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	W = NewWeather(1);
}

ADIWeather* ADIWeather::Get(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	for (TActorIterator<ADIWeather> It(World); It; ++It)
		if (IsValid(*It)) return *It;
	return nullptr;
}

void ADIWeather::BeginPlay()
{
	Super::BeginPlay();
	LoadRecords();   // ([L5] every machine: the map pack's Weather/records.bin)
	if (HasAuthority())
	{
		ReadCommandLine();
		bHaveState = true;
		ToRep();
	}
	// The sky and the rain are each machine's own (nothing of them is sent).
	if (GetNetMode() != NM_DedicatedServer)
	{
		FActorSpawnParameters P;
		P.Owner = this;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		P.ObjectFlags |= RF_Transient;
		SkyActor = GetWorld()->SpawnActor<ADISky>(ADISky::StaticClass(), FTransform::Identity, P);
		FxActor = GetWorld()->SpawnActor<ADIWeatherFx>(ADIWeatherFx::StaticClass(), FTransform::Identity, P);
	}
	WeatherMpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Weather/MPC_Weather.MPC_Weather"));
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: %s, %s; MPC_Weather %s; estate ground %s"),
		HasAuthority() ? TEXT("host") : TEXT("joined"), *ForecastText(), WeatherMpc ? TEXT("yes") : TEXT("NOT built (run Tools/ue_build_weather.py)"),
		DI_WEATHER_HAS_ESTATE ? TEXT("in the build") : TEXT("not in this build"));
	ApplySun();
	ApplySky();
	ADISkyRainTest::StartIfAsked(GetWorld());   // ([L4] -DISkyRainTest: no rain from a blue sky, on screen)
	ADIWeatherTest::StartIfAsked(GetWorld());   // (-DIRainTest: the rain and snow's hands-off check)
	ADIRainProfile::StartIfAsked(GetWorld());   // (-DIRainProfile=cab|out: the rain's frame cost, measured)
	ADIRainDrive::StartIfAsked(GetWorld());     // (-DIRainDrive=<folder>: pictures of the rain from a truck at rest and at speed)
}

void ADIWeather::EndPlay(const EEndPlayReason::Type Reason)
{
	if (SkyActor) SkyActor->Destroy();
	if (FxActor) FxActor->Destroy();
	SkyActor = nullptr;
	FxActor = nullptr;
	Super::EndPlay(Reason);
}

void ADIWeather::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIWeather, Rep);
}

void ADIWeather::ReadCommandLine()
{
	const TCHAR* Cmd = FCommandLine::Get();
	int32 Seed = 0;
	FString Text;
	EWeatherDifficulty Difficulty = EWeatherDifficulty::Changeable;
	if (FParse::Value(Cmd, TEXT("DIDifficulty="), Text)) DifficultyFromKey(std::string(TCHAR_TO_UTF8(*Text.ToLower())), Difficulty);
	// (The seed: the estate's, or the time the host started, so each game's weather differs.)
	if (!FParse::Value(Cmd, TEXT("DIWeatherSeed="), Seed)) Seed = (int32)(FDateTime::UtcNow().ToUnixTimestamp() & 0x7fffffff);
	W = NewWeather((uint32)Seed, Difficulty);
	// [L5] The record year this game starts in (its years walk through the records from there), and the source.
	W.RecordYear = (int32)(((uint32)Seed * 2654435761u) >> 8) % 1000;
	if (FParse::Value(Cmd, TEXT("DIWeatherSource="), Text))
		W.Source = Text == TEXT("real") ? DeadIronFront::WeatherRecords : Text == TEXT("live") ? DeadIronFront::WeatherLive : DeadIronFront::WeatherMadeUp;
	float Scale = 1.0f;
	if (FParse::Value(Cmd, TEXT("DITimeScale="), Scale)) TimeScale = FMath::Clamp(Scale, 0.0f, 1000.0f);
	double Hour = 0.0;
	if (FParse::Value(Cmd, TEXT("DIClock="), Hour)) SetClockHour(Hour);
	EWeatherKind Kind = EWeatherKind::Dry;
	bool bStorm = false;
	if (FParse::Value(Cmd, TEXT("DIWeather="), Text) && KindFromText(Text, Kind, bStorm)) SetWeatherNow(Kind, 6.0, bStorm);
	// [snow] -DICold=<C>: that much colder (a test's snow); -DISnow=<cm>: snow lying from the start.
	double Cold = 0.0, SnowCm = 0.0;
	if (FParse::Value(Cmd, TEXT("DICold="), Cold)) SetChill(-FMath::Abs(Cold));
	if (FParse::Value(Cmd, TEXT("DISnow="), SnowCm)) LaySnow(SnowCm / 100.0);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: seed %d, %s, clock %.2f, time x%.2f"), Seed,
		UTF8_TO_TCHAR(DifficultyKey(W.Difficulty)), ClockHour(), TimeScale);
}

double ADIWeather::ClockHour() const
{
	return GetClock().Clock(EstateCalendar());
}

float ADIWeather::FloodRiseMetres() const
{
	return (float)(W.Flood * WeatherConfig().FloodRise);
}

float ADIWeather::FloodWidenMetres() const
{
	return W.Flood > 0.0 ? (float)WeatherConfig().FloodWiden : 0.0f;
}

double ADIWeather::ServerSeconds() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
	return GS ? GS->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.0);
}

FString ADIWeather::ForecastText() const
{
	const FForecastCard Card = GetForecast();
	FString Out = UTF8_TO_TCHAR(Card.Summary.c_str());
	for (const auto& L : Card.Lines) Out += FString::Printf(TEXT(" | %s (%s)"), UTF8_TO_TCHAR(L.first.c_str()), UTF8_TO_TCHAR(L.second.c_str()));
	return Out;
}

FString ADIWeather::Describe() const
{
	const FWeatherNow N = GetNow();
	const FSpell* S = SpellAt(W, W.Hours);
	return FString::Printf(TEXT("clock %.2f (day %d), sun %.1f deg bearing %.0f, day light %.2f; %s%s, rain %.2f (%.1f mm/h), cloud %.2f, fog %.2f, visibility %.0f m; ground open %.2f forest %.2f, burns %.2f (%.2f m up); %s"),
		ClockHour(), GetClock().DayOfYear(EstateCalendar()), SunE, SunB, DayLight, UTF8_TO_TCHAR(WeatherKey(N.Kind)),
		S && IsThunderSpell(*S) ? TEXT(" (thunderstorm)") : TEXT(""), N.Rain, Sky.Rain, N.Cloud, N.Fog, Sky.Visibility, W.Open, W.Forest, W.Flood, FloodRiseMetres(),
		SkyActor ? *SkyActor->Describe() : TEXT("no sky"));
}

void ADIWeather::SetWeatherNow(EWeatherKind Kind, double Hours, bool bStorm)
{
	if (!HasAuthority()) return;
	// ([L5] a weather set by hand is the made-up weather's: the records don't overwrite it)
	W.Source = DeadIronFront::WeatherMadeUp;
	// The spell now ends; this one runs from now for Hours, and Dead Iron deals the rest after it.
	FSpell S{Kind, W.Hours, W.Hours + FMath::Max(Hours, 0.1)};
	if (Kind == EWeatherKind::Heavy)
	{
		S.From = StormFrom(W.Hours, bStorm);
		S.To = S.From + FMath::Max(Hours, 0.1);
		W.Hours = S.From;
	}
	W.Spells.clear();
	W.Spells.push_back(S);
	StepWeather(W, 1e-6);   // (deals the spells after it)
	ToRep();
	ForceNetUpdate();
	ApplyIn = 0.0;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: now %s%s for %.1f hours"), UTF8_TO_TCHAR(WeatherKey(Kind)),
		IsThunderSpell(S) ? TEXT(" (thunderstorm)") : TEXT(""), Hours);
}

void ADIWeather::SetWeatherThen(EWeatherKind Kind, double Hours)
{
	if (!HasAuthority() || W.Spells.empty()) return;
	const FSpell Now = W.Spells.front();
	W.Spells.clear();
	W.Spells.push_back(Now);
	W.Spells.push_back({Kind, Now.To, Now.To + FMath::Max(Hours, 0.1)});
	StepWeather(W, 1e-6);   // (deals the spells after it)
	ToRep();
	ForceNetUpdate();
	ApplyIn = 0.0;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: %s from %.1f hours on"), UTF8_TO_TCHAR(WeatherKey(Kind)), Now.To - W.Hours);
}

void ADIWeather::SetClockHour(double Hour)
{
	if (!HasAuthority()) return;
	// Forward to that hour (today, or tomorrow if it has passed): the weather moves on with it, the
	// spells and the ground as they would have gone (in game-minute steps).
	const double Now = ClockHour();
	double Ahead = FMath::Fmod(FMath::Fmod(Hour, 24.0) - Now + 48.0, 24.0);
	while (Ahead > 1e-9)
	{
		const double Step = FMath::Min(Ahead, 1.0 / 60.0);
		StepWeather(W, Step);
		StepSnow(W, EstateCalendar(), Step);
		Ahead -= Step;
	}
	ToRep();
	ForceNetUpdate();
	ApplyIn = 0.0;
}

void ADIWeather::SetTimeScale(float Scale)
{
	if (!HasAuthority()) return;
	TimeScale = FMath::Clamp(Scale, 0.0f, 1000.0f);
	ToRep();
	ForceNetUpdate();
}

void ADIWeather::SetDateTime(int32 Year, int32 DayOfYear, double Hour)
{
	if (!HasAuthority()) return;
	// [front end] Every hour in the state moves by the same amount: the spells, and so the weather, stay
	// as they are, only the calendar under them changes.
	const double Delta = DeadIronFront::HoursAt(EstateCalendar(), Year, DayOfYear, FMath::Fmod(FMath::Fmod(Hour, 24.0) + 24.0, 24.0)) - W.Hours;
	W.Hours += Delta;
	for (FSpell& S : W.Spells)
	{
		S.From += Delta;
		S.To += Delta;
	}
	GroundAtHours = -1.0;
	ToRep();
	ForceNetUpdate();
	ApplyIn = 0.0;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: clock set to %s %s"), UTF8_TO_TCHAR(DeadIronFront::DateText(Year, DayOfYear).c_str()),
		UTF8_TO_TCHAR(DeadIronFront::ClockText(Hour).c_str()));
}

void ADIWeather::RestoreState(const FWeatherState& State, float Scale)
{
	if (!HasAuthority()) return;
	W = State;
	TimeScale = FMath::Clamp(Scale, 0.0f, 1000.0f);
	bHaveState = true;
	GroundAtHours = -1.0;
	SpellsAtHours = -1e9;
	if (W.Source == DeadIronFront::WeatherLive) LiveFetchIn = 0.0;
	TickSource(0.0f);
	ToRep();
	ForceNetUpdate();
	ApplyIn = 0.0;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: restored from a saved game, clock %.2f, time x%.2f, %s"), ClockHour(), TimeScale, *ForecastText());
}

void ADIWeather::SetChill(double Degrees)
{
	if (!HasAuthority()) return;
	W.Chill = FMath::Clamp(Degrees, -30.0, 30.0);
	ToRep();
	ForceNetUpdate();
	ApplyIn = 0.0;
}

void ADIWeather::LaySnow(double Metres)
{
	if (!HasAuthority()) return;
	for (double& D : W.Snow) D = FMath::Clamp(Metres, 0.0, SnowConfig().MostDepth);
	GroundAtHours = -1.0;
	ToRep();
	ForceNetUpdate();
	ApplyIn = 0.0;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: %.0f cm of snow laid"), Metres * 100.0);
}

void ADIWeather::LaySnowAtLeast(double Metres)
{
	if (!HasAuthority()) return;
	bool bMore = false;
	for (double& D : W.Snow)
		if (D < Metres)
		{
			D = FMath::Clamp(Metres, 0.0, SnowConfig().MostDepth);
			bMore = true;
		}
	if (!bMore) return;
	GroundAtHours = -1.0;
	ToRep();
	ForceNetUpdate();
	ApplyIn = 0.0;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: snow lying at least %.0f cm"), Metres * 100.0);
}

void ADIWeather::SetDifficulty(EWeatherDifficulty D)
{
	if (!HasAuthority()) return;
	W.Difficulty = D;
	ToRep();
}

void ADIWeather::ShareDrift(int32 Layer, double E, double N)
{
	if (!HasAuthority() || Layer < 0 || Layer > 2) return;
	Rep.DriftE[Layer] = (float)E;
	Rep.DriftN[Layer] = (float)N;
	Rep.bDrift = true;
}

bool ADIWeather::SharedDrift(int32 Layer, double& E, double& N) const
{
	if (!Rep.bDrift || Layer < 0 || Layer > 2) return false;
	E = Rep.DriftE[Layer];
	N = Rep.DriftN[Layer];
	return true;
}

void ADIWeather::ToRep()
{
	Rep.Hours = W.Hours;
	Rep.Difficulty = (uint8)W.Difficulty;
	Rep.Rng = (int32)W.Rng;
	Rep.Spells.Reset();
	for (const FSpell& S : W.Spells) Rep.Spells.Add({(uint8)S.Kind, S.From, S.To});
	Rep.Open = W.Open;
	Rep.Forest = W.Forest;
	Rep.Flood = W.Flood;
	Rep.TimeScale = TimeScale;
	for (int32 I = 0; I < 5; ++I) Rep.Snow[I] = (float)W.Snow[I];
	Rep.Snow[5] = (float)W.Slush;
	Rep.Snow[6] = (float)W.Ice;
	Rep.Snow[7] = (float)W.Chill;
	for (int32 I = 0; I < 5; ++I) Rep.Frost[I] = (float)W.Frost[I];
	Rep.Source = (uint8)W.Source;
	Rep.RecordYear = W.RecordYear;
	Rep.LiveNow = LiveNowLocal;
	if (Rep.LiveBase != LiveRecords.BaseUnix() || Rep.Live.Num() != (int32)LiveRecords.Raw16().size())
	{
		Rep.LiveBase = LiveRecords.BaseUnix();
		Rep.Live.Reset();
		for (int16_t V : LiveRecords.Raw16()) Rep.Live.Add(V);
	}
}

void ADIWeather::FromRep()
{
	W.Hours = Rep.Hours;
	W.Difficulty = (EWeatherDifficulty)FMath::Min<uint8>(Rep.Difficulty, (uint8)EWeatherDifficulty::Count - 1);
	W.Rng = (uint32)Rep.Rng;
	W.Spells.clear();
	for (const FDIWeatherSpellRep& S : Rep.Spells)
		W.Spells.push_back({(EWeatherKind)FMath::Min<uint8>(S.Kind, (uint8)EWeatherKind::Count - 1), S.From, S.To});
	W.Open = Rep.Open;
	W.Forest = Rep.Forest;
	W.Flood = Rep.Flood;
	TimeScale = Rep.TimeScale;
	for (int32 I = 0; I < 5; ++I) W.Snow[I] = Rep.Snow[I];
	W.Slush = Rep.Snow[5];
	W.Ice = Rep.Snow[6];
	W.Chill = Rep.Snow[7];
	for (int32 I = 0; I < 5; ++I) W.Frost[I] = Rep.Frost[I];
	W.Source = Rep.Source;
	W.RecordYear = Rep.RecordYear;
	if (Rep.LiveNow > 0.0) LiveNowLocal = Rep.LiveNow;
	if (Rep.Live.Num() > 0 && (Rep.LiveBase != LiveRecords.BaseUnix() || Rep.Live.Num() != (int32)LiveRecords.Raw16().size()))
		LiveRecords.FromRaw16(Rep.LiveBase, std::vector<int16_t>(Rep.Live.GetData(), Rep.Live.GetData() + Rep.Live.Num()));
	bHaveState = !W.Spells.empty();
}

void ADIWeather::OnRep_Weather()
{
	// The host's state, as it was a moment ago: taken whole (it is a few minutes of game time at most
	// from ours, so nothing in the sky jumps).
	FromRep();
	ApplyIn = 0.0;
}

void ADIWeather::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.25f);
	if (bHaveState)
	{
		// The clock and the weather on by game hours (every machine steps; the host's is sent).
		const double Dh = Dt * FEstateClock::Rate(EstateCalendar()) * TimeScale;
		if (Dh > 0.0)
		{
			StepWeather(W, Dh);
		}
		// The snow lies and thaws at least at the standard day's pace (a 30 minute day), whatever the clock: with
		// the day stopped or a long day chosen it fell and fell and never lay (the person, 0.13.0: "I couldn't get
		// the snow to lay on the ground despite having weather as always snowing").
		const double DhSnow = FMath::Max(Dh, Dt * FEstateClock::Rate(EstateCalendar()));
		if (DhSnow > 0.0)
		{
			StepSnow(W, EstateCalendar(), DhSnow);
			// (The snow fallen in the last few hours here, for the tracks filling in.)
			Fresh = Fresh * FMath::Exp(-DhSnow / 3.0) + FMath::Max(0.0, Sky.Snow) * 0.01 * DhSnow;
		}
	}
	if (HasAuthority() && (SendIn -= Dt) <= 0.0)
	{
		SendIn = 0.5;
		ToRep();
	}
	const FString Kind = UTF8_TO_TCHAR(WeatherKey(GetNow().Kind));
	if (Kind != LastKindLogged)
	{
		LastKindLogged = Kind;
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] weather: %s"), *ForecastText());
	}
	TickSource(Dt);
	ApplySun();
	TickField();
	if ((ApplyIn -= Dt) <= 0.0)
	{
		ApplyIn = 0.1;
		ApplySky();
	}
	ApplyMpc();
	DriveGround();
}

static TAutoConsoleVariable<float> CVarSunStep(TEXT("di.SunStepDeg"), 0.1f,
	TEXT("Dead Iron: the sun's light turns in steps of this many degrees (each turn redraws its whole virtual shadow map)."));

static TAutoConsoleVariable<int32> CVarSunRayStep(TEXT("di.SunRayStep"), 0,
	TEXT("Measure di.SunStepDeg between light rays. 0 uses the previous full orientation for comparison."));

void ADIWeather::ApplySun()
{
	UWorld* World = GetWorld();
	if (!World) return;
	const FEstateCalendar& C = EstateCalendar();
	const FEstateClock Clock = GetClock();
	EstateSun(Clock, C, SunE, SunB);
	if (SkyActor) SkyActor->SetSkyClock(Clock.Unix(C), C.Lat, C.Lon);
	DayLight = SkyActor ? SkyActor->DayLightAt(SunE) : FMath::SmoothStep(-4.0f, 6.0f, (float)SunE);
	if (!SunActor.IsValid())
	{
		// The level's sun: the one tagged DISun, else the first.
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			if (!SunActor.IsValid() || It->ActorHasTag(FName(TEXT("DISun")))) SunActor = *It;
			if (It->ActorHasTag(FName(TEXT("DISun")))) break;
		}
		if (ADirectionalLight* Sun = SunActor.Get())
			if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
				L->SetMobility(EComponentMobility::Movable);
	}
	ADirectionalLight* Sun = SunActor.Get();
	if (!Sun) return;
	// Below the horizon the light goes on pointing at the real sun (down to the sky's lowest), so the
	// glow sits where it went down; once its light is gone and the moon is up, the light is the moon's, and with
	// no moon the night floor's, high and soft (ADISky::NightLightNow).
	double Points = SkyActor ? SkyActor->LightElevationAt(SunE) : FMath::Max(SunE, 2.0);
	double PointsBearing = SunB;
	double MoonE = 0.0, MoonB = 0.0;
	const bool bNight = SkyActor && SkyActor->NightLightNow(SunE, MoonE, MoonB);
	// Direction is updated each frame but sky photometry normally runs at 10 Hz.
	// Never point a daytime intensity at the night source or vice versa.
	if (bNightDirection != bNight) ApplyIn = 0.0;
	bNightDirection = bNight;
	if (bNight)
	{
		Points = MoonE;
		PointsBearing = MoonB;
	}
	const FRotator Want(-Points, LightYaw(PointsBearing), 0.0);
	// Turned in steps of 0.1 deg, not each frame: any turn of the light throws its whole virtual shadow map cache
	// away and every page is drawn again. In a short day the sun moved 0.02 deg every other frame, so nothing
	// was ever cached (9-10 ms of shadows at 4K, dry or wet). A 0.1 deg step moves a 10 m tree's shadow tip
	// about 5 cm, a fifth of the sun's disc: in a 30 minute day twice a second, in a real day every 24 s.
	// (di.SunStepDeg: 0.01 was the old way, for comparing.)
	// A directional light is invariant under roll about its ray. At high elevations
	// a change of azimuth can rotate the actor much farther than the light ray.
	const double TurnDeg = FMath::RadiansToDegrees(CVarSunRayStep.GetValueOnGameThread()
		? FMath::Acos(FVector::DotProduct(Sun->GetActorForwardVector(), Want.Vector()))
		: Sun->GetActorQuat().AngularDistance(Want.Quaternion()));
	if (TurnDeg >= FMath::Max(0.001f, CVarSunStep.GetValueOnGameThread()))
	{
		Sun->SetActorRotation(Want);
		if (DIRideTiming::bActive) DIRideTiming::Current.bSunTurned = true;
#if !UE_BUILD_SHIPPING
		if (FParse::Param(FCommandLine::Get(), TEXT("DIKTMVSM")))
		{
			UE_LOG(LogDeadIron, Display, TEXT("KTM sun step %.5f elevation %.2f"), TurnDeg, Points);
		}
#endif
	}
}

// --- [L4] One weather over the map -------------------------------------------------------------------------

namespace
{
// The weather map's size and the grids painted for it (the sky's looks say the map's size).
constexpr int32 NearN = 129;       // points a side: the weather map's 128 texels and one (700 m: a shower core is several)
constexpr int32 WideN = 17;
constexpr double WideStepM = 12000.0;
constexpr int32 PaintRowsPerTick = 8;
constexpr double CellsEveryH = 0.004;   // the showers worked out again every 0.3 s of a normal day
}

FRegimeAt ADIWeather::Regime() const
{
	// [L5] The place's records, or the live feed: the real weather, hour by hour.
	if (W.Source == DeadIronFront::WeatherLive && LiveRecords.Valid())
	{
		const DeadIronSim::FWeatherRecords* L = &LiveRecords;
		const double NowIndex = LiveRecords.IndexForUnix(LiveNowLocal), H0 = W.Hours;
		// (game hours either side of now are real hours of the feed: the front's cloud ahead is the forecast's)
		return [L, NowIndex, H0](double H) { return L->RegimeAt(NowIndex + (H - H0)); };
	}
	if (W.Source != DeadIronFront::WeatherMadeUp && Records.Valid())
	{
		const ADIWeather* Self = this;
		return [Self](double H) { return Self->Records.RegimeAt(Self->RecordIndexAt(H)); };
	}
	// (The spells, as they are now: the field asks it hundreds of times a frame, and the spells change only
	// when stepped, on this machine, between those asks.)
	const FWeatherState* State = &W;
	return [State](double H) { return SpellRegime(*State, H); };
}

// --- [L5] Real weather -------------------------------------------------------------------------------------

double ADIWeather::RecordIndexAt(double GameHours) const
{
	FEstateClock Clock;
	Clock.Hours = GameHours;
	return Records.IndexFor(Clock.Unix(EstateCalendar()), W.RecordYear);
}

bool ADIWeather::RealWeatherOn() const
{
	return (W.Source == DeadIronFront::WeatherLive && LiveRecords.Valid()) || (W.Source != DeadIronFront::WeatherMadeUp && Records.Valid());
}

FString ADIWeather::SourceText() const
{
	if (W.Source == DeadIronFront::WeatherLive && LiveRecords.Valid())
		return FString::Printf(TEXT("live weather at %.2f, %.2f (fetched %s)"), Records.Valid() ? Records.Lat() : MiddleLat, Records.Valid() ? Records.Lon() : MiddleLon,
			LiveFetchedAt < 0.0 ? TEXT("by the host") : *FString::Printf(TEXT("%.0f min ago"), (FPlatformTime::Seconds() - LiveFetchedAt) / 60.0));
	if (W.Source != DeadIronFront::WeatherMadeUp && Records.Valid())
	{
		const double I = RecordIndexAt(W.Hours);
		return FString::Printf(TEXT("real weather: this place's records (ERA5), now %d's"), Records.FirstYear() + (int32)(I / (365.25 * 24.0)));
	}
	if (W.Source != DeadIronFront::WeatherMadeUp)
		return FString::Printf(TEXT("made up (no records for this map: %s)"), *RecordsWhy);
	return TEXT("made up (Dead Iron's dealing)");
}

void ADIWeather::LoadRecords()
{
	const FString Path = FDIMaps::DataFile(this, TEXT("Weather/records.bin"));
	std::string Why;
	if (!Path.IsEmpty() && Records.Load(TCHAR_TO_UTF8(*Path), &Why))
	{
		MiddleLat = Records.Lat();
		MiddleLon = Records.Lon();
		RecordsWhy.Reset();
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: records for %.3f, %.3f, %d to %d (%d hours) from %s"), Records.Lat(), Records.Lon(),
			Records.FirstYear(), Records.FirstYear() + Records.Years() - 1, (int32)Records.HourCount(), *Path);
	}
	else
	{
		RecordsWhy = Path.IsEmpty() ? FString(TEXT("no map folder")) : UTF8_TO_TCHAR(Why.c_str());
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: no weather records for this map (%s): the made-up weather stands in"), *RecordsWhy);
	}
}

void ADIWeather::SetSource(int32 InSource)
{
	if (!HasAuthority()) return;
	W.Source = FMath::Clamp(InSource, 0, 2);
	SpellsAtHours = -1e9;
	if (W.Source == DeadIronFront::WeatherLive) LiveFetchIn = 0.0;
	TickSource(0.0f);
	ToRep();
	ForceNetUpdate();
	ApplyIn = 0.0;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: %s"), *SourceText());
}

void ADIWeather::SpellsFromReal()
{
	// Dead Iron's spells from the real weather for the hours ahead (the forecast card, the ground, the burns
	// read them as ever; the forecast is the real one). Each spell keeps its start (a run that began up to a
	// day ago is found from there), so nothing keyed to a spell's start changes under it.
	const double From = FMath::FloorToDouble(W.Hours / 0.25) * 0.25 - 24.0;
	const double To = W.Hours + WeatherConfig().Forecast + 2.0;
	std::vector<FSpell> S;
	if (W.Source == DeadIronFront::WeatherLive && LiveRecords.Valid())
	{
		const double NowIndex = LiveRecords.IndexForUnix(LiveNowLocal), H0 = W.Hours;
		S = LiveRecords.Spells(From, To, [NowIndex, H0](double H) { return NowIndex + (H - H0); });
	}
	else
		S = Records.Spells(From, To, [this](double H) { return RecordIndexAt(H); });
	while (S.size() > 1 && S.front().To <= W.Hours) S.erase(S.begin());
	if (!S.empty()) W.Spells = S;
}

void ADIWeather::TickSource(float Dt)
{
	LiveNowLocal = LiveNowLocal > 0.0 ? LiveNowLocal + Dt : (double)FDateTime::UtcNow().ToUnixTimestamp();
	if (HasAuthority())
	{
		LiveNowLocal = (double)FDateTime::UtcNow().ToUnixTimestamp();
		if (W.Source == DeadIronFront::WeatherLive && (LiveFetchIn -= Dt) <= 0.0)
		{
			LiveFetchIn = 1800.0;   // (every half hour)
			FetchLive();
		}
	}
	if (!RealWeatherOn())
	{
		W.AirSea = -999.0;
		return;
	}
	// The real air at sea level now (the snow's AirAt reads it).
	if (W.Source == DeadIronFront::WeatherLive && LiveRecords.Valid())
		W.AirSea = LiveRecords.AtIndex(LiveRecords.IndexForUnix(LiveNowLocal)).Air;
	else
		W.AirSea = Records.AtIndex(RecordIndexAt(W.Hours)).Air;
	if (HasAuthority() && FMath::Abs(W.Hours - SpellsAtHours) >= 0.1)
	{
		SpellsAtHours = W.Hours;
		SpellsFromReal();
	}
}

void ADIWeather::FetchLive()
{
	if (bLiveFetching) return;
	const double Lat = Records.Valid() ? Records.Lat() : MiddleLat, Lon = Records.Valid() ? Records.Lon() : MiddleLon;
	// Open-Meteo's forecast (free for non-commercial use, data CC BY 4.0): yesterday, today and tomorrow, hourly, in UTC.
	const FString Url = FString::Printf(TEXT("https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f")
		TEXT("&hourly=cloud_cover_low,cloud_cover_mid,cloud_cover_high,precipitation,snowfall,temperature_2m,dew_point_2m,")
		TEXT("wind_speed_10m,wind_direction_10m,wind_speed_80m,wind_direction_80m,wind_gusts_10m,pressure_msl")
		TEXT("&wind_speed_unit=ms&timezone=GMT&past_days=1&forecast_days=2&timeformat=unixtime"), Lat, Lon);
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Url);
	Req->SetVerb(TEXT("GET"));
	Req->SetHeader(TEXT("User-Agent"), TEXT("DeadIronUE (game; live weather)"));
	Req->SetTimeout(20.0f);
	bLiveFetching = true;
	TWeakObjectPtr<ADIWeather> Weak(this);
	Req->OnProcessRequestComplete().BindLambda([Weak](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk) {
		ADIWeather* Self = Weak.Get();
		if (!Self) return;
		Self->bLiveFetching = false;
		TSharedPtr<FJsonObject> Root;
		if (!bOk || !Resp.IsValid() || Resp->GetResponseCode() != 200 ||
			!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Resp->GetContentAsString()), Root) || !Root.IsValid())
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] weather: the live weather didn't come (%d); the records stand in, trying again in 5 minutes"),
				Resp.IsValid() ? Resp->GetResponseCode() : -1);
			Self->LiveFetchIn = 300.0;
			return;
		}
		const TSharedPtr<FJsonObject>* Hourly = nullptr;
		if (!Root->TryGetObjectField(TEXT("hourly"), Hourly) || !Hourly) return;
		auto Col = [Hourly](const TCHAR* Name) {
			TArray<double> Out;
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if ((*Hourly)->TryGetArrayField(Name, A) && A)
				for (const TSharedPtr<FJsonValue>& V : *A) Out.Add(V.IsValid() && !V->IsNull() ? V->AsNumber() : std::numeric_limits<double>::quiet_NaN());
			return Out;
		};
		const TArray<double> Time = Col(TEXT("time"));
		const TArray<double> Low = Col(TEXT("cloud_cover_low")), Mid = Col(TEXT("cloud_cover_mid")), High = Col(TEXT("cloud_cover_high"));
		const TArray<double> Pr = Col(TEXT("precipitation")), Sn = Col(TEXT("snowfall")), T = Col(TEXT("temperature_2m")), Td = Col(TEXT("dew_point_2m"));
		const TArray<double> Ws = Col(TEXT("wind_speed_10m")), Wd = Col(TEXT("wind_direction_10m")), Ws80 = Col(TEXT("wind_speed_80m")), Wd80 = Col(TEXT("wind_direction_80m"));
		const TArray<double> Gu = Col(TEXT("wind_gusts_10m")), P = Col(TEXT("pressure_msl"));
		const int32 N = Time.Num();
		if (N < 24 || Low.Num() != N || Pr.Num() != N || T.Num() != N) return;
		auto Get = [](const TArray<double>& A, int32 I, double Or) { return A.IsValidIndex(I) && FMath::IsFinite(A[I]) ? A[I] : Or; };
		std::vector<FRecordHour> Hours;
		for (int32 I = 0; I < N; ++I)
		{
			FRecordHour R;
			R.Low = Get(Low, I, 0.0) / 100.0;
			R.Mid = Get(Mid, I, 0.0) / 100.0;
			R.High = Get(High, I, 0.0) / 100.0;
			R.Precip = Get(Pr, I, 0.0);
			R.SnowWater = Get(Sn, I, 0.0) / 0.7;   // (cm of snow to mm of water)
			R.Air = Get(T, I, 10.0);
			R.Dew = FMath::Min(R.Air, Get(Td, I, R.Air - 2.0));
			const double To10 = FMath::DegreesToRadians(Get(Wd, I, 225.0) + 180.0), To80 = FMath::DegreesToRadians(Get(Wd80, I, 230.0) + 180.0);
			R.U10 = FMath::Sin(To10) * Get(Ws, I, 5.0);
			R.V10 = FMath::Cos(To10) * Get(Ws, I, 5.0);
			R.U100 = FMath::Sin(To80) * Get(Ws80, I, 7.0);
			R.V100 = FMath::Cos(To80) * Get(Ws80, I, 7.0);
			R.Gust = Get(Gu, I, 9.0);
			R.Pressure = Get(P, I, 1013.0);
			Hours.push_back(R);
		}
		Self->LiveRecords.FromHours(Time[0], Hours);
		Self->LiveFetchedAt = FPlatformTime::Seconds();
		Self->SpellsAtHours = -1e9;
		Self->ToRep();
		Self->ForceNetUpdate();
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: live weather fetched, %d hours from %s"), N,
			*FDateTime::FromUnixTimestamp((int64)Time[0]).ToString());
	});
	Req->ProcessRequest();
}

TorqueWeather::State ADIWeather::WeatherAt(const FVector& At) const
{
	return Field.At(Regime(), At.X / 100.0, -At.Y / 100.0, W.Hours, CellsNow);
}

double ADIWeather::RainAt(const FVector& At) const
{
	return WeatherAt(At).Rain;
}

void ADIWeather::TickField()
{
	const FRegimeAt R = Regime();
	if (FMath::Abs(W.Hours - CellsAtHours) >= CellsEveryH)
	{
		CellsAtHours = W.Hours;
		CellsNow = Field.Cells(R, W.Hours);
	}
	if (GetNetMode() == NM_DedicatedServer) return;
	// Painted round the camera, snapped to a lattice so it doesn't creep, a few rows a frame into a back grid.
	const double MapSizeM = SkyActor ? FMath::Max(SkyActor->GetLooks().MapSizeM, 1000.0) : 90000.0;
	const double StepM = MapSizeM / double(NearN - 1);
	if (PaintRow < 0)
	{
		FVector Cam = FVector::ZeroVector;
		if (const UWorld* World = GetWorld())
			if (const APlayerController* PC = World->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
				Cam = PC->PlayerCameraManager->GetCameraLocation();
		const double Snap = StepM * 4.0;
		PaintE = FMath::RoundToDouble(Cam.X / 100.0 / Snap) * Snap;
		PaintN = FMath::RoundToDouble(-Cam.Y / 100.0 / Snap) * Snap;
		PaintH = W.Hours;
		NearBack.N = NearN;
		NearBack.StepM = StepM;
		TorqueWeather::Offset(MiddleLat, MiddleLon, PaintE, PaintN, NearBack.Lat, NearBack.Lon);
		NearBack.Points.assign((size_t)NearN * NearN, TorqueWeather::State());
		NearBack.Elevation.assign((size_t)NearN * NearN, 0.0);
		NearBack.Ahead.clear();
		NearBack.AheadIn.clear();
		PaintRow = 0;
	}
	const double Half = (NearN - 1) * 0.5;
	for (int32 K = 0; K < PaintRowsPerTick && PaintRow < NearN; ++K, ++PaintRow)
		for (int32 Col = 0; Col < NearN; ++Col)
			NearBack.Points[(size_t)PaintRow * NearN + Col] = Field.At(R, PaintE + (Col - Half) * StepM, PaintN + (Half - PaintRow) * StepM, W.Hours, CellsNow);
	if (PaintRow >= NearN)
	{
		Swap(NearGrid, NearBack);
		WideGrid = Field.Paint(R, W.Hours, PaintE, PaintN, WideN, WideStepM, MiddleLat, MiddleLon, CellsNow);
		++FieldGen;
		PaintRow = -1;
	}
}

void ADIWeather::ApplySky()
{
	const FEstateCalendar& C = EstateCalendar();
	// The viewer: this machine's camera, metres above Ordnance Datum (UE Z 0).
	double ViewAsl = 2.0;
	FVector Cam = FVector::ZeroVector;
	if (const UWorld* World = GetWorld())
		if (const APlayerController* PC = World->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
		{
			Cam = PC->PlayerCameraManager->GetCameraLocation();
			ViewAsl = Cam.Z / 100.0;
		}
	// [L4] The weather where the camera is, from the one field the sky's clouds are drawn from: the rain
	// here falls only from the closed cloud drawn over it. The ground's wetness is the whole estate's
	// (Dead Iron's), as SkyWeather gives it.
	{
		const TorqueWeather::State Whole = SkyWeather(W, GetClock(), C);
		Sky = WeatherAt(Cam);
		Sky.RoadWet = Whole.RoadWet;
		Sky.Puddles = Whole.Puddles;
		Sky.Snow = Whole.Snow;
		Sky.SnowDepth = Whole.SnowDepth;
	}
	// [snow] The air at the viewer's height, what falls there as snow and what lies (Sim/Weather/Snow.h).
	ColdSky(Sky, W, C, ViewAsl - 1.7);
	if (!SkyActor) return;
	const float Open = FxActor ? FxActor->OpenToSky() : 1.0f;
	// (The ground mist is NS_DIMist's banks when it's there; the fog's second layer only stands in.)
	SkyActor->SetGroundMist(FxActor && !FxActor->MistIsParticles() ? FxActor->Mist() : 0.0f, (ViewAsl - 1.7) * 100.0);
	SkyActor->Apply(Sky, SunE, TorqueWeather::HazeAt(Sky, ViewAsl), ViewAsl - 1.7, Open, ViewAsl);
}

void ADIWeather::ApplyMpc()
{
	UWorld* World = GetWorld();
	if (!World || !WeatherMpc) return;
	auto Set = [this, World](const TCHAR* Name, float Value) {
		if (WeatherMpc->GetScalarParameterByName(FName(Name))) UKismetMaterialLibrary::SetScalarParameterValue(World, WeatherMpc, FName(Name), Value);
	};
	const FWeatherNow N = GetNow();
	Set(TEXT("WetOpen"), (float)W.Open);
	Set(TEXT("WetForest"), (float)W.Forest);
	Set(TEXT("Wetness"), (float)WetLookOf(W.Open));
	Set(TEXT("Puddles"), (float)PuddlesOf(W.Open));
	// (the rain for the eye, under cover none: the shed roof, a bridge)
	Set(TEXT("Rain"), (float)TorqueWeather::RainShow(Sky));
	Set(TEXT("Flood"), (float)W.Flood);
	Set(TEXT("FloodRise"), FloodRiseMetres());
	const double To = FMath::DegreesToRadians(Sky.WindFrom + 180.0);
	Set(TEXT("Wind"), (float)TorqueWeather::SwayFromWind(Sky));
	Set(TEXT("WindX"), (float)FMath::Sin(To));
	Set(TEXT("WindY"), (float)-FMath::Cos(To));
	Set(TEXT("Night"), 1.0f - DayLight);
	Set(TEXT("DayLight"), DayLight);
	Set(TEXT("Fog"), (float)N.Fog);
	// [snow] Lying snow's cover at the viewer (0..1, the trees' and the old materials'), and for the lying
	// snow's look (Tools/weather/snow_cover.hlsl): the depth at each height, slush, ice, fresh fall, falling now.
	Set(TEXT("Snow"), (float)TorqueWeather::SnowCover(Sky));
	Set(TEXT("SnowB0"), (float)W.Snow[0]);
	Set(TEXT("SnowB1"), (float)W.Snow[1]);
	Set(TEXT("SnowB2"), (float)W.Snow[2]);
	Set(TEXT("SnowB3"), (float)W.Snow[3]);
	Set(TEXT("SnowB4"), (float)W.Snow[4]);
	Set(TEXT("Slush"), (float)W.Slush);
	Set(TEXT("Ice"), (float)W.Ice);
	Set(TEXT("SnowFresh"), (float)Fresh);
	Set(TEXT("SnowFall"), (float)FMath::Clamp(Sky.Snow / 3.0, 0.0, 1.0));
	Set(TEXT("Air"), (float)Sky.Air);
	const FLeafSeason Leaves = LeafSeason(GetClock().DayOfYear(EstateCalendar()));
	Set(TEXT("LeafFresh"), (float)Leaves.Fresh);
	Set(TEXT("LeafTurn"), (float)Leaves.Turn);
	Set(TEXT("LeafDrop"), (float)Leaves.Drop);
	Set(TEXT("Time"), (float)FMath::Fmod(ServerSeconds(), 3600.0));
	if (SkyActor)
	{
		Set(TEXT("CloudShadow"), (float)SkyActor->Now().LegacyShadow);
		Set(TEXT("LeafGlow"), (float)SkyActor->Now().LeafGlow);
	}
}

void ADIWeather::DriveGround()
{
	// Every game minute: the estate's ground takes the weather's wetness (the wheels and the ruts read it).
	if (FMath::Abs(W.Hours - GroundAtHours) < 1.0 / 60.0) return;
	GroundAtHours = W.Hours;
#if DI_WEATHER_HAS_ESTATE
	if (ADIEstate* Estate = ADIEstate::Find(GetWorld()))
		if (FEstateGround* Ground = Estate->MutableGround())
		{
			FGroundWetness Wet;
			Wet.Open = W.Open;
			Wet.Forest = W.Forest;
			Ground->SetWetness(Wet);
			// (And the wind that drifts it, as MPC_Weather has it for the materials: SnowGround.h WindDrift.)
			FGroundSnow Sn = GroundSnowOf(W);
			const double To = FMath::DegreesToRadians(Sky.WindFrom + 180.0);
			Sn.WindX = FMath::Sin(To);
			Sn.WindZ = -FMath::Cos(To);
			Sn.Wind = SnowWindOf(Sky);
			Ground->SetSnow(Sn);
		}
#endif
}

// --- The spawner ---------------------------------------------------------------------------------------

bool UDIWeatherSpawner::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDIWeatherSpawner::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	if (World.GetNetMode() == NM_Client || ADIWeather::Get(&World)) return;
	bool bSun = false;
	for (TActorIterator<ADirectionalLight> It(&World); It && !bSun; ++It) bSun = true;
	if (!bSun) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (World.SpawnActor<ADIWeather>(ADIWeather::StaticClass(), FTransform::Identity, P))
		{ UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: the level had none: one spawned")); }
}
