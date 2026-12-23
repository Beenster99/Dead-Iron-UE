#include "Map/DIFoliageCover.h"
#include "Bike/DIRideTiming.h"
#include "Map/DIMaps.h"

#include "Async/Async.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

#include <algorithm>
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Map/DIEstate.h"
#include "Materials/MaterialInterface.h"
#include "RHI.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sim/Foliage/GroundCover.h"
#include "Sim/Map/EstateGround.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIFoliageCover, Log, All);

static TAutoConsoleVariable<float> CVarFoliageDensity(
	TEXT("di.FoliageDensity"), 1.0f,
	TEXT("Share of the ground plants kept (0..1), times the actor's Density. Takes effect as squares are rebuilt."));
static TAutoConsoleVariable<float> CVarFoliageCull(
	TEXT("di.FoliageCull"), 1.0f,
	TEXT("Multiplies every ground plant's draw distance (0.7 draws them 30% less far); Settings > Graphics > Draw distance sets it. Live."));

namespace
{
constexpr int32 NumBands = 6;   // a species thins out evenly over these, Cull .. Cull x CullSpread
constexpr int32 MaxVariants = 6;   // scanned variants of one species drawn (FDICoverSpecies::ScannedMore)
}

ADIFoliageCover::ADIFoliageCover()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	bReplicates = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	RootComponent = Root;
}

void ADIFoliageCover::BeginPlay()
{
	Super::BeginPlay();
	InFlight = MakeShared<int32, ESPMode::ThreadSafe>(0);
	KeepDensity = Density * CVarFoliageDensity.GetValueOnGameThread();
	float Cmd = 1.0f;
	if (FParse::Value(FCommandLine::Get(), TEXT("DIFoliage="), Cmd)) KeepDensity *= Cmd;
	KeepDensity = FMath::Clamp(KeepDensity, 0.0f, 1.0f);
	CullMul = FMath::Clamp(CullScale * CVarFoliageCull.GetValueOnGameThread(), 0.1f, 4.0f);
	bOff = GetNetMode() == NM_DedicatedServer || KeepDensity <= 0.0f;
	if (bOff) return;
	// "Foliage": in the current map's pack (Docs/Map.md "Map packs"); "Data/...": project-relative, as before.
	const FString Dir = FoliageDir.StartsWith(TEXT("Data/")) ? FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), FoliageDir)) : FDIMaps::DataFile(this, FoliageDir);
	TWeakObjectPtr<ADIFoliageCover> Self(this);
	const double T0 = FPlatformTime::Seconds();
	Async(EAsyncExecution::ThreadPool, [Self, Dir, T0]()
	{
		TSharedPtr<DeadIronSim::FGroundCover> C = MakeShared<DeadIronSim::FGroundCover>();
		std::string Err;
		if (!C->Load(TCHAR_TO_UTF8(*Dir), &Err))
		{
			UE_LOG(LogDIFoliageCover, Warning, TEXT("[DeadIron] no ground plants: %s (python Tools/map/make_foliage.py)"), UTF8_TO_TCHAR(Err.c_str()));
			return;
		}
		const double Secs = FPlatformTime::Seconds() - T0;
		AsyncTask(ENamedThreads::GameThread, [Self, C, Secs]()
		{
			if (ADIFoliageCover* A = Self.Get()) A->Loaded(C, Secs);
		});
	});
}

void ADIFoliageCover::Loaded(TSharedPtr<DeadIronSim::FGroundCover> InCover, double Seconds)
{
	Cover = InCover;
	LayerReachM.Reset();
	for (const DeadIronSim::FCoverLayer& L : Cover->Layers) LayerReachM.Add(float(L.Reach) * CullMul);
	if (Species.Num() != int32(Cover->Species.size()))
		{ UE_LOG(LogDIFoliageCover, Warning, TEXT("[DeadIron] foliage.json lists %d species, the actor has %d meshes: run Tools/map/ue_foliage.py again"),
			int32(Cover->Species.size()), Species.Num()); }
	UE_LOG(LogDIFoliageCover, Log, TEXT("[DeadIron] ground plants: %d layers, %d species, %d communities, loaded in %.2f s (density %.2f, cull x%.2f)"),
		int32(Cover->Layers.size()), int32(Cover->Species.size()), int32(Cover->Communities.size()), Seconds, KeepDensity, CullMul);
}

