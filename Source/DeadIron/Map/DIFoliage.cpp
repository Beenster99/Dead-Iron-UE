#include "Map/DIFoliage.h"
#include "Bike/DIRideTiming.h"
#include "Map/DIMaps.h"

#include "Async/Async.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Map/DIEstate.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sim/Foliage/EstateTrees.h"
#include "Sim/Map/EstateGround.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIFoliage, Log, All);

static TAutoConsoleVariable<float> CVarTreeNear(
	TEXT("di.TreeNear"), -1.0f,
	TEXT("cm: chunks of trees nearer the camera than this draw the full models (-1: the actor's NearDistance)."));
static TAutoConsoleVariable<float> CVarTreeTraced(
	TEXT("di.TreeTraced"), 25000.0f,
	TEXT("cm (Q2): chunks of trees nearer the camera than this are in the ray tracer's scene (Lumen's reflections and bounce light, ")
	TEXT("the lamps' MegaLights shadows): a wet track mirrors the trees beside it, a wood darkens what's under it. 0: none."));
static TAutoConsoleVariable<float> CVarTreeNearScale(
	TEXT("di.TreeNearScale"), 1.0f,
	TEXT("Times the full models' distance (Settings > Graphics > Draw distance sets it). Live."));
static TAutoConsoleVariable<int32> CVarScannedPlants(
	TEXT("di.ScannedPlants"), 1,
	TEXT("1: photo-scanned trees and ground plants where the map has them (Megaplants); 0: the game's own models. Live."));
static TAutoConsoleVariable<int32> CVarScannedFar(
	TEXT("di.ScannedFar"), 1,
	TEXT("1: a scanned tree with no far model of its own draws its scan (Nanite) in the far chunks too; 0: the game's own far ")
	TEXT("model there (lighter: leaf masses of a few hundred triangles). Live."));
static TAutoConsoleVariable<float> CVarTreeFarKeep(
	TEXT("di.TreeFarKeep"), -1.0f,
	TEXT("Share of the far chunks' trees drawn, 0..1 (-1: the actor's FarKeep). Takes effect as chunks are rebuilt."));

namespace
{
// A stable 0..1 per tree, so a lower FarKeep keeps a subset of the same trees.
float Hash01(uint32 X)
{
	X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16;
	return (X & 0xFFFFFF) / float(0x1000000);
}
constexpr float ChunkHysteresis = 20000.0f;   // cm: a chunk changes look only this far past the line
} // namespace

ADIFoliage::ADIFoliage()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	bReplicates = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	RootComponent = Root;
}

ADIFoliage* ADIFoliage::Find(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	ADIFoliage* Any = nullptr;
	for (TActorIterator<ADIFoliage> It(World); It; ++It)
	{
		if (It->bIsTrees) return *It;
		if (!Any) Any = *It;
	}
	return Any;
}

void ADIFoliage::BeginPlay()
{
	Super::BeginPlay();
	int32 Cmd = 1;
	bDraw = GetNetMode() != NM_DedicatedServer && !(FParse::Value(FCommandLine::Get(), TEXT("DITrees="), Cmd) && Cmd == 0);
	// "Trees": in the current map's pack (Docs/Map.md "Map packs"); "Data/...": project-relative, as before.
	const FString Dir = TreesDir.StartsWith(TEXT("Data/")) ? FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TreesDir)) : FDIMaps::DataFile(this, TreesDir);
	TWeakObjectPtr<ADIFoliage> Self(this);
	const double T0 = FPlatformTime::Seconds();
	Async(EAsyncExecution::ThreadPool, [Self, Dir, T0]()
	{
		TSharedPtr<DeadIronSim::FEstateTrees> T = MakeShared<DeadIronSim::FEstateTrees>();
		std::string Err;
		if (!T->Load(TCHAR_TO_UTF8(*Dir), &Err))
		{
			UE_LOG(LogDIFoliage, Warning, TEXT("[DeadIron] no trees: %s (python Tools/map/make_trees.py)"), UTF8_TO_TCHAR(Err.c_str()));
			return;
		}
		const double Secs = FPlatformTime::Seconds() - T0;
		AsyncTask(ENamedThreads::GameThread, [Self, T, Secs]()
		{
			if (ADIFoliage* A = Self.Get()) A->Loaded(T, Secs);
		});
	});
}

