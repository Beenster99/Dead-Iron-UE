// The rain and snow round the camera (DIWeatherFx.h). Rebuilt for the rain and snow plan (7 Dec 2026):
// the falling drops on the graphics card with a cover picture, in place of torque-shed-ue's 2,000
// CPU-moved streaks and the one look upward from the eye. Splashes are still torque-shed-ue's
// (ATorqueWeatherFx at 456b80e), now landing on what the rain falls on, with drips and spray added.
#include "Weather/DIWeatherFx.h"

#include "DeadIron.h"
#include "Weather/DIWeather.h"
#include "Water/DIWaterSubsystem.h"
#include "Sim/Water/Water.h"
#include "Weather/Torque/WeatherModel.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Ground/GroundMemorySubsystem.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "RHI.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckCab.h"
#include "Vehicle/DITruckSubsystem.h"

// What drew that drop? 1: each water effect in its own colour (falling rain green, splashes and pings magenta,
// run-off cyan; what the game draws itself stays white). For the rain drive's pictures (DIRainDrive).
static TAutoConsoleVariable<int32> CVarRainTag(TEXT("di.Rain.Tag"), 0, TEXT("1: each rain effect in its own colour, to see which drew a drop"));

namespace DIWeatherFxImpl
{
constexpr int32 DataFloats = 6;          // per sprite (M_DIRainSprite): colour (3), alpha, softness, seed
constexpr int32 MaxBits = 2500;          // splash droplets, drips and spray in the air at once
constexpr int32 CoverCells = 128;        // the cover picture: 128 cells of 50 cm, 64 m across
constexpr double CoverCell = 50.0;
constexpr int32 TraceBudget = 384;       // cover traces started a frame (off the game thread)
constexpr int32 TracesInFlight = 1200;
constexpr int32 NearRefresh = 24;        // cells either side looked at again and again (12 m: trucks move)
constexpr double TraceUp = 3000.0, TraceDown = 3000.0;
const FLinearColor Rain(0.52f, 0.56f, 0.62f);
const FLinearColor SnowTint(0.88f, 0.9f, 0.94f);
const FTransform Hidden(FQuat::Identity, FVector(0.0, 0.0, -100000.0), FVector(1e-4));
float Quality = 1.0f;

int32 NearPool()
{
	int32 N = 16000;
	FParse::Value(FCommandLine::Get(), TEXT("DIRainDrops="), N);
	return FMath::Clamp(N, 0, 40000);
}

// Wraps travel so far into [0, Span) without a jump for any drop (the shader's fall speeds are in sixteenths).
double WrapTo(double V, double Span)
{
	return Span > 1.0 ? FMath::Fmod(FMath::Fmod(V, Span) + Span, Span) : 0.0;
}
} // namespace DIWeatherFxImpl

namespace DWX = DIWeatherFxImpl;

void ADIWeatherFx::SetQuality(float Share) { DWX::Quality = FMath::Clamp(Share, 0.25f, 1.0f); }
float ADIWeatherFx::GetQuality() { return DWX::Quality; }

ADIWeatherFx::ADIWeatherFx()
	: Grid(DWX::CoverCells, DWX::CoverCell)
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

static UMaterialInterface* LoadWeatherMaterial(UWorld* World, const TCHAR* Name)
{
	const FString Package = FString::Printf(TEXT("/Game/Weather/%s"), Name);
	if (!FPackageName::DoesPackageExist(Package)) return nullptr;
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s.%s"), *Package, Name));
	if (Mat && World)
		if (UMaterial* Base = Mat->GetMaterial(); Base && Base->IsCompilingOrHadCompileError(GShaderPlatformForFeatureLevel[World->GetFeatureLevel()]))
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] rain: %s didn't compile"), Name);
			return nullptr;
		}
	return Mat;
}

bool ADIWeatherFx::MakeLayer(FLayer& L, const TCHAR* Name, int32 Count, double Half, double Below, double Above, UMaterialInterface* Mat)
{
	L.Count = Count;
	L.Half = Half;
	L.Below = Below;
	L.Above = Above;
	if (Count <= 0 || !Mat) return false;
	UProceduralMeshComponent* C = NewObject<UProceduralMeshComponent>(this, Name);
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
	C->bUseAsyncCooking = true;
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetUsingAbsoluteScale(true);
	C->SetupAttachment(GetRootComponent());
	C->RegisterComponent();
	// One quad a drop: its four corners at the drop's own place in the box (so the bounds are the box's),
	// corners in UV0, its random place across in UV1, its height, brightness, fall speed and its place in
	// the count in the colour. The material does the rest.
	TArray<FVector> V;
	TArray<int32> Tri;
	TArray<FVector> Nrm;
	TArray<FVector2D> Uv0, Uv1;
	TArray<FLinearColor> Col;
	V.Reserve(Count * 4);
	Tri.Reserve(Count * 6);
	Nrm.Reserve(Count * 4);
	Uv0.Reserve(Count * 4);
	Uv1.Reserve(Count * 4);
	Col.Reserve(Count * 4);
	FRandomStream R(Count * 7 + (int32)Half);
	static const FVector2D Corner[4] = {FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1)};
	for (int32 I = 0; I < Count; ++I)
	{
		const FVector2D Across(R.FRand(), R.FRand());
		// (The count is taken in a shuffled order so a thinner rain thins evenly: the colour's alpha.)
		const FLinearColor C4(R.FRand(), R.FRand(), R.FRand(), (I + 0.5f) / Count);
		const FVector At((Across.X - 0.5) * 2.0 * Half, (Across.Y - 0.5) * 2.0 * Half, C4.R * (Below + Above) - Below);
		const int32 B = V.Num();
		for (int32 K = 0; K < 4; ++K)
		{
			V.Add(At);
			Nrm.Add(FVector::UpVector);
			Uv0.Add(Corner[K]);
			Uv1.Add(Across);
			Col.Add(C4);
		}
		Tri.Append({B, B + 1, B + 2, B, B + 2, B + 3});
	}
	C->CreateMeshSection_LinearColor(0, V, Tri, Nrm, Uv0, Uv1, TArray<FVector2D>(), TArray<FVector2D>(), Col, TArray<FProcMeshTangent>(), false, false);
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Mat, this);
	C->SetMaterial(0, Mid);
	// (Its drops are moved anywhere in the box round the camera by the material: never culled as a whole.)
	C->SetBoundsScale(2.0f);
	C->SetVisibility(false);
	L.Mesh = C;
	L.Mid = Mid;
	Keep.Add(C);
	Keep.Add(Mid);
	return true;
}

