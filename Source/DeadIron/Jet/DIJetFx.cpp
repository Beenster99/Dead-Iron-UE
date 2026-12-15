#include "Jet/DIJetFx.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace DIJetFxDetail
{
const TCHAR* StreakMesh = TEXT("/Engine/BasicShapes/Cube.Cube");   // 100 cm each way, stretched along its flight
const TCHAR* PuffMesh = TEXT("/Engine/BasicShapes/Sphere.Sphere");         // 100 cm across
const TCHAR* StreakMat = TEXT("/Game/Rooms/M_JetStreak.M_JetStreak");
const TCHAR* PuffMat = TEXT("/Game/Rooms/M_JetPuff.M_JetPuff");
const TCHAR* ConeMesh = TEXT("/Engine/BasicShapes/Cone.Cone");   // 100 cm tall, 50 cm radius at its base, tip up
const TCHAR* ConeMat = TEXT("/Game/Rooms/M_JetCone.M_JetCone");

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
	Stream = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Stream"));
	Stream->SetupAttachment(Streaks);
	Stream->SetMobility(EComponentMobility::Movable);
	Stream->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Stream->SetCastShadow(false);
	Stream->ComponentTags.Add(TEXT("DINotGround"));
	Stream->SetUsingAbsoluteLocation(true);
	Stream->SetUsingAbsoluteRotation(true);
	Stream->SetUsingAbsoluteScale(true);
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
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, ConeMesh)) Stream->SetStaticMesh(M);
	if (UMaterialInterface* CM = LoadObject<UMaterialInterface>(nullptr, ConeMat, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		StreamMid = UMaterialInstanceDynamic::Create(CM, this);
		Stream->SetMaterial(0, StreamMid);
	}
	Stream->SetVisibility(false);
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
	// The blaster, the guns and the oil can: their authored Niagara systems (Jet/DIJetFxNiagara.cpp).
	if (FeedNiagara(A, Dt))
	{
		LastStreaks = Sim->Streaks();
		LastPuffs = Sim->Puffs();
		return;
	}
	DrawStream(A, Dt);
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
			// (The blaster's dust is what it beats off the surface: the part's own paint (the jet's colour, from the
			// part as drawn) and its rust, wisp by wisp; 0.13.0, the person: "much more paint dust and rust dust".)
			FLinearColor D = Dust;
			if (bGrit)
			{
				const uint32 H = uint32(NP) * 2654435761u;
				const float Mix = float((H >> 8) & 255u) / 255.f;
				const FLinearColor Rust(0.36f, 0.17f, 0.08f);
				D = Mix < 0.5f ? FMath::Lerp(Base, Dust, 0.25f) : FMath::Lerp(Rust, Dust, Mix - 0.5f);
			}
			Puffs->SetCustomDataValue(NP, 0, D.R, false);
			Puffs->SetCustomDataValue(NP, 1, D.G, false);
			Puffs->SetCustomDataValue(NP, 2, D.B, false);
			// (The blaster's haze: a thin brown-grey cloud, the rust it took off in it; Sim/Jet EBit::Haze.)
			const bool bHaze = B.Kind == DeadIronJet::EBit::Haze;
			if (bHaze)
			{
				Puffs->SetCustomDataValue(NP, 0, D.R * 0.85f, false);
				Puffs->SetCustomDataValue(NP, 1, D.G * 0.8f, false);
				Puffs->SetCustomDataValue(NP, 2, D.B * 0.75f, false);
			}
			Puffs->SetCustomDataValue(NP, 3, Alpha * (bHaze ? 0.16f : bGrit ? 0.45f : bWater ? 0.2f : bOil ? 0.25f : 0.35f), false);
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

void ADIJetFx::DrawStream(const FDIJetAim& A, float Dt)
{
	// Eased in and out (a trigger's squeeze and let-go, not a switch), only for the blaster and the guns.
	const bool bWants = A.bFiring && (Kind == DeadIronJet::EJet::Grit || Kind == DeadIronJet::EJet::Paint);
	StreamOn = FMath::FInterpConstantTo(StreamOn, bWants ? 1.f : 0.f, Dt, bWants ? 8.f : 5.f);
	if (!StreamMid || StreamOn <= 0.01f)
	{
		Stream->SetVisibility(false);
		return;
	}
	const FVector Dir = A.Dir.GetSafeNormal();
	// From the nozzle to what it meets (or as far as it reaches), widening at the jet's own cone.
	double Len = Sim ? Sim->T.Reach * 0.8 : 150.0;
	if (A.bHit) Len = FMath::Max(5.0, FVector::DotProduct(A.At - A.Nozzle, Dir) + 4.0);
	const double Half = Sim ? Sim->T.Cone : 0.1;
	const double Radius = FMath::Max(0.6, Len * FMath::Tan(Half) * 0.9);
	// (The engine's cone has its tip up: turned to point back at the nozzle.)
	const FQuat Q = FRotationMatrix::MakeFromZ(-Dir).ToQuat();
	Stream->SetWorldTransform(FTransform(Q, A.Nozzle + Dir * Len * 0.5, FVector(Radius / 50.0, Radius / 50.0, Len / 100.0)));
	const bool bGrit = Kind == DeadIronJet::EJet::Grit;
	// (The blaster's stream is mostly air: a pale cone, a little more of it than of the grit in it: 0.13.0.)
	const FLinearColor C = bGrit ? FLinearColor(0.86f, 0.85f, 0.82f) : FLinearColor(Colour) * 0.85f + FLinearColor(0.1f, 0.1f, 0.1f);
	StreamMid->SetVectorParameterValue(TEXT("Color"), C);
	StreamMid->SetScalarParameterValue(TEXT("Opacity"), StreamOn * (bGrit ? 0.28f : 0.16f));
	Stream->SetVisibility(true);
}

int32 ADIJetFx::TakeNewHits()
{
	if (!Sim) return 0;
	const long N = Sim->Hits - HitsTaken;
	HitsTaken = Sim->Hits;
	return int32(FMath::Clamp<long>(N, 0, 100000));
}
