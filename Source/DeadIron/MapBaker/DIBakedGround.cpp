#include "MapBaker/DIBakedGround.h"

#include "Async/Async.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Map/DIEstate.h"
#include "Map/DIMaps.h"
#include "MapBaker/DIMapTransfer.h"
#include "Net/UnrealNetwork.h"
#include "MapBaker/DIBakedTest.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Sim/Map/EstateGround.h"
#include "Sim/Map/GroundMesher.h"
#include "Sim/Map/YardRig.h"
#include "Sim/Water/EstateWater.h"
#include "VT/RuntimeVirtualTexture.h"
#include "Water/DIWaterSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIBaked, Log, All);

namespace
{
constexpr int32 ChunkCells = 125;   // 250 m at 2 m
const FName TerrainTag(TEXT("DIEstateGround"));

FVector ToUE(float X, float Y, float Z) { return FVector(X, Z, Y) * 100.0; }

// A chunk's distance (m) from the nearest viewer, on the ground plane.
double Distance(double MinX, double MinZ, double MaxX, double MaxZ, const TArray<FVector>& Viewers)
{
	double Best = TNumericLimits<double>::Max();
	for (const FVector& V : Viewers)
	{
		const double X = V.X / 100.0, Z = V.Y / 100.0;
		const double Dx = FMath::Max3(MinX - X, 0.0, X - MaxX), Dz = FMath::Max3(MinZ - Z, 0.0, Z - MaxZ);
		Best = FMath::Min(Best, FMath::Sqrt(Dx * Dx + Dz * Dz));
	}
	return Best;
}
} // namespace

ADIBakedGround::ADIBakedGround()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
	// (Replicated for the host's map's id and fingerprint: joiners fetch the map they don't have.)
	bReplicates = true;
	bAlwaysRelevant = true;
}

void ADIBakedGround::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIBakedGround, HostMapId);
	DOREPLIFETIME(ADIBakedGround, HostMapName);
	DOREPLIFETIME(ADIBakedGround, HostFingerprint);
	DOREPLIFETIME(ADIBakedGround, HostBytes);
}

void ADIBakedGround::OnRep_HostMap()
{
	// The joiner: the host plays this map. Ours, or fetched from the host and joined again (UDIMapTransfer).
	if (GetNetMode() != NM_Client) return;
	if (const FDIMapInfo* Now = FDIMaps::Find(FDIMaps::BakedMap()))
		if (Now->bBaked && FDIMaps::FingerprintOf(*Now) == HostFingerprint) bDraw = true;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (APlayerController* PC = It->Get())
			if (PC->IsLocalController())
				if (UDIMapTransfer* T = PC->FindComponentByClass<UDIMapTransfer>())
				{
					T->HostMapIs(HostMapId, HostMapName, HostFingerprint, HostBytes);
					return;
				}
	// (The controller isn't here yet: asked again from Tick.)
	bHostMapPending = true;
}

ADIBakedGround* ADIBakedGround::Find(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	for (TActorIterator<ADIBakedGround> It(World); It; ++It) return *It;
	return nullptr;
}

const FName ADIBakedGround::YardRigTag(TEXT("DIYardRig"));

void ADIBakedGround::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// Before anyone logs in (the host's player is placed before BeginPlay): the yard rig to the map's yard.
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;
	CarryYardRig();
	// The shed's inspection pit, where the rig put it: the ground isn't drawn there (Docs/Shed.md "Painted
	// bays and the pit"; the shed's floor slab covers the cut cells' edge).
	Holes.clear();
	static const FName PitTag(TEXT("DIShedPit"));
	FBox Pit(ForceInit);
	for (TActorIterator<AActor> It(World); It; ++It)
		if (It->ActorHasTag(PitTag)) Pit += It->GetComponentsBoundingBox(true);
	if (Pit.IsValid)
	{
		// (A 10 cm margin, as make_terrain.py's; Unreal cm to sim metres: X = x, Y = z.)
		Holes.push_back({Pit.Min.X / 100.0 - 0.1, Pit.Min.Y / 100.0 - 0.1, Pit.Max.X / 100.0 + 0.1, Pit.Max.Y / 100.0 + 0.1});
		UE_LOG(LogDIBaked, Log, TEXT("[DeadIron] baked map: no ground drawn under the shed's pit (%.1f, %.1f)..(%.1f, %.1f) m"), Holes[0][0], Holes[0][1], Holes[0][2], Holes[0][3]);
	}
}

