// Flung mud and the mud on the trucks (DIMudSubsystem.h).
#include "Mud/DIMudSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Bike/DIBike.h"
#include "Bike/DIBikeSubsystem.h"
#include "Mud/DIFlungMud.h"
#include "Mud/DIMudDriveTest.h"
#include "RHICommandList.h"
#include "RHIGPUReadback.h"
#include "RenderingThread.h"
#include "TextureResource.h"
#include "UnrealClient.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Wet/DIWetSubsystem.h"

#include <atomic>

DEFINE_LOG_CATEGORY_STATIC(LogDIMud, Log, All);

using namespace DeadIronSim;

// Her tile read back from the GPU: copied on the render thread, handed to the game thread when ready.
struct FMudReadback
{
	FRHIGPUTextureReadback Rb{TEXT("DIMudCoat")};
	TArray<uint8> Px;
	std::atomic<bool> bDone{false};
	bool bBgra = false;
};

namespace
{
const TCHAR* AtlasPath = TEXT("/Game/Mud/RT_MudCoat.RT_MudCoat"); // Tools/ue_build_mud.py

V3 DirFromUnreal(const FVector& D) { return V3(D.X, D.Z, D.Y); }
FVector4f F4(const FVector& V, double W) { return FVector4f(float(V.X), float(V.Y), float(V.Z), float(W)); }

// Custom primitive data (Tools/mud/mud_nodes.py reads the same numbers).
constexpr int32 CpdWetPlane = 10, CpdCoatX = 25, CpdCoatZ = 29, CpdTile = 33, CpdHeight = 34;
// The look's (Tools/mud/mud_look.hlsl): her wheels along her coat box and their radius; the box's size and her hubs' height.
// In 0-7, which only her wheels use otherwise (the tyre squash, never set here): Unreal draws 0-35 only, and
// 36-43 (0.8.0) read nothing, so no flicks. Tools/ci/cpd_lint.py checks every index.
constexpr int32 CpdArch = 0, CpdBox = 4;
// Her part meshes' tags (ADITruck::BuildModel): her cab's fittings and levers, and what is reached with her bonnet open.
const TCHAR* MudCabTag = TEXT("DIMudCab");
const TCHAR* MudBayTag = TEXT("DIMudBay");
// Floats a tile takes in the system's Tiles (niagara_mud.hlsl), and spots sent a frame at most.
constexpr int32 TileFloats = 7, SpotsAFrame = 32;
// Globs drawn for each the tread model throws.
constexpr int32 GlobsDrawnPerThrown = 6;
// Fewer the deeper she stands in the ground (the share of the tyre's radius down, 0 to 0.9). Until 14 Dec 2026 bits
// were let go under the ground's face and most of those were never seen; let go above it, all of them are. These
// keep the mud seen in the air about as it was (the person has had it cut back once: "50% over done").
constexpr double GlobsLostToSink = 0.4;
constexpr double SpecksLostToSink = 0.77;
constexpr double Thick = 0.03; // m of mud at thickness 1
constexpr double DryHalfLife = 900.0; // s for her coat's wetness to halve

// Each truck's wheels have ids of their own in the fling: her object's id and the wheel's number.
int64 WheelId(const ADITruck* Truck, int32 I) { return (int64(Truck->GetUniqueID()) << 8) | int64(I); }

// One wheel's work for the system: its tread (the sim's frame) and where it is (Unreal's).
struct FWheelJob
{
	FMudWheelIn In;
	FVector Hub, Forward, Up, VelCm;
	double RadiusCm = 40, WidthCm = 25;
	int32 Truck = -1;
};

// A face's two spans (m) across her coat box: sides (z, y), ends (x, y), top and underside (x, z).
void Spans(int32 Face, const V3& Lo, const V3& Hi, double& SA, double& SB)
{
	SA = Face <= 1 ? Hi.z - Lo.z : Hi.x - Lo.x;
	SB = Face <= 3 ? Hi.y : Hi.z - Lo.z;
	SA = FMath::Max(SA, 0.05);
	SB = FMath::Max(SB, 0.05);
}
} // namespace

bool UDIMudSubsystem::bProfileNoReadBack = false;

UDIMudSubsystem* UDIMudSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDIMudSubsystem>() : nullptr;
}

bool UDIMudSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDIMudSubsystem::Deinitialize()
{
	FlushRenderingCommands(); // (the readbacks' render commands hold their buffers)
	Trucks.Empty();
	Super::Deinitialize();
}

TStatId UDIMudSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDIMudSubsystem, STATGROUP_Tickables);
}

UDIMudSubsystem::FTruckMud* UDIMudSubsystem::Find(const ADITruck* Truck)
{
	for (auto& It : Trucks)
		if (It.Key.Get() == Truck) return &It.Value;
	return nullptr;
}

bool UDIMudSubsystem::DrawnByNiagara() const { return Drawn && Drawn->DrawnByNiagara(); }

int32 UDIMudSubsystem::InAir() const
{
	int32 N = 0;
	for (const TPair<double, int32>& R : Recent)
		if (Clock - R.Key < 1.5) N += R.Value;
	return N;
}

bool UDIMudSubsystem::WheelFling(const ADITruck* Truck, int32 I, int32& Bits, double& ExitMs)
{
	FTruckMud* M = Find(Truck);
	if (!M || !M->WheelBits.IsValidIndex(I)) return false;
	Bits = M->WheelBits[I];
	ExitMs = M->WheelExit[I];
	return true;
}

int32 UDIMudSubsystem::LiveBits() const { return Drawn ? Drawn->Live() : -1; }

double UDIMudSubsystem::TreadLoad(const ADITruck* Truck, int32 I) const { return Truck ? MudFling.Load(WheelId(Truck, I)) : 0.0; }

void UDIMudSubsystem::CleanTruck(const ADITruck* Truck)
{
	if (FTruckMud* M = Find(Truck)) M->bCleanNow = true;
}

bool UDIMudSubsystem::Where(const ADITruck* Truck, const FTruckMud& M, const FVector& WorldAt, const FVector& WorldNormal, int32& Face, int32& Layer, double& A,
	double& B) const
{
	if (!Truck || !M.bHasBox) return false;
	const FTransform F = Truck->DesignFrame();
	const FVector L = F.InverseTransformPosition(WorldAt), N = F.InverseTransformVectorNoScale(WorldNormal);
	const V3 P(L.X / 100.0, L.Z / 100.0, L.Y / 100.0);
	Face = MudCoatLayout::FaceOf(V3(N.X, N.Z, N.Y));
	Layer = MudCoatLayout::LayerOf(Face, P, M.Lo, M.Hi);
	MudCoatLayout::FaceAB(Face, P, M.Lo, M.Hi, A, B);
	return true;
}

void UDIMudSubsystem::Spot(const FTruckMud& M, int32 Face, int32 Layer, double A, double B, double RadiusM, double Keep, double Add)
{
	if (M.Tile <= 0) return;
	double SA, SB;
	Spans(Face, M.Lo, M.Hi, SA, SB);
	FSpot S;
	S.Tile = M.Tile;
	S.Region = Face * 4 + Layer;
	S.A = float(A);
	S.B = float(B);
	S.RA = float(RadiusM / SA);
	S.RB = float(RadiusM / SB);
	S.Keep = float(Keep);
	S.Add = float(Add);
	Spots.Add(S);
}

void UDIMudSubsystem::Watch(const ADITruck* Truck)
{
	if (FTruckMud* M = Find(Truck))
	{
		M->ScrubClock = Clock;
		M->WatchClock = Clock;
	}
}

bool UDIMudSubsystem::TakeJetHitsOn(const ADITruck* Truck, TArray<FVector>& Out)
{
	Out.Reset();
	if (!DrawnByNiagara()) return false;
	FTruckMud* M = Find(Truck);
	if (!Truck || !M || !M->bHasBox) return true;
	// (Hers: inside her coat box, her wheels with it, give or take a few cm.)
	const FTransform F = Truck->DesignFrame();
	for (int32 I = JetHits.Num() - 1; I >= 0; --I)
	{
		const FVector L = F.InverseTransformPosition(JetHits[I].At) / 100.0;
		const V3 P(L.X, L.Z, L.Y);
		if (P.x < M->Lo.x - 0.1 || P.x > M->Hi.x + 0.1 || P.y < -0.1 || P.y > M->Hi.y + 0.1 || P.z < M->Lo.z - 0.1 || P.z > M->Hi.z + 0.1) continue;
		Out.Add(JetHits[I].At);
		JetHits.RemoveAtSwap(I);
	}
	return true;
}

void UDIMudSubsystem::JetWater(const FVector& Nozzle, const FVector& Dir0, bool bHit, const FVector& At, const FVector& Normal, double RadiusM, double Rate, float Dt)
{
	if (Dt <= 0.f) return;
	// (Meeting something, at it: the lance is aimed where its holder looks, which is what it meets.)
	const FVector Dir = (bHit && FVector::DistSquared(At, Nozzle) > 100.0 ? At - Nozzle : Dir0).GetSafeNormal();
	// Its drops: 1800 a second (30 a frame at 60), at 28 m/s, filling a patch RadiusM round where it meets.
	constexpr double DropsPerS = JetDropsPerS, SpeedMs = 28.0;
	// Its patch: the drops thickest at its middle, thinning out to its edge (each drop's own 8 cm round): the
	// washer's patch, RadiusM, a little inside it, a metre off. Its nozzle's cone is fixed: held closer the
	// patch is smaller (right up to her, a few cm, all of it on the spot), further off wider.
	const double EdgeCm = FMath::Clamp(RadiusM * 100.0 * 0.8, 10.0, 55.0);
	const double Spread = FMath::Atan(EdgeCm / 100.0);
	const double Dist = bHit ? FMath::Max(0.0, FVector::DotProduct(At - Nozzle, Dir)) : 300.0;
	JetDropsOwed = FMath::Min(JetDropsOwed + DropsPerS * Dt, 60.0);
	const int32 N = int32(JetDropsOwed);
	JetDropsOwed -= N;
	// Each drop's scrub: at the patch's middle a texel is struck most frames, so Rate of a full coat a second
	// comes off there in well under a second; its edge clears slowly (sweeping the jet, as a player does).
	const double Took = FMath::Clamp(Rate * 0.85, 0.05, 0.8);
	FVector U, V;
	Dir.FindBestAxisVectors(U, V);
	for (int32 I = 0; I < N; ++I)
	{
		// (Thickest at its middle: a random its radius.)
		const double Rr = Spread * FMath::FRand(), Ang = FMath::FRand() * UE_TWO_PI;
		const FVector D = (Dir + (U * FMath::Cos(Ang) + V * FMath::Sin(Ang)) * FMath::Tan(Rr)).GetSafeNormal();
		// (Strung out along its first frame's flight, so the stream reads whole, not in a frame's clumps.)
		// (Never past what it meets: the lance can be held right up to her.)
		const FVector P = Nozzle + D * FMath::Min(SpeedMs * 100.0 * Dt * FMath::FRand(), bHit ? FMath::Max(0.0, Dist * FMath::Cos(Rr) - 2.0) : 1e9);
		WaterDue.Add(F4(P, 3.0));
		WaterDue.Add(F4(D * SpeedMs * FMath::FRandRange(0.92, 1.04) * 100.0, Took));
	}
	JetDropsHalf += N;
	// (What it meets throws back its spray, and the mud it knocks off her: the drops' own doing, on the GPU, where
	// each strikes; told back here by ADIFlungMud.)
	if (WaterDue.Num() > 2 * 240) WaterDue.RemoveAt(0, WaterDue.Num() - 2 * 240);
}

bool UDIMudSubsystem::Daub(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal)
{
	FTruckMud* M = Find(Truck);
	int32 Face, Layer;
	double A, B;
	if (!M || M->Tile <= 0 || !Where(Truck, *M, WorldAt, WorldNormal, Face, Layer, A, B)) return false;
	M->WatchClock = Clock;
	Spot(*M, Face, Layer, A, B, 0.12, 1.0, 0.9);
	return true;
}