void ADIFoliageCover::EndPlay(const EEndPlayReason::Type Reason)
{
	for (auto& KV : Cells) Drop(KV.Value);
	Cells.Reset();
	ReleaseSpare();
	{
		FScopeLock Lock(&DoneLock);
		Done.Reset();
	}
	// (Workers still running hold their own reference to the cover and drop their result.)
	Cover.Reset();
	Super::EndPlay(Reason);
}

bool ADIFoliageCover::ViewPoint(FVector& Out) const
{
	UWorld* World = GetWorld();
	if (!World) return false;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (PC && PC->IsLocalController() && PC->PlayerCameraManager)
		{
			Out = PC->PlayerCameraManager->GetCameraLocation();
			return true;
		}
	}
	return false;
}

int32 ADIFoliageCover::LayersFor(float DistM) const
{
	int32 Bits = 0;
	for (int32 L = 0; L < LayerReachM.Num() && L < 31; ++L)
		if (DistM <= LayerReachM[L]) Bits |= 1 << L;
	return Bits;
}

bool ADIFoliageCover::ScannedOn()
{
	// (di.ScannedPlants lives with the trees, Map/DIFoliage.cpp.)
	static IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("di.ScannedPlants"));
	return !V || V->GetInt() != 0;
}

void ADIFoliageCover::Tick(float DeltaSeconds)
{
	DIRideTiming::FMeasure Measure(DIRideTiming::Current.Cover);
	Super::Tick(DeltaSeconds);
	if (bOff || !Cover) return;
	// Settings > Graphics > Draw distance (di.FoliageCull) changed: the reaches again, and every built
	// square dropped so it comes back with the new cull distances (nearest first, as on arrival).
	const float Mul = FMath::Clamp(CullScale * CVarFoliageCull.GetValueOnGameThread(), 0.1f, 4.0f);
	const bool bScan = ScannedOn();
	if (bScan != bScannedShown || !FMath::IsNearlyEqual(Mul, CullMul, 0.01f))
	{
		bScannedShown = bScan;
		CullMul = Mul;
		LayerReachM.Reset();
		for (const DeadIronSim::FCoverLayer& L : Cover->Layers) LayerReachM.Add(float(L.Reach) * CullMul);
		// Workers only hold plant data. Discard their results if a settings change
		// invalidated a partially populated cell, then request its new layers.
		for (auto It = Cells.CreateIterator(); It; ++It)
		{
			Drop(It.Value());
			if (It.Value().bPending) It.Value().bDiscardPending = true;
			else It.RemoveCurrent();
		}
		ReleaseSpare();
	}
	Update();
}

namespace
{
// Whether a plant's patch reaches into one of the worn ways' wheel tracks (pressed over 1.2 cm): asked at its root and
// on two rings round it, 8 points half way and 16 at 0.85 of its model's half width (`Reach`, m at scale 1), a third
// of a metre apart on the widest grass carpet, so a narrow rut can't slip between them. Nothing grows in the tracks
// (the traffic keeps them bare, and their puddles showed grass standing through the water, 19 Dec). Thread safe.
bool InWheelTrack(const DeadIronSim::FEstateGround& Ground, const DeadIronSim::FPlant& P, double Reach)
{
	auto Pressed = [&Ground](double X, double Z) { return Ground.Worn.Change(X, Z, 0) < -0.012; };
	if (Pressed(P.X, P.Z)) return true;
	const double Rad = Reach * P.Scale * 0.85;
	for (int32 K = 0; K < 24; ++K)
	{
		const bool bOuter = K >= 8;
		const double A = bOuter ? (K - 8) * UE_DOUBLE_PI / 8.0 : K * UE_DOUBLE_PI / 4.0 + UE_DOUBLE_PI / 8.0;
		const double D = bOuter ? Rad : Rad * 0.5;
		if (Pressed(P.X + D * FMath::Cos(A), P.Z + D * FMath::Sin(A))) return true;
	}
	return false;
}
} // namespace