void ADIBakedGround::CarryYardRig()
{
	UWorld* World = GetWorld();
	const FDIMapInfo* Map = FDIMaps::ForWorld(this);
	const FDIMapInfo* Estate = FDIMaps::Find(FDIMaps::EstateId);
	if (!Map || !Estate || Map->Dir == Estate->Dir) return;
	DeadIronSim::FYardFrame From, To;
	std::string Err;
	if (!From.Read(TCHAR_TO_UTF8(*(Estate->Dir / TEXT("features.json"))), &Err) || !To.Read(TCHAR_TO_UTF8(*(Map->Dir / TEXT("features.json"))), &Err))
	{
		UE_LOG(LogDIBaked, Warning, TEXT("[DeadIron] baked map: the yard rig stays at the estate's yard (%s)"), UTF8_TO_TCHAR(Err.c_str()));
		return;
	}
	int32 Moved = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (!It->ActorHasTag(YardRigTag)) continue;
		const FVector L = It->GetActorLocation();
		const FRotator R = It->GetActorRotation();
		const DeadIronSim::FRigPlace P = DeadIronSim::CarryRig(From, To, {L.X, L.Y, L.Z, R.Yaw});
		if (USceneComponent* Root = It->GetRootComponent()) Root->SetMobility(EComponentMobility::Movable);
		It->SetActorLocationAndRotation(FVector(P.X, P.Y, P.Z), FRotator(R.Pitch, P.YawDeg, R.Roll), false, nullptr, ETeleportType::TeleportPhysics);
		++Moved;
	}
	UE_LOG(LogDIBaked, Log, TEXT("[DeadIron] baked map: the yard rig (%d) carried to the yard at (%.0f, %.0f)"), Moved, To.X, To.Z);
}

void ADIBakedGround::BeginPlay()
{
	Super::BeginPlay();
	bDraw = GetNetMode() != NM_DedicatedServer;
	// A joiner draws only once the host's map is known to be this PC's chosen one (OnRep_HostMap; else it
	// fetches it and joins again: UDIMapTransfer).
	if (GetNetMode() == NM_Client) bDraw = false;
	StartTime = FPlatformTime::Seconds();
	Lock = MakeShared<FCriticalSection, ESPMode::ThreadSafe>();
	Done = MakeShared<TArray<FBuilt>, ESPMode::ThreadSafe>();
	InFlight = MakeShared<int32, ESPMode::ThreadSafe>(0);
	WeightsA = MakeShared<TArray<uint8>, ESPMode::ThreadSafe>();
	WeightsB = MakeShared<TArray<uint8>, ESPMode::ThreadSafe>();
	bWeightsBuilt = MakeShared<FThreadSafeBool, ESPMode::ThreadSafe>(false);
	MacroBytes = MakeShared<TArray<uint8>, ESPMode::ThreadSafe>();
	Pixels = MakeShared<FIntVector, ESPMode::ThreadSafe>(0, 0, 0);
	const FDIMapInfo* Map = FDIMaps::ForWorld(this);
	// The PC's hands-off check of this level (Tools/mapbaker/baked_test.ps1).
	if (ADIBakedTest::IsAsked() && GetNetMode() != NM_Client)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GetWorld()->SpawnActor<ADIBakedTest>(ADIBakedTest::StaticClass(), FTransform::Identity, P);
	}
	UE_LOG(LogDIBaked, Log, TEXT("[DeadIron] baked map: %s"), Map ? *FString::Printf(TEXT("%s (%s)"), *Map->Name, *Map->Dir) : TEXT("none chosen: the estate's pack"));
	// The host tells joiners which map this is.
	if (HasAuthority() && GetNetMode() != NM_Standalone && Map && Map->bBaked)
	{
		HostMapName = Map->Name;
		HostFingerprint = FDIMaps::FingerprintOf(*Map);
		const TSharedPtr<TArray<uint8>> Blob = UDIMapTransfer::HostBlob(*Map);
		HostBytes = Blob.IsValid() ? Blob->Num() : 0;
		HostMapId = Map->Id;
	}
}

void ADIBakedGround::EndPlay(const EEndPlayReason::Type Reason)
{
	// Workers still running keep their own hold on the ground and the result list; nothing here is touched by them.
	Chunks.Reset();
	Super::EndPlay(Reason);
}

