#include "Weather/DIWeatherTest.h"
#include "Engine/PostProcessVolume.h"
#include "HAL/IConsoleManager.h"

#include "DeadIron.h"
#include "Weather/DIWeather.h"
#include "Weather/DIWeatherFx.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/HUD.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Vehicle/DITruck.h"
#include "Weather/SnowField.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/UObjectIterator.h"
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
	FString Dir;
	const bool bShots = FParse::Value(FCommandLine::Get(), TEXT("DIRainShots="), Dir);
	if (!World || World->GetNetMode() == NM_Client || (!bShots && !FParse::Param(FCommandLine::Get(), TEXT("DIRainTest")))) return;
	for (TActorIterator<ADIWeatherTest> It(World); It; ++It) return;
	ADIWeatherTest* T = World->SpawnActor<ADIWeatherTest>();
	if (T && bShots)
	{
		T->bShots = true;
		T->ShotDir = Dir;
		// (-DIRainShotSet=surfaces: the lying snow's and the runoff's pictures instead, Docs/Weather.md "Lying snow")
		FString Set;
		T->Step = FParse::Value(FCommandLine::Get(), TEXT("DIRainShotSet="), Set) && Set == TEXT("surfaces") ? 200 : 100;
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] rain %s started on %s"), bShots ? TEXT("pictures") : TEXT("check"), *World->GetMapName());
}

void ADIWeatherTest::Look(APlayerController* PC, const FVector& From, const FVector& To)
{
	if (!Camera) Camera = GetWorld()->SpawnActor<ACameraActor>();
	if (!Camera) return;
	Camera->SetActorLocationAndRotation(From, (To - From).Rotation());
	Camera->GetCameraComponent()->SetFieldOfView(70.f);
	Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	PC->SetViewTarget(Camera);
	if (PC->GetHUD()) PC->GetHUD()->bShowHUD = false;
}

// Whether a tree's crown hangs over P within R (cm): the woods are instanced meshes whose leaves block no
// trace, so their instances (anything over 4 m tall) are looked for round P at a few heights instead.
static bool UnderCanopy(UWorld* World, const FVector& P, double R)
{
	for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
	{
		const UInstancedStaticMeshComponent* Ism = *It;
		if (Ism->GetWorld() != World || !Ism->GetStaticMesh() || Ism->GetInstanceCount() == 0) continue;
		const FBoxSphereBounds B = Ism->Bounds;
		if (FVector::Dist2D(B.Origin, P) > B.SphereRadius + R) continue;
		const double Tall = Ism->GetStaticMesh()->GetBounds().BoxExtent.Z * 2.0;
		for (const double Up : {400.0, 1000.0, 1800.0})
		{
			for (const int32 I : Ism->GetInstancesOverlappingSphere(P + FVector(0, 0, Up), R, true))
			{
				FTransform T;
				if (Ism->GetInstanceTransform(I, T, true) && Tall * T.GetScale3D().Z > 400.0) return true;
			}
		}
	}
	return false;
}

// The yard's truck nearest the camera with the open sky over her (nothing over her cab for 50 m, no tree's crown within 7 m).
ADITruck* ADIWeatherTest::OpenTruck(const FVector& Eye) const
{
	UWorld* World = GetWorld();
	ADITruck* Near = nullptr;
	double Best = TNumericLimits<double>::Max();
	FCollisionQueryParams Open(SCENE_QUERY_STAT(DIRainShotsOpen), false);
	for (TActorIterator<ADITruck> It(World); It; ++It)
	{
		FHitResult Over;
		Open.ClearIgnoredSourceObjects();
		Open.AddIgnoredActor(*It);
		const FVector At = It->GetActorLocation() + FVector(0, 0, 400.0);
		if (World->LineTraceSingleByChannel(Over, At, At + FVector(0, 0, 5000.0), ECC_Visibility, Open)) continue;
		if (It->GetActorUpVector().Z < 0.85 || UnderCanopy(World, It->GetActorLocation(), 700.0)) continue;   // (on her wheels, not a wreck on her roof)
		if (const double D = FVector::DistSquared(It->GetActorLocation(), Eye); D < Best) { Best = D; Near = *It; }
	}
	return Near;
}