void ADIWeatherFx::Make()
{
	bMade = true;
	UWorld* World = GetWorld();
	// The cover picture's texture: two floats a cell, the height (cm) rain stops at and 1 where that is water.
	CoverTex = UTexture2D::CreateTransient(DWX::CoverCells, DWX::CoverCells, PF_G32R32F, TEXT("DIRainCover"));
	if (CoverTex)
	{
		CoverTex->SRGB = false;
		CoverTex->Filter = TF_Nearest;
		CoverTex->AddressX = TA_Wrap;
		CoverTex->AddressY = TA_Wrap;
		CoverTex->CompressionSettings = TC_HDR;
		CoverTex->NeverStream = true;
		CoverTex->UpdateResource();
	}
	// The falling rain and snow, their splashes and the mist: the Niagara systems; the quads below only
	// if the rain or snow system isn't there.
	RainNs = MakeNiagara(TEXT("NS_DIRain"));
	SnowNs = MakeNiagara(TEXT("NS_DISnow"));
	bNiagara = RainNs && SnowNs;
	if (bNiagara)
	{
		SplashNs = MakeNiagara(TEXT("NS_DIRainSplash"));
		MistNs = MakeNiagara(TEXT("NS_DIMist"));
		RunoffNs = MakeNiagara(TEXT("NS_DIRunoff"));
	}
	UMaterialInterface* Field = bNiagara ? nullptr : LoadWeatherMaterial(World, TEXT("M_DIRainField"));
	if (!bNiagara && !Field)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] rain: no NS_DIRain, NS_DISnow or M_DIRainField (run Tools/ue_build_weather.py): no rain or snow falling"));
	}
	const int32 NearN = DWX::NearPool();
	const bool bNear = MakeLayer(NearLayer, TEXT("RainNear"), NearN, 1300.0, 400.0, 1000.0, Field);
	const bool bFar = MakeLayer(FarLayer, TEXT("RainFar"), FMath::Max(NearN * 3 / 8, 0), 6000.0, 800.0, 2500.0, Field);
	if (bNiagara)
	{
		NearLayer.Count = NearN;
		FarLayer.Count = FMath::Max(NearN * 3 / 8, 0);
	}
	NearLayer.Nearest = 120.0;
	NearLayer.Fade = FVector4(100.0, 250.0, 1000.0, 1300.0);
	FarLayer.Nearest = 900.0;
	FarLayer.Fade = FVector4(900.0, 1700.0, 4500.0, 6000.0);

	// The splashes, drips and spray.
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	UMaterialInterface* Sprite = LoadWeatherMaterial(World, TEXT("M_DIRainSprite"));
	if (Plane && Sprite)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, TEXT("RainSplashes"));
		C->SetStaticMesh(Plane);
		C->SetMaterial(0, Sprite);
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
		C->SetBoundsScale(1000.0f);
		PuffPool = DWX::MaxBits;
		TArray<FTransform> All;
		All.Init(DWX::Hidden, PuffPool);
		C->AddInstances(All, false, true);
		C->SetVisibility(false);
		Puffs = C;
	}
	// The lying snow's look: a post-process on everything, off until snow lies.
	if (UMaterialInterface* Cover = LoadWeatherMaterial(World, TEXT("M_DISnowCover")))
	{
		SnowMid = UMaterialInstanceDynamic::Create(Cover, this);
		SnowPost = NewObject<UPostProcessComponent>(this, TEXT("SnowCover"));
		SnowPost->bUnbound = true;
		SnowPost->bEnabled = false;
		SnowPost->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.0f, SnowMid));
		SnowPost->SetupAttachment(GetRootComponent());
		SnowPost->RegisterComponent();
	}
	else
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] snow: no M_DISnowCover (run Tools/ue_build_weather.py): lying snow not drawn"));
	}
	GroundMpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Ground/MPC_Ground.MPC_Ground"));
	MakeSnowSurfaces();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] rain: %d near drops, %d far (%s), splashes %s, mist %s, %d droplets for drips, cover picture %dx%d of %.0f cm"),
		NearLayer.Count, FarLayer.Count, bNiagara ? TEXT("Niagara NS_DIRain, NS_DISnow") : (bNear || bFar) ? TEXT("M_DIRainField") : TEXT("none"),
		SplashNs ? TEXT("NS_DIRainSplash") : TEXT("droplets"), MistNs ? TEXT("NS_DIMist") : TEXT("fog"), PuffPool,
		DWX::CoverCells, DWX::CoverCells, DWX::CoverCell);
}

UNiagaraComponent* ADIWeatherFx::MakeNiagara(const TCHAR* Name)
{
	const FString Package = FString::Printf(TEXT("/Game/Weather/%s"), Name);
	UNiagaraSystem* System = FPackageName::DoesPackageExist(Package)
		? LoadObject<UNiagaraSystem>(nullptr, *FString::Printf(TEXT("%s.%s"), *Package, Name)) : nullptr;
	if (!System)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] rain: no %s (run Tools/ue_build_weather.py)"), Name);
		return nullptr;
	}
	UNiagaraComponent* C = NewObject<UNiagaraComponent>(this, Name);
	C->SetAsset(System);
	C->SetAutoActivate(false);
	C->SetCastShadow(false);
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetUsingAbsoluteScale(true);
	C->SetupAttachment(GetRootComponent());
	C->RegisterComponent();
	if (CoverTex) UNiagaraFunctionLibrary::SetTextureObject(C, TEXT("User.CoverTex"), CoverTex);
	Keep.Add(C);
	return C;
}

void ADIWeatherFx::Wake(UNiagaraComponent* C, bool bNeeded, double& Quiet, float Dt)
{
	if (!C) return;
	// On while needed and for a while after (what's in the air finishes falling); off when long quiet.
	Quiet = bNeeded ? 0.0 : Quiet + Dt;
	const bool bOn = Quiet < 20.0;
	if (bOn && !C->IsActive()) C->Activate(true);
	else if (!bOn && C->IsActive()) C->Deactivate();
}