bool ADIBakedGround::Start()
{
	ADIEstate* Estate = ADIEstate::Find(this);
	if (!Estate || !Estate->GroundShared()) return false;
	Ground = Estate->GroundShared();
	const DeadIronSim::FEstateGround& G = *Ground;
	for (int32 J = 0; J < G.Nz - 1; J += ChunkCells)
		for (int32 I = 0; I < G.Nx - 1; I += ChunkCells)
		{
			FChunk C;
			C.I0 = I;
			C.J0 = J;
			C.MinX = G.X0 + I * G.CellSize;
			C.MinZ = G.Z0 + J * G.CellSize;
			C.MaxX = G.X0 + FMath::Min(I + ChunkCells, G.Nx - 1) * G.CellSize;
			C.MaxZ = G.Z0 + FMath::Min(J + ChunkCells, G.Nz - 1) * G.CellSize;
			Chunks.Add(C);
		}
	UE_LOG(LogDIBaked, Log, TEXT("[DeadIron] baked ground: %d x %d points, %d chunks"), G.Nx, G.Nz, Chunks.Num());
	if (bDraw)
	{
		BuildWeights();
		BuildBridges();
		BuildPlaces();
	}
	return true;
}

TArray<FVector> ADIBakedGround::Viewers() const
{
	TArray<FVector> Out;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (!PC || !PC->IsLocalController()) continue;
		FVector Loc;
		FRotator Rot;
		PC->GetPlayerViewPoint(Loc, Rot);
		Out.Add(Loc);
	}
	// No one yet (the level just loaded): the yard, where everyone starts.
	if (Out.IsEmpty())
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			if (It->ActorHasTag(TEXT("DITruckBay")))
			{
				Out.Add(It->GetActorLocation());
				break;
			}
	if (Out.IsEmpty()) Out.Add(FVector::ZeroVector);
	return Out;
}

void ADIBakedGround::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bHostMapPending && !HostMapId.IsEmpty())
	{
		bHostMapPending = false;
		OnRep_HostMap();
	}
	if (!bDraw) return;
	if (!bStarted)
	{
		bStarted = Start();
		if (!bStarted) return;
	}
	SincePlan += DeltaSeconds;
	if (SincePlan > 0.2f)
	{
		SincePlan = 0.f;
		Plan();
	}
	TArray<FBuilt> Ready;
	{
		FScopeLock L(Lock.Get());
		const int32 N = FMath::Min(Done->Num(), FMath::Max(1, ApplyPerFrame));
		for (int32 K = 0; K < N; ++K) Ready.Add((*Done)[K]);
		Done->RemoveAt(0, N);
	}
	for (const FBuilt& B : Ready) Apply(B);
	if (!bWeightsOn && *bWeightsBuilt) ApplyWeights();
	if (!bWaterDrawn) BuildWater();
	if (!bReadyLogged && IsReady())
	{
		bReadyLogged = true;
		UE_LOG(LogDIBaked, Log, TEXT("[DeadIron] baked ground ready: %d chunks, %lld triangles, in %.1f s"), ChunksDrawn(), Triangles,
			FPlatformTime::Seconds() - StartTime);
	}
}

void ADIBakedGround::Plan()
{
	const TArray<FVector> Eyes = Viewers();
	// The nearest chunks first.
	TArray<TPair<double, int32>> Order;
	for (int32 K = 0; K < Chunks.Num(); ++K)
	{
		FChunk& C = Chunks[K];
		const double D = Distance(C.MinX, C.MinZ, C.MaxX, C.MaxZ, Eyes);
		C.Want = DeadIronSim::GroundStepKeep(D, C.Step, NearMetres, KeepMetres);
		if (C.Want != C.Step && !C.bBuilding) Order.Add({D, K});
	}
	Order.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
	const int32 MaxFlight = FMath::Max(2, FPlatformMisc::NumberOfCoresIncludingHyperthreads() - 2);
	for (const TPair<double, int32>& O : Order)
	{
		if (*InFlight >= MaxFlight) break;
		FChunk& C = Chunks[O.Value];
		C.bBuilding = true;
		++(*InFlight);
		DeadIronSim::GroundChunkSpec S;
		S.I0 = C.I0;
		S.J0 = C.J0;
		S.Cells = ChunkCells;
		S.Step = C.Want;
		S.Skirt = 1.0;	   // (at least; each skirt point reaches under the lowest survey point within 16 along its edge,
		S.SkirtReach = 16; // so no neighbour at any step leaves a gap: 1.5 x step left holes in the hills, Sim/Map/GroundMesher.h)
		S.Holes = Holes;
		Async(EAsyncExecution::ThreadPool, [G = Ground, S, Index = O.Value, L = Lock, D = Done, F = InFlight]()
		{
			TSharedPtr<DeadIronSim::GroundChunkMesh> M = MakeShared<DeadIronSim::GroundChunkMesh>();
			DeadIronSim::BuildGroundChunk(*G, S, *M);
			FScopeLock Guard(L.Get());
			D->Add({Index, S.Step, M});
			--(*F);
		});
	}
}