bool UDIMudSubsystem::Plaster(const ADITruck* Truck, int32 Globs)
{
	FTruckMud* M = Find(Truck);
	if (!M || !M->bHasBox || M->Tile <= 0) return false;
	M->WatchClock = Clock;
	FRandomStream R(1234);
	for (int32 I = 0; I < Globs; ++I)
	{
		// Low on her mostly (where a wheel throws it), on either side or an end; her outer layer.
		const double Y = FMath::Lerp(0.05, FMath::Min(1.8, M->Hi.y), FMath::Pow(R.FRand(), 1.6));
		const int32 Pick = R.RandRange(0, 9);
		const int32 Face = Pick < 4 ? 0 : (Pick < 8 ? 1 : (Pick < 9 ? 2 : 3));
		const int32 Layer = Face <= 1 ? 0 : (Face == 2 ? 0 : 2);
		Spot(*M, Face, Layer, R.FRand(), Y / FMath::Max(0.1, M->Hi.y), 0.06, 1.0, 0.5);
	}
	return true;
}

// ---- Her coat, read back ---------------------------------------------------------------------------

void UDIMudSubsystem::ReadBack(FTruckMud& M)
{
	if (M.Tile <= 0) return;
	ReadTile(M.Read, M.Tile);
	ReadTile(M.WheelRead, M.Tile + Tiles / 2); // her wheels' coat
}

void UDIMudSubsystem::ReadTile(FCoatRead& R, int32 Tile)
{
	if (!Atlas || Tile <= 0 || Tile > Tiles) return;
	if (R.bPending && R.Rb)
	{
		if (R.Rb->bDone.load())
		{
			R.Px = MoveTemp(R.Rb->Px);
			R.Got = Clock;
			R.bPending = false;
			R.Rb.Reset();
		}
		else
		{
			TSharedPtr<FMudReadback, ESPMode::ThreadSafe> Rb = R.Rb;
			ENQUEUE_RENDER_COMMAND(DIMudCoatPoll)([Rb](FRHICommandListImmediate&) {
				if (Rb->bDone.load() || !Rb->Rb.IsReady()) return;
				int32 Pitch = 0;
				const uint8* Src = static_cast<const uint8*>(Rb->Rb.Lock(Pitch));
				if (Src)
				{
					Rb->Px.SetNumUninitialized(TileSize * TileSize * 4);
					for (int32 Y = 0; Y < TileSize; ++Y) FMemory::Memcpy(&Rb->Px[Y * TileSize * 4], Src + size_t(Y) * Pitch * 4, TileSize * 4);
					// (RT_MudCoat's RGBA8 is B8G8R8A8 on the card: put it in R, G, B, A order.)
					if (Rb->bBgra)
						for (int32 I = 0; I < TileSize * TileSize * 4; I += 4) Swap(Rb->Px[I], Rb->Px[I + 2]);
				}
				Rb->Rb.Unlock();
				Rb->bDone.store(true);
			});
		}
		return;
	}
	if (Clock - R.Got < 0.25) return;
	FTextureRenderTargetResource* Res = Atlas->GameThread_GetRenderTargetResource();
	if (!Res) return;
	const int32 PerRow = AtlasSize / TileSize;
	const FIntVector At(((Tile - 1) % PerRow) * TileSize, ((Tile - 1) / PerRow) * TileSize, 0);
	R.Rb = MakeShared<FMudReadback, ESPMode::ThreadSafe>();
	R.bPending = true;
	TSharedPtr<FMudReadback, ESPMode::ThreadSafe> Rb = R.Rb;
	ENQUEUE_RENDER_COMMAND(DIMudCoatRead)([Rb, Res, At](FRHICommandListImmediate& RHICmdList) {
		if (FRHITexture* Tex = Res->GetRenderTargetTexture())
		{
			Rb->bBgra = Tex->GetFormat() == PF_B8G8R8A8;
			Rb->Rb.EnqueueCopy(RHICmdList, Tex, At, 0, FIntVector(TileSize, TileSize, 1));
		}
		else
			Rb->bDone.store(true);
	});
}

int32 UDIMudSubsystem::TileOf(const ADITruck* Truck) const
{
	for (const auto& It : Trucks)
		if (It.Key.Get() == Truck) return It.Value.Tile;
	return 0;
}

int32 UDIMudSubsystem::CoatRestarts(const ADITruck* Truck) const
{
	for (const auto& It : Trucks)
		if (It.Key.Get() == Truck) return It.Value.Restarts;
	return 0;
}

double UDIMudSubsystem::ReadAge(const ADITruck* Truck)
{
	FTruckMud* M = Find(Truck);
	if (!M) return 1e9;
	M->WatchClock = Clock;
	return M->Read.Px.Num() ? Clock - M->Read.Got : 1e9;
}

bool UDIMudSubsystem::Texel(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal, FVector4& Out)
{
	FTruckMud* M = Find(Truck);
	if (!M) return false;
	M->WatchClock = Clock;
	int32 Face, Layer;
	double A, B;
	if (M->Read.Px.Num() != TileSize * TileSize * 4 || !Where(Truck, *M, WorldAt, WorldNormal, Face, Layer, A, B)) return false;
	double U, V;
	MudCoatLayout::TileUV(Face, Layer, A, B, U, V);
	const int32 X = FMath::Clamp(int32(U * TileSize), 0, TileSize - 1), Y = FMath::Clamp(int32(V * TileSize), 0, TileSize - 1);
	const uint8* P = &M->Read.Px[(Y * TileSize + X) * 4];
	Out = FVector4(P[0] / 255.0, P[1] / 255.0, P[2] / 255.0, P[3] / 255.0);
	return true;
}

double UDIMudSubsystem::ThickAt(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal)
{
	FVector4 T;
	return Texel(Truck, WorldAt, WorldNormal, T) ? T.X : -1.0;
}

double UDIMudSubsystem::WashedAt(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal)
{
	FVector4 T;
	return Texel(Truck, WorldAt, WorldNormal, T) ? T.W : -1.0;
}

double UDIMudSubsystem::CoatVolume(const ADITruck* Truck)
{
	FTruckMud* M = Find(Truck);
	if (!M) return -1.0;
	M->WatchClock = Clock;
	if (M->Read.Px.Num() != TileSize * TileSize * 4) return -1.0;
	double Sum = 0.0;
	for (int32 Face = 0; Face < 6; ++Face)
		for (int32 Layer = 0; Layer < (Face <= 1 ? 2 : (Face <= 3 ? 3 : 2)); ++Layer)
		{
			int32 X0, Y0, W, H;
			MudCoatLayout::Region(Face, Layer, X0, Y0, W, H);
			double SA, SB;
			Spans(Face, M->Lo, M->Hi, SA, SB);
			double R = 0.0;
			for (int32 Y = Y0; Y < Y0 + H; ++Y)
				for (int32 X = X0; X < X0 + W; ++X) R += M->Read.Px[(Y * TileSize + X) * 4];
			Sum += R / 255.0 * (SA / W) * (SB / H);
		}
	return Sum * Thick;
}

double UDIMudSubsystem::Cover(const ADITruck* Truck, int32 Face, int32 Layer, double B0, double B1, double Over)
{
	FTruckMud* M = Find(Truck);
	if (!M) return -1.0;
	M->WatchClock = Clock;
	if (M->Read.Px.Num() != TileSize * TileSize * 4) return -1.0;
	int32 X0, Y0, W, H;
	MudCoatLayout::Region(Face, Layer, X0, Y0, W, H);
	int32 N = 0, In = 0;
	for (int32 Y = Y0; Y < Y0 + H; ++Y)
	{
		const double B = (Y - Y0 + 0.5) / H;
		if (B < B0 || B >= B1) continue;
		for (int32 X = X0; X < X0 + W; ++X)
		{
			++N;
			In += M->Read.Px[(Y * TileSize + X) * 4] >= Over * 255.0 ? 1 : 0;
		}
	}
	return N ? double(In) / N : 0.0;
}

double UDIMudSubsystem::WheelCover(const ADITruck* Truck, int32 I, int32 Part, double Over)
{
	FTruckMud* M = Find(Truck);
	if (!M) return -1.0;
	M->WatchClock = Clock;
	if (M->WheelRead.Px.Num() != TileSize * TileSize * 4 || I < 0 || I >= 8) return -1.0;
	// Her wheel tile's rows for that wheel (Tools/mud/coat.hlsl): 0-23 its outer wall (its rim's dish the
	// inner 0.6 of it), 24-39 its tread, 40-63 its inner wall.
	const int32 Y0 = I * 64 + (Part == 0 ? 24 : (Part == 3 ? 40 : 0));
	const int32 H = Part == 0 ? 16 : (Part == 2 ? 14 : 24);
	int32 N = 0, In = 0;
	for (int32 Y = Y0; Y < Y0 + H; ++Y)
		for (int32 X = 0; X < TileSize; ++X)
		{
			++N;
			In += M->WheelRead.Px[(Y * TileSize + X) * 4] >= Over * 255.0 ? 1 : 0;
		}
	return N ? double(In) / N : 0.0;
}

double UDIMudSubsystem::WheelWet(const ADITruck* Truck, int32 I, int32 Part, double Over)
{
	FTruckMud* M = Find(Truck);
	if (!M) return -1.0;
	M->WatchClock = Clock;
	if (M->WheelRead.Px.Num() != TileSize * TileSize * 4 || I < 0 || I >= 8) return -1.0;
	const int32 Y0 = I * 64 + (Part == 0 ? 24 : (Part == 3 ? 40 : 0));
	const int32 H = Part == 0 ? 16 : (Part == 2 ? 14 : 24);
	int32 N = 0;
	double Sum = 0.0;
	for (int32 Y = Y0; Y < Y0 + H; ++Y)
		for (int32 X = 0; X < TileSize; ++X)
		{
			const int32 At = (Y * TileSize + X) * 4;
			if (M->WheelRead.Px[At] < Over * 255.0) continue;
			++N;
			Sum += M->WheelRead.Px[At + 1] / 255.0;
		}
	return N ? Sum / N : -1.0;
}

// ---- Each frame --------------------------------------------------------------------------------------

void UDIMudSubsystem::Begin()
{
	bBegun = true;
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Drawn = World->SpawnActor<ADIFlungMud>(ADIFlungMud::StaticClass(), FTransform::Identity, Params);
	Atlas = LoadObject<UTextureRenderTarget2D>(nullptr, AtlasPath);
	if (!Atlas)
		{ UE_LOG(LogDIMud, Warning, TEXT("[DeadIron] %s missing: run Tools/ue_build_mud.py. No mud on the trucks."), AtlasPath); }
	else if (Atlas->SizeX != AtlasSize || Atlas->SizeY != AtlasSize || Atlas->RenderTargetFormat != RTF_RGBA8)
	{
		UE_LOG(LogDIMud, Warning, TEXT("[DeadIron] %s is %dx%d, not %d square RGBA8: run Tools/ue_build_mud.py again. No mud coat."), AtlasPath,
			Atlas->SizeX, Atlas->SizeY, AtlasSize);
		Atlas = nullptr;
	}
	if (Drawn) Drawn->Start(Atlas);

	// The drive check (-DIMudDriveTest): a Ranger driven through a bog, a camera by her rear wheel.
	ADIMudDriveTest::StartIfAsked(World);

	// The packaged game's check rides on the props check (Tools/shed/props_test.ps1), which quits after its wait.
	const TCHAR* Cmd = FCommandLine::Get();
	if ((FParse::Param(Cmd, TEXT("DIPropCheck")) || FCString::Strifind(Cmd, TEXT("-DIPropCheck="))) && World->GetNetMode() != NM_Client)
	{
		float Wait = 15.f;
		FParse::Value(Cmd, TEXT("DIPropCheck="), Wait);
		CheckAt = FMath::Max(7.0, double(Wait) - 1.5);
		UE_LOG(LogDIMud, Log, TEXT("DI TEST start: mud in %.0f s"), CheckAt);
	}
}

int32 UDIMudSubsystem::FreeTile() const
{
	if (!Atlas) return 0;
	// (Tiles 1..8 her body's coat, 9..16 her wheels', each her own tile + 8.)
	for (int32 T = 1; T <= Tiles / 2; ++T)
	{
		bool bTaken = false;
		for (const auto& It : Trucks) bTaken |= It.Value.Tile == T;
		for (const auto& It : BikeCoats) bTaken |= It.Value.Tile == T;   // [Bikes M8]
		if (!bTaken) return T;
	}
	return 0; // more trucks than tiles: she flings mud but has no coat (until ShareTiles gives her one)
}