void ADIWeatherFx::FindTruck(float Dt)
{
	// The nearest truck within 25 m, looked for twice a second, and the box her body fills (her own frame).
	if ((TruckIn -= Dt) > 0.0) return;
	TruckIn = 0.5;
	ADITruck* Best = nullptr;
	double Near2 = FMath::Square(2500.0);
	if (const UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
		for (ADITruck* T : Trucks->AllTrucks())
		{
			if (!IsValid(T)) continue;
			const double D2 = FVector::DistSquared(T->GetActorLocation(), Eye);
			if (D2 < Near2) { Near2 = D2; Best = T; }
		}
	if (Best && Best != NearTruck.Get())
	{
		FBox B(ForceInit);
		TArray<UStaticMeshComponent*> Meshes;
		Best->GetComponents(Meshes);
		for (const UStaticMeshComponent* M : Meshes)
			if (M && M->IsVisible() && M->GetStaticMesh())
				B += M->GetStaticMesh()->GetBoundingBox().TransformBy(M->GetComponentTransform().GetRelativeTransform(Best->GetActorTransform()));
		if (!B.IsValid) Best = nullptr;
		else
		{
			NearHalf = B.GetExtent().ComponentMin(FVector(200.0, 800.0, 300.0));
			NearMid = FVector(B.GetCenter().X, B.GetCenter().Y, FMath::Lerp(B.Min.Z, B.Max.Z, 0.25));   // (about her wings' height)
		}
	}
	NearTruck = Best;
}

void ADIWeatherFx::CommonNiagara(UNiagaraComponent* C)
{
	if (!C || !C->IsActive()) return;
	// The cover picture is fixed to the world in 64 m squares: the camera's place within one (x, y), so the
	// GPU finds a world cell's slot without a world position it can't hold precisely.
	const double Span = DWX::CoverCells * DWX::CoverCell;
	const FVector Lead = (FVector(EyeVel.X, EyeVel.Y, 0.0) * 0.6).GetClampedToMaxSize(1500.0);
	C->SetWorldLocation(Eye);
	C->SetVariablePosition(TEXT("User.Eye"), Eye);
	C->SetVariableFloat(TEXT("User.Px"), PxAngle);
	C->SetVariableVec3(TEXT("User.Lead"), Lead);
	C->SetVariableVec3(TEXT("User.EyeVel"), EyeVel);
	C->SetVariableVec3(TEXT("User.CoverEye"), FVector(DWX::WrapTo(Eye.X, Span), DWX::WrapTo(Eye.Y, Span), Eye.Z));
	C->SetVariableVec4(TEXT("User.Cover"), FVector4(Grid.CellSize(), Grid.Cells(), CoverTex ? 1.0 : 0.0, Span));
}

void ADIWeatherFx::TickNiagara(float Dt, const FVector& Wind, double Gust, double WindDirX, double WindDirY, double SnowCmH)
{
	const double Q = DWX::Quality;
	const double Snowy = FMath::Clamp(Look.Snow, 0.0, 1.0), Rainy = 1.0 - Snowy;
	const double NearN = NearLayer.Count, FarN = FarLayer.Count;
	const FVector4 WindV(Wind.X, Wind.Y, Gust, 0.0);
	const bool bTag = CVarRainTag.GetValueOnGameThread() != 0;
	const FLinearColor RainTint = DWX::Rain, SnowTint = DWX::SnowTint;
	Shown = 0;

	// The nearest truck, for the drops pinging off her and to keep the rain out of her cab.
	const ADITruck* T = NearTruck.Get();
	FVector At = FVector::ZeroVector, Vel = FVector::ZeroVector;
	FVector4 X(1.0, 0.0, 0.0, 0.0), Glass(0.0, 0.0, 0.0, 0.0);
	double CabBack = 1e6;   // (none: nothing is inside)
	double CabRoof = -1e6;  // (none: no roof past her windscreen's head)
	FVector CabNose = FVector::ZeroVector, CabUp(0.0, 0.0, 1.0);   // (her own axes, for her cab)
	if (T)
	{
		const FVector Nose = -T->GetActorRightVector().GetSafeNormal2D();   // (her nose is her -Y: Vehicle/DITruckFrame)
		At = T->GetActorTransform().TransformPosition(NearMid) - Eye;
		Vel = T->ShownSnap().Vel;   // (cm/s; the sim moves her, so GetVelocity is always nought)
		X = FVector4(Nose.X, Nose.Y, NearHalf.Y, NearHalf.X);
		FVector Foot, Head, Back;
		if (const UDITruckCab* Cab = T->FindComponentByClass<UDITruckCab>(); Cab && Cab->Inside(Foot, Head, Back))
		{
			// (In her own frame: she leans on a slope, and her cab with her.)
			const FVector Mid = At + Eye;
			CabNose = -T->GetActorRightVector();
			CabUp = T->GetActorUpVector();
			Glass = FVector4(FVector::DotProduct(Foot - Mid, CabNose), FVector::DotProduct(Foot - Mid, CabUp),
				FVector::DotProduct(Head - Mid, CabNose), FVector::DotProduct(Head - Mid, CabUp));
			CabBack = FVector::DotProduct(Back - Mid, CabNose);
			FVector Roof;
			if (Cab->RoofFront(Roof)) CabRoof = FVector::DotProduct(Roof - Mid, CabNose);
		}
	}

	// The rain: as many drops in the air as the look wants (spawned at count / lifetime).
	const ADIWeather* OwnerWeather = Cast<ADIWeather>(GetOwner());
	const float Day = OwnerWeather ? OwnerWeather->GetDayLight() : 1.f;
	const double RainNear = NearN * Look.Near * Q * Rainy, RainFar = FarN * Look.Far * Q * Rainy;
	Wake(RainNs, RainNear + RainFar > 1.0, RainQuiet, Dt);
	if (RainNs && RainNs->IsActive())
	{
		const double Life = 2.5;
		CommonNiagara(RainNs);
		RainNs->SetVariableVec4(TEXT("User.Wind"), WindV);
		RainNs->SetVariableVec3(TEXT("User.TruckAt"), At);
		RainNs->SetVariableVec4(TEXT("User.TruckX"), X);
		RainNs->SetVariableVec4(TEXT("User.CabGlass"), Glass);
		RainNs->SetVariableFloat(TEXT("User.CabBack"), (float)CabBack);
		RainNs->SetVariableFloat(TEXT("User.CabRoof"), (float)CabRoof);
		RainNs->SetVariableVec3(TEXT("User.CabNose"), CabNose);
		RainNs->SetVariableVec3(TEXT("User.CabUp"), CabUp);
		RainNs->SetVariableVec4(TEXT("User.Gust"), FVector4(Gust, WindDirX, WindDirY, CurtainPhase));
		RainNs->SetVariableVec4(TEXT("User.Shape"), FVector4(Look.Width, 0.0, Look.Stretch * FMath::Lerp(0.55f, 1.f, Day), FMath::Lerp(22.f, 80.f, Day)));
		RainNs->SetVariableVec4(TEXT("User.Alpha"), FVector4(Look.Alpha, Look.FarAlpha, 0.0, 0.0));
		RainNs->SetVariableVec4(TEXT("User.Tint"), bTag ? FVector4(0.0, 3.0, 0.0, 1.0) : FVector4(RainTint.R, RainTint.G, RainTint.B, 1.0));
		RainNs->SetVariableFloat(TEXT("User.Fall"), (float)FMath::Max(Look.Fall, 300.0));
		RainNs->SetVariableFloat(TEXT("User.Life"), (float)Life);
		RainNs->SetVariableFloat(TEXT("User.NearRate"), (float)(RainNear / Life));
		RainNs->SetVariableFloat(TEXT("User.FarRate"), (float)(RainFar / (Life * 2.4)));
		Shown += FMath::RoundToInt(RainNear + RainFar);
	}
	// The snow: flakes bigger the harder it snows, swirled by the eddies, more so in the gusts.
	// (Three times the drops' count in a box a third the size, and two and a half times the far ones: heavy snow
	// fills the air far more than rain seems to, its flakes being slow and white.)
	const double SnowNear = NearN * 3.0 * Look.Near * Q * Snowy, SnowFar = FarN * 2.5 * Look.Far * Q * Snowy;
	Wake(SnowNs, SnowNear + SnowFar > 1.0, SnowQuiet, Dt);
	if (SnowNs && SnowNs->IsActive())
	{
		const double Life = 6.0;
		CommonNiagara(SnowNs);
		SnowNs->SetVariableVec4(TEXT("User.Wind"), WindV);
		SnowNs->SetVariableVec4(TEXT("User.Flake"), FVector4(FMath::Lerp(1.3, 2.8, FMath::Clamp(SnowCmH / 4.0, 0.0, 1.0)), 35.0 + Look.Swirl, 0.0, 0.0));
		SnowNs->SetVariableVec4(TEXT("User.Alpha"), FVector4(FMath::Max(Look.Alpha, 0.85), FMath::Max(Look.FarAlpha, 0.4), 0.0, 0.0));
		SnowNs->SetVariableVec4(TEXT("User.Tint"), FVector4(SnowTint.R, SnowTint.G, SnowTint.B, 1.0));
		SnowNs->SetVariableFloat(TEXT("User.Fall"), (float)FMath::Clamp(Look.Fall, 40.0, 250.0));
		SnowNs->SetVariableFloat(TEXT("User.Life"), (float)Life);
		SnowNs->SetVariableFloat(TEXT("User.NearRate"), (float)(SnowNear / Life));
		SnowNs->SetVariableFloat(TEXT("User.FarRate"), (float)(SnowFar / (Life * 2.0)));
		Shown += FMath::RoundToInt(SnowNear + SnowFar);
	}
	// The splashes: a few droplets each, and a ring.
	const double Splashes = Look.Splash * Q * Rainy;
	Wake(SplashNs, Splashes > 0.5, SplashQuiet, Dt);
	if (SplashNs && SplashNs->IsActive())
	{
		CommonNiagara(SplashNs);
		SplashNs->SetVariableVec4(TEXT("User.Tint"), bTag ? FVector4(3.0, 0.0, 3.0, 1.0) : FVector4(RainTint.R, RainTint.G, RainTint.B, 1.0));
		SplashNs->SetVariableVec4(TEXT("User.Splash"), FVector4(1.0, 0.7, 0.0, 0.0));
		SplashNs->SetVariableFloat(TEXT("User.SplashRate"), (float)(Splashes * 6.0));   // (six droplets a splash)
		SplashNs->SetVariableFloat(TEXT("User.RingRate"), (float)Splashes);
		// The drops pinging off the nearest truck: as many again on her alone, four droplets each.
		SplashNs->SetVariableVec3(TEXT("User.TruckAt"), At);
		SplashNs->SetVariableVec4(TEXT("User.TruckX"), X);
		SplashNs->SetVariableVec3(TEXT("User.TruckVel"), Vel);
		SplashNs->SetVariableVec4(TEXT("User.CabGlass"), Glass);
		SplashNs->SetVariableFloat(TEXT("User.CabBack"), (float)CabBack);
		SplashNs->SetVariableFloat(TEXT("User.CabRoof"), (float)CabRoof);
		SplashNs->SetVariableVec3(TEXT("User.CabNose"), CabNose);
		SplashNs->SetVariableVec3(TEXT("User.CabUp"), CabUp);
		SplashNs->SetVariableFloat(TEXT("User.PingRate"), T ? (float)(Splashes * 2.0 * 4.0) : 0.0f);
	}
	// The mist: banks low over the ground, as many as the look's mist wants.
	const double Banks = 260.0 * Look.Mist * Q;
	Wake(MistNs, Banks > 0.5, MistQuiet, Dt);
	if (MistNs && MistNs->IsActive())
	{
		CommonNiagara(MistNs);
		const FLinearColor MistTint = FMath::Lerp(FLinearColor(0.72f, 0.75f, 0.78f), FLinearColor(0.9f, 0.92f, 0.95f), (float)Snowy);
		MistNs->SetVariableVec4(TEXT("User.Tint"), FVector4(MistTint.R, MistTint.G, MistTint.B, 1.0));
		MistNs->SetVariableVec4(TEXT("User.Wind"), WindV);
		// (Thinner and wider than 0.12's 0.14 and 9 m, which stood out as blobs: more of them overlap, none alone.)
		MistNs->SetVariableVec4(TEXT("User.Mist"), FVector4(FMath::Lerp(0.018f, 0.1f, Day), 60.0, 1100.0, 0.0));
		MistNs->SetVariableFloat(TEXT("User.MistRate"), (float)(Banks / 9.5));
	}
	// The runoff: streams off the edges while the roofs are wet (in the rain and a few minutes after).
	const double Pour = RoofWet * Q;
	Wake(RunoffNs, Pour > 0.02, RunoffQuiet, Dt);
	if (RunoffNs && RunoffNs->IsActive())
	{
		CommonNiagara(RunoffNs);
		RunoffNs->SetVariableVec4(TEXT("User.Tint"), bTag ? FVector4(0.0, 3.0, 3.0, 1.0) : FVector4(RainTint.R, RainTint.G, RainTint.B, 1.0));
		RunoffNs->SetVariableVec4(TEXT("User.Runoff"), FVector4(Pour, FMath::Lerp(0.25, 0.7, FMath::Min(Pour, 1.0)), 0.0, 0.0));
		RunoffNs->SetVariableVec3(TEXT("User.TruckAt"), At);
		RunoffNs->SetVariableVec4(TEXT("User.TruckX"), X);
		RunoffNs->SetVariableVec4(TEXT("User.CabGlass"), Glass);
		RunoffNs->SetVariableFloat(TEXT("User.CabBack"), (float)CabBack);
		RunoffNs->SetVariableFloat(TEXT("User.CabRoof"), (float)CabRoof);
		RunoffNs->SetVariableVec3(TEXT("User.CabNose"), CabNose);
		RunoffNs->SetVariableVec3(TEXT("User.CabUp"), CabUp);
		RunoffNs->SetVariableFloat(TEXT("User.RunoffRate"), (float)(Pour * 2400.0));
	}
}

// --- The cover picture ---------------------------------------------------------------------------------------

void ADIWeatherFx::OnCoverTrace(const FTraceHandle& Handle, FTraceDatum& Datum, int32 Cx, int32 Cy, float EyeZ)
{
	(void)Handle;
	TracesOut = FMath::Max(0, TracesOut - 1);
	// The first thing it meets coming down; nothing at all: far below (open).
	float Z = EyeZ - (float)DWX::TraceDown;
	for (const FHitResult& H : Datum.OutHits)
		if (H.bBlockingHit)
		{
			Z = (float)H.ImpactPoint.Z;
			break;
		}
	// The water (a burn, a ford, the sea) is drawn with no collision, so the trace found its bed: rain stops at
	// its surface, and rings there (NS_DIRainSplash's rings are on water only).
	bool bWater = false;
	if (const DeadIronSim::IWater* W = UDIWaterSubsystem::WaterOf(this))
	{
		const FVector At((Cx + 0.5) * DWX::CoverCell, (Cy + 0.5) * DWX::CoverCell, Z);
		DeadIronSim::WaterHere Here;
		if (W->At(UDIWaterSubsystem::SimX(At), UDIWaterSubsystem::SimZ(At), Here) && Here.Depth > 0.01 && Here.Surface * 100.0 > Z - 5.0)
		{
			Z = (float)(Here.Surface * 100.0);
			bWater = true;
		}
	}
	Grid.Set(Cx, Cy, Z, bWater);
}

void ADIWeatherFx::TickCover(float Dt)
{
	UWorld* World = GetWorld();
	if (!World) return;
	Grid.Centre(DeadIronSim::FCoverGrid::CellOf(Eye.X, DWX::CoverCell), DeadIronSim::FCoverGrid::CellOf(Eye.Y, DWX::CoverCell));
	// Looked for only while anything falls or drips, or might soon (the first fill takes about half a second).
	const bool bWanted = Look.Near > 0.0 || RoofWet > 0.01f || Look.Splash > 0.0 || bSnowShown;
	if (bWanted && TracesOut < DWX::TracesInFlight)
	{
		std::vector<std::pair<int, int>> Cells;
		Grid.Next(FMath::Min(DWX::TraceBudget, DWX::TracesInFlight - TracesOut), DWX::NearRefresh, Cells);
		const APlayerController* PC = World->GetFirstPlayerController();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DIRainCover), false);
		if (PC && PC->GetPawn()) Params.AddIgnoredActor(PC->GetPawn());
		Params.AddIgnoredActor(this);
		for (const std::pair<int, int>& C : Cells)
		{
			const FVector At((C.first + 0.5) * DWX::CoverCell, (C.second + 0.5) * DWX::CoverCell, Eye.Z);
			const FTraceDelegate Done = FTraceDelegate::CreateUObject(this, &ADIWeatherFx::OnCoverTrace, (int32)C.first, (int32)C.second, (float)Eye.Z);
			World->AsyncLineTraceByChannel(EAsyncTraceType::Single, At + FVector(0.0, 0.0, DWX::TraceUp), At - FVector(0.0, 0.0, DWX::TraceDown),
				ECC_Visibility, Params, FCollisionResponseParams::DefaultResponseParam, &Done);
			++TracesOut;
		}
	}
	// To the texture at most ten times a second, and only when it changed.
	if ((SendIn -= Dt) <= 0.0 && Grid.Dirty())
	{
		SendIn = 0.1;
		SendCover();
	}
}