void ADIBakedGround::Apply(const FBuilt& B)
{
	if (!Chunks.IsValidIndex(B.Chunk)) return;
	FChunk& C = Chunks[B.Chunk];
	C.bBuilding = false;
	const DeadIronSim::GroundChunkMesh& M = *B.Mesh;
	if (!C.Comp)
	{
		C.Comp = NewObject<UProceduralMeshComponent>(this, *FString::Printf(TEXT("Ground_%d_%d"), C.I0 / ChunkCells, C.J0 / ChunkCells));
		C.Comp->SetMobility(EComponentMobility::Static);
		C.Comp->bUseAsyncCooking = true;
		C.Comp->ComponentTags.Add(TerrainTag);
		C.Comp->SetCollisionProfileName(TEXT("BlockAll"));
		if (GroundRVT) C.Comp->RuntimeVirtualTextures.Add(GroundRVT);
		C.Comp->SetupAttachment(RootComponent);
		C.Comp->RegisterComponent();
		Held.Add(C.Comp);
	}
	const int32 NV = M.Vertices();
	TArray<FVector> V;
	TArray<FVector> N;
	TArray<FVector2D> UV;
	TArray<int32> T;
	V.SetNumUninitialized(NV);
	N.SetNumUninitialized(NV);
	UV.SetNumUninitialized(NV);
	for (int32 K = 0; K < NV; ++K)
	{
		V[K] = ToUE(M.Pos[K * 3], M.Pos[K * 3 + 1], M.Pos[K * 3 + 2]);
		N[K] = FVector(M.Nrm[K * 3], M.Nrm[K * 3 + 2], M.Nrm[K * 3 + 1]);
		UV[K] = FVector2D(M.UV[K * 2], M.UV[K * 2 + 1]);
	}
	T.Append(M.Tri.data(), int32(M.Tri.size()));
	if (C.Step) ++Rebuilds;
	if (C.Step) Triangles -= C.Comp->GetProcMeshSection(0) ? C.Comp->GetProcMeshSection(0)->ProcIndexBuffer.Num() / 3 : 0;
	// Collision only at full detail: there are people near it. (The trucks drive on the sim's ground.)
	C.Comp->CreateMeshSection_LinearColor(0, V, T, N, UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), B.Step == 1);
	Triangles += T.Num() / 3;
	const bool bShadow = B.Step <= DeadIronSim::GroundStepFor(FMath::Max(0.0, ShadowMetres - 1.0), NearMetres);
	if (C.Comp->CastShadow != bShadow) C.Comp->SetCastShadow(bShadow);
	ADIEstate* Estate = ADIEstate::Find(this);
	// The first chunk brings the base material; ADIEstate makes the shared instance from it and hands it on.
	if (GroundMaterial && (!Estate || !Estate->GroundMaterial())) C.Comp->SetMaterial(0, GroundMaterial);
	if (Estate) Estate->AdoptTerrain(C.Comp);
	C.Step = B.Step;
}