void UDIMudSubsystem::GiveTile(FTruckMud& M, int32 Tile)
{
	// Her tile starts clean (whatever was in it was another truck's), and every part and wheel is told it again.
	M.Tile = Tile;
	M.bCleanNow = true;
	M.bPlaceAll = true;
	M.Placed.Reset();
	M.WheelMesh.Reset();
	M.Read = FCoatRead();
	M.WheelRead = FCoatRead();
}

void UDIMudSubsystem::DropTile(FTruckMud& M)
{
	// Her parts and wheels show no coat (tile 0) rather than the next truck's.
	for (const auto& P : M.Placed)
		if (UStaticMeshComponent* C = P.Key.Get()) C->SetCustomPrimitiveDataFloat(CpdTile, 0.f);
	for (const TWeakObjectPtr<UStaticMeshComponent>& W : M.WheelMesh)
		if (UStaticMeshComponent* C = W.Get()) C->SetCustomPrimitiveDataFloat(CpdTile, 0.f);
	M.Tile = 0;
	M.bPlaceAll = true;
	M.Placed.Reset();
	M.WheelMesh.Reset();
	M.Read = FCoatRead();
	M.WheelRead = FCoatRead();
}

void UDIMudSubsystem::ShareTiles(const TArray<TObjectPtr<ADITruck>>& All, const FVector& Eye)
{
	for (int32 Pass = 0; Pass < Tiles / 2; ++Pass)
	{
		FTruckMud* Near = nullptr;
		FTruckMud* Far = nullptr;
		double NearD = 1e30, FarD = -1.0;
		for (const TObjectPtr<ADITruck>& P : All)
		{
			ADITruck* T = P.Get();
			if (!IsValid(T) || T->Wheels().Num() == 0) continue;
			FTruckMud* M = Trucks.Find(T);
			if (!M) continue;
			const double D = FVector::Dist(T->GetActorLocation(), Eye);
			if (M->Tile > 0)
			{
				if (D > FarD) { FarD = D; Far = M; }
			}
			else if (D < NearD) { NearD = D; Near = M; }
		}
		// (20 m nearer, so two trucks at about the same distance don't swap coats back and forth.)
		if (!Near || !Far || NearD + 2000.0 > FarD) return;
		const int32 Tile = Far->Tile;
		UE_LOG(LogDIMud, Log, TEXT("DI MUD: coat tile %d to a truck %.0f m off, from one %.0f m off"), Tile, NearD / 100.0, FarD / 100.0);
		DropTile(*Far);
		GiveTile(*Near, Tile);
	}
}

bool UDIMudSubsystem::CoatPart(const ADITruck* Truck, const UStaticMeshComponent* C, const FTransform& Design, FBox* OutBox)
{
	// Her own shown parts only: not her wheels (their own tile), nor a rope, strap, cable or hose drawn on her
	// (spline pieces that sway and come and go as it's laid: 0.13.0's off-screen wash test lost her coat as her
	// box was built again round them, and a box that moves starts her coat again), nor an instanced mesh's
	// spares parked far off, nor anything bigger than a truck.
	if (!C || !C->IsVisible() || C->bHiddenInGame || !C->GetStaticMesh() || Truck->IsWheelMesh(C) || C->IsA<USplineMeshComponent>()) return false;
	const FBox U = C->CalcBounds(C->GetComponentTransform().GetRelativeTransform(Design)).GetBox();
	if (!U.IsValid || U.GetSize().GetMax() > 1500.0 || U.ComputeSquaredDistanceToPoint(FVector::ZeroVector) > FMath::Square(1500.0)) return false;
	if (OutBox) *OutBox = U;
	return true;
}

void UDIMudSubsystem::BuildBox(ADITruck* Truck, FTruckMud& M)
{
	const FTransform Design = Truck->DesignFrame();
	TArray<UStaticMeshComponent*> Meshes;
	Truck->GetComponents<UStaticMeshComponent>(Meshes);
	FBox All(ForceInit);
	int32 Parts = 0;
	for (UStaticMeshComponent* C : Meshes)
	{
		// Her part's box in her design frame (Unreal axes, cm) and then the sim's (m).
		FBox U;
		if (!CoatPart(Truck, C, Design, &U)) continue;
		All += FBox(FVector(U.Min.X, U.Min.Z, U.Min.Y) / 100.0, FVector(U.Max.X, U.Max.Z, U.Max.Y) / 100.0);
		++Parts;
	}
	M.PartsSeen = Parts;
	if (!All.IsValid) return;
	FVector Lo = All.Min - FVector(0.1), Hi = All.Max + FVector(0.1);
	// Across her, no wider than her body: her wheels' outsides and 20 cm. Her mirrors (a Ranger's to 1.51 m out,
	// her body's sides 1.06-1.25 m) and her steps widened her box to 3.2 m, so her outer eighth (her side's skin,
	// the coat's outer layer) began outside her body: the mud on her sides was filed with her arch walls', and her
	// mirrors and steps beyond take none.
	M.bBoxByWheels = false;
	{
		const FTransform Inv = Design.Inverse();
		double Left = 1e9, Right = -1e9;
		for (const FDIDrawnWheel& Wl : Truck->Wheels())
		{
			if (Wl.Radius <= 0) continue;
			const double X = Inv.TransformPosition(Wl.Hub).X / 100.0;
			Left = FMath::Min(Left, X - 0.5 * double(Wl.Width));
			Right = FMath::Max(Right, X + 0.5 * double(Wl.Width));
		}
		if (Right > Left)
		{
			Lo.X = FMath::Max(Lo.X, Left - 0.2);
			Hi.X = FMath::Min(Hi.X, Right + 0.2);
			M.bBoxByWheels = true;
		}
	}
	const V3 NewLo(Lo.X, 0.0, Lo.Z), NewHi(Hi.X, Hi.Y, Hi.Z);
	// Her coat stays on her when a part comes off, unless her bounds changed (then it starts again).
	if (!M.bHasBox || (NewLo - M.Lo).Length() > 0.05 || (NewHi - M.Hi).Length() > 0.05)
	{
		// (Said each time, so a coat that vanishes in a test run says why.)
		if (M.bHasBox)
		{
			UE_LOG(LogDIMud, Log, TEXT("DI MUD: %s coat box changed (%d parts; low %s -> %s, high %s -> %s m): her coat starts again"), *Truck->GetName(), Parts,
				*FVector(M.Lo.x, M.Lo.y, M.Lo.z).ToString(), *FVector(NewLo.x, NewLo.y, NewLo.z).ToString(), *FVector(M.Hi.x, M.Hi.y, M.Hi.z).ToString(),
				*FVector(NewHi.x, NewHi.y, NewHi.z).ToString());
		}
		if (M.bHasBox) ++M.Restarts;
		M.bCleanNow = true;
		M.bPlaceAll = true;
	}
	M.Lo = NewLo;
	M.Hi = NewHi;
	M.bHasBox = true;
	if (!bSaidHello)
	{
		bSaidHello = true;
		UE_LOG(LogDIMud, Log, TEXT("DI MUD: %s coat box %.2f x %.2f x %.2f m from %d parts, coat tile %d"), *Truck->GetName(), Hi.X - Lo.X, Hi.Y, Hi.Z - Lo.Z, Parts, M.Tile);
	}
}

void UDIMudSubsystem::TileFrame(ADITruck* Truck, FTruckMud& M, double Dt, FVector4f* Out, FVector4f* WheelOut)
{
	// 0: in use, wash it all off now, wetness kept this frame, her box's height.
	const float Dry = float(FMath::Exp(-UE_LN2 * Dt / DryHalfLife));
	Out[0] = FVector4f(1.f, M.bCleanNow ? 1.f : 0.f, Dry, float(M.Hi.y));
	// Her wheels' tile (Tools/mud/niagara_mud.hlsl, COAT_STAGE): in use, washed with her, w -1 a wheel tile.
	WheelOut[0] = FVector4f(1.f, M.bCleanNow ? 1.f : 0.f, Dry, -1.f);
	M.bCleanNow = false;
	float Keep[WetBands], Most[WetBands], Unwash[WetBands];
	for (int32 I = 0; I < WetBands; ++I)
	{
		Keep[I] = 1.f;
		Most[I] = 1.f;
		Unwash[I] = 0.f;
	}
	// The wetness system washes her by height bands (a ford, rain; Docs/Wet.md): where a band's dirt drops,
	// the coat in that band drops with it. Her band's dirt is how thick her coat there may get: the bands are
	// sent to every machine, so each one's coat on her is about as muddy as the others'.
	UDIWetSubsystem* Wet = UDIWetSubsystem::Get(this);
	FBodyWet Now;
	if (Wet && Wet->BodyOf(Truck, Now))
	{
		for (int32 I = 0; I < WetBands; ++I) Most[I] = float(FMath::Clamp(0.55 + 0.6 * Now.Dirt[size_t(I)], 0.55, 1.0));
		if (M.LastDirt.Num() != WetBands)
		{
			M.LastDirt.SetNum(WetBands);
			for (int32 I = 0; I < WetBands; ++I) M.LastDirt[I] = Now.Dirt[size_t(I)];
		}
		// (The pressure washer's jet on her: it scrubs her coat where it hits, not band by band.)
		// (Looked at each half second: the bands come over the network rounded, and a frame's step down of a
		// rounding is no wash. Real washing, a ford or rain, takes off well over 1% in that time.)
		const bool bJet = Clock - M.ScrubClock < 2.0;
		const bool bLook = Clock - M.DirtClock >= 0.5;
		if (bLook) M.DirtClock = Clock;
		for (int32 I = 0; I < WetBands && bLook; ++I)
		{
			const double Was = M.LastDirt[I], Is = Now.Dirt[size_t(I)];
			M.LastDirt[I] = Is;
			if (bJet) continue;
			const double Drop = Was - Is;
			// (Muddier again, out in the mud: what the pressure washer washed in that band is covered again.)
			if (Drop < -0.02) Unwash[I] = 0.5f;
			if (Drop > 0.01) Keep[I] = float(FMath::Clamp(1.0 - Drop / FMath::Max(Was, 0.15), 0.0, 1.0));
		}
	}
	// (Her streaks, splats of their own (FDIMudStuck), washed with her coat band by band; the bands were looked at
	// each half second, so a band's drop is taken once.)
	if (Drawn)
		for (int32 I = 0; I < WetBands; ++I)
			if (Keep[I] < 1.f)
			{
				Drawn->Stuck().WashTruck(Truck, I * 0.25, I == WetBands - 1 ? 100.0 : (I + 1) * 0.25, Keep[I]);
				Drawn->Clumps().WashTruck(Truck, I * 0.25, I == WetBands - 1 ? 100.0 : (I + 1) * 0.25, Keep[I]);
			}
	for (int32 Q = 0; Q < 2; ++Q)
	{
		Out[1 + Q] = FVector4f(Keep[Q * 4], Keep[Q * 4 + 1], Keep[Q * 4 + 2], Keep[Q * 4 + 3]);
		Out[3 + Q] = FVector4f(Most[Q * 4], Most[Q * 4 + 1], Most[Q * 4 + 2], Most[Q * 4 + 3]);
		Out[5 + Q] = FVector4f(Unwash[Q * 4], Unwash[Q * 4 + 1], Unwash[Q * 4 + 2], Unwash[Q * 4 + 3]);
	}
	// Her wheels, by slot: washed as her lowest band (1, 2), and the mud each tread carries, packing it (3, 4).
	float Load[8] = {};
	// (Each: its grooves' packing x 999, whole, + its loose load, the fraction: niagara_mud.hlsl's wheel tile.)
	for (int32 I = 0; I < FMath::Min(8, Truck->Wheels().Num()); ++I)
	{
		const int64 Id = WheelId(Truck, I);
		Load[I] = float(FMath::FloorToDouble(FMath::Clamp(MudFling.Packed(Id), 0.0, 1.0) * 999.0) + FMath::Min(0.999, FMath::Clamp(MudFling.Loose(Id), 0.0, 1.0)));
		// (Its grooves fill as layers of mud from their floor up to its lugs' tops, then, wet, over them (Caked, the
		// second unit), riding on the wheel: FDIMudClumps.)
		if (Drawn) Drawn->Clumps().Tread(const_cast<ADITruck*>(Truck), I, Truck->Wheels()[I], MudFling.Packed(Id) + MudFling.Caked(Id));
	}
	// (Its walls and its rim's dish are mudded only by what strikes them: its bits, and the bog pushed onto them as it
	// rolls, the Fling's smears.) 1, 2: in a ford, each slot washed as deep as the water stands at its foot, all the
	// way round as it turns (MudFordWash): the share of its radius under water x 1000, whole, and this frame's wash.
	float Ford[8] = {};
	for (int32 I = 0; I < FMath::Min(8, Truck->Wheels().Num()); ++I)
	{
		const FDIDrawnWheel& Wl = Truck->Wheels()[I];
		const DeadIronSim::FMudFordWash Fw = DeadIronSim::MudFordWash(Wl.WaterDepth, Wl.Radius > 0 ? Wl.Radius : 0.4, Wl.Spin, Dt);
		Ford[I] = float(FMath::FloorToDouble(Fw.Under * 1000.0) + FMath::Min(0.999, Fw.Wash));
	}
	WheelOut[1] = FVector4f(Ford[0], Ford[1], Ford[2], Ford[3]);
	WheelOut[2] = FVector4f(Ford[4], Ford[5], Ford[6], Ford[7]);
	WheelOut[3] = FVector4f(Load[0], Load[1], Load[2], Load[3]);
	WheelOut[4] = FVector4f(Load[4], Load[5], Load[6], Load[7]);
	// 5: how far the tread's packing goes toward its load this frame (filling over about 20 s), and clearing;
	// the coat kept (washed as her lowest band).
	WheelOut[5] = FVector4f(float(1.0 - FMath::Exp(-Dt / 20.0)), float(1.0 - FMath::Exp(-Dt / 4.0)), Keep[0], 0.f);
	// 6: how deep each is down in the ground now, the share of its radius: slots 0-3 x 999, whole, + slots 4-7 x 0.999,
	// the fraction. Its walls are mudded as far in from the shoulder as it sinks (the person, 15 Dec 2026: "only the
	// part of the tyre wall which has been submerged in mud should go brown. So it it goes 4 inches into mud then
	// there should be 4 inches of dirt on the tyre wall"); its coat keeps the deepest it has been.
	float Sunk[8] = {};
	for (int32 I = 0; I < FMath::Min(8, Truck->Wheels().Num()); ++I)
	{
		const FDIDrawnWheel& Wl = Truck->Wheels()[I];
		Sunk[I] = Wl.Radius > 0.f ? FMath::Clamp(Wl.Sink / Wl.Radius, 0.f, 1.f) : 0.f;
	}
	for (int32 K = 0; K < 4; ++K) WheelOut[6][K] = FMath::FloorToFloat(Sunk[K] * 999.f) + FMath::Min(0.999f, Sunk[K + 4] * 0.999f);
}

