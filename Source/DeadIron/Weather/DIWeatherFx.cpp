// torque-shed-ue's ATorqueWeatherFx (Source/TorqueShedProto/Weather/TorqueWeatherFx.cpp at 456b80e), moved
// to Dead Iron UE: the weather from ADIWeather, the material from Tools/ue_build_weather.py, no tyre spray.
#include "Weather/DIWeatherFx.h"

#include "DeadIron.h"
#include "Weather/DIWeather.h"
#include "Weather/Torque/WeatherModel.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "RHI.h"

namespace DIWeatherFxImpl
{
constexpr int32 DataFloats = 6;          // per sprite (M_DIRainSprite): colour (3), alpha, softness, seed
constexpr double BoxHalf = 1300.0;       // the rain's box round the camera: 26 m across
constexpr double BoxBelow = 400.0, BoxAbove = 1000.0;
constexpr int32 MaxBits = 1500;          // splash droplets in the air at once
const FLinearColor Rain(0.52f, 0.56f, 0.62f);
const FTransform Hidden(FQuat::Identity, FVector(0.0, 0.0, -100000.0), FVector(1e-4));

int32 DropPool()
{
	int32 N = 2000;
	FParse::Value(FCommandLine::Get(), TEXT("DIRainDrops="), N);
	return FMath::Clamp(N, 0, 8000);
}
} // namespace DIWeatherFxImpl

namespace DWX = DIWeatherFxImpl;

ADIWeatherFx::ADIWeatherFx()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;   // after the camera has moved
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	SetReplicates(false);
}

void ADIWeatherFx::BeginPlay()
{
	Super::BeginPlay();
	Make();
}

void ADIWeatherFx::Make()
{
	bMade = true;
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	UMaterialInterface* Mat = FPackageName::DoesPackageExist(TEXT("/Game/Weather/M_DIRainSprite"))
		? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Weather/M_DIRainSprite.M_DIRainSprite")) : nullptr;
	if (Mat && GetWorld())
		if (UMaterial* Base = Mat->GetMaterial(); Base && Base->IsCompilingOrHadCompileError(GShaderPlatformForFeatureLevel[GetWorld()->GetFeatureLevel()]))
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] rain: M_DIRainSprite didn't compile: no rain drawn"));
			Mat = nullptr;
		}
	if (!Plane || !Mat)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] rain: no %s: no rain drawn"), Plane ? TEXT("M_DIRainSprite (run Tools/ue_build_weather.py)") : TEXT("plane mesh"));
		return;
	}
	auto MakeIsm = [this, Plane, Mat](const TCHAR* Name, int32 Count) {
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, Name);
		C->SetStaticMesh(Plane);
		C->SetMaterial(0, Mat);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCastShadow(false);
		C->SetCanEverAffectNavigation(false);
		C->bAffectDistanceFieldLighting = false;
		C->bAffectDynamicIndirectLighting = false;
		C->bVisibleInRayTracing = false;
		C->bVisibleInReflectionCaptures = false;
		C->bVisibleInRealTimeSkyCaptures = false;
		C->bReceivesDecals = false;
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->SetUsingAbsoluteScale(true);
		C->SetNumCustomDataFloats(DWX::DataFloats);
		C->SetupAttachment(GetRootComponent());
		C->RegisterComponent();
		C->SetWorldTransform(FTransform::Identity);
		// (Never culled as a whole: its instances move with the camera.)
		C->SetBoundsScale(1000.0f);
		TArray<FTransform> All;
		All.Init(DWX::Hidden, Count);
		C->AddInstances(All, false, true);
		C->SetVisibility(false);
		return C;
	};
	// The rain: each streak's look is fixed (a little fainter or brighter by its seed); only where it is changes.
	const int32 Pool = DWX::DropPool();
	Streaks = MakeIsm(TEXT("RainStreaks"), Pool);
	Drops.SetNum(Pool);
	TArray<float> Data;
	Data.SetNumZeroed(DWX::DataFloats);
	for (int32 I = 0; I < Pool; ++I)
	{
		FDrop& D = Drops[I];
		D.Seed = FMath::FRand();
		D.Fall = FMath::FRandRange(750.0f, 950.0f);
		D.Pos = FVector(FMath::FRandRange(-DWX::BoxHalf, DWX::BoxHalf), FMath::FRandRange(-DWX::BoxHalf, DWX::BoxHalf),
			FMath::FRandRange(-DWX::BoxBelow, DWX::BoxAbove));   // (round the camera once it's known)
		Data[0] = DWX::Rain.R;
		Data[1] = DWX::Rain.G;
		Data[2] = DWX::Rain.B;
		Data[3] = FMath::Lerp(0.30f, 0.55f, D.Seed);
		Data[4] = 2.0f;   // (M_DIRainSprite: a thin tapered streak)
		Data[5] = D.Seed;
		Streaks->SetCustomData(I, Data, false);
	}
	Streaks->MarkRenderStateDirty();
	PuffPool = DWX::MaxBits;
	Puffs = MakeIsm(TEXT("RainSplashes"), PuffPool);
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] rain: %d streaks, %d splash droplets, drawn with %s"), Pool, PuffPool, *Mat->GetName());
}