void ADIFoliageCover::Update()
{
	// Finished squares first: a few a frame.
	TArray<TSharedPtr<FResult, ESPMode::ThreadSafe>> Ready;
	{
		FScopeLock Lock(&DoneLock);
		const int32 N = FMath::Min(Done.Num(), MaxInFlight);
		for (int32 K = 0; K < N; ++K) Ready.Add(Done[K]);
		Done.RemoveAt(0, N);
	}
	for (auto& R : Ready) Build(*R);

	FVector View;
	if (!ViewPoint(View)) return;
	const double Vx = View.X / 100.0, Vz = View.Y / 100.0;   // the sim's x east, z south
	float MaxReach = 0.0f;
	for (float R : LayerReachM) MaxReach = FMath::Max(MaxReach, R);
	const double Cell = CellSize;
	// Drop squares beyond every reach (with a margin, so walking to and fro doesn't rebuild them).
	for (auto It = Cells.CreateIterator(); It; ++It)
	{
		const FIntPoint K = It.Key();
		const double Cx = FMath::Clamp(Vx, K.X * Cell, (K.X + 1) * Cell), Cz = FMath::Clamp(Vz, K.Y * Cell, (K.Y + 1) * Cell);
		const float D = float(FMath::Sqrt((Cx - Vx) * (Cx - Vx) + (Cz - Vz) * (Cz - Vz)));
		if (D > MaxReach + Cell * 0.5 && !It.Value().bPending)
		{
			Drop(It.Value());
			It.RemoveCurrent();
		}
	}
	// Squares wanting more layers than they hold, nearest first.
	struct FWant { FIntPoint Key; int32 Layers; float D; };
	TArray<FWant, TInlineAllocator<256>> Want;
	const int32 R0x = FMath::FloorToInt32((Vx - MaxReach) / Cell), R1x = FMath::FloorToInt32((Vx + MaxReach) / Cell);
	const int32 R0z = FMath::FloorToInt32((Vz - MaxReach) / Cell), R1z = FMath::FloorToInt32((Vz + MaxReach) / Cell);
	for (int32 Z = R0z; Z <= R1z; ++Z)
		for (int32 X = R0x; X <= R1x; ++X)
		{
			const double Cx = FMath::Clamp(Vx, X * Cell, (X + 1) * Cell), Cz = FMath::Clamp(Vz, Z * Cell, (Z + 1) * Cell);
			const float D = float(FMath::Sqrt((Cx - Vx) * (Cx - Vx) + (Cz - Vz) * (Cz - Vz)));
			const int32 Need = LayersFor(D);
			if (!Need) continue;
			const FCell* C = Cells.Find(FIntPoint(X, Z));
			if (C && (C->bPending || (C->Layers & Need) == Need)) continue;
			Want.Add({FIntPoint(X, Z), Need & ~(C ? C->Layers : 0), D});
		}
	Want.Sort([](const FWant& A, const FWant& B) { return A.D < B.D; });
	// For keeping plants out of the worn ways' wheel tracks (InWheelTrack, on the worker): the ground, and each
	// species' half width on it (m, its model's bounds at the frame's scale).
	const ADIEstate* Estate = Want.Num() ? ADIEstate::Find(this) : nullptr;
	// (Shared: a worker holds it while it scatters, whatever happens to the estate meanwhile.)
	TSharedPtr<const DeadIronSim::FEstateGround> Ground;
	if (Estate) Ground = Estate->GroundShared();
	if (!Ground) return;
	TArray<double> Reach;
	if (!Ground->Worn.Empty())
	{
		Reach.Init(0.25, int32(Cover->Species.size()));
		for (int32 Si = 0; Si < Reach.Num() && Si < Species.Num(); ++Si)
		{
			// (The widest it may be drawn: the game's own model or any scanned one, at its own fit; scanned tufts are
			// wider than the models they stand in for, 19 Dec.)
			double Most = 0.0;
			auto Half = [](const UStaticMesh* M) { const FVector E = M->GetBounds().BoxExtent; return FMath::Max(E.X, E.Y) / 100.0; };
			if (const UStaticMesh* M = Species[Si].Mesh) Most = Half(M) * FrameScale;
			for (int32 V = 0; V < Species[Si].NumScanned(); ++V)
				if (const UStaticMesh* M = Species[Si].ScannedAt(V)) Most = FMath::Max(Most, Half(M) * Species[Si].FitAt(V));
			if (Most > 0.0) Reach[Si] = FMath::Clamp(Most, 0.05, 1.5);
		}
	}
	for (const FWant& W : Want)
	{
		if (*InFlight >= MaxInFlight) break;
		FCell& C = Cells.FindOrAdd(W.Key);
		C.bPending = true;
		++(*InFlight);
		TSharedPtr<DeadIronSim::FGroundCover> Cv = Cover;
		TSharedPtr<int32, ESPMode::ThreadSafe> Flight = InFlight;
		TWeakObjectPtr<ADIFoliageCover> Self(this);
		const double X0 = W.Key.X * Cell, Z0 = W.Key.Y * Cell;
		const float Keep = KeepDensity;
		const int32 WantLayers = W.Layers;
		const FIntPoint Key = W.Key;
		Async(EAsyncExecution::ThreadPool, [Cv, Flight, Self, X0, Z0, Cell, Keep, WantLayers, Key, Ground, Reach]()
		{
			TSharedPtr<FResult, ESPMode::ThreadSafe> R = MakeShared<FResult, ESPMode::ThreadSafe>();
			R->Key = Key;
			R->Layers = WantLayers;
			std::vector<DeadIronSim::FPlant> Out;
			for (int32 L = 0; L < int32(Cv->Layers.size()); ++L)
				if (WantLayers & (1 << L)) Cv->Scatter(L, X0, Z0, Cell, nullptr, Keep, Out);
			if (Reach.Num() && Ground->Worn.AnyIn(X0 - 1.5, Z0 - 1.5, X0 + Cell + 1.5, Z0 + Cell + 1.5)) // (a patch reaches past its square)
				Out.erase(std::remove_if(Out.begin(), Out.end(), [&Ground, &Reach](const DeadIronSim::FPlant& P) {
					return InWheelTrack(*Ground, P, Reach.IsValidIndex(P.Species) ? Reach[P.Species] : 0.25);
				}), Out.end());
			// Ground and cover are held by the worker. SurveyHeight only reads the immutable survey.
			const auto Height = [&Ground](double X, double Z) { return Ground->SurveyHeight(X, Z); };
			for (auto& P : Out)
				if (P.Species < Cv->Species.size()) Cv->Settle(P, Height);
			R->Plants.Append(Out.data(), int32(Out.size()));
			AsyncTask(ENamedThreads::GameThread, [Self, R, Flight]()
			{
				--(*Flight);
				if (ADIFoliageCover* A = Self.Get())
				{
					FScopeLock Lock(&A->DoneLock);
					A->Done.Add(R);
				}
			});
		});
	}
	const double Now = FPlatformTime::Seconds();
	if (Now - LastLog > 30.0)
	{
		LastLog = Now;
		UE_LOG(LogDIFoliageCover, Verbose, TEXT("[DeadIron] ground plants: %d in %d components, %d squares, %d spare"), Plants, Parts, Cells.Num(), AllComps.Num() - Parts);
	}
}