void UDIMudSubsystem::PlaceWheels(ADITruck* Truck, FTruckMud& M)
{
	// Each drawn wheel's mesh (the nearest to its hub) gets its own coat, turning with it (Tools/mud/coat.hlsl):
	// its axle and hub along it, a line square to the axle fixed in its frame and its radius, and its tread's
	// half width (+ if its axle points out of her), all in its mesh's own units; and its slot in her wheel tile.
	const TArray<FDIDrawnWheel>& Wheels = Truck->Wheels();
	const int32 N = FMath::Min(8, Wheels.Num());
	TArray<UStaticMeshComponent*> Meshes;
	Truck->GetComponents<UStaticMeshComponent>(Meshes);
	Meshes.RemoveAll([Truck](UStaticMeshComponent* C) { return !C || !Truck->IsWheelMesh(C); });
	bool bSame = M.WheelMesh.Num() == N;
	for (int32 I = 0; bSame && I < N; ++I) bSame = M.WheelMesh[I].IsValid() || Wheels[I].Radius <= 0;
	if (bSame && !M.bPlaceAll) return;
	M.WheelMesh.Init(nullptr, N);
	M.WheelSlot.Init(-1, N);
	M.WheelRef.Init(FVector::ZeroVector, N);
	M.WheelOut.Init(false, N);
	const FTransform F = Truck->DesignFrame();
	const FVector Up = F.GetUnitAxis(EAxis::Z);
	FVector Middle = FVector::ZeroVector;
	for (int32 I = 0; I < N; ++I) Middle += Wheels[I].Hub / FMath::Max(1, N);
	for (int32 I = 0; I < N; ++I)
	{
		const FDIDrawnWheel& W = Wheels[I];
		if (W.Radius <= 0) continue;
		UStaticMeshComponent* Best = nullptr;
		double BestD = 60.0 * 60.0;
		for (UStaticMeshComponent* C : Meshes)
			if (FVector::DistSquared(C->Bounds.Origin, W.Hub) < BestD)
			{
				BestD = FVector::DistSquared(C->Bounds.Origin, W.Hub);
				Best = C;
			}
		if (!Best) continue;
		const FTransform& T = Best->GetComponentTransform();
		const double S = FMath::Max(1e-3, T.GetScale3D().GetAbsMax());
		const FVector AxleW = FVector::CrossProduct(Up, W.Forward).GetSafeNormal();
		const FVector AxleL = T.InverseTransformVectorNoScale(AxleW).GetSafeNormal();
		const FVector RefL = FVector::CrossProduct(AxleL, FMath::Abs(AxleL.X) < 0.9 ? FVector::XAxisVector : FVector::YAxisVector).GetSafeNormal();
		const FVector HubL = T.InverseTransformPosition(W.Hub);
		const double Along = FVector::DotProduct(AxleL, HubL);
		if ((HubL - AxleL * Along).Size() * S > 3.0)
		{
			UE_LOG(LogDIMud, Warning, TEXT("[DeadIron] mud: %s wheel %d's mesh is %.0f cm off its axle: its coat will smear."), *Truck->GetName(), I,
				(HubL - AxleL * Along).Size() * S);
		}
		const bool bOut = FVector::DotProduct(AxleW, W.Hub - Middle) > 0;
		Best->SetCustomPrimitiveDataVector4(CpdCoatX, FVector4(AxleL.X, AxleL.Y, AxleL.Z, Along));
		// (Its radius as modelled, in its mesh's own units, when that is near her spec's: the tread's band and its
		// lugs' depth are read against it (Tools/mud/coat.hlsl, mud_look.hlsl). At the spec's radius the lugs stood
		// proud of it and their tops read as never mudded.)
		double RadL = W.Radius * 100.0 / S;
		{
			const FBoxSphereBounds Lb = Best->CalcBounds(FTransform::Identity);
			const FVector E = Lb.BoxExtent;
			const FVector A = AxleL.GetAbs();
			const int32 Ax = A.X >= FMath::Max(A.Y, A.Z) ? 0 : (A.Y >= A.Z ? 1 : 2);
			double Most = 0.0;
			for (int32 K = 0; K < 3; ++K)
			{
				if (K != Ax) Most = FMath::Max(Most, E[K]);
			}
			if (Most > 0.8 * RadL && Most < 1.3 * RadL) RadL = Most;
		}
		Best->SetCustomPrimitiveDataVector4(CpdCoatZ, FVector4(RefL.X, RefL.Y, RefL.Z, RadL));
		Best->SetCustomPrimitiveDataFloat(CpdTile, float(17 + 8 * (M.Tile - 1) + I));
		Best->SetCustomPrimitiveDataFloat(CpdHeight, float((bOut ? 0.5 : -0.5) * W.Width * 100.0 / S));
		M.WheelMesh[I] = Best;
		// (Her wheels take no decals: they have their own coat, turning with them; her streaks' boxes beside them
		// reach over their walls.)
		if (Best) Best->bReceivesDecals = false;
		M.WheelSlot[I] = I;
		M.WheelRef[I] = RefL;
		M.WheelOut[I] = bOut;
	}
}

