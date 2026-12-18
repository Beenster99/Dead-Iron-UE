#include "Map/DIBarriers.h"
#include "Map/DIMaps.h"
#include "Map/DIBarriersTest.h"

#include "Async/Async.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Math/RotationMatrix.h"
#include "Math/ScaleMatrix.h"
#include "Math/TranslationMatrix.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sim/Vehicle/SimJson.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIBarriers, Log, All);

namespace
{
constexpr float CollideHysteresis = 5000.0f;   // cm
}

ADIBarriers::ADIBarriers()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	bReplicates = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	RootComponent = Root;
}

ADIBarriers* ADIBarriers::Find(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	// (The walls' own: a level also has the story scenes' ADIBarriers (BarriersDir "Scenes", Docs/EstateScenes.md).)
	ADIBarriers* Any = nullptr;
	for (TActorIterator<ADIBarriers> It(World); It; ++It)
	{
		if (It->BarriersDir == TEXT("Barriers")) return *It;
		if (!Any) Any = *It;
	}
	return Any;
}

bool ADIBarriers::bScannedNow() const
{
	static const IConsoleVariable* Cvar = IConsoleManager::Get().FindConsoleVariable(TEXT("di.ScannedPlants"));
	return Cvar ? Cvar->GetInt() != 0 : true;
}

void ADIBarriers::BeginPlay()
{
	Super::BeginPlay();
	// The walls' and fences' hands-off check (-DIBarriersTest).
	if (ADIBarriersTest::IsAsked() && GetNetMode() != NM_Client)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GetWorld()->SpawnActor<ADIBarriersTest>(ADIBarriersTest::StaticClass(), FTransform::Identity, P);
	}
	int32 Cmd = 1;
	bDraw = GetNetMode() != NM_DedicatedServer && !(FParse::Value(FCommandLine::Get(), TEXT("DIBarriers="), Cmd) && Cmd == 0);
	if (!bDraw) return;   // (the trucks' circles are the ground's: nothing here for a server to do)
	const FString Dir = BarriersDir.StartsWith(TEXT("Data/")) ? FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), BarriersDir))
		: FDIMaps::DataFile(this, BarriersDir);
	const FString Path = FPaths::Combine(Dir, TEXT("barriers.json"));
	if (!FPaths::FileExists(Path))
	{
		UE_LOG(LogDIBarriers, Log, TEXT("[DeadIron] barriers: none (%s: python Tools/map/make_barriers.py)"), *Path);
		return;
	}
	// The model names in our order, for the worker to map the file's indices to.
	TArray<FString> Names;
	for (const FDIBarrierModel& M : Models) Names.Add(M.Name.ToString());
	TWeakObjectPtr<ADIBarriers> Self(this);
	const double T0 = FPlatformTime::Seconds();
	Async(EAsyncExecution::ThreadPool, [Self, Path, Names, T0]()
	{
		DeadIronSim::Json J;
		std::string Err;
		if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err))
		{
			UE_LOG(LogDIBarriers, Warning, TEXT("[DeadIron] barriers: %s isn't readable (%s)"), *Path, UTF8_TO_TCHAR(Err.c_str()));
			return;
		}
		TArray<int32> Map;
		int32 Unknown = 0;
		if (const DeadIronSim::Json* Ms = J.Get("models"))
			for (const DeadIronSim::Json& M : Ms->A)
			{
				const int32 K = Names.IndexOfByKey(FString(UTF8_TO_TCHAR(M.Str("name").c_str())));
				Map.Add(K);
				Unknown += K == INDEX_NONE ? 1 : 0;
			}
		TArray<FItem> Out;
		if (const DeadIronSim::Json* Is = J.Get("items"))
		{
			Out.Reserve(int32(Is->A.size()));
			for (const DeadIronSim::Json& I : Is->A)
			{
				const int32 Fm = int32(I.At(0, -1));
				if (!Map.IsValidIndex(Fm) || Map[Fm] == INDEX_NONE) continue;
				FItem It;
				It.Model = Map[Fm];
				// Sim (x, y, z) metres -> Unreal (100 x, 100 z, 100 y) cm.
				It.Pos = FVector3f(float(I.At(1) * 100.0), float(I.At(3) * 100.0), float(I.At(2) * 100.0));
				It.Yaw = float(I.At(4)), It.Pitch = float(I.At(5)), It.Roll = float(I.At(6));
				It.Scale = FVector3f(float(I.At(7, 1)), float(I.At(8, 1)), float(I.At(9, 1)));
				Out.Add(It);
			}
		}
		const double Secs = FPlatformTime::Seconds() - T0;
		AsyncTask(ENamedThreads::GameThread, [Self, Out = MoveTemp(Out), Secs, Unknown]() mutable
		{
			if (ADIBarriers* A = Self.Get()) A->Loaded(MoveTemp(Out), Secs, Unknown);
		});
	});
}