void ADIFoliage::Loaded(TSharedPtr<DeadIronSim::FEstateTrees> InTrees, double Seconds)
{
	TreesPtr = InTrees;
	Chunks.SetNum(TreesPtr->ChunksX * TreesPtr->ChunksZ);
	UE_LOG(LogDIFoliage, Log, TEXT("[DeadIron] trees: %d (%d solid), %d models, loaded in %.2f s%s"),
		int32(TreesPtr->Trees.size()), int32(TreesPtr->NumSolid()), int32(TreesPtr->Models.size()), Seconds,
		bDraw ? TEXT("") : TEXT(" (not drawn)"));
	if (Models.Num() != int32(TreesPtr->Models.size()))
		{ UE_LOG(LogDIFoliage, Warning, TEXT("[DeadIron] trees.json lists %d models, the actor has %d meshes: run Tools/map/ue_foliage.py again"),
			int32(TreesPtr->Models.size()), Models.Num()); }
	{
		// (Which set draws, in every log: the person asked why the tests showed the game's own trees, 21 Dec.)
		int32 NScan = 0, NFar = 0;
		TArray<FString> Own;
		for (int32 M = 0; M < Models.Num(); ++M)
		{
			const bool bScan = ScannedModels.IsValidIndex(M) && ScannedModels[M].Near;
			NScan += bScan ? 1 : 0;
			NFar += bScan && ScannedModels[M].Far ? 1 : 0;
			if (!bScan) Own.Add(Models[M].Name.ToString());
		}
		UE_LOG(LogDIFoliage, Log, TEXT("[DeadIron] trees: %s models; %d of %d have a scan (%d with a far one); the game's own: %s"),
			CVarScannedPlants.GetValueOnGameThread() != 0 ? TEXT("scanned") : TEXT("the game's own (di.ScannedPlants 0)"),
			NScan, Models.Num(), NFar, Own.Num() ? *FString::Join(Own, TEXT(", ")) : TEXT("none"));
	}
	HookObstacles();
	UpdateClock = 1.0f;
}

void ADIFoliage::HookObstacles()
{
	if (bObstaclesHooked || !TreesPtr) return;
	ADIEstate* Estate = ADIEstate::Find(this);
	DeadIronSim::FEstateGround* Ground = Estate ? Estate->MutableGround() : nullptr;
	if (!Ground) return;   // (the estate loads its ground in its BeginPlay: try again next tick)
	Ground->AddObstacleSource(TreesPtr.Get());
	// (Rocks and dead wood: what a wheel climbs, Docs/RocksAndDeadWood.md.)
	if (TreesPtr->NumRide()) Ground->AddClutterSource(TreesPtr.Get());
	bObstaclesHooked = true;
	UE_LOG(LogDIFoliage, Log, TEXT("[DeadIron] trees: %d solid trunks handed to the trucks"), int32(TreesPtr->NumSolid()));
}

void ADIFoliage::EndPlay(const EEndPlayReason::Type Reason)
{
	if (bObstaclesHooked && TreesPtr)
		if (ADIEstate* Estate = ADIEstate::Find(this))
			if (DeadIronSim::FEstateGround* Ground = Estate->MutableGround())
			{
				Ground->RemoveObstacleSource(TreesPtr.Get());
				Ground->RemoveClutterSource(TreesPtr.Get());
			}
	bObstaclesHooked = false;
	for (FChunk& C : Chunks) ClearChunk(C);
	Chunks.Reset();
	TreesPtr.Reset();
	Super::EndPlay(Reason);
}

void ADIFoliage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!TreesPtr) return;
	if (!bObstaclesHooked) HookObstacles();
	// Spread distant collision creation over frames. Nearby chunks are completed
	// synchronously in Update, including after a teleport or a new pawn joining.
	int32 Budget = 96;
	for (FChunk& Chunk : Chunks)
	{
		if (Chunk.PendingBodies.IsEmpty()) continue;
		Budget -= AppendBodies(Chunk, Budget);
		if (!Budget) break;
	}
	UpdateClock += DeltaSeconds;
	if (UpdateClock < 0.25f) return;
	UpdateClock = 0.0f;
	Update();
}

bool ADIFoliage::ViewPoint(FVector& Out) const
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