// ---- [Bikes M8] the bikes' coats ----
// A bike's coat is a truck's body coat (the same tile, splats and look, Tools/mud/coat.hlsl): its box round its frame,
// forks and swingarm in its own frame (x across it, y up from its floor, z along it), built once when it takes a
// tile (its parts move with the suspension and the bars, but stay inside it). Its wheels turn, so they take none
// (their tyres show the ground's mud as a truck's wet marks do not: left for later). The lean-to's washer scrubs it
// as it does a truck (the jet's drops scrub any coat box they strike in, niagara_mud.hlsl); a ford washes it up to
// the water at its wheels; it dries as a truck's does.
void UDIMudSubsystem::BikeCoat(ADIBike* Bike, double Dt, FMudFeed& Feed)
{
	FBikeMud* Mp = BikeCoats.Find(Bike);
	if (!Mp || Mp->Tile <= 0) return;
	FBikeMud& M = *Mp;
	const FTransform& Her = Bike->GetActorTransform();
	TArray<UStaticMeshComponent*> Meshes;
	Bike->GetComponents<UStaticMeshComponent>(Meshes);
	auto OnCoat = [&](const UStaticMeshComponent* C) {
		return C && C->IsVisible() && !C->bHiddenInGame && C->GetStaticMesh() && !Bike->IsWheelMesh(C) && !C->IsA<USplineMeshComponent>();
	};
	if (!M.bHasBox)
	{
		FBox All(ForceInit);
		for (UStaticMeshComponent* C : Meshes)
		{
			if (!OnCoat(C)) continue;
			const FBox U = C->CalcBounds(C->GetComponentTransform().GetRelativeTransform(Her)).GetBox();
			if (U.IsValid && U.GetSize().GetMax() < 400.0) All += U;
		}
		if (!All.IsValid) return;
		// (Actor frame, cm, z up. Which of its x and y runs along it is read off its wheels: the rear hub to the
		// front's; 20 Dec, the first PC run, found the box 2.03 m across and 1.13 m long with x taken as along.)
		ADIBike::FMudWheel Hw[2];
		if (Bike->MudWheels(Hw))
		{
			const FVector D = Her.InverseTransformPosition(Hw[0].Hub) - Her.InverseTransformPosition(Hw[1].Hub);
			M.bAlongY = FMath::Abs(D.Y) > FMath::Abs(D.X);
		}
		else M.bAlongY = All.GetSize().Y > All.GetSize().X;
		const double AlongLo = M.bAlongY ? All.Min.Y : All.Min.X, AlongHi = M.bAlongY ? All.Max.Y : All.Max.X;
		const double AcrossLo = M.bAlongY ? All.Min.X : All.Min.Y, AcrossHi = M.bAlongY ? All.Max.X : All.Max.Y;
		// (8 cm round it, as a truck's 10.)
		M.FloorCm = All.Min.Z - 8.0;
		M.Lo = V3((AcrossLo - 8.0) / 100.0, 0.0, (AlongLo - 8.0) / 100.0);
		M.Hi = V3((AcrossHi + 8.0) / 100.0, (All.Max.Z + 8.0 - M.FloorCm) / 100.0, (AlongHi + 8.0) / 100.0);
		M.bHasBox = true;
		M.bCleanNow = true;
		M.bPlaceAll = true;
		UE_LOG(LogDIMud, Log, TEXT("DI MUD: bike %s coat box %.2f x %.2f x %.2f m, coat tile %d"), *Bike->GetName(), M.Hi.x - M.Lo.x, M.Hi.y, M.Hi.z - M.Lo.z, M.Tile);
	}
	const FVector Ax = Her.GetUnitAxis(M.bAlongY ? EAxis::X : EAxis::Y), Ay = Her.GetUnitAxis(EAxis::Z), Az = Her.GetUnitAxis(M.bAlongY ? EAxis::Y : EAxis::X);
	const FVector O = Her.TransformPosition(FVector(0, 0, M.FloorCm));
	M.Vel = M.bHasLast ? (O - M.LastOrigin) / Dt : FVector::ZeroVector;
	if (M.Vel.SizeSquared() > 6000.0 * 6000.0) M.Vel = FVector::ZeroVector;
	M.LastOrigin = O;
	M.bHasLast = true;
	// Its row, as a truck's (niagara_mud.hlsl, five float4).
	Feed.Trucks.Add(F4(O - Feed.Origin, M.Tile));
	Feed.Trucks.Add(F4(Ax, M.Lo.x));
	Feed.Trucks.Add(F4(Ay, M.Hi.y));
	Feed.Trucks.Add(F4(Az, M.Lo.z));
	Feed.Trucks.Add(FVector4f(float(M.Hi.x), float(M.Hi.z), float(FVector::DotProduct(M.Vel, Az)), float(FVector::DotProduct(M.Vel, Ax))));
	++Feed.TruckCount;
	// Its tile: in use, washed clean now (a new one's), drying; a ford washes it band by band (a quarter metre
	// each, as a truck's) up to the water standing at its wheels, while it moves through (still in it, slowly).
	FVector4f* Out = &Feed.Tiles[(M.Tile - 1) * TileFloats];
	const float Dry = float(FMath::Exp(-UE_LN2 * Dt / DryHalfLife));
	Out[0] = FVector4f(1.f, M.bCleanNow ? 1.f : 0.f, Dry, float(M.Hi.y));
	M.bCleanNow = false;
	ADIBike::FMudWheel Bw[2];
	double Water = 0.0;
	if (Bike->MudWheels(Bw)) Water = FMath::Max(double(Bw[0].Water), double(Bw[1].Water));
	const double Moving = FMath::Clamp(M.Vel.Size() / 300.0, 0.15, 1.0);
	float Keep[8], Most[8], Unwash[8];
	for (int32 I = 0; I < 8; ++I)
	{
		const double Under = FMath::Clamp((Water - I * 0.25) / 0.25, 0.0, 1.0);
		Keep[I] = float(FMath::Exp(-Dt * Moving * Under / 3.0));
		Most[I] = 1.f;
		Unwash[I] = 0.f;
	}
	for (int32 Q = 0; Q < 2; ++Q)
	{
		Out[1 + Q] = FVector4f(Keep[Q * 4], Keep[Q * 4 + 1], Keep[Q * 4 + 2], Keep[Q * 4 + 3]);
		Out[3 + Q] = FVector4f(Most[Q * 4], Most[Q * 4 + 1], Most[Q * 4 + 2], Most[Q * 4 + 3]);
		Out[5 + Q] = FVector4f(Unwash[Q * 4], Unwash[Q * 4 + 1], Unwash[Q * 4 + 2], Unwash[Q * 4 + 3]);
	}
	// Its parts: where each is on its coat (custom primitive data, as PlaceParts gives a truck's), again when one
	// moved on it (the bars, the forks, the swingarm: most frames while it rides, so only past a centimetre).
	const double Lx = FMath::Max(1e-3, M.Hi.x - M.Lo.x), Lz = FMath::Max(1e-3, M.Hi.z - M.Lo.z);
	// The look's wheels along its box (front, none, rear) and radius, its box, its hubs' height (Tools/mud/mud_look.hlsl).
	FVector4 Arch(-1, -1, -1, 0);
	// (Its outside, from the middle of its box: as wide as its pegs and bars, not only its tyres.)
	double HubY = 0;
	const double HalfOut = 0.5 * Lx;
	if (Bw[0].Radius > 0 && Bw[1].Radius > 0)
	{
		const FVector Fh = Her.InverseTransformPosition(Bw[0].Hub), Rh = Her.InverseTransformPosition(Bw[1].Hub);
		const double Fa = ((M.bAlongY ? Fh.Y : Fh.X) / 100.0 - M.Lo.z) / Lz, Ra = ((M.bAlongY ? Rh.Y : Rh.X) / 100.0 - M.Lo.z) / Lz;
		Arch = FVector4(FMath::Min(Fa, Ra), -1, FMath::Max(Fa, Ra), FMath::Max(Bw[0].Radius, Bw[1].Radius) * 100.0);
		HubY = 0.5 * (Fh.Z + Rh.Z) - M.FloorCm;
	}
	const FVector4 Box(Lz * 100.0, Lx * 100.0, HubY, FMath::Min(999.0, HalfOut * 100.0));
	for (UStaticMeshComponent* P : Meshes)
	{
		if (!OnCoat(P)) continue;
		const FTransform Rel = P->GetComponentTransform().GetRelativeTransform(Her);
		const FTransform* Was = M.Placed.Find(P);
		if (!M.bPlaceAll && Was && Was->Equals(Rel, 1.0)) continue;
		M.Placed.Add(P, Rel);
		const FQuat R = P->GetComponentQuat();
		const FVector S = P->GetComponentScale();
		const FVector T = P->GetComponentLocation();
		const FVector Cx = S * R.UnrotateVector(Ax) / (100.0 * Lx);
		const FVector Cz = S * R.UnrotateVector(Az) / (100.0 * Lz);
		const double Wx = (M.Lo.x - FVector::DotProduct(Ax, T - O) / 100.0) / Lx;
		const double Wz = (M.Lo.z - FVector::DotProduct(Az, T - O) / 100.0) / Lz;
		const FVector N = S * R.UnrotateVector(Ay);
		P->SetCustomPrimitiveDataVector4(CpdWetPlane, FVector4(N.X, N.Y, N.Z, FVector::DotProduct(Ay, O - T)));
		P->SetCustomPrimitiveDataVector4(CpdCoatX, FVector4(Cx.X, Cx.Y, Cx.Z, Wx));
		P->SetCustomPrimitiveDataVector4(CpdCoatZ, FVector4(Cz.X, Cz.Y, Cz.Z, Wz));
		P->SetCustomPrimitiveDataFloat(CpdTile, float(M.Tile));
		P->SetCustomPrimitiveDataFloat(CpdHeight, float(M.Hi.y * 100.0));
		P->SetCustomPrimitiveDataVector4(CpdArch, Arch);
		P->SetCustomPrimitiveDataVector4(CpdBox, Box);
	}
	M.bPlaceAll = false;
}

int32 UDIMudSubsystem::BikeTileOf(const ADIBike* Bike) const
{
	// (Here, not in the header: a weak pointer to a bike needs the whole ADIBike.)
	const FBikeMud* M = BikeCoats.Find(const_cast<ADIBike*>(Bike));
	return M && M->bHasBox ? M->Tile : 0;
}

void UDIMudSubsystem::DropBikeTile(FBikeMud& M)
{
	for (const auto& P : M.Placed)
		if (UStaticMeshComponent* C = P.Key.Get()) C->SetCustomPrimitiveDataFloat(CpdTile, 0.f);
	M = FBikeMud();
}

void UDIMudSubsystem::PlaceParts(ADITruck* Truck, FTruckMud& M)
{
	const FTransform Design = Truck->DesignFrame();
	const FTransform& Her = Truck->GetActorTransform();
	const FVector O = Design.GetLocation();
	const FVector Ax = Design.GetUnitAxis(EAxis::X), Az = Design.GetUnitAxis(EAxis::Y), Up = Design.GetUnitAxis(EAxis::Z);
	const double Lx = FMath::Max(1e-3, M.Hi.x - M.Lo.x), Lz = FMath::Max(1e-3, M.Hi.z - M.Lo.z);
	const FTransform Inv = Design.Inverse();
	// Her wheels for the flicks (thrown out round each arch): front, rear and a middle axle along her coat box
	// (0..1, -1 none), their radius and their hubs' height above her ground line, cm.
	double Front = 2, Rear = -1, Mid = -1, Radius = 0, HubY = 0;
	// And how far her wheels' outsides are from the middle of her coat box across her (m): the look's "her
	// outside", which her mirrors and steps don't widen as they do her box (Docs/Mud.md, "Where it can reach").
	double HalfOut = 0;
	const double MiddleX = 0.5 * (M.Lo.x + M.Hi.x);
	int32 NHub = 0;
	TArray<double, TInlineAllocator<8>> Alongs;
	for (const FDIDrawnWheel& W : Truck->Wheels())
	{
		if (W.Radius <= 0) continue;
		const FVector L = Inv.TransformPosition(W.Hub) / 100.0;
		const double A = (L.Y - M.Lo.z) / Lz;
		Alongs.Add(A);
		Front = FMath::Min(Front, A);
		Rear = FMath::Max(Rear, A);
		Radius = FMath::Max(Radius, double(W.Radius));
		HalfOut = FMath::Max(HalfOut, FMath::Abs(L.X - MiddleX) + 0.5 * double(W.Width));
		HubY += L.Z;
		++NHub;
	}
	for (double A : Alongs)
		if (A > Front + 0.08 && A < Rear - 0.08) Mid = A;
	const FVector4 Arch = NHub ? FVector4(Front, Mid, Rear, Radius * 100.0) : FVector4(-1, -1, -1, 0);
	const FVector4 Box(Lz * 100.0, Lx * 100.0, NHub ? HubY / NHub * 100.0 : 0.0, 0.0);
	// (Her wheels may not have been drawn yet when she is first placed: set every part again once they are.)
	if (!Arch.Equals(M.LastArch, 0.01))
	{
		M.LastArch = Arch;
		M.bPlaceAll = true;
	}
	TArray<UStaticMeshComponent*> Meshes;
	Truck->GetComponents<UStaticMeshComponent>(Meshes);
	for (UStaticMeshComponent* P : Meshes)
	{
		if (!P || !P->IsVisible() || Truck->IsWheelMesh(P)) continue;
		// Only parts that moved on her (an axle, a door) need it again, or all when her coat box changed.
		const FTransform Rel = P->GetComponentTransform().GetRelativeTransform(Her);
		const FTransform* Was = M.Placed.Find(P);
		if (!M.bPlaceAll && Was && Was->Equals(Rel, 0.01)) continue;
		M.Placed.Add(P, Rel);
		// A covector of the part's own frame for a direction D of hers: S R^-1 D (the wet marks' sum).
		const FQuat R = P->GetComponentQuat();
		const FVector S = P->GetComponentScale();
		const FVector T = P->GetComponentLocation();
		const FVector Cx = S * R.UnrotateVector(Ax) / (100.0 * Lx);
		const FVector Cz = S * R.UnrotateVector(Az) / (100.0 * Lz);
		const double Wx = (M.Lo.x - FVector::DotProduct(Ax, T - O) / 100.0) / Lx;
		const double Wz = (M.Lo.z - FVector::DotProduct(Az, T - O) / 100.0) / Lz;
		const FVector N = S * R.UnrotateVector(Up);
		P->SetCustomPrimitiveDataVector4(CpdWetPlane, FVector4(N.X, N.Y, N.Z, FVector::DotProduct(Up, O - T)));
		P->SetCustomPrimitiveDataVector4(CpdCoatX, FVector4(Cx.X, Cx.Y, Cx.Z, Wx));
		P->SetCustomPrimitiveDataVector4(CpdCoatZ, FVector4(Cz.X, Cz.Y, Cz.Z, Wz));
		P->SetCustomPrimitiveDataFloat(CpdTile, float(M.Tile));
		P->SetCustomPrimitiveDataFloat(CpdHeight, float(M.Hi.y * 100.0));
		P->SetCustomPrimitiveDataVector4(CpdArch, Arch);
		// Box.w: where on her the part is, for how much mud can reach it (Tools/mud/mud_look.hlsl): 1000 x 0 outside
		// (her own shape says), 1 in her cab (none: her controls, dials and fittings; the person, 0.11: "there should
		// not be mud splatters inside the vehicle"), 2 her engine bay ("only some"), plus her wheels' outside in cm.
		const double Shelter = P->ComponentHasTag(FName(MudCabTag)) ? 1.0 : (P->ComponentHasTag(FName(MudBayTag)) ? 2.0 : 0.0);
		P->SetCustomPrimitiveDataVector4(CpdBox, FVector4(Box.X, Box.Y, Box.Z, Shelter * 1000.0 + FMath::Min(999.0, HalfOut * 100.0)));
	}
	M.bPlaceAll = false;
}