// A camera spot about Dist from her at Height, under the open sky (nothing over it for 50 m), clear of branches
// and with a clear line to her: tried round her from behind her quarter outward; the wanted spot if none is.
FVector ADIWeatherTest::OpenView(const FVector& At, const FVector& Fwd, double Dist, double Height) const
{
	UWorld* World = GetWorld();
	FCollisionQueryParams Open(SCENE_QUERY_STAT(DIRainShotsView), false);
	Open.AddIgnoredActor(ShotTruck);
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd);
	const FVector Wanted = At + (-Fwd * 0.9 + Right * 0.45).GetSafeNormal() * Dist + FVector(0, 0, Height);
	for (const double Scale : {1.0, 0.75, 1.3, 0.55})
	{
		for (int32 K = 0; K < 24; ++K)
		{
			const double A = FMath::DegreesToRadians(153.0 + ((K & 1) ? 1.0 : -1.0) * 15.0 * ((K + 1) / 2));
			const FVector Dir = Fwd * FMath::Cos(A) + Right * FMath::Sin(A);
			const FVector Cam = At + Dir * (Dist * Scale) + FVector(0, 0, Height);
			FHitResult Hit;
			if (World->LineTraceSingleByChannel(Hit, Cam, Cam + FVector(0, 0, 5000.0), ECC_Visibility, Open)) continue;
			if (UnderCanopy(World, Cam, 450.0)) continue;
			if (World->LineTraceSingleByChannel(Hit, Cam, At + FVector(0, 0, 120.0), ECC_Visibility, Open)) continue;
			if (World->SweepTestByChannel(Cam, Cam + FVector(0, 0, 1.0), FQuat::Identity, ECC_Visibility,
				FCollisionShape::MakeSphere(150.f), Open)) continue;
			return Cam;
		}
	}
	UE_LOG(LogDeadIron, Warning, TEXT("DI rainshot: no open camera spot round the truck, shooting from the wanted one"));
	return Wanted;
}