void ADIBakedGround::BuildWeights()
{
	const int32 Px = FMath::Clamp(WeightPixels, 64, 8192);
	// The pack's own pictures where the baker wrote them (Tools/mapbaker/bake.py: make_terrain's layer weights
	// with their ecotones, the natural ground grown into its neighbours over 10-20 m with noisy edges, and the
	// macro picture: heather, bracken, wetness and swathes), else the weights straight from the classes.
	const FString Dir = FDIMaps::DataDir(this);
	Async(EAsyncExecution::ThreadPool, [G = Ground, Px, Dir, A = WeightsA, B = WeightsB, M = MacroBytes, Size = Pixels, Built = bWeightsBuilt]()
	{
		// A picture's bytes as BGRA8, exactly as written (linear: no gamma change), or false.
		auto Read = [](const FString& Path, TArray<uint8>& Out, int32& W, int32& H) -> bool {
			FImage Img;
			if (!FPaths::FileExists(Path) || !FImageUtils::LoadImage(*Path, Img)) return false;
			if (Img.Format != ERawImageFormat::BGRA8 || Img.SizeX != Img.SizeY) return false;
			W = Img.SizeX, H = Img.SizeY;
			Out = MoveTemp(Img.RawData);
			return Out.Num() == W * H * 4;
		};
		int32 Wa = 0, Ha = 0, Wb = 0, Hb = 0;
		if (Read(FPaths::Combine(Dir, TEXT("Weights_A.png")), *A, Wa, Ha) && Read(FPaths::Combine(Dir, TEXT("Weights_B.png")), *B, Wb, Hb) && Wa == Wb)
		{
			Size->X = Wa;
			int32 Wm = 0, Hm = 0;
			if (Read(FPaths::Combine(Dir, TEXT("Macro.png")), *M, Wm, Hm)) Size->Y = Wm;
			Size->Z = 1;
			*Built = true;
			return;
		}
		std::vector<uint8_t> Wav, Wbv;
		DeadIronSim::BuildGroundWeights(*G, Px, Wav, Wbv);
		A->SetNumUninitialized(int32(Wav.size()));
		B->SetNumUninitialized(int32(Wbv.size()));
		// Into BGRA, the texture's own order.
		for (size_t P = 0; P < Wav.size(); P += 4)
		{
			(*A)[P] = Wav[P + 2], (*A)[P + 1] = Wav[P + 1], (*A)[P + 2] = Wav[P], (*A)[P + 3] = Wav[P + 3];
			(*B)[P] = Wbv[P + 2], (*B)[P + 1] = Wbv[P + 1], (*B)[P + 2] = Wbv[P], (*B)[P + 3] = Wbv[P + 3];
		}
		Size->X = Px;
		*Built = true;
	});
}

void ADIBakedGround::ApplyWeights()
{
	ADIEstate* Estate = ADIEstate::Find(this);
	UMaterialInstanceDynamic* Mid = Estate ? Estate->GroundMaterial() : nullptr;
	if (!Mid) return;   // (no chunk drawn yet)
	const int32 Px = Pixels->X;
	auto Make = [this](const TArray<uint8>& Bytes, int32 Px, const TCHAR* Name) -> UTexture2D* {
		UTexture2D* T = UTexture2D::CreateTransient(Px, Px, PF_B8G8R8A8, Name);
		if (!T) return nullptr;
		T->SRGB = false;
		T->Filter = TF_Bilinear;
		T->AddressX = TA_Clamp;
		T->AddressY = TA_Clamp;
		T->CompressionSettings = TC_VectorDisplacementmap;
		FTexture2DMipMap& Mip = T->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Bytes.GetData(), Bytes.Num());
		Mip.BulkData.Unlock();
		T->UpdateResource();
		return T;
	};
	WeightTexA = Make(*WeightsA, Px, TEXT("T_BakedWeights_A"));
	WeightTexB = Make(*WeightsB, Px, TEXT("T_BakedWeights_B"));
	if (Pixels->Y > 0)
	{
		MacroTex = Make(*MacroBytes, Pixels->Y, TEXT("T_BakedMacro"));
		if (MacroTex)
		{
			Mid->SetTextureParameterValue(TEXT("Macro"), MacroTex);
			Mid->SetScalarParameterValue(TEXT("MacroOn"), 1.0f);
		}
		MacroBytes->Empty();
	}
	const DeadIronSim::FEstateGround& G = *Ground;
	Mid->SetTextureParameterValue(TEXT("WeightsA"), WeightTexA);
	Mid->SetTextureParameterValue(TEXT("WeightsB"), WeightTexB);
	// Unreal cm: the field's north-west corner and its size (the picture is square over the field's x).
	Mid->SetScalarParameterValue(TEXT("FieldX0"), float(G.X0 * 100.0));
	Mid->SetScalarParameterValue(TEXT("FieldZ0"), float(G.Z0 * 100.0));
	Mid->SetScalarParameterValue(TEXT("FieldSize"), float((G.Nx - 1) * G.CellSize * 100.0));
	WeightsA->Empty();
	WeightsB->Empty();
	bWeightsOn = true;
	UE_LOG(LogDIBaked, Log, TEXT("[DeadIron] baked ground weights: %d px over the field (%s)%s"), Px,
		Pixels->Z ? TEXT("the pack's, with ecotones") : TEXT("from the classes"),
		MacroTex ? *FString::Printf(TEXT(", macro %d px"), Pixels->Y) : TEXT(""));
}