bool ADIWeatherFx::GroundBelow(const FVector& At, FVector& Hit) const
{
	FHitResult H;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DIRainSplash), false);
	if (!GetWorld()->LineTraceSingleByChannel(H, At, At - FVector(0.0, 0.0, 3000.0), ECC_Visibility, Params)) return false;
	Hit = H.ImpactPoint;
	return true;
}

void ADIWeatherFx::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	const ADIWeather* Weather = Cast<ADIWeather>(GetOwner());
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!Weather || !PC || !PC->PlayerCameraManager || !bMade || !Streaks || !Puffs) return;
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	// The camera, and how fast it's going (so the rain streaks past as you drive).
	Eye = PC->PlayerCameraManager->GetCameraLocation();
	if (bHaveEye && Dt > 0.0f)
	{
		const FVector V = (Eye - LastEye) / Dt;
		EyeVel = V.SizeSquared() > FMath::Square(8000.0) ? EyeVel : FMath::Lerp(EyeVel, V, FMath::Min(Dt * 10.0f, 1.0f));   // (not across a teleport)
	}
	if (!bHaveEye)
	{
		for (FDrop& D : Drops) D.Pos += Eye;
		bHaveEye = true;
	}
	LastEye = Eye;

	// Under a roof (the shed, a bridge, a barn door): no rain where you are. Looked for a few times a second.
	if ((ShelterCheckIn -= Dt) <= 0.0)
	{
		ShelterCheckIn = 0.3;
		FHitResult H;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DIRainShelter), false, PC->GetPawn());
		OpenTarget = World->LineTraceSingleByChannel(H, Eye + FVector(0.0, 0.0, 30.0), Eye + FVector(0.0, 0.0, 3000.0), ECC_Visibility, Params) ? 0.0f : 1.0f;
	}
	Open = FMath::FInterpConstantTo(Open, OpenTarget, Dt, 1.5f);

	const TorqueWeather::State& W = Weather->GetSkyWeather();
	const double Show = TorqueWeather::RainShow(W) * Open;
	// The wind drives the rain: a share of it, in cm/s, the way it blows (x east, y south).
	const double To = FMath::DegreesToRadians(W.WindFrom + 180.0);
	const FVector Wind(FMath::Sin(To) * W.Wind * 100.0 * 0.6, -FMath::Cos(To) * W.Wind * 100.0 * 0.6, 0.0);
	TickRain(Dt, Show, Wind);
	TickSplashes(Dt, Show);
	SimulateBits(Dt);
	DrawBits();
}