// The change's pictures for the lying snow (Docs/Weather.md "Lying snow"): a morning's snow in the yard round
// the nearest truck under the open sky, a truck's wheel tracks curving past her and boot prints walking up to
// her, drifted round her in the wind (snow_tracks.png, and from above, snow_tracks_top.png); then the snow
// gone to heavy rain on soaked ground, water running off her cab and body in streams and sheets, boot prints
// in the mud (rain_runoff.png). The truck and the camera are kept out from under the trees' crowns.
void ADIWeatherTest::TickSurfaceShots(ADIWeather* Wx, APlayerController* PC)
{
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	DeadIronSim::FSnowField& F = DeadIronSim::SnowField();
	auto Shoot = [this](const TCHAR* Name) {
		const FString Path = FPaths::Combine(ShotDir, Name);
		FScreenshotRequest::RequestScreenshot(Path, FParse::Param(FCommandLine::Get(), TEXT("DIRainShotUI")), false);
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS rainshot:%s"), *Path);
	};
	// Boots from A to B (cm), a pace 72 cm, the feet 22 cm apart, into the snow (0) or the mud (1).
	auto Walk = [&F](const FVector& A, const FVector& B, int32 Channel) {
		const FVector D = (B - A).GetSafeNormal2D();
		const FVector Side(-D.Y, D.X, 0.0);
		const double Yaw = FMath::Atan2(D.Y, D.X);
		const int32 Steps = FMath::FloorToInt32(FVector::Dist2D(A, B) / 72.0);
		for (int32 I = 0; I < Steps; ++I)
		{
			const FVector At = A + D * (I * 72.0) + Side * ((I & 1) ? 11.0 : -11.0);
			F.Press(At.X / 100.0, At.Y / 100.0, 0.15, 0.055, Yaw, 0.85, Channel);
		}
	};
	switch (Step)
	{
	case 200:
		if (Age < 6.0) break;
		{
			ShotTruck = OpenTruck(Eye);
			if (!ShotTruck)
			{
				Fail(TEXT("rainshot"), TEXT("no truck under the open sky on this map"));
				Quit();
				break;
			}
			Wx->SetTimeScale(0.f);
			Wx->SetChill(-9.0);
			Wx->SetClockHour(11.0);
			Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Steady, 6.0, false);
			Wx->LaySnow(0.35);
		}
		Step = 201;
		Age = 0.0;
		break;
	case 201:
		if (Age < 3.0) break;   // (the snow laid on the ground, the marks' window round the camera)
		{
			const FVector At = ShotTruck->GetActorLocation(), Fwd = (-ShotTruck->GetActorRightVector()).GetSafeNormal2D();
			const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd);
			const FVector Cam = OpenView(At, Fwd, 1000.0, 160.0);
			Look(PC, Cam, At + Fwd * 300.0 + FVector(0, 0, -60.0));
			// (The marks' window follows the camera: moved to the new one now, or the marks laid fall outside it.)
			F.SetFocus(Cam.X / 100.0, Cam.Y / 100.0);
			// A truck's wheels curving past her: two tracks 1.9 m apart, a tyre's patch every 10 cm.
			for (int32 I = 0; I <= 260; ++I)
			{
				const double T = I / 260.0;
				const FVector P = At - Fwd * 1600.0 + Fwd * (3200.0 * T) + Right * (-350.0 - 260.0 * FMath::Sin(T * PI));
				const FVector Tan = (Fwd * 3200.0 - Right * 260.0 * PI * FMath::Cos(T * PI)).GetSafeNormal2D();
				const FVector Across(-Tan.Y, Tan.X, 0.0);
				for (const double Off : {-95.0, 95.0})
				{
					const FVector W = P + Across * Off;
					F.Press(W.X / 100.0, W.Y / 100.0, 0.18, 0.15, FMath::Atan2(Tan.Y, Tan.X), 0.8, 0);
				}
			}
			// And a walk from beside the camera up to her door.
			Walk(Cam + Fwd * 150.0 - FVector(0, 0, 160.0), At - Right * 140.0, 0);
		}
		Step = 202;
		Age = 0.0;
		break;
	case 202:
		if (Age < 8.0) break;
		Shoot(TEXT("snow_tracks.png"));
		Step = 2021;
		Age = 0.0;
		break;
	case 2021:   // (the same from 26 m straight above: the tracks' curve, the walk, the drift round her)
		if (Age < 1.0) break;
		Look(PC, ShotTruck->GetActorLocation() + FVector(-1.0, 0, 2600.0), ShotTruck->GetActorLocation());
		Step = 2022;
		Age = 0.0;
		break;
	case 2022:
		if (Age < 3.0) break;
		Shoot(TEXT("snow_tracks_top.png"));
		Step = 203;
		Age = 0.0;
		break;
	case 203:
		if (Age < 2.0) break;
		{
			Wx->SetChill(0.0);
			Wx->LaySnow(0.0);
			Wx->SetClockHour(14.0);
			Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Heavy, 6.0, false);
			// Soaked ground (the prints show in wet mud).
			DeadIronSim::FWeatherState S = Wx->GetState();
			S.Open = 0.92;
			S.Forest = 0.92;
			Wx->RestoreState(S, 0.f);
			const FVector At = ShotTruck->GetActorLocation(), Fwd = (-ShotTruck->GetActorRightVector()).GetSafeNormal2D();
			const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd);
			const FVector Cam = OpenView(At, Fwd, 430.0, 210.0);
			Look(PC, Cam, At + Right * 60.0 + FVector(0, 0, 90.0));
			F.SetFocus(Cam.X / 100.0, Cam.Y / 100.0);
			Walk(Cam - FVector(0, 0, 230.0) + Fwd * 100.0, At + Right * 160.0 - Fwd * 60.0, 1);
		}
		Step = 204;
		Age = 0.0;
		break;
	case 204:
		if (Age < 10.0) break;   // (the roofs wetted: the streams running)
		Shoot(TEXT("rain_runoff.png"));
		Step = 205;
		Age = 0.0;
		break;
	case 205:
		if (Age < 3.0) break;
		Quit();
		break;
	default:
		break;
	}
}