void ADIFoliage::Update()
{
	const DeadIronSim::FEstateTrees& T = *TreesPtr;
	const float Size = float(T.ChunkSize * 100.0);
	// The season: broadleaves bare while half their leaves are down.
	bool bDown = false;
	if (Weather) bDown = UKismetMaterialLibrary::GetScalarParameterValue(this, Weather, TEXT("LeafDrop")) > 0.5f;
	const bool bSeasonChanged = bDown != bLeavesDown;
	bLeavesDown = bDown;
	// Scanned trees or the game's own changed (Settings > Graphics): every built chunk again, nearest first.
	const int32 Scanned = (CVarScannedPlants.GetValueOnGameThread() != 0 ? 1 : 0) + (CVarScannedFar.GetValueOnGameThread() != 0 ? 2 : 0);
	if (ScannedShown >= 0 && Scanned != ScannedShown)
	{
		UE_LOG(LogDIFoliage, Log, TEXT("[DeadIron] trees: %s models%s"), (Scanned & 1) ? TEXT("scanned") : TEXT("the game's own"),
			(Scanned & 1) ? ((Scanned & 2) ? TEXT(", far too") : TEXT(", near only")) : TEXT(""));
		for (int32 J = 0; J < T.ChunksZ; ++J)
			for (int32 I = 0; I < T.ChunksX; ++I)
				if (Chunks[J * T.ChunksX + I].Look != EChunkLook::None) BuildChunk(I, J, EChunkLook::None);
	}
	ScannedShown = Scanned;

	FVector View = FVector::ZeroVector;
	const bool bView = bDraw && ViewPoint(View);
	const float NearCvar = CVarTreeNear.GetValueOnGameThread();
	const float Near = (NearCvar >= 0.0f ? NearCvar : NearDistance) * FMath::Clamp(CVarTreeNearScale.GetValueOnGameThread(), 0.25f, 2.0f);
	// The pawns, for the colliders (every pawn this machine knows: on the host, everyone's).
	TArray<FVector, TInlineAllocator<16>> Pawns;
	if (CollisionReach > 0.0f && TrunkCollider)
		for (TActorIterator<APawn> It(GetWorld()); It; ++It) Pawns.Add(It->GetActorLocation());

	int32 Rebuilt = 0;
	struct FWant { int32 I, J; EChunkLook Look; float D; };
	TArray<FWant, TInlineAllocator<128>> Want;
	for (int32 J = 0; J < T.ChunksZ; ++J)
		for (int32 I = 0; I < T.ChunksX; ++I)
		{
			FChunk& C = Chunks[J * T.ChunksX + I];
			const FBox2D Box(FVector2D((T.X0 + I * T.ChunkSize) * 100.0, (T.Z0 + J * T.ChunkSize) * 100.0),
			                 FVector2D((T.X0 + (I + 1) * T.ChunkSize) * 100.0, (T.Z0 + (J + 1) * T.ChunkSize) * 100.0));
			// Colliders near any pawn.
			if (CollisionReach > 0.0f && TrunkCollider)
			{
				// Start 60 m early, inside the existing 200 m retention margin.
				double DistanceSq = TNumericLimits<double>::Max();
				for (const FVector& P : Pawns)
					DistanceSq = FMath::Min(DistanceSq, Box.ComputeSquaredDistanceToPoint(FVector2D(P.X, P.Y)));
				const bool bRequired = DistanceSq < FMath::Square(double(CollisionReach));
				const bool bNear = DistanceSq < FMath::Square(double(CollisionReach + (C.Colliders ? ChunkHysteresis : 6000.f)));
				if (bNear != (C.Colliders != nullptr)) BuildColliders(I, J, bNear, !bRequired);
				if (bRequired && !C.PendingBodies.IsEmpty()) AppendBodies(C, MAX_int32);
			}
			if (!bView) continue;
			const float D = FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(FVector2D(View.X, View.Y)));
			EChunkLook L;
			if (C.Look == EChunkLook::Far) L = D < Near - ChunkHysteresis ? EChunkLook::Near : EChunkLook::Far;
			else if (C.Look == EChunkLook::None) L = D < Near ? EChunkLook::Near : EChunkLook::Far;
			else L = D > Near + ChunkHysteresis ? EChunkLook::Far : EChunkLook::Near;
			if (L == EChunkLook::Near && bDown) L = EChunkLook::NearBare;
			if (L != C.Look || (bSeasonChanged && L != EChunkLook::Far)) Want.Add({I, J, L, D});
			// (Q2) The near trees in the ray-traced scene (with a little hysteresis), the rest kept out of it.
			const float Traced = CVarTreeTraced.GetValueOnGameThread();
			const bool bTrace = C.Look != EChunkLook::None && C.Look != EChunkLook::Far && Traced > 0.0f && D < Traced + (C.bTraced ? ChunkHysteresis : 0.0f);
			if (bTrace != C.bTraced) SetTraced(C, bTrace);
		}
	// Nearest first, a few a tick (each is up to a few tens of thousands of instances).
	Want.Sort([](const FWant& A, const FWant& B) { return A.D < B.D; });
	for (const FWant& W : Want)
	{
		if (Rebuilt >= 2 && Chunks[W.J * T.ChunksX + W.I].Look != EChunkLook::None) break;
		if (Rebuilt >= 6) break;
		BuildChunk(W.I, W.J, W.Look);
		++Rebuilt;
	}
}

