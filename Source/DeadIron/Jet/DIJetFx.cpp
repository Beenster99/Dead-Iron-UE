#include "Jet/DIJetFx.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace DIJetFxDetail
{
const TCHAR* StreakMesh = TEXT("/Engine/BasicShapes/Cube.Cube");   // 100 cm each way, stretched along its flight
const TCHAR* PuffMesh = TEXT("/Engine/BasicShapes/Sphere.Sphere");         // 100 cm across
const TCHAR* StreakMat = TEXT("/Game/Rooms/M_JetStreak.M_JetStreak");
const TCHAR* PuffMat = TEXT("/Game/Rooms/M_JetPuff.M_JetPuff");

DeadIronSim::V3 ToV3(const FVector& P) { return DeadIronSim::V3(P.X, P.Y, P.Z); }
FVector ToF(const DeadIronSim::V3& P) { return FVector(P.x, P.y, P.z); }
} // namespace DIJetFxDetail
using namespace DIJetFxDetail;

ADIJetFx::ADIJetFx()
{
	PrimaryActorTick.bCanEverTick = false;   // (fed by whoever draws it: Workshop/DISprayFx, the washer, the oil can)
	bReplicates = false;
	auto Make = [this](const TCHAR* Name) {
		UInstancedStaticMeshComponent* C = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->bDisableCollision = true;
		C->NumCustomDataFloats = 4;
		C->ComponentTags.Add(TEXT("DINotGround"));
		return C;
	};
	Streaks = Make(TEXT("Streaks"));
	RootComponent = Streaks;
	Puffs = Make(TEXT("Puffs"));
	Puffs->SetupAttachment(Streaks);
	Tags.Add(TEXT("DINotGround"));
}

void ADIJetFx::BeginPlay()
{
	Super::BeginPlay();
	SetActorTransform(FTransform::Identity);   // (instances are in world space)
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, StreakMesh)) Streaks->SetStaticMesh(M);
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, PuffMesh)) Puffs->SetStaticMesh(M);
	UMaterialInterface* SM = LoadObject<UMaterialInterface>(nullptr, StreakMat, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* PM = LoadObject<UMaterialInterface>(nullptr, PuffMat, nullptr, LOAD_NoWarn | LOAD_Quiet);
	bDrawn = SM && PM;
	if (bDrawn)
	{
		Streaks->SetMaterial(0, SM);
		Puffs->SetMaterial(0, PM);
	}
	else
	{
		static bool bSaid = false;
		if (!bSaid) { UE_LOG(LogTemp, Warning, TEXT("[DeadIron] jets: %s or %s missing (run Tools/jet/ue_jet.py): the jets aren't drawn"), StreakMat, PuffMat); }
		bSaid = true;
	}
	Streaks->SetVisibility(false);
	Puffs->SetVisibility(false);
	Remake(DeadIronJet::EJet::Grit);
}