// The two pictures for the change's page (Docs/Weather.md): a held storm at 01:00 beside the yard's nearest truck under the open sky
// with her master switch and headlamps on, looking along her beams; then a blizzard on the highest ground within
// 300 m at 13:00. Each is given 8 s to settle (the particles fill their boxes), then written.
void ADIWeatherTest::TickShots(ADIWeather* Wx, APlayerController* PC)
{
	UWorld* World = GetWorld();
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	auto Shoot = [this](const TCHAR* Name) {
		const FString Path = FPaths::Combine(ShotDir, Name);
		FScreenshotRequest::RequestScreenshot(Path, FParse::Param(FCommandLine::Get(), TEXT("DIRainShotUI")), false);   // (-DIRainShotUI: with what's drawn over the view, e.g. Niagara's debug HUD)
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS rainshot:%s"), *Path);
	};
	switch (Step)
	{
	case 100:
		if (Age < 6.0) break;   // (the level streamed in)
		{
			// (-DIRainShotSnow: snow in the first picture too, to see the flakes in the beams)
			Wx->SetChill(FParse::Param(FCommandLine::Get(), TEXT("DIRainShotSnow")) ? -16.0 : 0.0);
			Wx->LaySnow(0.0);
			Wx->SetTimeScale(0.f);
			double Hour = 1.0;
			FParse::Value(FCommandLine::Get(), TEXT("DIRainShotHour="), Hour);   // (another hour, to look at the drops by day)
			Wx->SetClockHour(Hour);
			Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Heavy, 6.0, !FParse::Param(FCommandLine::Get(), TEXT("DIRainShotSnow")));
			ADITruck* Near = nullptr;
			double Best = TNumericLimits<double>::Max();
			FCollisionQueryParams Open(SCENE_QUERY_STAT(DIRainShotsOpen), false);
			for (TActorIterator<ADITruck> It(World); It; ++It)
			{
				// (under the open sky: nothing over her cab for 50 m)
				FHitResult Over;
				Open.ClearIgnoredSourceObjects();
				Open.AddIgnoredActor(*It);
				const FVector At = It->GetActorLocation() + FVector(0, 0, 400.0);
				if (World->LineTraceSingleByChannel(Over, At, At + FVector(0, 0, 5000.0), ECC_Visibility, Open)) continue;
				if (const double D = FVector::DistSquared(It->GetActorLocation(), Eye); D < Best) { Best = D; Near = *It; }
			}
			if (!Near)
			{
				Fail(TEXT("rainshot"), TEXT("no truck on this map"));
				Quit();
				break;
			}
			FDITruckControls C = Near->AppliedControls();
			C.bMaster = true;
			C.bLights = true;
			Near->HostSetControls(C);
			ShotTruck = Near;
			// (her front is her -Y: the lamps' beams are turned -90 degrees, Vehicle/DITruckLamps)
			const FVector At = Near->GetActorLocation(), Fwd = (-Near->GetActorRightVector()).GetSafeNormal2D(), Right = FVector::CrossProduct(FVector::UpVector, Fwd);
			Look(PC, At - Fwd * 350.0 + Right * 320.0 + FVector(0, 0, 190.0), At + Fwd * 1400.0 + FVector(0, 0, 60.0));
		}
		Step = 101;
		Age = 0.0;
		break;
	case 101:
		if (Age < 8.0) break;
		Shoot(TEXT("rain_night.png"));
		// (-DIRainShotDiag: the night picture taken apart, one light source at a time: Docs/Lighting.md "Night
		// diagnosis". Where the grey-brown under the clouds and the yellow over everything come from.)
		Step = FParse::Param(FCommandLine::Get(), TEXT("DIRainShotDiag")) ? 400 : 102;
		Age = 0.0;
		break;
	case 102:
		if (Age < 2.0) break;
		{
			Wx->SetChill(-16.0);
			Wx->SetClockHour(13.0);
			Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Heavy, 6.0, false);
			Wx->LaySnow(0.3);
			// The highest ground within 300 m (traced on a 20 m grid), looking back down toward the yard.
			FVector Top = Eye;
			bool bAny = false;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIRainShots), false);
			for (double Y = -30000.0; Y <= 30000.0; Y += 2000.0)
				for (double X = -30000.0; X <= 30000.0; X += 2000.0)
				{
					FHitResult Hit;
					const FVector P = Eye + FVector(X, Y, 0.0);
					if (World->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 50000.0), P - FVector(0, 0, 50000.0), ECC_Visibility, Q) && (!bAny || Hit.ImpactPoint.Z > Top.Z))
					{
						Top = Hit.ImpactPoint;
						bAny = true;
					}
				}
			FVector Down = (Eye - Top).GetSafeNormal2D();
			if (Down.IsNearlyZero()) Down = FVector::ForwardVector;
			// Level across the valley: the flakes against the sky and the far woods.
			Look(PC, Top + FVector(0, 0, 220.0), Top + Down * 3000.0 + FVector(0, 0, 60.0));
		}
		Step = 103;
		Age = 0.0;
		break;
	case 103:
		if (Age < 8.0) break;
		Shoot(TEXT("snow_hill.png"));
		Step = 104;
		Age = 0.0;
		break;
	case 400: case 401: case 402: case 403: case 404: case 405: case 406: case 407: case 408: case 409: case 410: case 411: case 412: case 413: case 414: case 415:
		TickNightDiag(Wx, PC);
		break;
	case 104:
		if (Age < 3.0) break;   // (the picture written)
		Wx->SetChill(0.0);
		Wx->LaySnow(0.0);
		Quit();
		break;
	default:
		break;
	}
}