void ADIWeatherFx::TickRain(float Dt, double Show, const FVector& Wind)
{
	const int32 Want = FMath::Clamp(FMath::RoundToInt(Drops.Num() * Show), 0, Drops.Num());
	if (Want == 0)
	{
		if (!bStreaksHidden)
		{
			Streaks->SetVisibility(false);
			bStreaksHidden = true;
		}
		Shown = 0;
		return;
	}
	if (bStreaksHidden)
	{
		Streaks->SetVisibility(true);
		bStreaksHidden = false;
	}
	const double H = DWX::BoxBelow + DWX::BoxAbove;
	TArray<FTransform> Xfs;
	Xfs.SetNumUninitialized(FMath::Max(Want, Shown));
	for (int32 I = 0; I < Want; ++I)
	{
		FDrop& D = Drops[I];
		const FVector Vel(Wind.X, Wind.Y, -D.Fall);
		D.Pos += Vel * Dt;
		// Round the box: out one side, in the other (and a new spot each time it comes in from the top).
		FVector Rel = D.Pos - Eye;
		if (Rel.X > DWX::BoxHalf) D.Pos.X -= 2.0 * DWX::BoxHalf; else if (Rel.X < -DWX::BoxHalf) D.Pos.X += 2.0 * DWX::BoxHalf;
		if (Rel.Y > DWX::BoxHalf) D.Pos.Y -= 2.0 * DWX::BoxHalf; else if (Rel.Y < -DWX::BoxHalf) D.Pos.Y += 2.0 * DWX::BoxHalf;
		if (Rel.Z < -DWX::BoxBelow)
		{
			D.Pos.Z += H;
			D.Pos.X = Eye.X + FMath::FRandRange(-DWX::BoxHalf, DWX::BoxHalf);
			D.Pos.Y = Eye.Y + FMath::FRandRange(-DWX::BoxHalf, DWX::BoxHalf);
		}
		else if (Rel.Z > DWX::BoxAbove) D.Pos.Z -= H;
		// Far outside (a teleport): back in the box.
		Rel = D.Pos - Eye;
		if (FMath::Abs(Rel.X) > 2.0 * DWX::BoxHalf || FMath::Abs(Rel.Y) > 2.0 * DWX::BoxHalf || FMath::Abs(Rel.Z) > H)
		{
			D.Pos = Eye + FVector(FMath::FRandRange(-DWX::BoxHalf, DWX::BoxHalf), FMath::FRandRange(-DWX::BoxHalf, DWX::BoxHalf),
				FMath::FRandRange(-DWX::BoxBelow, DWX::BoxAbove));
			Rel = D.Pos - Eye;
		}
		// A streak: as long as the drop moves (against the camera) in about a 40th of a second, facing the
		// camera, about a pixel wide wherever it is. Too near the eye it's left out (no bars across the screen).
		const double Dist = Rel.Size();
		if (Dist < 150.0)
		{
			Xfs[I] = DWX::Hidden;
			continue;
		}
		const FVector ToEye = -Rel / Dist;
		const FVector Rv = Vel - EyeVel;
		FVector Along = Rv - ToEye * FVector::DotProduct(Rv, ToEye);
		const double Moving = Along.Size();
		Along = Moving > 1.0 ? Along / Moving : FVector::UpVector;
		const double Len = FMath::Clamp(Moving * 0.035, 15.0, FMath::Min(150.0, Dist * 0.25));
		const double Width = 0.25 + Dist * 0.0012;
		const FMatrix M = FRotationMatrix::MakeFromZX(ToEye, Along);
		Xfs[I] = FTransform(M.ToQuat(), D.Pos, FVector(Len / 100.0, Width / 100.0, 1.0));
	}
	for (int32 I = Want; I < Shown; ++I) Xfs[I] = DWX::Hidden;   // (those no longer falling)
	Streaks->BatchUpdateInstancesTransforms(0, Xfs, true, true, true);
	Shown = Want;
}

void ADIWeatherFx::TickSplashes(float Dt, double Show)
{
	if (Show <= 0.0) return;
	// Drops landing on the ground round you, more the harder it rains, most of them near: each a tiny
	// crown of a few droplets of a millimetre or two jumping a few centimetres and falling back.
	SplashDebt += Dt * Show * 420.0;
	while (SplashDebt >= 1.0 && Bits.Num() + 4 <= PuffPool)
	{
		SplashDebt -= 1.0;
		const double R = 700.0 * FMath::Sqrt(FMath::FRand()) + 60.0;
		const double A = FMath::FRand() * UE_DOUBLE_TWO_PI;
		FVector Ground;
		if (!GroundBelow(Eye + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 300.0), Ground)) continue;
		const int32 Count = FMath::RandRange(2, 4);
		for (int32 K = 0; K < Count; ++K)
		{
			FBit B;
			const double Out = FMath::FRand() * UE_DOUBLE_TWO_PI;
			const double Spread = FMath::FRandRange(25.0, 70.0);
			B.Pos = Ground + FVector(0.0, 0.0, 0.5);
			B.Vel = FVector(FMath::Cos(Out) * Spread, FMath::Sin(Out) * Spread, FMath::FRandRange(70.0, 150.0));
			B.Life = FMath::FRandRange(0.12f, 0.24f);
			B.Size0 = FMath::FRandRange(0.25f, 0.45f);
			B.Size1 = B.Size0 * 0.8f;
			B.Alpha = FMath::FRandRange(0.5f, 0.8f);
			B.Seed = FMath::FRand();
			Bits.Add(B);
		}
	}
	SplashDebt = FMath::Min(SplashDebt, 4.0);
}