UInstancedStaticMeshComponent* ADIFoliage::NewPart(UStaticMesh* Mesh, bool bShadow)
{
	// Transient: made afresh at every start, never saved into the level.
	UInstancedStaticMeshComponent* Ism = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Ism->SetMobility(EComponentMobility::Static);
	Ism->SetupAttachment(RootComponent);
	Ism->SetStaticMesh(Mesh);
	Ism->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ism->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Ism->SetCanEverAffectNavigation(false);
	Ism->SetGenerateOverlapEvents(false);
	Ism->SetCastShadow(bShadow);
	// Swaying crowns would otherwise redraw their virtual shadow pages every frame.
	Ism->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;
	Ism->bReceivesDecals = false;
	// Two million trees stay out of Lumen's distance fields and the ray tracer's scene.
	Ism->bAffectDistanceFieldLighting = false;
	Ism->bVisibleInRayTracing = false;
	Ism->WorldPositionOffsetDisableDistance = WpoDisableDistance;
	return Ism;
}

void ADIFoliage::SetTraced(FChunk& C, bool bOn)
{
	C.bTraced = bOn;
	for (UInstancedStaticMeshComponent* P : C.Parts)
		if (P)
		{
			P->bVisibleInRayTracing = bOn;
			P->bAffectDistanceFieldLighting = bOn;
			P->MarkRenderStateDirty();
		}
}

void ADIFoliage::ClearChunk(FChunk& C)
{
	for (UInstancedStaticMeshComponent* P : C.Parts)
		if (P)
		{
			AllParts.Remove(P);
			P->DestroyComponent();
		}
	C.Parts.Reset();
	if (C.Colliders)
	{
		AllParts.Remove(C.Colliders);
		C.Colliders->DestroyComponent();
		C.Colliders = nullptr;
		C.PendingBodies.Empty();
		C.NextBody = 0;
	}
	C.Look = EChunkLook::None;
}

