// ADIWeatherFx's part of the lying snow in the materials (Docs/Weather.md "Lying snow"): the marks wheels
// and boots leave in the snow and the mud (Sim/Weather/SnowField.h), filled back in by fresh snow, the
// wind and the rain; the wind's drifts round what stands in it, worked from the cover picture; and both
// sent to the render targets the materials read:
//
//   /Game/Weather/RT_DISnowTracks  1024 x 1024 RG8, 6.25 cm a texel (64 m, wrapping, fixed to the world):
//                                  R the snow pressed (0 .. 1 of its depth), G a print's depth in wet mud
//   /Game/Weather/RT_DISnowCover   128 x 128 RG32F, 50 cm a texel (the cover picture's slots): R the height
//                                  (cm) rain and snow stop at, G the drift there (0 not worked: WindDrift)
//
// Both are made by Tools/ue_build_weather.py; MF_DISnowSurface (the ground, the rut patch, the yard's
// blocks and roofs, the trucks' paint) samples them. Without them nothing here runs and the materials draw
// the snow undrifted and untracked.
#include "Weather/DIWeatherFx.h"
#include "DeadIron.h"
#include "Weather/DIWeather.h"
#include "Weather/SnowField.h"
#include "Weather/Torque/WeatherModel.h"
#include "Vehicle/SnowGround.h"
#include "Components/CapsuleComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/PackageName.h"
#include "RenderingThread.h"
#include "RHICommandList.h"
#include "TextureResource.h"

namespace DIWeatherSnowImpl
{
// A boot: 30 cm by 11 cm, a pace 72 cm, the feet 22 cm apart.
constexpr double BootHalfLen = 0.15, BootHalfWid = 0.055, Pace = 72.0, FeetApart = 22.0;

UTextureRenderTarget2D* LoadTarget(const TCHAR* Name)
{
	const FString Package = FString::Printf(TEXT("/Game/Weather/%s"), Name);
	if (!FPackageName::DoesPackageExist(Package)) return nullptr;
	return LoadObject<UTextureRenderTarget2D>(nullptr, *FString::Printf(TEXT("%s.%s"), *Package, Name));
}

// The lying snow's depth (m) at a height (m above OD), between the five heights.
double DepthAt(const DeadIronSim::FWeatherState& S, double HeightM)
{
	DeadIronSim::FGroundSnow G;
	for (int32 I = 0; I < DeadIronSim::FGroundSnow::Bands; ++I) G.Depth[I] = S.Snow[I];
	return G.At(HeightM);
}
} // namespace DIWeatherSnowImpl

namespace DWS = DIWeatherSnowImpl;

void ADIWeatherFx::MakeSnowSurfaces()
{
	TrackRT = DWS::LoadTarget(TEXT("RT_DISnowTracks"));
	CoverRT = DWS::LoadTarget(TEXT("RT_DISnowCover"));
	const bool bTracks = TrackRT && TrackRT->SizeX == DeadIronSim::FSnowField::N && TrackRT->SizeY == DeadIronSim::FSnowField::N
		&& TrackRT->RenderTargetFormat == RTF_RG8;
	const bool bCover = CoverRT && CoverRT->SizeX == Grid.Cells() && CoverRT->SizeY == Grid.Cells() && CoverRT->RenderTargetFormat == RTF_RG32f;
	if (!bTracks || !bCover)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] snow: no RT_DISnowTracks or RT_DISnowCover as they should be (run Tools/ue_build_weather.py): no tracks, prints or drifts in the lying snow"));
		TrackRT = nullptr;
		CoverRT = nullptr;
		return;
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] snow: tracks and prints %dx%d of %.2f cm, drifts on the cover picture"),
		DeadIronSim::FSnowField::N, DeadIronSim::FSnowField::N, DeadIronSim::FSnowField::Cell * 100.0);
}

void ADIWeatherFx::TickSnowSurfaces(float Dt, const ADIWeather* Weather)
{
	if (!TrackRT || !Weather) return;
	DeadIronSim::FSnowField& F = DeadIronSim::SnowField();
	F.SetFocus(Eye.X / 100.0, Eye.Y / 100.0);
	const DeadIronSim::FWeatherState& S = Weather->GetState();
	const TorqueWeather::State& Sky = Weather->GetSkyWeather();
	const double Depth = DWS::DepthAt(S, (Eye.Z - 170.0) / 100.0);
	const bool bSnow = Depth > 0.005;
	// Prints in mud: soft wet ground (and no snow over it).
	const bool bMud = !bSnow && S.Open > 0.45;
	TickFeet(Weather, bSnow, bMud);
	// Filling in: fresh snow as fast as it builds over the pressed depth, the wind blowing it in (a gale
	// fills a track in about an hour); none lying, the marks go with it. The mud's prints: an hour or so,
	// washed out in ten minutes by heavy rain.
	const double Wind = FMath::Clamp((TorqueWeather::SwayFromWind(Sky) - 0.3) / 1.5, 0.0, 1.0);
	const double SnowFill = bSnow ? (FMath::Max(Sky.Snow, 0.0) / 100.0 / 3600.0) / FMath::Max(Depth, 0.02) + Wind / 3600.0 : 1.0 / 20.0;
	const double MudFill = 1.0 / 3600.0 + FMath::Clamp(Sky.Rain / 3.0, 0.0, 1.0) / 600.0;
	F.Refill(Dt, SnowFill, MudFill);
	if ((DriftIn -= Dt) <= 0.0)
	{
		DriftIn = 0.5;
		WorkDrifts(Weather);
	}
	SendMarks();
}

