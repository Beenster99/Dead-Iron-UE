#include "Weather/DIWeatherTest.h"

#include "DeadIron.h"
#include "Weather/DIWeather.h"
#include "Weather/DIWeatherFx.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#if __has_include("Map/DIEstate.h")
#include "Map/DIEstate.h"
#include "Sim/Map/EstateGround.h"
#define DI_RAINTEST_HAS_ESTATE 1
#else
#define DI_RAINTEST_HAS_ESTATE 0
#endif

namespace DIWeatherTestDetail
{
const TCHAR* TestName = TEXT("rain");
constexpr double Settle = 4.0, Measure = 10.0, MostSeconds = 120.0;
} // namespace DIWeatherTestDetail
using namespace DIWeatherTestDetail;

ADIWeatherTest::ADIWeatherTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIWeatherTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIRainTest"))) return;
	for (TActorIterator<ADIWeatherTest> It(World); It; ++It) return;
	World->SpawnActor<ADIWeatherTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] rain check started on %s"), *World->GetMapName());
}

void ADIWeatherTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestName, *S); }

void ADIWeatherTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestName, *S, *Why);
}

void ADIWeatherTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (bAll)
	{
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestName);
	}
	else
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s"), TestName);
	}
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIWeatherTest::Next()
{
	++Step;
	Age = 0.0;
	Frames = 0.0;
	Worst = 0.0;
}

bool ADIWeatherTest::Fps(const TCHAR* Name, float Dt)
{
	if (Age < Settle) return false;
	Frames += 1.0;
	Worst = FMath::Max(Worst, (double)Dt);
	if (Age < Settle + Measure) return false;
	const double Avg = Frames / Measure;
	if (Avg >= 59.0) Pass(FString::Printf(TEXT("%s (%.0f fps, worst frame %.1f ms)"), Name, Avg, Worst * 1000.0));
	else Fail(Name, FString::Printf(TEXT("%.0f fps on average (worst frame %.1f ms)"), Avg, Worst * 1000.0));
	return true;
}

void ADIWeatherTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	UWorld* World = GetWorld();
	ADIWeather* Wx = ADIWeather::Get(World);
	ADIWeatherFx* Fx = Wx ? Wx->GetFx() : nullptr;
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!Wx || !Fx || !PC || !PC->PlayerCameraManager)
	{
		if (Age > 30.0)
		{
			Fail(TEXT("start"), TEXT("no weather, rain or player on this map"));
			Quit();
		}
		return;
	}
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	switch (Step)
	{
	case 0:
		Wx->SetChill(0.0);
		Wx->LaySnow(0.0);
		Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Heavy, 6.0, true);
		Next();
		break;
	case 1:   // storm
		if (Age < Settle) break;
		{
			const DeadIronSim::FPrecipLook& L = Fx->GetLook();
			const DeadIronSim::FCoverGrid& G = Fx->Cover();
			int32 Known = 0, All = 0;
			const int32 Cx = DeadIronSim::FCoverGrid::CellOf(Eye.X, G.CellSize()), Cy = DeadIronSim::FCoverGrid::CellOf(Eye.Y, G.CellSize());
			for (int32 Y = Cy - 20; Y <= Cy + 20; ++Y)
				for (int32 X = Cx - 20; X <= Cx + 20; ++X, ++All) Known += G.Known(X, Y) ? 1 : 0;
			if (L.Near < 0.9 || L.Far < 0.9) Fail(TEXT("storm"), FString::Printf(TEXT("near %.2f, far %.2f of the drops"), L.Near, L.Far));
			else if (Fx->DropsShown() < 1000) Fail(TEXT("storm"), FString::Printf(TEXT("only %d drops drawn (M_DIRainField missing?)"), Fx->DropsShown()));
			else if (Known < All * 95 / 100) Fail(TEXT("storm"), FString::Printf(TEXT("the cover picture knows %d of %d cells near"), Known, All));
			else Pass(FString::Printf(TEXT("storm (%d drops, %d of %d cells known)"), Fx->DropsShown(), Known, All));
		}
		Next();
		break;
	case 2:   // cover
	{
		int32 Under = 0, Agree = 0;
		FRandomStream R(17);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIRainTest), false, PC->GetPawn());
		for (int32 I = 0; I < 200; ++I)
		{
			const FVector Top = Eye + FVector(R.FRandRange(-1200.f, 1200.f), R.FRandRange(-1200.f, 1200.f), 1500.0);
			FHitResult Ground;
			if (!World->LineTraceSingleByChannel(Ground, Top, Top - FVector(0, 0, 5000.0), ECC_Visibility, Q)) continue;
			// Under the first surface met coming down (a roof, a truck): the next one down, and a place just over
			// it; under cover if a line up from there meets something (it should: what we came down through).
			FHitResult Up;
			FHitResult Floor;
			if (!World->LineTraceSingleByChannel(Floor, Ground.ImpactPoint - FVector(0, 0, 30.0), Ground.ImpactPoint - FVector(0, 0, 3000.0), ECC_Visibility, Q)) continue;
			const FVector Low = Floor.ImpactPoint + FVector(0, 0, 50.0);
			if (Low.Z > Ground.ImpactPoint.Z - 80.0) continue;   // (no room under it: solid ground)
			if (!World->LineTraceSingleByChannel(Up, Low, Low + FVector(0, 0, 3000.0), ECC_Visibility, Q)) continue;
			++Under;
			const float Stop = Fx->Cover().StopZ(Low.X, Low.Y);
			if (Stop != DeadIronSim::FCoverGrid::Open && Stop > Low.Z) ++Agree;
		}
		if (Under == 0) Pass(TEXT("cover (nothing over the ground within 12 m here: nothing to check)"));
		else if (Agree * 100 >= Under * 97) Pass(FString::Printf(TEXT("cover (%d of %d places under cover keep the rain off)"), Agree, Under));
		else Fail(TEXT("cover"), FString::Printf(TEXT("only %d of %d places under cover keep the rain off"), Agree, Under));
		Next();
		break;
	}
	case 3:   // fps in the storm
		if (Fps(TEXT("fps"), DeltaSeconds))
		{
			Wx->SetChill(-16.0);
			Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Heavy, 6.0, false);
			Wx->LaySnow(0.3);
			Next();
		}
		break;
	case 4:   // snow
		if (Age < Settle) break;
		{
			const DeadIronSim::FPrecipLook& L = Fx->GetLook();
			bool bGround = true;
#if DI_RAINTEST_HAS_ESTATE
			if (ADIEstate* Estate = ADIEstate::Find(World))
				if (const DeadIronSim::FEstateGround* G = Estate->MutableGround())
				{
					DeadIronSim::SnowPatch P;
					bGround = G->SnowAt(Eye.X / 100.0, Eye.Y / 100.0, P) && P.Depth > 0.05;
				}
#endif
			if (L.Snow < 0.95) Fail(TEXT("snow"), FString::Printf(TEXT("what falls is %.0f%% snow at %.1f C"), L.Snow * 100.0, Wx->GetSkyWeather().Air));
			else if (!Fx->SnowShown()) Fail(TEXT("snow"), TEXT("the lying snow's look is off (M_DISnowCover missing?)"));
			else if (!bGround) Fail(TEXT("snow"), TEXT("no snow under the player for the trucks"));
			else Pass(FString::Printf(TEXT("snow (%.1f C, %.1f cm/h falling, %.0f cm lying)"), Wx->GetSkyWeather().Air, Wx->GetSkyWeather().Snow, Wx->GetState().Snow[0] * 100.0));
		}
		Next();
		break;
	case 5:   // fps in the blizzard
		if (Fps(TEXT("fps2"), DeltaSeconds))
		{
			Before = Wx->GetState().Snow[0];
			Wx->SetChill(10.0);
			Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Steady, 6.0, false);
			Wx->SetClockHour(FMath::Fmod(Wx->ClockHour() + 6.0, 24.0));
			Next();
		}
		break;
	case 6:   // thaw
	{
		const double After = Wx->GetState().Snow[0];
		if (After < Before * 0.8) Pass(FString::Printf(TEXT("thaw (%.0f cm to %.0f cm, slush %.2f)"), Before * 100.0, After * 100.0, Wx->GetState().Slush));
		else Fail(TEXT("thaw"), FString::Printf(TEXT("%.0f cm to %.0f cm in six mild hours"), Before * 100.0, After * 100.0));
		Wx->SetChill(0.0);
		Wx->LaySnow(0.0);
		Quit();
		break;
	}
	default:
		break;
	}
	if (Age > MostSeconds)
	{
		Fail(FString::Printf(TEXT("step%d"), Step), TEXT("timed out"));
		Quit();
	}
}