void ADIFoliage::BuildChunk(int32 I, int32 J, EChunkLook Look)
{
	DIRideTiming::FMeasure Measure(DIRideTiming::Current.Visual);
	const DeadIronSim::FEstateTrees& T = *TreesPtr;
	FChunk& C = Chunks[J * T.ChunksX + I];
	for (UInstancedStaticMeshComponent* P : C.Parts)
		if (P)
		{
			AllParts.Remove(P);
			P->DestroyComponent();
		}
	C.Parts.Reset();
	C.Look = Look;
	if (Look == EChunkLook::None) return;
	const float KeepCvar = CVarTreeFarKeep.GetValueOnGameThread();
	const float Keep = Look == EChunkLook::Far ? FMath::Clamp(KeepCvar >= 0.0f ? KeepCvar : FarKeep, 0.0f, 1.0f) : 1.0f;
	const auto R = T.Chunk(I, J);
	// (Scanned scree lies on the ground's slope: the estate's ground, when there is one, tilts it.)
	const DeadIronSim::FEstateGround* HugGround = nullptr;
	for (const FDITreeModel& HugModel : ScannedModels)
		if (HugModel.bHug) { if (ADIEstate* HugEstate = ADIEstate::Find(this)) HugGround = HugEstate->MutableGround(); break; }
	// Trees in a chunk are sorted by model: one component per run.
	size_t K = R.Begin;
	while (K < R.End)
	{
		const uint8 Model = T.Trees[K].Model;
		size_t E = K;
		while (E < R.End && T.Trees[E].Model == Model) ++E;
		UStaticMesh* Mesh = nullptr;
		bool bScan = false;   // an Unreal asset (no glb frame), scaled by its Fit
		float Fit = 1.0f, Lift = 0.0f, Turn = 0.0f;
		bool bHug = false;
		if (Models.IsValidIndex(Model))
		{
			const FDITreeModel& M = Models[Model];
			Mesh = M.Near;
			if (Look == EChunkLook::Far && M.Far) Mesh = M.Far;
			if (Look == EChunkLook::NearBare && M.Bare) Mesh = M.Bare;
		}
		if (CVarScannedPlants.GetValueOnGameThread() != 0 && ScannedModels.IsValidIndex(Model) && ScannedModels[Model].Near)
		{
			const FDITreeModel& S = ScannedModels[Model];
			// (A broadleaf scan with no bare winter model leaves the winter to the game's own bare one; an
			// evergreen, which has none of its own, stays scanned.)
			const bool bOwnBare = Models.IsValidIndex(Model) && Models[Model].Bare;
			// (Far: the scan's own far model, else the scan itself (Nanite thins it), unless di.ScannedFar 0. Before 21 Dec
			// every far chunk drew the game's own far model: the person saw "home grown" trees in every test picture.)
			UStaticMesh* Pick = Look == EChunkLook::Far ? (S.Far ? S.Far.Get() : CVarScannedFar.GetValueOnGameThread() != 0 ? S.Near.Get() : nullptr)
				: Look == EChunkLook::NearBare && (S.Bare || bOwnBare) ? S.Bare.Get() : S.Near.Get();
			if (Pick) Mesh = Pick, bScan = true, Fit = S.Fit, Lift = S.Lift, Turn = S.Turn, bHug = S.bHug;
		}
		if (Mesh)
		{
			TArray<FTransform> Xf;
			Xf.Reserve(int32(E - K));
			for (size_t Q = K; Q < E; ++Q)
			{
				if (Keep < 1.0f && Hash01(uint32(Q) * 2654435761u) >= Keep) continue;
				const DeadIronSim::FTree& Tr = T.Trees[Q];
				const float Sc = Tr.ScaleFactor() * (bScan ? Fit : FrameScale);
				const FQuat Rot(FVector::UpVector, FMath::DegreesToRadians((bScan ? Turn : FrameYaw) + float(Tr.YawDegrees())));
				if (bHug && HugGround)
				{
					// (A scanned patch of scree: tilted to the ground's slope over 1 m either way, its middle on
					// the ground and pressed in 3 cm. Sim x east, z south, y up -> Unreal x, y, z.)
					const double Hx = (HugGround->Height(Tr.X + 1.0, Tr.Z) - HugGround->Height(Tr.X - 1.0, Tr.Z)) / 2.0;
					const double Hz = (HugGround->Height(Tr.X, Tr.Z + 1.0) - HugGround->Height(Tr.X, Tr.Z - 1.0)) / 2.0;
					const FVector Slope = FVector(-Hx, -Hz, 1.0).GetSafeNormal();
					const double OnGround = HugGround->Height(Tr.X, Tr.Z) - 0.03;
					Xf.Add(FTransform(FQuat::FindBetweenNormals(FVector::UpVector, Slope) * Rot,
						FVector(Tr.X * 100.0, Tr.Z * 100.0, OnGround * 100.0 + Lift * Sc), FVector(Sc)));
					continue;
				}
				Xf.Add(FTransform(Rot, FVector(Tr.X * 100.0, Tr.Z * 100.0, Tr.Y * 100.0 + Lift * Sc), FVector(Sc, Sc * (bScan ? 1.0f : FrameMirror), Sc)));
			}
			if (Xf.Num())
			{
				UInstancedStaticMeshComponent* Ism = NewPart(Mesh, true);
				Ism->bVisibleInRayTracing = C.bTraced && Look != EChunkLook::Far;   // (Q2: SetTraced)
				Ism->bAffectDistanceFieldLighting = Ism->bVisibleInRayTracing;
				Ism->RegisterComponent();
				Ism->AddInstances(Xf, false, true);
				AddInstanceComponent(Ism);
				C.Parts.Add(Ism);
				AllParts.Add(Ism);
			}
		}
		K = E;
	}
}

int32 ADIFoliage::AppendBodies(FChunk& C, int32 Limit)
{
	DIRideTiming::FMeasure Measure(DIRideTiming::Current.Append);
	const int32 Count = FMath::Min(Limit, C.PendingBodies.Num() - C.NextBody);
	if (Count <= 0 || !C.Colliders) return 0;
	TArray<FTransform> Batch(C.PendingBodies.GetData() + C.NextBody, Count);
	C.Colliders->AddInstances(Batch, false, false, false);
	C.NextBody += Count;
	ensure(C.Colliders->GetInstanceCount() == C.NextBody);
	if (C.NextBody == C.PendingBodies.Num())
	{
		C.PendingBodies.Empty();
		C.NextBody = 0;
	}
	return Count;
}