void ADIFoliageCover::ReleaseSpare()
{
	for (auto& Group : Spare)
		for (auto* P : Group.Value)
		{
			AllComps.Remove(P);
			P->DestroyComponent();
		}
	Spare.Reset();
}

void ADIFoliageCover::Drop(FCell& C)
{
	for (auto& Entry : C.Comps)
	{
		Entry.Value->ClearInstances();
		Spare.FindOrAdd(Entry.Key).Add(Entry.Value);
	}
	Parts -= C.Comps.Num();
	Plants -= C.NumPlants;
	C.Comps.Reset();
	C.NumPlants = 0;
	C.Layers = 0;
}

void ADIFoliageCover::Build(FResult& R)
{
	FCell* C = Cells.Find(R.Key);
	if (!C || !Cover) return;
	C->bPending = false;
	if (C->bDiscardPending)
	{
		Cells.Remove(R.Key);
		return;
	}
	// Keep earlier layers intact. Each scatter job contains only missing layers.
	C->Layers |= R.Layers;
	const DeadIronSim::FGroundCover& Cv = *Cover;
	// Per species and distance band.
	const int32 NS = int32(Cv.Species.size());
	// Scanned plants (di.ScannedPlants, Settings > Graphics) where the species has one.
	const bool bScanOn = ScannedOn();
	auto Scan = [this, bScanOn](int32 Si) { return bScanOn && Species.IsValidIndex(Si) && Species[Si].Scanned; };
	// Per species, band and scanned variant (a species with no scan, or scans off, has variant 0 only).
	TArray<TArray<FTransform>> Xf;
	Xf.SetNum(NS * NumBands * MaxVariants);
	for (DeadIronSim::FPlant& P : R.Plants)
	{
		if (P.Species >= NS) continue;
		const DeadIronSim::FCoverSpecies& S = Cv.Species[P.Species];
		const int32 Band = S.CullSpread > 1.01 ? FMath::Clamp(int32(P.Band * NumBands), 0, NumBands - 1) : 0;
		const bool bScan = Scan(P.Species);
		// Which variant: a stable hash of where it stands (every machine picks the same).
		int32 Var = 0;
		if (bScan)
		{
			const int32 NV = FMath::Min(Species[P.Species].NumScanned(), MaxVariants);
			const uint32 H = HashCombineFast(GetTypeHash(int32(FMath::FloorToInt(P.X * 7.0f))), GetTypeHash(int32(FMath::FloorToInt(P.Z * 7.0f))) * 2654435761u);
			Var = NV > 1 ? int32(H % uint32(NV)) : 0;
		}
		FQuat Rot(FVector::UpVector, FMath::DegreesToRadians((bScan ? 0.0f : FrameYaw) + P.Yaw));
		if (P.Nx != 0.0f || P.Nz != 0.0f)
		{
			// The ground's normal in Unreal's frame: sim (x, y, z) is Unreal (x, z, y).
			const FVector N(P.Nx, P.Nz, FMath::Sqrt(FMath::Max(0.0f, 1.0f - P.Nx * P.Nx - P.Nz * P.Nz)));
			Rot = FQuat::FindBetweenNormals(FVector::UpVector, N.GetSafeNormal()) * Rot;
		}
		const float Sc = P.Scale * (bScan ? Species[P.Species].FitAt(Var) : FrameScale);
		Xf[(P.Species * NumBands + Band) * MaxVariants + Var].Add(FTransform(Rot, FVector(P.X * 100.0, P.Z * 100.0, P.Y * 100.0), FVector(Sc, Sc * (bScan ? 1.0f : FrameMirror), Sc)));
	}
	for (int32 V = 0; V < Xf.Num(); ++V)
	{
		if (!Xf[V].Num()) continue;
		const int32 Si = V / (NumBands * MaxVariants), Band = (V / MaxVariants) % NumBands, Var = V % MaxVariants;
		if (!Species.IsValidIndex(Si) || !Species[Si].Mesh) continue;
		const DeadIronSim::FCoverSpecies& S = Cv.Species[Si];
		const float Spread = float(S.CullSpread);
		// Each band ends a step further out, so a species thins out evenly to nothing at Cull x CullSpread
		// (15 Dec: three bands, half the plants at the first, drew a ring the person could see at 150%).
		const float BandCull = 1.0f + (Spread - 1.0f) * float(Band + 1) / float(NumBands);
		const float Cull = float(S.Cull) * 100.0f * CullMul * BandCull;
		UInstancedStaticMeshComponent* Ism;
		auto& Free = Spare.FindOrAdd(V);
		if (!Free.IsEmpty())
		{
			Ism = Free.Pop(EAllowShrinking::No);
		}
		else
		{
			Ism = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
			Ism->SetMobility(EComponentMobility::Static);
			Ism->SetupAttachment(RootComponent);
			if (Scan(Si) && Species[Si].ScannedAt(Var)) Ism->SetStaticMesh(Species[Si].ScannedAt(Var));   // (its own materials)
			else
			{
				Ism->SetStaticMesh(Species[Si].Mesh);
				if (Species[Si].Material) Ism->SetMaterial(0, Species[Si].Material);
			}
			Ism->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Ism->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
			Ism->SetCanEverAffectNavigation(false);
			Ism->SetGenerateOverlapEvents(false);
			Ism->SetCastShadow(S.bShadow);
			Ism->bCastContactShadow = S.bShadow;
			Ism->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;
			Ism->bReceivesDecals = false;
			Ism->bAffectDistanceFieldLighting = false;
			Ism->bAffectDynamicIndirectLighting = false;
			Ism->bVisibleInRayTracing = false;
			Ism->WorldPositionOffsetDisableDistance = WpoDisableDistance;
			Ism->SetCullDistances(int32(Cull * 0.85f), int32(Cull));
			Ism->LDMaxDrawDistance = Cull * 1.05f;
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
			// Offscreen cost attribution only. Keep the same scatter, transforms and streaming.
			static const bool bAudit = FParse::Param(FCommandLine::Get(), TEXT("DIKTMTrace")) &&
				FParse::Param(FCommandLine::Get(), TEXT("RenderOffScreen")) &&
				FParse::Param(FCommandLine::Get(), TEXT("DICoverAudit"));
			if (bAudit)
			{
				const bool bSkipDraw = FParse::Param(FCommandLine::Get(), TEXT("DICoverSkipDraw"));
				const bool bSkipShadow = FParse::Param(FCommandLine::Get(), TEXT("DICoverSkipShadow"));
				if (bSkipDraw || bSkipShadow) Ism->SetCastShadow(false);
				if (bSkipDraw) Ism->SetVisibility(false);
				static TSet<int32> Logged;
				if (!Logged.Contains(V))
				{
					Logged.Add(V);
					const UStaticMesh* Mesh = Ism->GetStaticMesh();
					const bool bNanite = Mesh && Mesh->HasValidNaniteData();
					for (int32 Slot = 0; Slot < Ism->GetNumMaterials(); ++Slot)
					{
						auto* Mat = Ism->GetMaterial(Slot);
						if (!Mat) continue;
						if (bNanite)
							if (auto* Override = Mat->GetNaniteOverride()) Mat = Override;
						UE_LOG(LogDIFoliageCover, Display, TEXT("CoverAudit %d %d %d %d %d %d %d %d %d %d %s %s %s"),
							V, Slot, int32(Cull), WpoDisableDistance, int32(bNanite), int32(Ism->IsVisible()),
							int32(Ism->CastShadow), int32(Mat->IsMasked()), int32(Mat->IsTwoSided()),
							int32(Mat->IsUsingWorldPositionOffset_Concurrent(GMaxRHIShaderPlatform)),
							UTF8_TO_TCHAR(S.Name.c_str()), *GetNameSafe(Mesh), *Mat->GetPathName());
					}
				}
			}
#endif
			Ism->RegisterComponent();
			AllComps.Add(Ism);
		}
		Ism->AddInstances(Xf[V], false, true);
		C->Comps.Emplace(V, Ism);
		++Parts;
		Plants += Xf[V].Num();
		C->NumPlants += Xf[V].Num();
	}

}