void ADIBakedGround::BuildBridges()
{
	const DeadIronSim::FEstateGround& G = *Ground;
	if (G.Decks.empty()) return;
	TArray<FVector> V, N;
	TArray<FVector2D> UV;
	TArray<int32> T;
	auto Quad = [&](const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Nrm) {
		// A B C D round the face, both windings (the deck is a closed box: the inner faces never show).
		const int32 Base = V.Num();
		V.Append({A, B, C, D});
		N.Append({Nrm, Nrm, Nrm, Nrm});
		UV.Append({FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1)});
		T.Append({Base, Base + 3, Base + 1, Base + 1, Base + 3, Base + 2, Base, Base + 1, Base + 3, Base + 1, Base + 2, Base + 3});
	};
	for (const DeadIronSim::FBridgeDeck& D : G.Decks)
	{
		// The deck: Span + 2 m long along (DirX, DirZ), Width across, its top at TopAt, 0.6 m thick, with
		// low parapets. Sim (x, z) -> Unreal (x, y).
		const FVector2D Along(D.DirX, D.DirZ), Across(-D.DirZ, D.DirX);
		const double HalfL = D.Span * 0.5 + 1.0, HalfW = D.Width * 0.5;
		auto P = [&](double A, double C, double Up) {
			const FVector2D Q = FVector2D(D.X, D.Z) + Along * A + Across * C;
			return FVector(Q.X * 100.0, Q.Y * 100.0, (D.TopAt(Q.X, Q.Y) + Up) * 100.0);
		};
		const FVector Up3(0, 0, 1);
		const FVector Side(Across.X, Across.Y, 0), Fwd(Along.X, Along.Y, 0);
		// Top, bottom, two sides, two parapets (0.5 m high, 0.3 m thick) along the edges.
		Quad(P(-HalfL, -HalfW, 0), P(HalfL, -HalfW, 0), P(HalfL, HalfW, 0), P(-HalfL, HalfW, 0), Up3);
		Quad(P(-HalfL, HalfW, -0.6), P(HalfL, HalfW, -0.6), P(HalfL, -HalfW, -0.6), P(-HalfL, -HalfW, -0.6), -Up3);
		for (int32 S = -1; S <= 1; S += 2)
		{
			const double W = S * HalfW, Wi = S * (HalfW - 0.3);
			const FVector Out = Side * S;
			Quad(P(-HalfL, W, -0.6), P(HalfL, W, -0.6), P(HalfL, W, 0.5), P(-HalfL, W, 0.5), Out);
			Quad(P(HalfL, Wi, 0), P(-HalfL, Wi, 0), P(-HalfL, Wi, 0.5), P(HalfL, Wi, 0.5), -Out);
			Quad(P(-HalfL, Wi, 0.5), P(HalfL, Wi, 0.5), P(HalfL, W, 0.5), P(-HalfL, W, 0.5), Up3);
		}
	}
	Bridges = NewObject<UProceduralMeshComponent>(this, TEXT("Bridges"));
	Bridges->SetMobility(EComponentMobility::Static);
	Bridges->bUseAsyncCooking = true;
	Bridges->SetCollisionProfileName(TEXT("BlockAll"));
	Bridges->SetupAttachment(RootComponent);
	Bridges->RegisterComponent();
	Bridges->CreateMeshSection_LinearColor(0, V, T, N, UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), true);
	if (StoneMaterial) Bridges->SetMaterial(0, StoneMaterial);
	UE_LOG(LogDIBaked, Log, TEXT("[DeadIron] baked bridges: %d decks"), int32(G.Decks.size()));
}