void ADIFoliage::BuildColliders(int32 I, int32 J, bool bOn, bool bPrepare)
{
	DIRideTiming::FMeasure Measure(bOn ? DIRideTiming::Current.Build : DIRideTiming::Current.Retire);
	const DeadIronSim::FEstateTrees& T = *TreesPtr;
	FChunk& C = Chunks[J * T.ChunksX + I];
	if (C.Colliders)
	{
		AllParts.Remove(C.Colliders);
		C.Colliders->DestroyComponent();
		C.Colliders = nullptr;
		C.PendingBodies.Empty();
		C.NextBody = 0;
	}
	if (!bOn || !TrunkCollider) return;
	const auto R = T.Chunk(I, J);
	TArray<FTransform> Xf;
	for (size_t K = R.Begin; K < R.End; ++K)
	{
		const DeadIronSim::FTree& Tr = T.Trees[K];
		if (!Tr.IsSolid()) continue;
		using EShape = DeadIronSim::FTreeModel::EShape;
		const EShape Shape = T.Models[Tr.Model].Shape;
		if (Shape == EShape::Log || Shape == EShape::Windblow)
		{
			// (Dead wood, Docs/RocksAndDeadWood.md) The trunk: the cylinder laid along the piece's yaw (its axis
			// turned from up to +x, then the yaw), resting on its foot; a windblow's root plate an upright one.
			double Dx, Dz, Half;
			T.Axis(Tr, Dx, Dz, Half);
			const double TR = T.TrunkRadius(Tr);
			const FQuat Lay = FQuat(FVector::UpVector, FMath::Atan2(Dz, Dx)) * FQuat(FVector::RightVector, UE_HALF_PI);
			Xf.Add(FTransform(Lay, FVector(Tr.X * 100.0, Tr.Z * 100.0, (Tr.Y + TR) * 100.0), FVector(TR * 2.0, TR * 2.0, Half * 2.0)));
			if (Shape == EShape::Windblow)
			{
				double Px, Pz, Pr;
				T.PlateAt(Tr, Px, Pz, Pr);
				Xf.Add(FTransform(FQuat::Identity, FVector(Px * 100.0, Pz * 100.0, Tr.Y * 100.0 + Pr * 100.0), FVector(Pr * 2.0 * 0.8, Pr * 2.0 * 0.8, Pr * 2.0)));
			}
			continue;
		}
		const double Rad = T.TrunkRadius(Tr);
		// The engine's cylinder: 100 cm across and tall, its pivot in its middle. 4 m of trunk from the foot,
		// or (rocks) the model's own height.
		const double Tall = bColliderFitsHeight ? FMath::Max(0.3, T.TreeHeight(Tr)) : 4.0;
		Xf.Add(FTransform(FQuat::Identity, FVector(Tr.X * 100.0, Tr.Z * 100.0, Tr.Y * 100.0 + Tall * 50.0),
		                  FVector(Rad * 2.0, Rad * 2.0, Tall)));
	}
	if (!Xf.Num()) return;
	UInstancedStaticMeshComponent* Ism = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Ism->SetMobility(EComponentMobility::Static);
	Ism->SetupAttachment(RootComponent);
	Ism->SetStaticMesh(TrunkCollider);
	Ism->SetVisibility(false);
	Ism->SetHiddenInGame(true);
	Ism->SetCastShadow(false);
	Ism->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Ism->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Ism->SetCanEverAffectNavigation(false);
	Ism->SetGenerateOverlapEvents(false);
	// Populate the unregistered component so Chaos creates the static bodies in one batch.
	// Its relative transform is identity. Convert the world positions against the parent
	// explicitly because the component does not yet have its registered world transform.
	const FTransform ParentTransform = RootComponent->GetComponentTransform();
	for (FTransform& Transform : Xf) Transform = Transform.GetRelativeTransform(ParentTransform);
	if (FParse::Param(FCommandLine::Get(), TEXT("DIKTMProfile")) && Xf.Num() > 96)
	{
		UE_LOG(LogDIFoliage, Display, TEXT("KTM collision chunk %d %d bodies %d preparing %d"), I, J, Xf.Num(), int32(bPrepare));
	}
	if (bPrepare) C.PendingBodies = MoveTemp(Xf);
	else Ism->AddInstances(Xf, false, false, false);
	Ism->RegisterComponent();
	AddInstanceComponent(Ism);
	C.Colliders = Ism;
	AllParts.Add(Ism);
}