void ADIWeatherFx::SendCover()
{
	if (!CoverTex) return;
	const int32 N = Grid.Cells();
	// (R the stop height, G 1 on water.)
	float* Data = new float[N * N * 2];
	const std::vector<float>& Zs = Grid.Texels();
	const std::vector<uint8_t>& Ws = Grid.WaterTexels();
	for (int32 I = 0; I < N * N; ++I)
	{
		Data[I * 2] = Zs[I];
		Data[I * 2 + 1] = Ws[I] ? 1.0f : 0.0f;
	}
	Grid.Taken();
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, N, N);
	CoverTex->UpdateTextureRegions(0, 1, Region, N * 2 * sizeof(float), 2 * sizeof(float), reinterpret_cast<uint8*>(Data),
		[](uint8* Src, const FUpdateTextureRegion2D* Regions) {
			delete[] reinterpret_cast<float*>(Src);
			delete Regions;
		});
}

bool ADIWeatherFx::OpenAt(const FVector& At) const
{
	const float Stop = Grid.StopZ(At.X, At.Y);
	return Stop == DeadIronSim::FCoverGrid::Open || At.Z >= Stop - 5.0f;
}

// --- The frame ----------------------------------------------------------------------------------------------

void ADIWeatherFx::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	const ADIWeather* Weather = Cast<ADIWeather>(GetOwner());
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!Weather || !PC || !PC->PlayerCameraManager || !bMade) return;
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	// The camera, and how fast it's going (so the rain streaks past as you drive).
	Eye = PC->PlayerCameraManager->GetCameraLocation();
	if (bHaveEye && Dt > 0.0f)
	{
		const FVector V = (Eye - LastEye) / Dt;
		EyeVel = V.SizeSquared() > FMath::Square(8000.0) ? EyeVel : FMath::Lerp(EyeVel, V, FMath::Min(Dt * 10.0f, 1.0f));   // (not across a teleport)
	}
	bHaveEye = true;
	LastEye = Eye;
	// One drawn pixel's width at 1 cm: the view's angle over the pixels really drawn across it (the upscaler's).
	{
		int32 Vx = 0, Vy = 0;
		PC->GetViewportSize(Vx, Vy);
		static const IConsoleVariable* Pct = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
		const float Share = Pct && Pct->GetFloat() > 1.0f ? FMath::Clamp(Pct->GetFloat() / 100.0f, 0.33f, 1.0f) : 1.0f;
		const float Fov = FMath::Clamp(PC->PlayerCameraManager->GetFOVAngle(), 5.0f, 150.0f);
		PxAngle = 2.0f * FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f)) / (FMath::Max(Vx, 640) * Share);
	}
	FindTruck(Dt);

	// Under a roof (the shed, a bridge, a cab): looked for a few times a second, straight up from the eye
	// (the sky's exposure and the rain's sound read it). The rain itself goes by the cover picture.
	if ((ShelterCheckIn -= Dt) <= 0.0)
	{
		ShelterCheckIn = 0.3;
		FHitResult H;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DIRainShelter), false, PC->GetPawn());
		OpenTarget = World->LineTraceSingleByChannel(H, Eye + FVector(0.0, 0.0, 30.0), Eye + FVector(0.0, 0.0, 3000.0), ECC_Visibility, Params) ? 0.0f : 1.0f;
	}
	Open = FMath::FInterpConstantTo(Open, OpenTarget, Dt, 1.5f);

	const TorqueWeather::State& W = Weather->GetSkyWeather();
	Look = DeadIronSim::PrecipLook(W.Rain, W.Snow, W.Air);
	// Roofs and sills stay wet a few minutes after the rain, dripping on.
	const float Falling = (float)FMath::Clamp(W.Rain / 3.0, 0.0, 1.0) * (1.0f - (float)Look.Snow);
	RoofWet = Falling > RoofWet ? FMath::FInterpTo(RoofWet, Falling, Dt, 0.5f) : FMath::Max(Falling, RoofWet - Dt / 240.0f);
	TickCover(Dt);

	// The wind drives what falls: a share of it, in cm/s, the way it blows (x east, y south), gusting.
	const double Seconds = Weather->ServerSeconds();
	const double Gust = DeadIronSim::GustAt(Seconds, W.Wind, W.Gust);
	const double To = FMath::DegreesToRadians(W.WindFrom + 180.0);
	const double DirX = FMath::Sin(To), DirY = -FMath::Cos(To);
	const double Speed = W.Wind * (1.0 + 0.8 * Gust) * FMath::Lerp(0.6, 0.9, Look.Snow);   // m/s (snow rides the wind more)
	const FVector Wind(DirX * Speed * 100.0, DirY * Speed * 100.0, 0.0);
	Drift += FVector3d(Wind.X, Wind.Y, Look.Fall) * Dt;
	// (Kept small: whole multiples of every layer's box come off, so no drop moves.)
	const double Span = 2.0 * NearLayer.Half * 2.0 * FarLayer.Half;
	Drift.X = DWX::WrapTo(Drift.X, Span);
	Drift.Y = DWX::WrapTo(Drift.Y, Span);
	Drift.Z = DWX::WrapTo(Drift.Z, 16.0 * (NearLayer.Below + NearLayer.Above) * (FarLayer.Below + FarLayer.Above));
	CurtainPhase = FMath::Fmod(CurtainPhase + Dt * UE_DOUBLE_TWO_PI * Speed / 25.0, UE_DOUBLE_TWO_PI * 1000.0);
	Shown = 0;
	if (bNiagara) TickNiagara(Dt, Wind, Gust, DirX, DirY, W.Snow);
	else
	{
		DrawLayer(NearLayer, false, Wind, Gust, DirX, DirY, Seconds);
		DrawLayer(FarLayer, true, Wind, Gust, DirX, DirY, Seconds);
	}

	TickSnowCover(Weather);
	TickSnowSurfaces(Dt, Weather);
	TickSplashes(Dt);
	TickDrips(Dt);
	SimulateBits(Dt);
	DrawBits();
}