void ADIBarriers::Loaded(TArray<FItem>&& InItems, double Seconds, int32 Unknown)
{
	Items = MoveTemp(InItems);
	// Chunks over the pieces' own extent.
	FBox2D All(ForceInit);
	for (const FItem& It : Items) All += FVector2D(It.Pos.X, It.Pos.Y);
	const float Size = ChunkMetres * 100.0f;
	const int32 Nx = All.bIsValid ? FMath::Max(1, FMath::CeilToInt((All.Max.X - All.Min.X + 1) / Size)) : 0;
	const int32 Nz = All.bIsValid ? FMath::Max(1, FMath::CeilToInt((All.Max.Y - All.Min.Y + 1) / Size)) : 0;
	Chunks.SetNum(Nx * Nz);
	for (int32 J = 0; J < Nz; ++J)
		for (int32 I = 0; I < Nx; ++I)
		{
			const FVector2D Lo(All.Min.X + I * Size, All.Min.Y + J * Size);
			Chunks[J * Nx + I].Box = FBox2D(Lo, Lo + FVector2D(Size, Size));
		}
	for (int32 K = 0; K < Items.Num(); ++K)
	{
		const int32 I = FMath::Clamp(int32((Items[K].Pos.X - All.Min.X) / Size), 0, Nx - 1);
		const int32 J = FMath::Clamp(int32((Items[K].Pos.Y - All.Min.Y) / Size), 0, Nz - 1);
		Chunks[J * Nx + I].Items.Add(K);
	}
	for (FChunk& C : Chunks)
		C.Items.Sort([this](int32 A, int32 B) { return Items[A].Model < Items[B].Model; });
	UE_LOG(LogDIBarriers, Log, TEXT("[DeadIron] barriers: %d pieces in %d chunks, %d models, read in %.2f s%s"),
		Items.Num(), Chunks.Num(), Models.Num(), Seconds,
		Unknown ? *FString::Printf(TEXT(" (%d of the file's models not in the actor: run Tools/map/ue_foliage.py again)"), Unknown) : TEXT(""));
	Clock = 1.0f;
}

FTransform ADIBarriers::InstanceTransform(const FItem& It, bool bScan) const
{
	const FDIBarrierModel& M = Models[It.Model];
	// The mesh into the glb's frame on Unreal's axes (glb x -> X, z -> Y, y -> Z), then the piece's own
	// scale (along, across, up), its roll, pitch and yaw, and where it stands.
	const FMatrix Frame = bScan
		? FTranslationMatrix(FVector(0, 0, M.ScanLift)) * FScaleMatrix(M.ScanFit) * FRotationMatrix(FRotator(0, M.ScanYaw, 0))
		: FScaleMatrix(FVector(FrameScale, FrameScale * FrameMirror, FrameScale)) * FRotationMatrix(FRotator(0, FrameYaw, 0));
	const FMatrix Piece = FScaleMatrix(FVector(It.Scale)) * FRotationMatrix(FRotator(It.Pitch, It.Yaw, It.Roll)) * FTranslationMatrix(FVector(It.Pos));
	FTransform T;
	T.SetFromMatrix(Frame * Piece);
	return T;
}

void ADIBarriers::BuildChunk(FChunk& C)
{
	ClearChunk(C);
	C.bBuilt = true;
	const bool bScan = bScannedNow();
	int32 K = 0;
	while (K < C.Items.Num())
	{
		const int32 Model = Items[C.Items[K]].Model;
		int32 E = K;
		while (E < C.Items.Num() && Items[C.Items[E]].Model == Model) ++E;
		const FDIBarrierModel& M = Models[Model];
		const bool bUseScan = bScan && M.Scanned;
		UStaticMesh* Mesh = bUseScan ? M.Scanned.Get() : M.Mesh.Get();
		if (Mesh)
		{
			TArray<FTransform> Xf;
			Xf.Reserve(E - K);
			for (int32 Q = K; Q < E; ++Q) Xf.Add(InstanceTransform(Items[C.Items[Q]], bUseScan));
			UInstancedStaticMeshComponent* Ism = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
			Ism->SetMobility(EComponentMobility::Static);
			Ism->SetupAttachment(RootComponent);
			Ism->SetStaticMesh(Mesh);
			Ism->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Ism->SetCanEverAffectNavigation(false);
			Ism->SetGenerateOverlapEvents(false);
			Ism->SetCastShadow(M.bShadow);
			Ism->bReceivesDecals = false;
			Ism->bAffectDistanceFieldLighting = M.bTraced;
			Ism->bVisibleInRayTracing = M.bTraced;
			// Still things: their virtual shadow pages are drawn once and kept.
			Ism->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;
			const int32 Cull = FMath::RoundToInt(M.DrawMetres * 100.0f);
			Ism->SetCullDistances(FMath::RoundToInt(Cull * 0.85f), Cull);
			Ism->RegisterComponent();
			Ism->AddInstances(Xf, false, true);
			AddInstanceComponent(Ism);
			Ism->ComponentTags.Add(FName(*FString::FromInt(Model)));
			C.Parts.Add(Ism);
			AllParts.Add(Ism);
			Drawn += Xf.Num();
		}
		K = E;
	}
	if (C.bCollide) SetCollision(C, true);
}