void ADIJetFx::Remake(DeadIronJet::EJet InKind)
{
	Kind = InKind;
	Sim = MakeUnique<DeadIronJet::Jet>(Kind, uint32(GetUniqueID() * 2654435761u));
	HitsTaken = 0;
	Streaks->ClearInstances();
	Puffs->ClearInstances();
	const FTransform Hidden(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
	StreakXf.Init(Hidden, Sim->T.MaxStreaks);
	PuffXf.Init(Hidden, Sim->T.MaxPuffs);
	Streaks->AddInstances(StreakXf, false, true);
	Puffs->AddInstances(PuffXf, false, true);
}

void ADIJetFx::Feed(const FDIJetAim& A, float Dt)
{
	if (!Sim) return;
	// Another tool in hand: a new jet (what was in the air of the old one goes with it).
	const DeadIronJet::EJet Want = A.bWater ? DeadIronJet::EJet::Water : A.bOil ? DeadIronJet::EJet::Oil : (A.bGrit ? DeadIronJet::EJet::Grit : DeadIronJet::EJet::Paint);
	if (A.bFiring && Want != Kind) Remake(Want);
	const bool bGrit = Kind == DeadIronJet::EJet::Grit, bWater = Kind == DeadIronJet::EJet::Water, bOil = Kind == DeadIronJet::EJet::Oil;
	if (A.bFiring) Colour = A.Colour;
	DeadIronJet::JetSurface S;
	S.bHit = A.bHit;
	S.At = ToV3(A.At);
	S.N = ToV3(A.Normal.GetSafeNormal());
	S.Radius = bWater ? 60.0 : 45.0;
	// The floor under the nozzle: 1.6 m below the eye is near enough for dust.
	Sim->FloorZ = A.FloorZ > -1e8 ? A.FloorZ : A.Nozzle.Z - 135.0;
	Sim->Step(FMath::Clamp<double>(Dt, 1e-4, 0.05), ToV3(A.Nozzle), ToV3(A.Dir.GetSafeNormal()), A.bFiring, S);
	if (!bDrawn) return;

	const FLinearColor Base = FLinearColor(Colour);
	// (Penetrating oil: amber drops, a fainter mist of it. Water: white streaks and a pale mist cloud.)
	const FLinearColor Dust = bWater ? FLinearColor(0.88f, 0.91f, 0.94f) : bGrit ? FLinearColor(0.62f, 0.57f, 0.49f) : (bOil ? FLinearColor(0.5f, 0.36f, 0.12f) : Base * 0.9f + FLinearColor(0.08f, 0.08f, 0.08f));
	const FLinearColor Grit = bWater ? FLinearColor(0.80f, 0.87f, 0.95f) : bGrit ? FLinearColor(0.78f, 0.7f, 0.56f) : (bOil ? FLinearColor(0.56f, 0.37f, 0.08f) : Base);
	int32 NS = 0, NP = 0;
	const int32 WasS = LastStreaks, WasP = LastPuffs;
	for (const DeadIronJet::Bit& B : Sim->Bits())
	{
		const float Alpha = float(B.Alpha());
		if (B.Kind == DeadIronJet::EBit::Streak)
		{
			if (NS >= StreakXf.Num()) continue;
			const FVector V = ToF(B.V);
			const double Speed = V.Size();
			// A streak as long as it moves in a sixtieth (motion blur), at least 1.5 cm.
			const double Len = FMath::Clamp(Speed / 60.0 * 1.2, 1.5, 40.0);
			const FQuat Q = FRotationMatrix::MakeFromZ(Speed > 1.0 ? V / Speed : FVector::UpVector).ToQuat();
			StreakXf[NS] = FTransform(Q, ToF(B.P) - (Speed > 1.0 ? V / Speed : FVector::ZeroVector) * Len * 0.5, FVector(B.Size / 100.0, B.Size / 100.0, Len / 100.0));
			Streaks->SetCustomDataValue(NS, 0, Grit.R, false);
			Streaks->SetCustomDataValue(NS, 1, Grit.G, false);
			Streaks->SetCustomDataValue(NS, 2, Grit.B, false);
			Streaks->SetCustomDataValue(NS, 3, Alpha, false);
			++NS;
		}
		else
		{
			if (NP >= PuffXf.Num()) continue;
			PuffXf[NP] = FTransform(FQuat::Identity, ToF(B.P), FVector(B.Size / 50.0));
			Puffs->SetCustomDataValue(NP, 0, Dust.R, false);
			Puffs->SetCustomDataValue(NP, 1, Dust.G, false);
			Puffs->SetCustomDataValue(NP, 2, Dust.B, false);
			Puffs->SetCustomDataValue(NP, 3, Alpha * (bGrit ? 0.55f : bWater ? 0.2f : bOil ? 0.25f : 0.35f), false);
			++NP;
		}
	}
	const FTransform Hidden(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
	for (int32 I = NS; I < WasS && I < StreakXf.Num(); ++I) StreakXf[I] = Hidden;
	for (int32 I = NP; I < WasP && I < PuffXf.Num(); ++I) PuffXf[I] = Hidden;
	if (NS > 0 || WasS > 0) Streaks->BatchUpdateInstancesTransforms(0, StreakXf, true, true, true);
	if (NP > 0 || WasP > 0) Puffs->BatchUpdateInstancesTransforms(0, PuffXf, true, true, true);
	Streaks->SetVisibility(NS > 0);
	Puffs->SetVisibility(NP > 0);
	LastStreaks = NS;
	LastPuffs = NP;
}

int32 ADIJetFx::TakeNewHits()
{
	if (!Sim) return 0;
	const long N = Sim->Hits - HitsTaken;
	HitsTaken = Sim->Hits;
	return int32(FMath::Clamp<long>(N, 0, 100000));
}