void ADIWeatherFx::DrawLayer(FLayer& L, bool bFar, const FVector& Wind, double Gust, double WindDirX, double WindDirY, double Seconds)
{
	if (!L.Mesh || !L.Mid) return;
	const double Share = (bFar ? Look.Far : Look.Near) * DWX::Quality;
	const bool bShow = Share > 0.001;
	if (bShow != L.bShown)
	{
		L.Mesh->SetVisibility(bShow);
		L.bShown = bShow;
	}
	if (!bShow) return;
	Shown += FMath::RoundToInt(L.Count * Share);
	L.Mesh->SetWorldLocation(Eye);
	UMaterialInstanceDynamic* M = L.Mid;
	const double SizeXY = 2.0 * L.Half, SizeZ = L.Below + L.Above;
	M->SetVectorParameterValue(TEXT("Eye"), FLinearColor((float)Eye.X, (float)Eye.Y, (float)Eye.Z, 0.0f));
	M->SetVectorParameterValue(TEXT("Box"), FLinearColor((float)L.Half, (float)L.Below, (float)L.Above, (float)L.Nearest));
	M->SetVectorParameterValue(TEXT("Drift"), FLinearColor((float)DWX::WrapTo(Drift.X, SizeXY), (float)DWX::WrapTo(Drift.Y, SizeXY), (float)DWX::WrapTo(Drift.Z, 16.0 * SizeZ), 0.0f));
	M->SetVectorParameterValue(TEXT("Vel"), FLinearColor((float)Wind.X, (float)Wind.Y, (float)Look.Fall, 0.0f));
	M->SetVectorParameterValue(TEXT("EyeVel"), FLinearColor((float)EyeVel.X, (float)EyeVel.Y, (float)EyeVel.Z, 0.0f));
	// The far layer: soft sheets, wider and fainter, longer drawn.
	const double Wide = bFar ? 4.0 : 1.0;
	M->SetVectorParameterValue(TEXT("Shape"), FLinearColor((float)(Look.Width * Wide), (float)(Look.WidthPerCm * (bFar ? 2.5 : 1.0)), (float)(Look.Stretch * (bFar ? 1.6 : 1.0)), bFar ? 400.0f : 150.0f));
	M->SetVectorParameterValue(TEXT("Look"), FLinearColor((float)Share, (float)Look.Snow, (float)(Look.Swirl * (bFar ? 2.0 : 1.0)), (float)FMath::Fmod(Seconds, 3600.0)));
	M->SetVectorParameterValue(TEXT("Cover"), FLinearColor((float)Grid.CellSize(), (float)Grid.Cells(), CoverTex ? 1.0f : 0.0f, 0.0f));
	M->SetVectorParameterValue(TEXT("Fade"), FLinearColor((float)L.Fade.X, (float)L.Fade.Y, (float)L.Fade.Z, (float)L.Fade.W));
	M->SetVectorParameterValue(TEXT("Gust"), FLinearColor((float)Gust, (float)WindDirX, (float)WindDirY, (float)CurtainPhase));
	M->SetScalarParameterValue(TEXT("Alpha"), (float)(bFar ? Look.FarAlpha : Look.Alpha));
	M->SetScalarParameterValue(TEXT("Soft"), bFar ? 60.0f : 4.0f);
	const FLinearColor Tint = FMath::Lerp(DWX::Rain, DWX::SnowTint, (float)Look.Snow);
	M->SetVectorParameterValue(TEXT("Tint"), Tint);
	M->SetScalarParameterValue(TEXT("Glow"), FMath::Lerp(0.12f, 0.2f, (float)Look.Snow));
	if (CoverTex) M->SetTextureParameterValue(TEXT("CoverTex"), CoverTex);
}