void ADIBarriers::ClearChunk(FChunk& C)
{
	for (UInstancedStaticMeshComponent* P : C.Parts)
	{
		if (!P) continue;
		Drawn -= P->GetInstanceCount();
		AllParts.Remove(P);
		P->DestroyComponent();
	}
	C.Parts.Reset();
	C.bBuilt = false;
}

void ADIBarriers::SetCollision(FChunk& C, bool bOn)
{
	C.bCollide = bOn;
	for (UInstancedStaticMeshComponent* P : C.Parts)
	{
		if (!P || P->ComponentTags.IsEmpty()) continue;
		const int32 Model = FCString::Atoi(*P->ComponentTags[0].ToString());
		const EDIBarrierCollision Kind = Models.IsValidIndex(Model) ? Models[Model].Collision : EDIBarrierCollision::None;
		if (!bOn || Kind == EDIBarrierCollision::None)
		{
			P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			continue;
		}
		// The responses set in one go, then the instances' bodies made again from them. (16 Dec: set one by one
		// after the BlockAll profile, the posts' instance bodies kept blocking the trucks' channel, and a ranger
		// driven at a deer fence stopped dead at its posts.)
		FCollisionResponseContainer R(ECR_Block);
		if (Kind == EDIBarrierCollision::Pawn)
		{
			// People only: a post or a gate stops a person; a truck pushes the fence over (its sim meets no circle).
			R.SetAllChannels(ECR_Ignore);
			R.SetResponse(ECC_Pawn, ECR_Block);
			R.SetResponse(ECC_Visibility, ECR_Block);
		}
		P->SetCollisionObjectType(ECC_WorldStatic);
		P->SetCollisionResponseToChannels(R);
		P->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		P->RecreatePhysicsState();
	}
}

void ADIBarriers::EndPlay(const EEndPlayReason::Type Reason)
{
	for (FChunk& C : Chunks) ClearChunk(C);
	Chunks.Reset();
	Items.Reset();
	Super::EndPlay(Reason);
}

void ADIBarriers::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Chunks.IsEmpty()) return;
	Clock += DeltaSeconds;
	if (Clock < 0.5f) return;
	Clock = 0.0f;
	// Scanned or the game's own changed (Settings > Graphics): every chunk again.
	const int32 Scanned = bScannedNow() ? 1 : 0;
	if (ScannedShown >= 0 && Scanned != ScannedShown)
	{
		UE_LOG(LogDIBarriers, Log, TEXT("[DeadIron] barriers: %s models"), Scanned ? TEXT("scanned") : TEXT("the game's own"));
		for (FChunk& C : Chunks) ClearChunk(C);
		bBuilt = false;
	}
	ScannedShown = Scanned;
	// Every chunk built (their own cull distances keep the far ones cheap), nearest the camera first, a few a tick.
	FVector View = FVector::ZeroVector;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (const APlayerController* PC = It->Get(); PC && PC->IsLocalController() && PC->PlayerCameraManager)
		{
			View = PC->PlayerCameraManager->GetCameraLocation();
			break;
		}
	TArray<TPair<float, int32>, TInlineAllocator<256>> Want;
	for (int32 K = 0; K < Chunks.Num(); ++K)
		if (!Chunks[K].bBuilt && Chunks[K].Items.Num())
			Want.Add({float(Chunks[K].Box.ComputeSquaredDistanceToPoint(FVector2D(View.X, View.Y))), K});
	Want.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
	for (int32 K = 0; K < FMath::Min(Want.Num(), 12); ++K) BuildChunk(Chunks[Want[K].Value]);
	if (!bBuilt && Want.Num() <= 12)
	{
		bBuilt = true;
		UE_LOG(LogDIBarriers, Log, TEXT("[DeadIron] barriers: %d pieces drawn"), Drawn);
	}
	// The collision near the pawns.
	if (CollisionReach <= 0.0f) return;
	TArray<FVector2D, TInlineAllocator<16>> Pawns;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It) Pawns.Add(FVector2D(It->GetActorLocation()));
	for (FChunk& C : Chunks)
	{
		if (!C.bBuilt) continue;
		bool bNear = false;
		for (const FVector2D& P : Pawns)
			bNear |= FMath::Sqrt(C.Box.ComputeSquaredDistanceToPoint(P)) < CollisionReach + (C.bCollide ? CollideHysteresis : 0.0f);
		if (bNear != C.bCollide) SetCollision(C, bNear);
	}
}