// The night picture taken apart (-DIRainShotDiag, after rain_night.png): each variant 8 s to settle (the exposure
// moves 0.6 to 0.8 stops a second), then written.
void ADIWeatherTest::TickNightDiag(ADIWeather* Wx, APlayerController* PC)
{
	auto Shoot = [this](const TCHAR* Name) {
		const FString Path = FPaths::Combine(ShotDir, Name);
		FScreenshotRequest::RequestScreenshot(Path, false, false);
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS nightdiag:%s"), *Path);
	};
	auto Cvar = [](const TCHAR* Name, const TCHAR* Value) {
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) V->Set(Value, ECVF_SetByCode);
	};
	auto Lamps = [this](bool bOn) {
		if (!ShotTruck) return;
		FDITruckControls C = ShotTruck->AppliedControls();
		C.bLights = bOn;
		ShotTruck->HostSetControls(C);
	};
	auto LookUp = [this, PC]() {
		if (!ShotTruck) return;
		const FVector At = ShotTruck->GetActorLocation(), Fwd = (-ShotTruck->GetActorRightVector()).GetSafeNormal2D();
		Look(PC, At - Fwd * 350.0 + FVector(0, 0, 190.0), At + Fwd * 800.0 + FVector(0, 0, 5000.0));   // (steeply up: past the trees round the yard)
	};
	auto LookAlong = [this, PC]() {
		if (!ShotTruck) return;
		const FVector At = ShotTruck->GetActorLocation(), Fwd = (-ShotTruck->GetActorRightVector()).GetSafeNormal2D(), Right = FVector::CrossProduct(FVector::UpVector, Fwd);
		Look(PC, At - Fwd * 350.0 + Right * 320.0 + FVector(0, 0, 190.0), At + Fwd * 1400.0 + FVector(0, 0, 60.0));
	};
	auto LookDown = [this, PC]() {
		// (the beams' pattern on the ground, from 14 m up behind the cab)
		if (!ShotTruck) return;
		const FVector At = ShotTruck->GetActorLocation(), Fwd = (-ShotTruck->GetActorRightVector()).GetSafeNormal2D();
		Look(PC, At - Fwd * 600.0 + FVector(0, 0, 1400.0), At + Fwd * 2500.0);
	};
	// Each step: its picture at 8 s (the settings before it had settled), then half a second later (the
	// picture read back) the next step's settings.
	static const TMap<int32, const TCHAR*> Names = {
		{401, TEXT("diag_01_lamps_off.png")}, {402, TEXT("diag_00_base.png")}, {403, TEXT("diag_02_no_volfog.png")},
		{404, TEXT("diag_03_no_fog.png")}, {405, TEXT("diag_04_no_skylight.png")}, {406, TEXT("diag_05_no_clouds.png")},
		{407, TEXT("diag_06_white_6500_old.png")}, {412, TEXT("diag_11_meter_98.png")}, {413, TEXT("diag_12_local_highlight_0_4.png")},
		{408, TEXT("diag_07_sky_lamps_on.png")}, {409, TEXT("diag_08_sky_lamps_off.png")},
		{410, TEXT("diag_09_beams_from_above_dry.png")}, {411, TEXT("diag_10_dry_along.png")},
		{414, TEXT("diag_13_local_shadow_0_4.png")}, {415, TEXT("diag_14_trim_plus_half.png")}};
	if (Age < 8.0) return;
	if (!bDiagShot)
	{
		if (const TCHAR* const* N = Names.Find(Step)) Shoot(*N);
		bDiagShot = true;
		return;
	}
	if (Age < 8.5) return;
	bDiagShot = false;
	switch (Step)
	{
	case 400: Lamps(false); break;
	case 401: Lamps(true); break;
	case 402: Cvar(TEXT("r.VolumetricFog"), TEXT("0")); break;
	case 403: Cvar(TEXT("r.VolumetricFog"), TEXT("1")); Cvar(TEXT("r.Fog"), TEXT("0")); break;
	case 404: Cvar(TEXT("r.Fog"), TEXT("1")); Cvar(TEXT("di.SkyNight"), TEXT("0")); break;
	case 405: Cvar(TEXT("di.SkyNight"), TEXT("-1")); Cvar(TEXT("r.VolumetricCloud"), TEXT("0")); break;
	case 406: Cvar(TEXT("r.VolumetricCloud"), TEXT("1"));
		Cvar(TEXT("di.NightWhite"), TEXT("6500"));   // (the old look: no night white balance)
		break;
	case 407:
		Cvar(TEXT("di.NightWhite"), TEXT("-1"));
		Cvar(TEXT("di.MeterHigh"), TEXT("98"));
		Step = 412; Age = 0.0; return;
	// (lighting plan L1: the one exposure model's live trims, in place of the old night floor and highlight)
	case 412: Cvar(TEXT("di.MeterHigh"), TEXT("-1")); Cvar(TEXT("di.LocalHighlight"), TEXT("0.4")); break;
	case 413: Cvar(TEXT("di.LocalHighlight"), TEXT("-1")); Cvar(TEXT("di.LocalShadow"), TEXT("0.4")); break;
	case 414: Cvar(TEXT("di.LocalShadow"), TEXT("-1")); Cvar(TEXT("di.ExposureTrim"), TEXT("0.5")); break;
	case 415: Cvar(TEXT("di.ExposureTrim"), TEXT("0")); LookUp(); Step = 408; Age = 0.0; return;
	case 408: Lamps(false); break;
	case 409: Lamps(true); Wx->SetWeatherNow(DeadIronSim::EWeatherKind::Dry, 0.1, false); LookDown(); break;
	case 410: LookAlong(); break;
	case 411: Step = 104; Age = 0.0; return;
	default: break;
	}
	++Step;
	Age = 0.0;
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
	if (bShots)
	{
		if (Step >= 200 && !(Step >= 400 && Step < 500)) TickSurfaceShots(Wx, const_cast<APlayerController*>(PC));
		else TickShots(Wx, const_cast<APlayerController*>(PC));
		if (Age > MostSeconds)
		{
			Fail(FString::Printf(TEXT("shot%d"), Step), TEXT("timed out"));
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
			else if (!Fx->UsesNiagara()) Fail(TEXT("storm"), TEXT("the rain is the fallback quads, not the Niagara systems (NS_DIRain, NS_DISnow missing? run Tools/ue_build_weather.py)"));
			else if (Fx->DropsShown() < 1000) Fail(TEXT("storm"), FString::Printf(TEXT("only %d drops in the air"), Fx->DropsShown()));
			else if (Known < All * 95 / 100) Fail(TEXT("storm"), FString::Printf(TEXT("the cover picture knows %d of %d cells near"), Known, All));
			else Pass(FString::Printf(TEXT("storm (Niagara, %d drops, splashes %s, mist %s, %d of %d cells known)"), Fx->DropsShown(), Fx->SplashesAreParticles() ? TEXT("on") : TEXT("off"), Fx->MistIsParticles() ? TEXT("on") : TEXT("off"), Known, All));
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
			bool bGround = true, bMarks = true;
			FString MarksWhy = TEXT("no estate");
#if DI_RAINTEST_HAS_ESTATE
			if (ADIEstate* Estate = ADIEstate::Find(World))
				if (const DeadIronSim::FEstateGround* G = Estate->MutableGround())
				{
					DeadIronSim::SnowPatch P;
					bGround = G->SnowAt(Eye.X / 100.0, Eye.Y / 100.0, P) && P.Depth > 0.05;
					// A boot pressed into it 3 m off: the snow there packed and thinner for the wheels (SnowField.h).
					const double Tx = Eye.X / 100.0 + 3.0, Ty = Eye.Y / 100.0;
					DeadIronSim::SnowPatch Unpressed, After;
					if (G->SnowAt(Tx, Ty, Unpressed) && Unpressed.Depth > 0.02)
					{
						G->PressSnow(Tx, Ty, 0.15, 0.055, 0.0, 0.85, false);
						bMarks = G->SnowAt(Tx, Ty, After) && After.Packed > 0.5 && After.Depth < Unpressed.Depth * 0.6;
						MarksWhy = FString::Printf(TEXT("%.0f cm, packed %.2f, to %.0f cm, packed %.2f"), Unpressed.Depth * 100.0, Unpressed.Packed, After.Depth * 100.0, After.Packed);
					}
				}
#endif
			if (L.Snow < 0.95) Fail(TEXT("snow"), FString::Printf(TEXT("what falls is %.0f%% snow at %.1f C"), L.Snow * 100.0, Wx->GetSkyWeather().Air));
			else if (!Fx->SnowShown()) Fail(TEXT("snow"), TEXT("the lying snow's look is off (M_DISnowCover missing?)"));
			else if (!bGround) Fail(TEXT("snow"), TEXT("no snow under the player for the trucks"));
			else if (!Fx->MarksShown()) Fail(TEXT("snow"), TEXT("no tracks or drifts in the materials (RT_DISnowTracks, RT_DISnowCover missing? run Tools/ue_build_weather.py)"));
			else if (!bMarks) Fail(TEXT("snow"), FString::Printf(TEXT("a boot's press didn't pack the snow for the wheels (%s)"), *MarksWhy));
			else Pass(FString::Printf(TEXT("snow (%.1f C, %.1f cm/h falling, %.0f cm lying; a boot's press %s; %d uploads of the marks)"), Wx->GetSkyWeather().Air,
				Wx->GetSkyWeather().Snow, Wx->GetState().Snow[0] * 100.0, *MarksWhy, Fx->MarksUploads()));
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