void ADIWeatherFx::TickSnowCover(const ADIWeather* Weather)
{
	if (!SnowPost || !SnowMid || !Weather) return;
	bool bAny = false;
	for (double D : Weather->GetState().Snow) bAny = bAny || D > 0.002;
	if (bAny != bSnowShown)
	{
		SnowPost->bEnabled = bAny;
		bSnowShown = bAny;
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] snow: lying snow %s"), bAny ? TEXT("shown") : TEXT("gone"));
	}
	if (!bAny) return;
	SnowMid->SetVectorParameterValue(TEXT("Eye"), FLinearColor((float)Eye.X, (float)Eye.Y, (float)Eye.Z, 0.0f));
	SnowMid->SetVectorParameterValue(TEXT("Cover"), FLinearColor((float)Grid.CellSize(), (float)Grid.Cells(), CoverTex ? 1.0f : 0.0f, 0.0f));
	if (CoverTex) SnowMid->SetTextureParameterValue(TEXT("CoverTex"), CoverTex);
	// The wheels' tracks: the ground's rut picture and where it lies (MPC_Ground, set by the rut patch).
	UWorld* World = GetWorld();
	const UGroundMemorySubsystem* Ground = World ? World->GetSubsystem<UGroundMemorySubsystem>() : nullptr;
	UTexture* Ruts = Ground ? Ground->RutTexture() : nullptr;
	if (Ruts && GroundMpc)
	{
		SnowMid->SetTextureParameterValue(TEXT("RutTex"), Ruts);
		SnowMid->SetVectorParameterValue(TEXT("RutWindow"), UKismetMaterialLibrary::GetVectorParameterValue(World, GroundMpc, TEXT("RutWindow")));
		SnowMid->SetVectorParameterValue(TEXT("PatchGrid"), UKismetMaterialLibrary::GetVectorParameterValue(World, GroundMpc, TEXT("PatchGrid")));
	}
	else SnowMid->SetVectorParameterValue(TEXT("RutWindow"), FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
}

