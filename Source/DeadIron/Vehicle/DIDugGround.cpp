#include "Vehicle/DIDugGround.h"

#include "Engine/World.h"
#include "Ground/GroundMemorySubsystem.h"
#include "ProceduralMeshComponent.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckPhysics.h"

ADIDugGround::ADIDugGround()
{
	PrimaryActorTick.bCanEverTick = true;
	// (Before physics: the patch is under her before her body moves this frame.)
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	bReplicates = false;
	Patch = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Patch"));
	RootComponent = Patch;
	Patch->bUseAsyncCooking = true;
	Patch->bUseComplexAsSimpleCollision = true;
	Patch->SetMobility(EComponentMobility::Movable);
	Patch->SetCollisionObjectType(DITruckPhysics::DugGroundChannel);
	Patch->SetCollisionResponseToAllChannels(ECR_Ignore);
	Patch->SetCollisionResponseToChannel(DITruckPhysics::TruckChannel, ECR_Block);
	Patch->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Patch->SetGenerateOverlapEvents(false);
	Patch->SetVisibility(false);
	Patch->SetHiddenInGame(true);
	Patch->SetCastShadow(false);
}

void ADIDugGround::Follow(ADITruck* InTruck)
{
	Truck = InTruck;
	// (The first one cooked at once: her body must not meet the terrain unstopped while it cooks.)
	Patch->bUseAsyncCooking = false;
	Build(true);
	Patch->bUseAsyncCooking = true;
}

bool ADIDugGround::Covers(const FVector& At) const
{
	return At.X >= MinX.load() && At.X <= MaxX.load() && At.Y >= MinY.load() && At.Y <= MaxY.load();
}

bool ADIDugGround::Build(bool bFirst)
{
	ADITruck* T = Truck.Get();
	UGroundMemorySubsystem* Mem = UGroundMemorySubsystem::Get(this);
	// (Only on a level that has its survey: elsewhere the trucks' bodies meet the level as it stands.)
	if (!T || !Mem || !Mem->HasLevelSurvey())
	{
		bReady.store(false);
		return false;
	}
	const DeadIronSim::IGroundSurvey& Survey = Mem->Survey();
	DeadIronSim::FDigMap& Map = Mem->Map();
	const FVector At = T->GetActorLocation();
	// Snapped to the grid, so a patch made again lies on the same points (no step where two meet).
	const double Cm = CellM * 100.0;
	Centre = FVector2D(FMath::RoundToDouble(At.X / Cm) * Cm, FMath::RoundToDouble(At.Y / Cm) * Cm);
	const int32 N = int32(FMath::RoundToInt(2.0 * HalfM / CellM)) + 1;
	const double X0 = Centre.X / 100.0 - HalfM, Z0 = Centre.Y / 100.0 - HalfM;
	TArray<FVector> Verts;
	Verts.SetNumUninitialized(N * N);
	for (int32 j = 0; j < N; j++)
		for (int32 i = 0; i < N; i++)
		{
			const double X = X0 + i * CellM, Z = Z0 + j * CellM;
			const double H = Survey.Height(X, Z) + Map.HeightAt(X, Z);
			Verts[j * N + i] = FVector(X * 100.0, Z * 100.0, H * 100.0);
		}
	if (!bMade)
	{
		TArray<int32> Tris;
		Tris.Reserve((N - 1) * (N - 1) * 6);
		for (int32 j = 0; j + 1 < N; j++)
			for (int32 i = 0; i + 1 < N; i++)
			{
				const int32 A = j * N + i, B = A + 1, C = A + N, D = C + 1;
				// (Facing up in Unreal's frame: X east, Y south, Z up.)
				Tris.Append({A, C, B, B, C, D});
			}
		Patch->CreateMeshSection(0, Verts, Tris, TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), true);
		bMade = true;
	}
	else Patch->UpdateMeshSection(0, Verts, TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>());
	// (Its edge kept a cell in from where the terrain's own contacts go: the last row is the patch's.)
	MinX.store(Centre.X - (HalfM - CellM) * 100.0);
	MaxX.store(Centre.X + (HalfM - CellM) * 100.0);
	MinY.store(Centre.Y - (HalfM - CellM) * 100.0);
	MaxY.store(Centre.Y + (HalfM - CellM) * 100.0);
	SinceBuilt = 0;
	BuiltRev = Map.Revision();
	bReady.store(true);
	(void)bFirst;
	return true;
}

void ADIDugGround::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ADITruck* T = Truck.Get();
	if (!T)
	{
		Destroy();
		return;
	}
	SinceBuilt += DeltaSeconds;
	const FVector At = T->GetActorLocation();
	const bool bShift = !bReady.load() || FVector2D::Distance(FVector2D(At.X, At.Y), Centre) > ShiftM * 100.0;
	// Made again when the dig map under the patch has changed since (FDigMap::Revision, ForEachChangedTile:
	// her own wheels digging, a shovel, another truck's ruts), at most every EveryS; whole after a wipe.
	bool bDug = false;
	// (Resting, she lies asleep on it: the ground under her is made again when she wakes, 8 Dec.)
	if (!bShift && T->bResting) return;
	if (!bShift && SinceBuilt >= EveryS)
		if (UGroundMemorySubsystem* Mem = UGroundMemorySubsystem::Get(this))
		{
			const DeadIronSim::FDigMap& Map = Mem->Map();
			if (Map.Revision() != BuiltRev)
			{
				if (Map.WipeRevision() > BuiltRev) bDug = true;
				else
				{
					const double X0 = Centre.X / 100.0 - HalfM, X1 = Centre.X / 100.0 + HalfM;
					const double Z0 = Centre.Y / 100.0 - HalfM, Z1 = Centre.Y / 100.0 + HalfM;
					Map.ForEachChangedTile(BuiltRev, [&](int, int, double A0, double B0, double A1, double B1) { bDug = bDug || (A1 >= X0 && A0 <= X1 && B1 >= Z0 && B0 <= Z1); });
				}
				if (!bDug) BuiltRev = Map.Revision();   // (changes elsewhere only)
			}
		}
	if (bShift || bDug) Build(false);
}
