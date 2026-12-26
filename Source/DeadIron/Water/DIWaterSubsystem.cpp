#include "DIWaterSubsystem.h"

#include "Engine/World.h"
#include "Misc/Paths.h"
#include "Map/DIEstate.h"
#include "Sim/Map/EstateGround.h"
#include "Sim/Weather/EstateWeather.h"
#include "Water/DIWaterBodies.h"
#include "Water/DIWaterRipples.h"
#include "Water/DIWaterSound.h"
#include "Water/DIWaterSpray.h"
#include "Water/DIWaterTest.h"
#include "Weather/DIWeather.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIWater, Log, All);

// The depth is measured to the terrain itself, not to a bridge's deck over it.
struct UDIWaterSubsystem::FSurveyTerrain final : DeadIronSim::ITerrain
{
	const DeadIronSim::FEstateGround* G = nullptr;
	double Height(double X, double Z) const override { return G->SurveyHeight(X, Z); }
	double Softness(double X, double Z) const override { return G->Softness(X, Z); }
	int Surface(double X, double Z) const override { return G->Surface(X, Z); }
};

UDIWaterSubsystem* UDIWaterSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDIWaterSubsystem>() : nullptr;
}

const DeadIronSim::IWater* UDIWaterSubsystem::WaterOf(const UObject* WorldContext)
{
	const UDIWaterSubsystem* S = Get(WorldContext);
	return S ? S->Water() : nullptr;
}

void UDIWaterSubsystem::Deinitialize()
{
	EstateWater.Reset();
	Terrain.Reset();
	Super::Deinitialize();
}

void UDIWaterSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	// The Water plugin's bodies follow the sim's spate on every machine (Docs/Water.md).
	InWorld.SpawnActor<ADIWaterBodies>(ADIWaterBodies::StaticClass(), FTransform::Identity, Params);
	if (InWorld.GetNetMode() == NM_DedicatedServer) return;
	InWorld.SpawnActor<ADIWaterRipples>(ADIWaterRipples::StaticClass(), FTransform::Identity, Params);
	InWorld.SpawnActor<ADIWaterSpray>(ADIWaterSpray::StaticClass(), FTransform::Identity, Params);
	// Populate the existing process-wide recording cache before the drive.
	// First entering audible range otherwise decodes the files inside an actor tick.
	UDIWaterVoice::Recorded();
	InWorld.SpawnActor<ADIWaterSound>(ADIWaterSound::StaticClass(), FTransform::Identity, Params);
	// The water's hands-off check (-DIWaterTest), alone on the estate.
	if (ADIWaterTest::IsAsked() && InWorld.GetNetMode() != NM_Client) InWorld.SpawnActor<ADIWaterTest>(ADIWaterTest::StaticClass(), FTransform::Identity, Params);
}

bool UDIWaterSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDIWaterSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDIWaterSubsystem, STATGROUP_Tickables);
}

void UDIWaterSubsystem::TryLoad()
{
	ADIEstate* Estate = ADIEstate::Find(this);
	if (!Estate || !Estate->Ground()) return;
	bTried = true;
	const double T0 = FPlatformTime::Seconds();
	TSharedPtr<FSurveyTerrain> T = MakeShared<FSurveyTerrain>();
	T->G = Estate->Ground();
	TSharedPtr<DeadIronSim::FEstateWater> W = MakeShared<DeadIronSim::FEstateWater>();
	// (The weather's spate numbers, so the water and the weather's report agree.)
	W->Config.Rise = DeadIronSim::WeatherConfig().FloodRise;
	W->Config.Widen = DeadIronSim::WeatherConfig().FloodWiden;
	std::string Err;
	const FString Dir = Estate->DataDir();
	if (!W->Load(TCHAR_TO_UTF8(*Dir), *T, &Err))
	{
		UE_LOG(LogDIWater, Error, TEXT("The estate's water didn't load from %s: %s"), *Dir, UTF8_TO_TCHAR(Err.c_str()));
		return;
	}
	Terrain = T;
	EstateWater = W;
	UE_LOG(LogDIWater, Log, TEXT("The estate's water: %d burns, %d lochs, %d fords, loaded in %.0f ms"), int32(W->Streams.size()),
		int32(W->Lochs.size()), int32(W->Fords.size()), (FPlatformTime::Seconds() - T0) * 1000.0);
}

void UDIWaterSubsystem::Tick(float DeltaTime)
{
	// (The estate loads its ground in its BeginPlay; ask until it has.)
	if (!bTried) TryLoad();
	DeadIronSim::FEstateWater* W = Estate();
	if (!W || !bFloodFromWeather) return;
	const ADIWeather* Weather = ADIWeather::Get(this);
	const double F = Weather ? Weather->GetState().Flood : 0.0;
	if (FMath::Abs(F - LastFlood) > 1e-4)
	{
		W->SetFlood(F);
		LastFlood = F;
	}
}