void ADIBakedGround::BuildPlaces()
{
	const FString Path = FDIMaps::DataFile(this, TEXT("places.json"));
	FString Text;
	if (Path.IsEmpty() || !FPaths::FileExists(Path) || !FFileHelper::LoadFileToString(Text, *Path)) return;   // (an older map: none)
	TSharedPtr<FJsonObject> J;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid())
	{
		UE_LOG(LogDIBaked, Warning, TEXT("[DeadIron] places: %s isn't readable"), *Path);
		return;
	}
	const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
	if (!J->TryGetArrayField(TEXT("items"), Items)) return;
	TMap<FString, UStaticMesh*> Meshes;
	TSet<FString> Missing;
	for (const TSharedPtr<FJsonValue>& V : *Items)
	{
		const TSharedPtr<FJsonObject> It = V.IsValid() ? V->AsObject() : nullptr;
		if (!It.IsValid() || It->GetStringField(TEXT("set")) != TEXT("FredDibnah")) continue;
		// /Game/Env/FredDibnah/<category>/SM_<id> (Tools/env/ue_import_env.py; cooked: DirectoriesToAlwaysCook /Game/Env).
		const FString Asset = It->GetStringField(TEXT("asset"));
		const FString Obj = FString::Printf(TEXT("/Game/Env/FredDibnah/%s/%s.%s"), *It->GetStringField(TEXT("category")), *Asset, *Asset);
		UStaticMesh** Found = Meshes.Find(Obj);
		UStaticMesh* Mesh = Found ? *Found : Meshes.Add(Obj, LoadObject<UStaticMesh>(nullptr, *Obj, nullptr, LOAD_NoWarn | LOAD_Quiet));
		if (!Mesh)
		{
			Missing.Add(Obj);
			continue;
		}
		// Sim (x, z, y) metres -> Unreal (100 x, 100 z, 100 y) cm; the importer's frame as the estate's sites have it.
		const FVector Loc(It->GetNumberField(TEXT("x")) * 100.0, It->GetNumberField(TEXT("z")) * 100.0, It->GetNumberField(TEXT("y")) * 100.0);
		const FRotator Rot(0.0, PlacesYaw + It->GetNumberField(TEXT("yaw")), 0.0);
		const FVector Scale(PlacesScale, PlacesScale * PlacesMirror, PlacesScale);
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(Mesh);
		C->SetRelativeTransform(FTransform(Rot, Loc, Scale));
		C->SetCollisionProfileName(TEXT("BlockAll"));
		C->RegisterComponent();
		AddInstanceComponent(C);
		Places.Add(C);
	}
	UE_LOG(LogDIBaked, Log, TEXT("[DeadIron] places: %d models stood up%s"), Places.Num(),
		Missing.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(", %d not imported (e.g. %s)"), Missing.Num(), *Missing.Array()[0]));
}