void UDIMudSubsystem::Check(UWorld* World, double Dt, FMudFeed& Feed)
{
	CheckClock += Dt;
	if (bChecked || CheckAt < 0) return;
	// Frames timed before any mud (from 2 s, past the first hitches) and while the mud is flying (the last 3 s).
	const double FlingFrom = CheckAt - 6.0, BusyFrom = CheckAt - 3.0;
	if (CheckClock >= 2.0 && CheckClock < FlingFrom)
	{
		QuietTime += Dt;
		++QuietFrames;
	}
	if (CheckClock >= BusyFrom)
	{
		BusyTime += Dt;
		++BusyFrames;
		BusyBits = FMath::Max<int64>(BusyBits, InAir());
	}
	if (CheckClock >= FlingFrom)
	{
		// Four tyres spinning in a bog, 6 m in front of the eye, rolling across the view.
		APlayerController* PC = World->GetFirstPlayerController();
		FVector Eye = FVector::ZeroVector;
		FRotator Look = FRotator::ZeroRotator;
		if (PC) PC->GetPlayerViewPoint(Eye, Look);
		const FVector Ahead = FVector(Look.Vector().X, Look.Vector().Y, 0).GetSafeNormal(1e-4, FVector::XAxisVector);
		const FVector Across(-Ahead.Y, Ahead.X, 0);
		for (int32 I = 0; I < 4; ++I)
		{
			const FVector Hub = Eye + Ahead * (500.0 + 120.0 * (I / 2)) + Across * (I % 2 ? 90.0 : -90.0) - FVector(0, 0, 110);
			FMudWheelIn In;
			In.Id = -1 - I;
			In.Hub = DITruckFrame::FromUnreal(Hub);
			In.Up = V3(0, 1, 0);
			In.Forward = DirFromUnreal(Across);
			In.Radius = 0.45;
			In.Width = 0.3;
			In.Spin = 40.0;
			In.bContact = true;
			In.Soft = 1.0;
			const FMudThrown T = MudFling.Wheel(In, FMath::Min(Dt, 0.05));
			const int32 Clods = FMath::RoundToInt(T.Globs * 0.35);
			const int32 First = Feed.Throws;
			Feed.Throws += T.Globs + T.Specks;
			Feed.Wheels.Add(F4(Hub - Feed.Origin, 45.0));
			Feed.Wheels.Add(F4(Across, In.Spin));
			Feed.Wheels.Add(F4(FVector::UpVector, 30.0));
			Feed.Wheels.Add(F4(FVector::ZeroVector, T.Wet));
			Feed.Wheels.Add(FVector4f(float(T.Early), 0.99f, 0.f, 0.f));
			Feed.Wheels.Add(FVector4f(float(First), float(Clods), float(T.Globs - Clods), float(T.Specks)));
			Feed.Wheels.Add(FVector4f(0.f, 0.f, 0.f, 0.f));
			++Feed.WheelCount;
			TotalGlobs += T.Globs;
			TotalBits += T.Globs + T.Specks;
			Recent.Add(TPair<double, int32>(Clock, T.Globs + T.Specks));
		}
	}
	if (CheckClock >= CheckAt - 0.8 && !bShot)
	{
		bShot = true;
		FScreenshotRequest::RequestScreenshot(TEXT("mud_fling.png"), false, false);
	}
	if (CheckClock < CheckAt) return;
	bChecked = true;

	TArray<FString> Bad;
	const FString What = Drawn ? Drawn->Describe() : FString(TEXT("nothing drawn"));
	if (!Drawn)
		Bad.Add(TEXT("no flung mud actor"));
	else
	{
		if (!Drawn->DrawnByNiagara()) Bad.Add(TEXT("not drawn by the Niagara system NS_DIMudFling (run Tools/ue_build_mud.py)"));
		for (int32 S = 0; S < ADIFlungMud::GlobShapes; ++S)
			// Made with 320; the import may weld or drop a few, but the old faceted glob had 80.
			if (Drawn->Triangles(S) < 240) Bad.Add(FString::Printf(TEXT("glob %d has %d triangles, fewer than 240 (made with 320)"), S, Drawn->Triangles(S)));
		if (Drawn->Triangles(ADIFlungMud::GlobShapes) < 64) Bad.Add(FString::Printf(TEXT("fleck has %d triangles, fewer than 64 (made with 80)"), Drawn->Triangles(ADIFlungMud::GlobShapes)));
	}
	if (!Atlas) Bad.Add(TEXT("no mud coat atlas"));
	if (BusyBits < 2000) Bad.Add(FString::Printf(TEXT("only %lld bits flew"), BusyBits));
	const double QuietMs = QuietFrames ? 1000.0 * QuietTime / QuietFrames : 0;
	const double BusyMs = BusyFrames ? 1000.0 * BusyTime / BusyFrames : 0;
	// The mud's own cost is what fails it: under 60 fps (58 allows for a vsync'd 60) and over 1.5 ms dearer than before it flew.
	if (BusyMs > 1000.0 / 58.0 && BusyMs - QuietMs > 1.5)
		Bad.Add(FString::Printf(TEXT("%.0f fps with the mud flying, the mud costing %.1f ms"), 1000.0 / BusyMs, BusyMs - QuietMs));
	const FString Fps = FString::Printf(TEXT("%lld bits flying at %.0f fps (%.0f before, %.2f ms for the mud); screenshot mud_fling.png"), BusyBits,
		BusyMs > 0 ? 1000.0 / BusyMs : 0.0, QuietMs > 0 ? 1000.0 / QuietMs : 0.0, BusyMs - QuietMs);
	if (Bad.Num() == 0)
	{
		UE_LOG(LogDIMud, Display, TEXT("DI TEST PASS mud: %s; %s"), *What, *Fps);
	}
	else
	{
		UE_LOG(LogDIMud, Error, TEXT("DI TEST FAILED mud: %s; %s; %s"), *FString::Join(Bad, TEXT("; ")), *What, *Fps);
	}
}

void UDIMudSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer || !World->HasBegunPlay()) return;
	if (!bBegun) Begin();
	UDITruckSubsystem* TruckSys = UDITruckSubsystem::Get(this);
	if (!TruckSys && CheckAt < 0) return;
	if (DeltaTime <= 0) return;
	const double Dt = FMath::Min<double>(DeltaTime, 0.05);
	Clock += Dt;
	while (Recent.Num() && Clock - Recent[0].Key > 2.0) Recent.RemoveAt(0, EAllowShrinking::No);

	// Where the frame's places are measured from, and the system's bounds go round (80 m each way): the truck
	// nearest the eye, or the eye.
	FMudFeed Feed;
	static const TArray<TObjectPtr<ADITruck>> NoTrucks;
	const TArray<TObjectPtr<ADITruck>>& All = TruckSys ? TruckSys->AllTrucks() : NoTrucks;
	FVector Eye = FVector::ZeroVector;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		FRotator Look;
		PC->GetPlayerViewPoint(Eye, Look);
	}
	Feed.Origin = Eye;
	Feed.Dt = DeltaTime;
	Feed.Frame = float(GFrameCounter % 4096);
	double Nearest = 1e30;
	for (const TObjectPtr<ADITruck>& T : All)
		if (IsValid(T.Get()) && FVector::DistSquared(T->GetActorLocation(), Eye) < Nearest)
		{
			Nearest = FVector::DistSquared(T->GetActorLocation(), Eye);
			Feed.Origin = T->GetActorLocation();
		}
	Feed.Tiles.Init(FVector4f(0.f, 0.f, 1.f, 1.f), Tiles * TileFloats);

	if (CheckAt >= 0) Check(World, DeltaTime, Feed); // the real frame time, for its fps

	// The coat tiles to the trucks nearest the eye (looked at once a second).
	if (Clock - TileClock >= 1.0)
	{
		TileClock = Clock;
		ShareTiles(All, Eye);
	}

	for (const TObjectPtr<ADITruck>& TruckPtr : All)
	{
		ADITruck* Truck = TruckPtr.Get();
		if (!IsValid(Truck) || Truck->Wheels().Num() == 0) continue;
		FTruckMud& M = Trucks.FindOrAdd(Truck);
		// (A tile freed, by a truck gone, goes to one without: not only to a truck when she first comes.)
		if (M.Tile == 0)
			if (const int32 Free = FreeTile()) GiveTile(M, Free);
		const FTransform F = Truck->DesignFrame();
		M.Vel = M.bHasLast ? (F.GetLocation() - M.LastOrigin) / Dt : FVector::ZeroVector;
		// (A truck put somewhere new is not moving at 100 m/s.)
		if (M.Vel.SizeSquared() > 6000.0 * 6000.0) M.Vel = FVector::ZeroVector;
		M.LastOrigin = F.GetLocation();
		M.bHasLast = true;
		// Her box again when a part has come off or gone on (looked at once a second).
		if (M.PartsSeen < 0 || Clock - M.ShapeClock > 1.0)
		{
			M.ShapeClock = Clock;
			// (Counted as BuildBox counts them, or a part it leaves out builds her box again every second.)
			int32 Visible = 0;
			TArray<UStaticMeshComponent*> Meshes;
			Truck->GetComponents<UStaticMeshComponent>(Meshes);
			for (UStaticMeshComponent* C : Meshes) Visible += CoatPart(Truck, C, F) ? 1 : 0;
			bool bWheels = false;
			for (const FDIDrawnWheel& Wl : Truck->Wheels()) bWheels = bWheels || Wl.Radius > 0;
			if (Visible != M.PartsSeen || (bWheels && !M.bBoxByWheels)) BuildBox(Truck, M);
		}
		const int32 Index = Feed.TruckCount;
		if (M.bHasBox)
		{
			const FVector Ax = F.GetUnitAxis(EAxis::X), Ay = F.GetUnitAxis(EAxis::Z), Az = F.GetUnitAxis(EAxis::Y);
			Feed.Trucks.Add(F4(F.GetLocation() - Feed.Origin, M.Tile));
			Feed.Trucks.Add(F4(Ax, M.Lo.x));
			Feed.Trucks.Add(F4(Ay, M.Hi.y));
			Feed.Trucks.Add(F4(Az, M.Lo.z));
			// (Her velocity along her z and her x, cm/s: her own mud strikes her at its speed less hers, and the air
			// she drags along behind her carries her rear wheels' spray onto her back; niagara_mud.hlsl.)
			Feed.Trucks.Add(FVector4f(float(M.Hi.x), float(M.Hi.z), float(FVector::DotProduct(M.Vel, Az)), float(FVector::DotProduct(M.Vel, Ax))));
			++Feed.TruckCount;
			if (M.Tile > 0) TileFrame(Truck, M, Dt, &Feed.Tiles[(M.Tile - 1) * TileFloats], &Feed.Tiles[(M.Tile + Tiles / 2 - 1) * TileFloats]);
		}

		// Her wheels: hubs, spin, the ground's softness and the water at their feet; what each tread lets go.
		const TArray<FDIDrawnWheel>& Wheels = Truck->Wheels();
		M.LastHubs.SetNum(Wheels.Num());
		M.WheelBits.SetNumZeroed(Wheels.Num());
		M.WheelExit.SetNumZeroed(Wheels.Num());
		const FVector Up = F.GetUnitAxis(EAxis::Z);
		for (int32 I = 0; I < Wheels.Num(); ++I)
		{
			const FDIDrawnWheel& W = Wheels[I];
			FVector VelCm = M.LastHubs[I].IsZero() ? M.Vel : (W.Hub - M.LastHubs[I]) / Dt;
			if (VelCm.SizeSquared() > 6000.0 * 6000.0) VelCm = M.Vel;
			M.LastHubs[I] = W.Hub;
			FMudWheelIn In;
			In.Id = WheelId(Truck, I);
			In.Hub = DITruckFrame::FromUnreal(W.Hub);
			In.Up = DirFromUnreal(Up);
			In.Forward = DirFromUnreal(W.Forward);
			In.HubVel = DirFromUnreal(VelCm / 100.0);
			In.Radius = W.Radius > 0 ? W.Radius : 0.4;
			In.Width = W.Width > 0 ? W.Width : 0.25;
			In.Spin = W.Spin;
			In.bContact = W.bContact;
			In.Soft = W.Soft;
			In.Water = W.WaterDepth;
			FMudThrown T = MudFling.Wheel(In, Dt);
			// (How fast its bits leave: the tread's speed back and up off the hub, about 40 degrees past the
			// ground, plus the throw's kick out (about 1.1 m/s), over the hub's own speed.)
			{
				const double Tv = In.Spin * In.Radius, Th = 0.7;
				const FVector Back = -W.Forward.GetSafeNormal() * (Tv * FMath::Cos(Th)) + Up * (FMath::Abs(Tv) * FMath::Sin(Th));
				M.WheelExit[I] = (VelCm / 100.0 + Back).Size() + 1.1;
			}
			// Drawn six for each the tread model counts (the GPU draws them for next to nothing; the tread's
			// mass is the model's): a third of them clods, fist-sized lumps off a loaded tread.
			// (How deep it is down in the ground, its true sink as a share of its radius: not Depth below, which stops at 0.3.)
			const double Sunk = W.bContact ? FMath::Clamp(W.Sink / FMath::Max(0.1, In.Radius), 0.0, 0.9) : 0.0;
			T.Globs = FMath::FloorToInt(T.Globs * GlobsDrawnPerThrown * (1.0 - GlobsLostToSink * Sunk) + FMath::FRand() * 0.999);
			T.Specks = FMath::FloorToInt(T.Specks * (1.0 - SpecksLostToSink * Sunk) + FMath::FRand() * 0.999);
			// (Fist-sized only out of real mud: off a wet field's turf it is crumbs and spray.)
			const int32 Clods = FMath::RoundToInt(T.Globs * 0.35 * FMath::SmoothStep(0.5, 0.8, double(W.Soft)));
			// Rolling through soft ground, sunk in it (a share of its radius, as deep as the ground is soft): the bog
			// pushed against its walls as it goes, and sunk deep, slop flung up off them into its rims' dishes; bits of
			// their own after its thrown ones (never counted as thrown), as many as it sinks and rolls. (A tyre parked
			// in the bog, or spinning on the spot, pushes none.)
			const double RollMs = FMath::Abs(VelCm.Size() / 100.0);
			// (How deep: the tyre's own sink in the ground, as its share of its radius; where the ground model sinks it
			// none, as deep as the ground is soft.)
			const double SinkShare = W.Sink > 0.005f ? W.Sink / FMath::Max(0.1, In.Radius) : 0.25 * (W.Soft - 0.12) / 0.88;
			const double Depth = W.bContact && W.Soft > 0.12f ? FMath::Clamp(SinkShare, 0.0, 0.3) : 0.0;
			const int32 Smears = Depth > 0.0 && RollMs > 0.3
				? FMath::Min(16, FMath::FloorToInt(140.0 * Depth / 0.25 * FMath::Clamp(RollMs / 2.0, 0.3, 1.5) * Dt + FMath::FRand()))
				: 0;
			// Rolling on through deep mud or a puddle: the bow wave its tread shoves ahead of it, thrown up and out to
			// either side of it, its outside most (what reaches her sills, doors and bed sides: a tyre's own throw goes
			// back off its tread, past them). As many as it is sunk (or wading) and as fast as it rolls.
			const double Wade = W.bContact ? FMath::Clamp(double(W.WaterDepth) / 0.2, 0.0, 1.0) : 0.0;
			// (Only where she is really down in it, or on a bog: a wet field, as soft as 0.5 with the tyre riding on top of
			// it, threw lumps of mud all round her on grass, 0.16.0.)
			const double Ploughs = W.Sink > 0.005f || W.Soft > 0.6f ? Depth : 0.0;
			const double Push = FMath::Max((Ploughs - 0.08) / 0.12, Wade);
			const int32 Bows = Push > 0.1 && RollMs > 1.0
				? FMath::Min(48, FMath::FloorToInt(600.0 * FMath::Min(Push, 1.5) * FMath::Clamp(RollMs / 4.0, 0.25, 2.0) * Dt + FMath::FRand()))
				: 0;
			const int32 First = Feed.Throws;
			Feed.Throws += T.Globs + T.Specks + Smears + Bows;
			TotalBows += Bows;
			M.WheelBits[I] += T.Globs + T.Specks;
			Feed.Wheels.Add(F4(W.Hub - Feed.Origin, In.Radius * 100.0));
			Feed.Wheels.Add(F4(W.Forward, W.Spin));
			Feed.Wheels.Add(F4(Up, In.Width * 100.0));
			Feed.Wheels.Add(F4(VelCm, T.Wet));
			// (How deep it is down in the ground, whole, and the share torn from it: niagara_mud.hlsl lets nothing go
			// below the ground's face.)
			Feed.Wheels.Add(FVector4f(float(FMath::FloorToDouble(Sunk * 1000.0) + FMath::Clamp(double(T.Early), 0.0, 0.99)), float(Bows + FMath::Clamp(double(W.Soft), 0.0, 0.99)), float(Index), float(Smears + FMath::Min(Depth, 0.99))));
			Feed.Wheels.Add(FVector4f(float(First), float(Clods), float(T.Globs - Clods), float(T.Specks)));
			// 6: its coat's line square to its axle, turning with it (world), and its slot + 1 (+ axle out of her).
			UStaticMeshComponent* WM = M.WheelMesh.IsValidIndex(I) ? M.WheelMesh[I].Get() : nullptr;
			if (WM && M.Tile > 0)
				Feed.Wheels.Add(F4(WM->GetComponentTransform().TransformVectorNoScale(M.WheelRef[I]), (M.WheelOut[I] ? 1.0 : -1.0) * (M.WheelSlot[I] + 1)));
			else
				Feed.Wheels.Add(FVector4f(0.f, 0.f, 0.f, 0.f));
			++Feed.WheelCount;
			TotalGlobs += T.Globs;
			TotalBits += T.Globs + T.Specks;
			if (T.Globs + T.Specks) Recent.Add(TPair<double, int32>(Clock, T.Globs + T.Specks));
		}
		// Her coat read back while something asks about it (the washer, the checks).
		if (M.Read.bPending || (!bProfileNoReadBack && (Clock - M.WatchClock < 3.0 || Clock - M.ScrubClock < 2.0))) ReadBack(M);
		if (M.Tile > 0 && M.bHasBox)
		{
			PlaceWheels(Truck, M);
			PlaceParts(Truck, M);
		}
	}
	// (M1) The motorbikes' wheels: the roost off a spinning back tyre, the front's spray (Docs/Bikes.md "Off-road").
	// The same tread model as a truck's, at a knobbly's size; no coat of their own (no tile, no truck: -9), so their
	// mud strikes the trucks, the ground and the walls, not the bike.
	TMap<int64, FVector> HubsNow;
	if (const UDIBikeSubsystem* BikeSys = UDIBikeSubsystem::Get(this))
		for (const TObjectPtr<ADIBike>& BikePtr : BikeSys->All())
		{
			const ADIBike* Bike = BikePtr.Get();
			ADIBike::FMudWheel Bw[2];
			// [Bikes M8] Its coat: a tile while it is near the eye (80 m), given back when it is far (150 m).
			if (IsValid(Bike))
			{
				const double D2 = FVector::DistSquared(Bike->GetActorLocation(), Eye);
				FBikeMud& Bm = BikeCoats.FindOrAdd(const_cast<ADIBike*>(Bike));
				if (Bm.Tile > 0 && D2 > 15000.0 * 15000.0) DropBikeTile(Bm);
				else if (Bm.Tile == 0 && D2 < 8000.0 * 8000.0)
				{
					int32 Free = FreeTile();
					if (!Free)
					{
						// (M4) None free: a bike being ridden, or one 20 m nearer the eye, takes the farthest coated
						// bike's that is not ridden (five bikes in the lean-to and four trucks near: the fifth, the
						// one ridden, had no coat).
						FBikeMud* Far = nullptr;
						double FarD2 = -1.0;
						for (auto& It : BikeCoats)
						{
							const ADIBike* Other = It.Key.Get();
							if (Other == Bike || It.Value.Tile <= 0 || !IsValid(Other) || Other->HasRider()) continue;
							const double Od2 = FVector::DistSquared(Other->GetActorLocation(), Eye);
							if (Od2 > FarD2) { FarD2 = Od2; Far = &It.Value; }
						}
						if (Far && (Bike->HasRider() || FMath::Sqrt(D2) + 2000.0 < FMath::Sqrt(FarD2)))
						{
							Free = Far->Tile;
							UE_LOG(LogDIMud, Log, TEXT("DI MUD: bike %s takes coat tile %d from a bike %.0f m off"), *Bike->GetName(), Free, FMath::Sqrt(FarD2) / 100.0);
							DropBikeTile(*Far);
						}
					}
					if (Free)
					{
						Bm = FBikeMud();
						Bm.Tile = Free;
					}
				}
				if (Bm.Tile > 0) BikeCoat(const_cast<ADIBike*>(Bike), Dt, Feed);
			}
			if (!IsValid(Bike) || FVector::DistSquared(Bike->GetActorLocation(), Eye) > 15000.0 * 15000.0 || !Bike->MudWheels(Bw)) continue;
			for (int32 I = 0; I < 2; ++I)
			{
				const ADIBike::FMudWheel& W = Bw[I];
				const int64 Key = (int64(1) << 62) | (int64(Bike->GetUniqueID()) << 8) | int64(0x80 | I);   // (apart from the trucks' ids)
				const FVector* Last = BikeHubs.Find(Key);
				FVector VelCm = Last ? (W.Hub - *Last) / Dt : FVector::ZeroVector;
				if (VelCm.SizeSquared() > 6000.0 * 6000.0) VelCm = FVector::ZeroVector;
				HubsNow.Add(Key, W.Hub);
				FMudWheelIn In;
				In.Id = Key;
				In.Hub = DITruckFrame::FromUnreal(W.Hub);
				In.Up = DirFromUnreal(W.Up);
				In.Forward = DirFromUnreal(W.Forward);
				In.HubVel = DirFromUnreal(VelCm / 100.0);
				In.Radius = W.Radius;
				In.Width = W.Width;
				In.Spin = W.SpinRate;
				In.bContact = W.bContact;
				In.Soft = W.Soft;
				In.Water = W.Water;
				FMudThrown T = MudFling.Wheel(In, Dt);
				const double Sunk = W.bContact ? FMath::Clamp(W.Sink / FMath::Max(0.1, double(In.Radius)), 0.0, 0.9) : 0.0;
				T.Globs = FMath::FloorToInt(T.Globs * GlobsDrawnPerThrown * (1.0 - GlobsLostToSink * Sunk) + FMath::FRand() * 0.999);
				T.Specks = FMath::FloorToInt(T.Specks * (1.0 - SpecksLostToSink * Sunk) + FMath::FRand() * 0.999);
				const int32 Clods = FMath::RoundToInt(T.Globs * 0.35 * FMath::SmoothStep(0.5, 0.8, double(W.Soft)));
				const int32 First = Feed.Throws;
				Feed.Throws += T.Globs + T.Specks;
				Feed.Wheels.Add(F4(W.Hub - Feed.Origin, In.Radius * 100.0));
				Feed.Wheels.Add(F4(W.Forward, W.SpinRate));
				Feed.Wheels.Add(F4(W.Up, In.Width * 100.0));
				Feed.Wheels.Add(F4(VelCm, T.Wet));
				// (No bow wave or smears: a knobbly's narrow tread cuts through rather than shoving.)
				Feed.Wheels.Add(FVector4f(float(FMath::FloorToDouble(Sunk * 1000.0) + FMath::Clamp(double(T.Early), 0.0, 0.99)), float(FMath::Clamp(double(W.Soft), 0.0, 0.99)), -9.f, 0.f));   // (-9: no truck, as the GPU rounds it)
				Feed.Wheels.Add(FVector4f(float(First), float(Clods), float(T.Globs - Clods), float(T.Specks)));
				Feed.Wheels.Add(FVector4f(W.Ceiling, 0.f, 0.f, 0.f));   // (no coat; x: the roost's ceiling over the hub, the chase camera's)
				++Feed.WheelCount;
				TotalGlobs += T.Globs;
				TotalBits += T.Globs + T.Specks;
				BikeBits += T.Globs + T.Specks;
				if (T.Globs + T.Specks) Recent.Add(TPair<double, int32>(Clock, T.Globs + T.Specks));
			}
		}
	BikeHubs = MoveTemp(HubsNow);
	MudFling.ForgetUnseen();
	for (auto It = Trucks.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
	for (auto It = BikeCoats.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();

	// Where the jet's drops struck, as the GPU found them (a frame or two late): its spray, and the mud it
	// knocked off her (counted with the mud thrown); kept a moment for the washer's reckoning (TakeJetHitsOn).
	int32 MudSheds = 0;
	if (Drawn)
		for (const FMudJetHit& H : Drawn->TakeJetHits())
		{
			// A bit of mud struck something to stick to (a wall, a post, the shed; or the ground, which the trace
			// finds and leaves be): stuck there (FDIMudStuck), counted as a strike on anything.
			// A bit of a wheel's mud struck her near that wheel (niagara_mud.hlsl, "fan"): a streak fanning up and back
			// from the wheel on her side beside it. Its velocity slot is that wheel's hub from where it struck.
			// A bit of a wheel's mud struck the inside of its arch (niagara_mud.hlsl, "arch": a face looking down or back
			// at the wheel, near it): a lump of mud there, or added to one (FDIMudClumps). Its velocity slot is the
			// face's normal (x 100).
			if (H.Scrub <= -89.5f)
			{
				const float Code = -H.Scrub - 90.f;
				const int32 Kind = FMath::Clamp(FMath::FloorToInt(Code + 0.001f), 0, 2);
				const double SizeCm = FMath::Clamp(double(Code - Kind) / 5.0, 0.001, 0.2) * 100.0;
				// (Told from the wheel's hub as the GPU had it, a few frames back (niagara_mud.hlsl): H.At that hub, H.Vel
				// where it struck from it, whole cm, its face's normal x 0.45 in their fractions. Laid from her hub now,
				// so it lands on the face it struck and not in the air where that face was: round 37b.)
				const FVector Off(FMath::RoundToDouble(H.Vel.X), FMath::RoundToDouble(H.Vel.Y), FMath::RoundToDouble(H.Vel.Z));
				const FVector Face = ((FVector(H.Vel) - Off) / 0.45).GetSafeNormal(1e-3, -FVector::UpVector);
				for (const auto& It : Trucks)
				{
					ADITruck* Her = It.Key.Get();
					if (!Her || !It.Value.bHasBox) continue;
					const TArray<FDIDrawnWheel>& Ws = Her->Wheels();
					int32 Best = -1;
					double BestD = 1e30;
					for (int32 W = 0; W < Ws.Num(); ++W)
					{
						// (Her hub then to her hub now: how far she went in those frames, well under a radius.)
						const double R = FMath::Max(0.2, double(Ws[W].Radius)) * 100.0;
						const double D = FVector::DistSquared(Ws[W].Hub, FVector(H.At));
						if (D < R * R && D < BestD) BestD = D, Best = W;
					}
					if (Best < 0) continue;
					Drawn->Clumps().StrikeArch(Her, Best + 1, Ws[Best].Hub + Off, Face, SizeCm);
					break;
				}
				++MudStrikes[1];
				continue;
			}
			if (H.Scrub <= -59.5f)
			{
				const float Code = -H.Scrub - 60.f;
				const int32 Kind = FMath::Clamp(FMath::FloorToInt(Code + 0.001f), 0, 2);
				const double SizeCm = FMath::Clamp(double(Code - Kind) / 5.0, 0.001, 0.2) * 100.0;
				for (const auto& It : Trucks)
				{
					ADITruck* Her = It.Key.Get();
					if (!Her || !It.Value.bHasBox) continue;
					const TArray<FDIDrawnWheel>& Ws = Her->Wheels();
					int32 Best = -1;
					double BestD = 30.0 * 30.0;
					for (int32 W = 0; W < Ws.Num(); ++W)
					{
						const double D = FVector::DistSquared(Ws[W].Hub, H.At + H.Vel);
						if (D < BestD) BestD = D, Best = W;
					}
					if (Best < 0) continue;
					Drawn->Stuck().StrikeFan(Her, Ws[Best], Best + 1, It.Value.Lo.x, It.Value.Hi.x, Kind, SizeCm);
					break;
				}
				++MudStrikes[1];
				continue;
			}
			// A bit of mud struck her skin (niagara_mud.hlsl, herDecal): its streak drawn on the part there.
			if (H.Scrub <= -29.5f)
			{
				const float Code = -H.Scrub - 30.f;
				const int32 Idx = FMath::Clamp(FMath::FloorToInt(Code + 0.001f), 0, 17);
				const int32 Face = Idx / 3, Kind = Idx % 3;
				const double SizeCm = FMath::Clamp(double(Code - Idx) / 5.0, 0.001, 0.2) * 100.0;
				ADITruck* Her = nullptr;
				FTransform HerFrame;
				FVector HerVel = FVector::ZeroVector;
				for (const auto& It : Trucks)
				{
					if (!It.Key.IsValid() || !It.Value.bHasBox) continue;
					const FTransform F = It.Key->DesignFrame();
					const FVector L = F.InverseTransformPosition(H.At) / 100.0;
					const FTruckMud& M = It.Value;
					if (L.X > M.Lo.x - 0.1 && L.X < M.Hi.x + 0.1 && L.Z > -0.1 && L.Z < M.Hi.y + 0.1 && L.Y > M.Lo.z - 0.1 && L.Y < M.Hi.z + 0.1)
					{
						Her = It.Key.Get();
						HerFrame = F;
						HerVel = M.Vel;
						break;
					}
				}
				if (Her)
				{
					// (Her box's faces: 0 -x, 1 +x across her, 2 -z, 3 +z along her, 4 up, 5 down; her design frame's
					// X across, Y along, Z up.)
					const EAxis::Type Ax = Face <= 1 ? EAxis::X : (Face <= 3 ? EAxis::Y : EAxis::Z);
					const double Sign = (Face == 0 || Face == 2 || Face == 5) ? -1.0 : 1.0;
					Drawn->Stuck().StrikeTruck(Her, H.At, HerFrame.GetUnitAxis(Ax) * Sign, H.Vel, HerVel, Kind, SizeCm);
				}
				++MudStrikes[1];
				continue;
			}
			if (H.Scrub <= -9.5f)
			{
				const float Code = -H.Scrub - 10.f;
				const int32 Kind = FMath::Clamp(FMath::FloorToInt(Code + 0.001f), 0, 2);
				const double SizeCm = FMath::Clamp(double(Code - Kind) / 5.0, 0.001, 0.2) * 100.0;
				Drawn->Stuck().Strike(GetWorld(), H.At, H.Vel, Kind, SizeCm);
				++MudStrikes[0];
				continue;
			}
			// (A bit of mud's strike: counted, what it met, for the log.)
			if (H.Scrub < 0.f)
			{
				const int32 What = FMath::Clamp(FMath::RoundToInt(-H.Scrub - 1.f), 0, 2);
				++MudStrikes[What];
				// (Met nothing of hers by its reckoning, but inside a truck's box: counted apart, for the log.)
				if (What == 0)
					for (const auto& It : Trucks)
					{
						if (!It.Key.IsValid() || !It.Value.bHasBox) continue;
						const FVector L = It.Key->DesignFrame().InverseTransformPosition(H.At) / 100.0;
						const FTruckMud& M = It.Value;
						if (L.X > M.Lo.x - 0.1 && L.X < M.Hi.x + 0.1 && L.Z > -0.1 && L.Z < M.Hi.y + 0.1 && L.Y > M.Lo.z - 0.1 && L.Y < M.Hi.z + 0.1)
						{
							++MudStrikesInBox;
							break;
						}
					}
				continue;
			}
			if (H.Scrub >= 1.f)
				++MudSheds;
			else
				++JetMistHalf;
			++JetStrikes[0];
			// (Only where it struck one of the trucks: what struck nothing of hers scrubbed nothing.)
			if (FMath::Fmod(H.Scrub, 1.f) <= 0.f) continue;
			++JetStrikes[1];
			FMudJetHit& Kept = JetHits.Add_GetRef(H);
			Kept.Scrub = FMath::Fmod(H.Scrub, 1.f);
			// (Her streaks where the jet struck: scrubbed off as her coat is there.)
			Drawn->Stuck().WashNear(H.At, 6.0, 1.0 - FMath::Clamp(double(Kept.Scrub) * 3.0, 0.0, 1.0));
			Drawn->Clumps().WashNear(H.At, 6.0, 1.0 - FMath::Clamp(double(Kept.Scrub) * 3.0, 0.0, 1.0));
		}
	// (Half a second of them at most: what nobody took by then is stale.)
	if (JetHits.Num() > 900) JetHits.RemoveAt(0, JetHits.Num() - 900);
	// The mud on walls and posts: drying, the rain washing it, its decals kept in step.
	if (Drawn) Drawn->Stuck().Tick(GetWorld(), Dt);
	// The lumps in her arches, drawn as they've grown.
	if (Drawn) Drawn->Clumps().Tick(Dt);
	// The jet's water, then the frame's spots.
	Feed.ShedStart = Feed.Throws;
	for (int32 I = 0; I + 1 < WaterDue.Num(); I += 2)
	{
		Feed.Sheds.Add(FVector4f(WaterDue[I].X - float(Feed.Origin.X), WaterDue[I].Y - float(Feed.Origin.Y), WaterDue[I].Z - float(Feed.Origin.Z), WaterDue[I].W));
		Feed.Sheds.Add(WaterDue[I + 1]);
		++Feed.ShedCount;
	}
	WaterDue.Reset();
	if (Clock - JetClock >= 0.5)
	{
		JetClock = Clock;
		JetDropsRecent = JetDropsHalf;
		JetMistRecent = JetMistHalf;
		JetDropsHalf = JetMistHalf = 0;
	}
	Feed.Throws += Feed.ShedCount + 1; // (and a spare that does nothing: the system's splat grid is cleared every frame)
	TotalBits += MudSheds;
	if (MudSheds) Recent.Add(TPair<double, int32>(Clock, MudSheds));
	const int32 NSpots = FMath::Min(Spots.Num(), SpotsAFrame);
	for (int32 I = 0; I < NSpots; ++I)
	{
		const FSpot& S = Spots[I];
		Feed.Spots.Add(FVector4f(float(S.Tile), float(S.Region), S.A, S.B));
		Feed.Spots.Add(FVector4f(S.RA, S.RB, S.Keep, S.Add));
	}
	Feed.SpotCount = NSpots;
	Spots.RemoveAt(0, NSpots);
	// (Never empty: a data interface array of none reads as one of zeros.)
	if (!Feed.Wheels.Num()) Feed.Wheels.Add(FVector4f(0.f, 0.f, 0.f, 0.f));
	if (!Feed.Sheds.Num()) Feed.Sheds.Add(FVector4f(0.f, 0.f, 0.f, 0.f));
	if (!Feed.Trucks.Num()) Feed.Trucks.Add(FVector4f(0.f, 0.f, 0.f, 0.f));
	if (!Feed.Spots.Num()) Feed.Spots.Add(FVector4f(0.f, 0.f, 0.f, 0.f));
	if (Drawn) Drawn->Feed(Feed);

	// Now and then, while mud is flying, a line for the log (the stage-end run reads it).
	if (Clock - LogClock > 30.0 && TotalBits > LoggedBits)
	{
		LogClock = Clock;
		UE_LOG(LogDIMud, Log, TEXT("DI MUD: %lld bits flung (%lld globs and clods) since the start, %lld of bow wave; about %d in the air; %d trucks; rays met %lld ground (%lld in a truck's box), %lld truck, %lld wheel; %s"), TotalBits,
			TotalGlobs, TotalBows, InAir(), Trucks.Num(), MudStrikes[0], MudStrikesInBox, MudStrikes[1], MudStrikes[2],
			Drawn ? *Drawn->Stuck().Describe() : TEXT("nothing stuck"));
		if (Drawn)
		{
			UE_LOG(LogDIMud, Log, TEXT("DI MUD: %s"), *Drawn->Clumps().Describe());
		}
		LoggedBits = TotalBits;
	}
}