void ADIWeatherFx::SimulateBits(float Dt)
{
	for (int32 I = Bits.Num() - 1; I >= 0; --I)
	{
		FBit& B = Bits[I];
		B.Age += Dt;
		if (B.Age >= B.Life)
		{
			Bits.RemoveAtSwap(I);
			continue;
		}
		B.Vel.Z -= B.Gravity * Dt;
		B.Pos += B.Vel * Dt;
	}
}

void ADIWeatherFx::DrawBits()
{
	if (Bits.Num() == 0)
	{
		if (Puffs->IsVisible()) Puffs->SetVisibility(false);
		if (PuffsDrawn > 0)
		{
			// (hidden where they are: nothing left over when the rain comes back)
			TArray<FTransform> Xfs;
			Xfs.Init(DWX::Hidden, PuffsDrawn);
			Puffs->BatchUpdateInstancesTransforms(0, Xfs, true, true, true);
			PuffsDrawn = 0;
		}
		return;
	}
	if (!Puffs->IsVisible()) Puffs->SetVisibility(true);
	// Back to front (they're see-through). Only the slots used now or last frame are written.
	TArray<int32> Order;
	TArray<double> Dist2;
	Order.SetNumUninitialized(Bits.Num());
	Dist2.SetNumUninitialized(Bits.Num());
	for (int32 I = 0; I < Bits.Num(); ++I)
	{
		Order[I] = I;
		Dist2[I] = FVector::DistSquared(Bits[I].Pos, Eye);
	}
	Order.Sort([&Dist2](int32 A, int32 B) { return Dist2[A] > Dist2[B]; });
	const int32 Slots = FMath::Min(FMath::Max(Order.Num(), PuffsDrawn), PuffPool);
	TArray<FTransform> Xfs;
	Xfs.SetNumUninitialized(Slots);
	TArray<float> Data;
	Data.SetNumZeroed(DWX::DataFloats);
	for (int32 Slot = 0; Slot < Slots; ++Slot)
	{
		if (Slot >= Order.Num())
		{
			Xfs[Slot] = DWX::Hidden;
			continue;
		}
		const FBit& B = Bits[Order[Slot]];
		const float F = B.Age / FMath::Max(B.Life, 0.001f);
		const FVector ToEye = (Eye - B.Pos).GetSafeNormal();
		FVector U, V;
		ToEye.FindBestAxisVectors(U, V);
		const float Turn = B.Seed * 6.283f;
		const FVector Along = U * FMath::Cos(Turn) + V * FMath::Sin(Turn);
		float Size = FMath::Lerp(B.Size0, B.Size1, F);
		// A droplet smaller than about a pixel is drawn a pixel wide and fainter, so it doesn't flicker.
		float Fade = 1.0f;
		const float Least = (float)FVector::Dist(Eye, B.Pos) * 0.0012f;
		if (Size < Least)
		{
			Fade = FMath::Square(Size / Least);
			Size = Least;
		}
		const FMatrix M = FRotationMatrix::MakeFromZX(ToEye, Along);
		Xfs[Slot] = FTransform(M.ToQuat(), B.Pos, FVector(Size / 100.0f, Size / 100.0f, 1.0f));
		Data[0] = DWX::Rain.R;
		Data[1] = DWX::Rain.G;
		Data[2] = DWX::Rain.B;
		Data[3] = FMath::Clamp(B.Alpha * Fade * (1.0f - FMath::Square(F)), 0.0f, 1.0f);
		Data[4] = 0.1f;
		Data[5] = B.Seed;
		Puffs->SetCustomData(Slot, Data, false);
	}
	Puffs->BatchUpdateInstancesTransforms(0, Xfs, true, false, true);
	Puffs->MarkRenderStateDirty();
	PuffsDrawn = Order.Num();
}