void ADIBakedGround::BuildWater()
{
	const UDIWaterSubsystem* WS = UDIWaterSubsystem::Get(this);
	const DeadIronSim::FEstateWater* W = WS ? WS->Estate() : nullptr;
	if (!W || !Ground) return;
	bWaterDrawn = true;
	const DeadIronSim::FEstateGround& G = *Ground;
	Water = NewObject<UProceduralMeshComponent>(this, TEXT("Water"));
	Water->SetMobility(EComponentMobility::Static);
	Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Water->SetCastShadow(false);
	Water->SetupAttachment(RootComponent);
	Water->RegisterComponent();

	// The burns: a ribbon along each line on its water level, the channel's width.
	{
		TArray<FVector> V, N;
		TArray<FVector2D> UV;
		TArray<int32> T;
		double Along = 0;
		for (const DeadIronSim::FWaterStream& S : W->Streams)
		{
			const int32 P = int32(S.X.size());
			if (P < 2) continue;
			const double Half = FMath::Max(0.4, S.Width * 0.5);
			const int32 Base = V.Num();
			for (int32 K = 0; K < P; ++K)
			{
				const int32 A = FMath::Max(K - 1, 0), B = FMath::Min(K + 1, P - 1);
				FVector2D Dir(S.X[B] - S.X[A], S.Z[B] - S.Z[A]);
				Dir = Dir.GetSafeNormal();
				const FVector2D Side(-Dir.Y, Dir.X);
				if (K) Along += FMath::Sqrt(FMath::Square(S.X[K] - S.X[K - 1]) + FMath::Square(S.Z[K] - S.Z[K - 1]));
				for (int32 E = -1; E <= 1; E += 2)
				{
					const FVector2D Q = FVector2D(S.X[K], S.Z[K]) + Side * (Half * E);
					V.Add(FVector(Q.X * 100.0, Q.Y * 100.0, S.Water[K] * 100.0));
					N.Add(FVector(0, 0, 1));
					UV.Add(FVector2D(Along / 4.0, (E + 1) * 0.5 * Half / 2.0));
				}
			}
			for (int32 K = 0; K + 1 < P; ++K)
			{
				const int32 L0 = Base + K * 2, R0 = L0 + 1, L1 = L0 + 2, R1 = L0 + 3;
				// Both windings: which side is "up" for a ribbon depends on which way the burn runs.
				T.Append({L0, L1, R0, R0, L1, R1, L0, R0, L1, R0, R1, L1});
			}
		}
		if (T.Num())
		{
			Water->CreateMeshSection_LinearColor(0, V, T, N, UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
			if (BurnMaterial) Water->SetMaterial(0, BurnMaterial);
		}
	}
	// The lochs (discs at their level) and the sea (a sheet at sea level, the field and 4 km round it).
	{
		TArray<FVector> V, N;
		TArray<FVector2D> UV;
		TArray<int32> T;
		auto Disc = [&](double X, double Z, double R, double Level) {
			const int32 Seg = 24, Mid = V.Num();
			V.Add(FVector(X * 100.0, Z * 100.0, Level * 100.0));
			N.Add(FVector(0, 0, 1));
			UV.Add(FVector2D(X / 4.0, Z / 4.0));
			for (int32 K = 0; K < Seg; ++K)
			{
				const double A = 2.0 * PI * K / Seg, Px = X + R * FMath::Cos(A), Pz = Z + R * FMath::Sin(A);
				V.Add(FVector(Px * 100.0, Pz * 100.0, Level * 100.0));
				N.Add(FVector(0, 0, 1));
				UV.Add(FVector2D(Px / 4.0, Pz / 4.0));
				const int32 Cur = Mid + 1 + K, Next = Mid + 1 + (K + 1) % Seg;
				T.Append({Mid, Next, Cur});
			}
		};
		for (const DeadIronSim::FWaterLoch& L : W->Lochs) Disc(L.X, L.Z, FMath::Max(L.R, 4.0), L.Level);
		if (G.bHasSea)
		{
			const double X0 = G.X0 - 4000, Z0 = G.Z0 - 4000, X1 = G.X0 + (G.Nx - 1) * G.CellSize + 4000, Z1 = G.Z0 + (G.Nz - 1) * G.CellSize + 4000;
			const int32 Base = V.Num();
			const double Y = G.SeaLevel * 100.0;
			V.Append({FVector(X0 * 100, Z0 * 100, Y), FVector(X1 * 100, Z0 * 100, Y), FVector(X0 * 100, Z1 * 100, Y), FVector(X1 * 100, Z1 * 100, Y)});
			N.Append({FVector(0, 0, 1), FVector(0, 0, 1), FVector(0, 0, 1), FVector(0, 0, 1)});
			UV.Append({FVector2D(X0 / 4, Z0 / 4), FVector2D(X1 / 4, Z0 / 4), FVector2D(X0 / 4, Z1 / 4), FVector2D(X1 / 4, Z1 / 4)});
			// a (-x,-z), b (+x,-z), c (-x,+z), d (+x,+z): the ground's winding.
			T.Append({Base, Base + 2, Base + 1, Base + 1, Base + 2, Base + 3});
		}
		if (T.Num())
		{
			Water->CreateMeshSection_LinearColor(1, V, T, N, UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
			if (SeaMaterial) Water->SetMaterial(1, SeaMaterial);
		}
	}
	UE_LOG(LogDIBaked, Log, TEXT("[DeadIron] baked water: %d burns, %d lochs, %s"), int32(W->Streams.size()), int32(W->Lochs.size()),
		G.bHasSea ? TEXT("the sea") : TEXT("no sea"));
}

int32 ADIBakedGround::ChunksDrawn() const
{
	int32 N = 0;
	for (const FChunk& C : Chunks) N += C.Step > 0;
	return N;
}

bool ADIBakedGround::IsReady() const { return bStarted && Chunks.Num() > 0 && ChunksDrawn() == Chunks.Num() && bWeightsOn; }