// --- Splashes, drips and spray ---------------------------------------------------------------------------------

void ADIWeatherFx::Splash(const FVector& At, float Strength)
{
	// A tiny crown of a few droplets of a millimetre or two jumping a few centimetres and falling back.
	const int32 Count = FMath::RandRange(2, 4);
	for (int32 K = 0; K < Count && Bits.Num() < PuffPool; ++K)
	{
		FBit B;
		const double Out = FMath::FRand() * UE_DOUBLE_TWO_PI;
		const double Spread = FMath::FRandRange(25.0, 70.0) * Strength;
		B.Pos = At + FVector(0.0, 0.0, 0.5);
		B.Vel = FVector(FMath::Cos(Out) * Spread, FMath::Sin(Out) * Spread, FMath::FRandRange(70.0, 150.0) * Strength);
		B.Life = FMath::FRandRange(0.12f, 0.24f);
		B.Size0 = FMath::FRandRange(0.25f, 0.45f);
		B.Size1 = B.Size0 * 0.8f;
		B.Alpha = FMath::FRandRange(0.5f, 0.8f);
		B.Seed = FMath::FRand();
		Bits.Add(B);
	}
}

void ADIWeatherFx::TickSplashes(float Dt)
{
	if (Look.Splash <= 0.0 || !Puffs) return;
	if (SplashNs) SplashDebt = 0.0;   // (NS_DIRainSplash draws them)
	// Drops landing round you, more the harder it rains, most of them near: on whatever they land on
	// (the ground, the shed roof, a bonnet), as the cover picture has it.
	SplashDebt += Dt * Look.Splash * DWX::Quality;
	while (!SplashNs && SplashDebt >= 1.0 && Bits.Num() + 4 <= PuffPool)
	{
		SplashDebt -= 1.0;
		const double R = 700.0 * FMath::Sqrt(FMath::FRand()) + 60.0;
		const double A = FMath::FRand() * UE_DOUBLE_TWO_PI;
		const FVector At = Eye + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 0.0);
		const float Stop = Grid.StopZ(At.X, At.Y);
		if (Stop == DeadIronSim::FCoverGrid::Open || Stop < Eye.Z - 1500.0f) continue;
		Splash(FVector(At.X, At.Y, Stop), 1.0f);
	}
	SplashDebt = FMath::Min(SplashDebt, 4.0);
	// (Until 0.16.0 heavy rain lifted puffs of spray here too, soft round sprites half a metre to a metre and a half
	// across: in her headlamps each was a glowing white ball. The low mist in heavy rain is NS_DIMist's.)
}