void ADIWeatherFx::TickFeet(const ADIWeather* Weather, bool bSnow, bool bMud)
{
	DeadIronSim::FSnowField& F = DeadIronSim::SnowField();
	for (auto It = Feet.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		ACharacter* C = *It;
		const UCharacterMovementComponent* M = C->GetCharacterMovement();
		const UCapsuleComponent* Cap = C->GetCapsuleComponent();
		if (!M || !Cap) continue;
		FFeet& Ft = Feet.FindOrAdd(C);
		const FVector Foot = C->GetActorLocation() - FVector(0.0, 0.0, Cap->GetScaledCapsuleHalfHeight());
		const FVector Step = Foot - Ft.Last;
		Ft.Last = Foot;
		// (On the ground, walking, near the camera, out under the sky: not on a truck's deck or in the shed.)
		if (!M->IsMovingOnGround() || Step.SizeSquared2D() > FMath::Square(200.0) || FVector::DistSquared2D(Foot, Eye) > FMath::Square(3000.0)) continue;
		if (!OpenAt(Foot + FVector(0.0, 0.0, 60.0))) continue;
		Ft.Walked += Step.Size2D();
		if (Ft.Walked < DWS::Pace) continue;
		Ft.Walked = FMath::Fmod(Ft.Walked, DWS::Pace);
		Ft.bLeft = !Ft.bLeft;
		const FVector Dir = Step.GetSafeNormal2D();
		if (Dir.IsNearlyZero()) continue;
		const FVector Side(-Dir.Y, Dir.X, 0.0);
		const FVector At = Foot + Side * (Ft.bLeft ? -0.5 : 0.5) * DWS::FeetApart;
		const double Yaw = FMath::Atan2(Dir.Y, Dir.X);
		if (bSnow) F.Press(At.X / 100.0, At.Y / 100.0, DWS::BootHalfLen, DWS::BootHalfWid, Yaw, 0.85, 0);
		if (bMud) F.Press(At.X / 100.0, At.Y / 100.0, DWS::BootHalfLen, DWS::BootHalfWid, Yaw, 0.75, 1);
	}
}

