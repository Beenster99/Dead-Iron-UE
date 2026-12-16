#include "Weather/DIWeather.h"

#include "Front/FrontRules.h"

#include "DeadIron.h"
#include "Weather/DISky.h"
#include "Weather/DIWeatherFx.h"
#include "Weather/Snow.h"
#include "Weather/DIWeatherTest.h"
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
	ApplySun();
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
	// glow sits where it went down; once its light is gone and the moon is up, the light is the moon's.
	double Points = SkyActor ? SkyActor->LightElevationAt(SunE) : FMath::Max(SunE, 2.0);
	double PointsBearing = SunB;
	double MoonE = 0.0, MoonB = 0.0;
	if (SkyActor && SkyActor->MoonLightsNow(SunE, MoonE, MoonB))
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
	const double TurnDeg = FMath::RadiansToDegrees(Sun->GetActorQuat().AngularDistance(Want.Quaternion()));
	if (TurnDeg >= FMath::Max(0.001f, CVarSunStep.GetValueOnGameThread())) Sun->SetActorRotation(Want);
}

void ADIWeather::ApplySky()
{
	const FEstateCalendar& C = EstateCalendar();
	Sky = SkyWeather(W, GetClock(), C);
	// The viewer: this machine's camera, metres above Ordnance Datum (UE Z 0).
	double ViewAsl = 2.0;
	if (const UWorld* World = GetWorld())
		if (const APlayerController* PC = World->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
			ViewAsl = PC->PlayerCameraManager->GetCameraLocation().Z / 100.0;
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