void ADIWeatherFx::TickDrips(float Dt)
{
	// (NS_DIRunoff draws them, and keeps them out of her cab. Drawn here as well until 14 Dec 2026, twice over, they fell
	// inside it: an edge is the cover picture's, to 50 cm, so a truck's could be over her driver's knees.)
	if (!Puffs || RunoffNs) return;
	// The roofs' and sills' edges near you, from the cover picture: water running off the shed roof and
	// its gutters in sheets, dripping off a truck's sills, mirrors and bumpers.
	if ((EavesIn -= Dt) <= 0.0)
	{
		EavesIn = 0.5;
		std::vector<DeadIronSim::FCoverGrid::FEdge> E;
		if (RoofWet > 0.01f) Grid.Edges(60.0f, 20, E);
		Eaves.Reset();
		for (const DeadIronSim::FCoverGrid::FEdge& Ed : E) Eaves.Add(Ed);
	}
	if (RoofWet <= 0.01f || Eaves.Num() == 0) return;
	// About three drips a second off each half metre of edge in steady rain, a running sheet in a downpour.
	DripDebt += Dt * Eaves.Num() * 3.0 * RoofWet * DWX::Quality;
	static const int32 Dx[4] = {1, -1, 0, 0}, Dy[4] = {0, 0, 1, -1};
	while (DripDebt >= 1.0 && Bits.Num() < PuffPool)
	{
		DripDebt -= 1.0;
		const DeadIronSim::FCoverGrid::FEdge& Ed = Eaves[FMath::RandRange(0, Eaves.Num() - 1)];
		const double C = DWX::CoverCell;
		// On the edge between the cell and its lower neighbour, somewhere along it.
		const double Along = FMath::FRandRange(-0.5f, 0.5f) * C;
		const double Cx = (Ed.Cx + 0.5) * C + Dx[Ed.Dir] * 0.5 * C + (Dx[Ed.Dir] == 0 ? Along : 0.0);
		const double Cy = (Ed.Cy + 0.5) * C + Dy[Ed.Dir] * 0.5 * C + (Dy[Ed.Dir] == 0 ? Along : 0.0);
		if (FVector::DistSquared(FVector(Cx, Cy, Ed.Top), Eye) > FMath::Square(1400.0)) continue;
		FBit B;
		B.Pos = FVector(Cx, Cy, Ed.Top - 2.0f);
		B.Vel = FVector(Dx[Ed.Dir] * 15.0f, Dy[Ed.Dir] * 15.0f, 0.0f);
		B.StopZ = Ed.Top - Ed.Fall;
		B.Life = 3.0f;
		B.Size0 = B.Size1 = FMath::FRandRange(0.3f, 0.5f);
		B.Alpha = FMath::FRandRange(0.35f, 0.6f);
		B.Seed = FMath::FRand();
		B.Soft = 2.0f;
		B.bStreak = true;
		Bits.Add(B);
	}
	DripDebt = FMath::Min(DripDebt, 8.0);
}

void ADIWeatherFx::SimulateBits(float Dt)
{
	for (int32 I = Bits.Num() - 1; I >= 0; --I)
	{
		FBit& B = Bits[I];
		B.Age += Dt;
		B.Vel.Z -= B.Gravity * Dt;
		B.Pos += B.Vel * Dt;
		if (B.bStreak && B.Pos.Z <= B.StopZ)
		{
			// A drip lands: a splash where it hits.
			const FVector At(B.Pos.X, B.Pos.Y, B.StopZ);
			Bits.RemoveAtSwap(I);
			Splash(At, 0.8f);
			continue;
		}
		if (B.Age >= B.Life) Bits.RemoveAtSwap(I);
	}
}

void ADIWeatherFx::DrawBits()
{
	if (!Puffs) return;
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
		float Size = FMath::Lerp(B.Size0, B.Size1, F);
		// A droplet smaller than about a pixel is drawn a pixel wide and fainter, so it doesn't flicker.
		float Fade = 1.0f;
		const float Least = (float)FVector::Dist(Eye, B.Pos) * PxAngle * 1.5f;
		if (Size < Least)
		{
			Fade = FMath::Max(Size / Least, 0.1f);
			Size = Least;
		}
		FVector Along;
		float Length = Size;
		if (B.bStreak)
		{
			// A drip: a streak along its fall, as long as it moves in about a 60th of a second.
			const FVector V = B.Vel - EyeVel;
			Along = V - ToEye * FVector::DotProduct(V, ToEye);
			const float Moving = (float)Along.Size();
			Along = Moving > 1.0f ? Along / Moving : FVector::UpVector;
			Length = FMath::Clamp(Moving * 0.0167f, Size * 2.0f, 15.0f);
		}
		else
		{
			FVector U, V;
			ToEye.FindBestAxisVectors(U, V);
			const float Turn = B.Seed * 6.283f;
			Along = U * FMath::Cos(Turn) + V * FMath::Sin(Turn);
		}
		const FMatrix M = FRotationMatrix::MakeFromZX(ToEye, Along);
		Xfs[Slot] = FTransform(M.ToQuat(), B.Pos, FVector(Length / 100.0f, Size / 100.0f, 1.0f));
		Data[0] = DWX::Rain.R;
		Data[1] = DWX::Rain.G;
		Data[2] = DWX::Rain.B;
		Data[3] = FMath::Clamp(B.Alpha * Fade * (B.bStreak ? 1.0f : 1.0f - FMath::Square(F)), 0.0f, 1.0f);
		Data[4] = B.Soft;
		Data[5] = B.Seed;
		Puffs->SetCustomData(Slot, Data, false);
	}
	Puffs->BatchUpdateInstancesTransforms(0, Xfs, true, false, true);
	Puffs->MarkRenderStateDirty();
	PuffsDrawn = Order.Num();
}