void ADIWeatherFx::WorkDrifts(const ADIWeather* Weather)
{
	// The wind's drifts round what stands in it, in the cover picture's cells: in the lee of anything
	// standing 40 cm or more over the cell (a wall, a truck, the shed) within eight times its height upwind,
	// most at about twice its height behind it; a little piled in front of what's just downwind; and the
	// wind's own ridges and the ground's lee (WindDrift) under all of it. The sim reads the same (SnowField).
	if (!CoverRT) return;
	const TorqueWeather::State& Sky = Weather->GetSkyWeather();
	const double To = FMath::DegreesToRadians(Sky.WindFrom + 180.0);
	const double Wx = FMath::Sin(To), Wy = -FMath::Cos(To);
	const double Wind = FMath::Clamp((TorqueWeather::SwayFromWind(Sky) - 0.3) / 1.5, 0.0, 1.0);
	const int32 N = Grid.Cells();
	const double Cell = Grid.CellSize();
	const int32 Cx0 = Grid.CentreX(), Cy0 = Grid.CentreY();
	const std::vector<float>& Z = Grid.Texels();
	auto Height = [&](int32 Cx, int32 Cy, float& Out) {
		if (!Grid.InWindow(Cx, Cy) || !Grid.Known(Cx, Cy)) return false;
		const float V = Z[Grid.SlotOf(Cy) * N + Grid.SlotOf(Cx)];
		if (V <= DeadIronSim::FCoverGrid::Open * 0.5f) return false;
		Out = V;
		return true;
	};
	TArray<float> Px;
	Px.SetNumZeroed(N * N * 2);
	DeadIronSim::FSnowField& F = DeadIronSim::SnowField();
	const int32 Reach = N / 2 - 2;
	for (int32 Cy = Cy0 - Reach; Cy <= Cy0 + Reach; ++Cy)
		for (int32 Cx = Cx0 - Reach; Cx <= Cx0 + Reach; ++Cx)
		{
			const int32 K = (Grid.SlotOf(Cy) * N + Grid.SlotOf(Cx)) * 2;
			float H = 0.0f;
			if (!Height(Cx, Cy, H))
			{
				Px[K] = DeadIronSim::FCoverGrid::Open;
				F.SetDrift(Cx, Cy, 1.0f, false);
				continue;
			}
			Px[K] = H;
			// The ground's slope here (from its neighbours, kept sane where one is a roof).
			float Ha = H, Hb = H, Hc = H, Hd = H;
			Height(Cx + 1, Cy, Ha);
			Height(Cx - 1, Cy, Hb);
			Height(Cx, Cy + 1, Hc);
			Height(Cx, Cy - 1, Hd);
			const double Gx = FMath::Clamp((Ha - Hb) / (2.0 * Cell), -1.0, 1.0), Gy = FMath::Clamp((Hc - Hd) / (2.0 * Cell), -1.0, 1.0);
			const double L = FMath::Sqrt(Gx * Gx + Gy * Gy + 1.0);
			const double X = (Cx + 0.5) * Cell / 100.0, Y = (Cy + 0.5) * Cell / 100.0;
			double D = DeadIronSim::WindDrift(X, Y, Wx, Wy, Wind, -Gx / L, -Gy / L);
			if (Wind > 0.0)
			{
				double Lee = 0.0, Front = 0.0;
				for (int32 Kk = 1; Kk <= 24; ++Kk)
				{
					float U = 0.0f;
					const int32 Ux = FMath::FloorToInt32((X * 100.0 - Wx * Kk * Cell) / Cell), Uy = FMath::FloorToInt32((Y * 100.0 - Wy * Kk * Cell) / Cell);
					if (!Height(Ux, Uy, U)) continue;
					const double Up = (U - H) / 100.0, Dist = Kk * Cell / 100.0;
					if (Up < 0.4) continue;
					const double R = Dist / Up;
					Lee = FMath::Max(Lee, R < 2.0 ? R / 2.0 : R < 8.0 ? 1.0 - (R - 2.0) / 6.0 : 0.0);
				}
				for (int32 Kk = 1; Kk <= 6; ++Kk)
				{
					float U = 0.0f;
					const int32 Ux = FMath::FloorToInt32((X * 100.0 + Wx * Kk * Cell) / Cell), Uy = FMath::FloorToInt32((Y * 100.0 + Wy * Kk * Cell) / Cell);
					if (!Height(Ux, Uy, U)) continue;
					const double Up = (U - H) / 100.0, Dist = Kk * Cell / 100.0;
					if (Up >= 0.4 && Dist < 1.5 * Up) Front = FMath::Max(Front, 1.0 - Dist / (1.5 * Up));
				}
				D *= 1.0 + Wind * (1.1 * Lee + 0.4 * Front);
			}
			D = FMath::Clamp(D, 0.2, 2.6);
			Px[K + 1] = (float)D;
			F.SetDrift(Cx, Cy, (float)D, true);
		}
	FTextureRenderTargetResource* Res = CoverRT->GameThread_GetRenderTargetResource();
	if (!Res) return;
	ENQUEUE_RENDER_COMMAND(DISnowCover)([Res, N, Px = MoveTemp(Px)](FRHICommandListImmediate& RHICmdList) {
		FRHITexture* Tex = Res->GetTextureRHI();
		if (!Tex) return;
		const FUpdateTextureRegion2D Region(0, 0, 0, 0, N, N);
		RHICmdList.UpdateTexture2D(Tex, 0, Region, N * 2 * sizeof(float), reinterpret_cast<const uint8*>(Px.GetData()));
	});
}

void ADIWeatherFx::SendMarks()
{
	DeadIronSim::FSnowField& F = DeadIronSim::SnowField();
	const std::vector<DeadIronSim::FSnowRect> Rects = F.TakeDirty();
	if (Rects.empty()) return;
	FTextureRenderTargetResource* Res = TrackRT->GameThread_GetRenderTargetResource();
	if (!Res) return;
	constexpr int32 N = DeadIronSim::FSnowField::N;
	for (const DeadIronSim::FSnowRect& R : Rects)
	{
		const int32 W = R.X1 - R.X0 + 1, H = R.Y1 - R.Y0 + 1;
		if (W <= 0 || H <= 0) continue;
		TArray<uint8> Bytes;
		Bytes.SetNumUninitialized(W * H * 2);
		for (int32 Y = 0; Y < H; ++Y)
			FMemory::Memcpy(&Bytes[Y * W * 2], F.Data() + ((size_t)(R.Y0 + Y) * N + R.X0) * 2, W * 2);
		const int32 X0 = R.X0, Y0 = R.Y0;
		ENQUEUE_RENDER_COMMAND(DISnowTracks)([Res, X0, Y0, W, H, Bytes = MoveTemp(Bytes)](FRHICommandListImmediate& RHICmdList) {
			FRHITexture* Tex = Res->GetTextureRHI();
			if (!Tex) return;
			const FUpdateTextureRegion2D Region(X0, Y0, 0, 0, W, H);
			RHICmdList.UpdateTexture2D(Tex, 0, Region, W * 2, Bytes.GetData());
		});
	}
	++MarksSent;
}
