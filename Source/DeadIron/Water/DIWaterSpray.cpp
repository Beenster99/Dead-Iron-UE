// Spray and splash, drawn (DIWaterSpray.h).
#include "Water/DIWaterSpray.h"

#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Map/DIEstate.h"
#include "Materials/MaterialInterface.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Water/DIWaterRipples.h"
#include "Water/DIWaterSubsystem.h"

namespace DIWaterSprayDetail
{
const TCHAR* DropMesh = TEXT("/Engine/BasicShapes/Cube.Cube");      // 12 triangles, 100 cm
const TCHAR* MistMeshPath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
const TCHAR* DropMat = TEXT("/Game/Water/M_WaterDrop.M_WaterDrop");
const TCHAR* MistMat = TEXT("/Game/Water/M_WaterMist.M_WaterMist");
const double Streak = 0.035;     // s of a drop's own flight drawn as its streak (Dead Iron's)
const double DripFor = 20.0;     // s a truck drips after coming out
} // namespace DIWaterSprayDetail
using namespace DIWaterSprayDetail;

ADIWaterSpray::ADIWaterSpray()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = false;
	auto Make = [this](const TCHAR* Name) {
		UInstancedStaticMeshComponent* C = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->bDisableCollision = true;
		C->ComponentTags.Add(TEXT("DINotGround"));
		return C;
	};
	Drops = Make(TEXT("Drops"));
	RootComponent = Drops;
	MistMesh = Make(TEXT("Mist"));
	MistMesh->SetupAttachment(Drops);
	MistMesh->NumCustomDataFloats = 1;
	Tags.Add(TEXT("DINotGround"));
}

void ADIWaterSpray::BeginPlay()
{
	Super::BeginPlay();
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, DropMesh)) Drops->SetStaticMesh(M);
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, MistMeshPath)) MistMesh->SetStaticMesh(M);
	UMaterialInterface* DM = LoadObject<UMaterialInterface>(nullptr, DropMat);
	UMaterialInterface* MM = LoadObject<UMaterialInterface>(nullptr, MistMat);
	if (DM) Drops->SetMaterial(0, DM);
	if (MM) MistMesh->SetMaterial(0, MM);
	if (!DM || !MM) { UE_LOG(LogTemp, Warning, TEXT("[DeadIron] %s or %s missing: run Tools/water/ue_build_water.py. Spray is drawn grey."), DropMat, MistMat); }
	const FTransform Hidden(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
	Shown.Init(Hidden, (int32)Spray.Drops().size());
	MistShown.Init(Hidden, (int32)Spray.Mist().size());
	Drops->AddInstances(Shown, false, true);
	MistMesh->AddInstances(MistShown, false, true);
	Drops->SetVisibility(false);
	MistMesh->SetVisibility(false);
}

void ADIWaterSpray::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const DeadIronSim::IWater* Water = UDIWaterSubsystem::WaterOf(this);
	if (!Water) return;
	const double Dt = FMath::Clamp<double>(DeltaSeconds, 1e-4, 0.05);
	DeadIronSim::WaterHere H;
	auto Sim = [](const FVector& P) { return DeadIronSim::V3(P.X / 100.0, P.Z / 100.0, P.Y / 100.0); };
	auto SimDir = [](const FVector& D) { const FVector L = D.GetSafeNormal2D(); return DeadIronSim::V3(L.X, 0.0, L.Y); };
	ADIWaterRipples* Ripples = ADIWaterRipples::Find(this);
	TSet<TWeakObjectPtr<AActor>> Seen;

	// The trucks: each wheel in water, a plunge on arriving fast, the bow wave breaking, drips after.
	if (const UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
		for (const TObjectPtr<ADITruck>& T : Trucks->AllTrucks())
		{
			if (!IsValid(T)) continue;
			Seen.Add(T.Get());
			FWas& W = Was.FindOrAdd(T.Get());
			const TArray<FDIDrawnWheel>& Ws = T->Wheels();
			W.Feet.SetNum(Ws.Num());
			W.Depth.SetNum(Ws.Num());
			bool bAnyWet = false;
			FVector Mid = FVector::ZeroVector, Fwd = FVector::ZeroVector;
			double FrontMost = -1e30;
			for (int32 K = 0; K < Ws.Num(); ++K)
			{
				const FDIDrawnWheel& Wh = Ws[K];
				Mid += Wh.Foot;
				Fwd += Wh.Forward;
				FVector V = W.Feet[K].IsZero() ? FVector::ZeroVector : (Wh.Foot - W.Feet[K]) / (100.0 * Dt);
				if (V.SizeSquared() > 400.0) V = FVector::ZeroVector;   // a teleport
				W.Feet[K] = Wh.Foot;
				double D = 0.0, Surface = 0.0;
				if (Water->At(Wh.Foot.X / 100.0, Wh.Foot.Y / 100.0, H)) D = FMath::Max(0.0, H.Surface - Wh.Foot.Z / 100.0), Surface = H.Surface;
				if (D > 0.02)
				{
					bAnyWet = true;
					W.Deepest = FMath::Max(W.Deepest, D);
					// (Thrown from the surface over the tyre's back.)
					const FVector At(Wh.Foot.X - Wh.Forward.X * 30.0, Wh.Foot.Y - Wh.Forward.Y * 30.0, Surface * 100.0);
					Spray.Wheel(Sim(At), SimDir(Wh.Forward), Sim(V), D, Wh.Slip, Dt);
					if (W.Depth[K] < 0.05 && D > 0.1)
					{
						const FVector In(Wh.Foot.X, Wh.Foot.Y, Surface * 100.0);
						Spray.Plunge(Sim(In), Sim(V) + DeadIronSim::V3(0, -0.5, 0), 0.45);
						if (Ripples) Ripples->AddDrop(In, 0.6f, (float)FMath::Clamp(-0.025 * V.Size(), -0.12, 0.0));
					}
				}
				W.Depth[K] = D;
				FrontMost = FMath::Max(FrontMost, FVector::DotProduct(Wh.Foot, Wh.Forward));
			}
			if (Ws.Num() == 0) continue;
			Mid /= Ws.Num();
			Fwd = Fwd.GetSafeNormal2D();
			// Her bow wave breaking: as high as the ripples stand just ahead of her front wheels.
			if (bAnyWet && Ripples)
			{
				const FVector Front = Mid + Fwd * (FrontMost - FVector::DotProduct(Mid, Fwd) + 60.0);
				const float Bow = Ripples->HeightAt(Front);
				if (Water->At(Front.X / 100.0, Front.Y / 100.0, H))
				{
					const FVector V = T->GetVelocity() / 100.0;
					Spray.Bow(Sim(FVector(Front.X, Front.Y, H.Surface * 100.0)), SimDir(Fwd), 1.9, Bow, FVector::DotProduct(V, Fwd), Dt);
				}
			}
			// Dripping off her for a while after she comes out.
			W.DryFor = bAnyWet ? 0.0 : W.DryFor + Dt;
			if (W.DryFor > DripFor) W.Deepest = 0.0;
			if (!bAnyWet && W.Deepest > 0.05 && W.DryFor < DripFor)
			{
				const double Wet = (1.0 - W.DryFor / DripFor) * FMath::Min(1.0, W.Deepest / 0.4);
				double Len = 0.0;
				for (const FDIDrawnWheel& Wh : Ws) Len = FMath::Max(Len, FMath::Abs(FVector::DotProduct(Wh.Foot - Mid, Fwd)) * 2.0 / 100.0);
				Spray.Drip(Sim(Mid + FVector(0, 0, 55.0)), SimDir(Fwd), 1.7, FMath::Max(1.5, Len), Wet, Dt);
			}
		}

	// Players wading: spray off their legs as they go, a plunge jumping in.
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		ACharacter* C = *It;
		Seen.Add(C);
		FWas& W = Was.FindOrAdd(C);
		W.Depth.SetNum(1);
		const float Half = C->GetCapsuleComponent() ? C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
		const FVector Feet = C->GetActorLocation() - FVector(0, 0, Half);
		double D = 0.0;
		if (Water->At(Feet.X / 100.0, Feet.Y / 100.0, H)) D = FMath::Max(0.0, H.Surface - Feet.Z / 100.0);
		const FVector V = C->GetVelocity() / 100.0;
		if (D > 0.05)
		{
			const FVector At(Feet.X, Feet.Y, H.Surface * 100.0);
			Spray.Wheel(Sim(At), SimDir(V.IsNearlyZero() ? C->GetActorForwardVector() : V), Sim(V) * 0.5, FMath::Min(D, 0.5) * 0.4, 0.0, Dt);
			if (W.Depth[0] < 0.05 && D > 0.15 && V.Z < -1.5)
			{
				Spray.Plunge(Sim(At), Sim(V), 0.3);
				if (Ripples) Ripples->AddDrop(At, 0.4f, -0.05f);
			}
		}
		W.Depth[0] = D;
	}
	for (auto It = Was.CreateIterator(); It; ++It)
		if (!It.Key().IsValid() || !Seen.Contains(It.Key())) It.RemoveCurrent();

	// Fly them; a drop landing on the water rings the ripples (every few: a ripple cell is 12.5 cm).
	const ADIEstate* Estate = ADIEstate::Find(this);
	int32 Rings = 0;
	Spray.Step(
		Dt, [Water](double X, double Z, double& S) {
			DeadIronSim::WaterHere Q;
			if (!Water->At(X, Z, Q)) return false;
			S = Q.Surface;
			return true;
		},
		[Estate](double X, double Z) { return Estate ? Estate->GroundZ(FVector(X * 100.0, Z * 100.0, 0.0)) / 100.0 : -1e9; },
		[Ripples, &Rings](double X, double Y, double Z, double Size) {
			if (Ripples && (Size > 0.045 || (++Rings % 4) == 0)) Ripples->AddDrop(FVector(X * 100.0, Z * 100.0, Y * 100.0), 0.12f, (float)(-0.08 * Size));
		});

	// Draw: each drop a cube stretched along its flight into a streak; each puff a sphere, its age to the material.
	const int32 Flying = Spray.Flying();
	Most = FMath::Max(Most, Flying);
	const int32 MistLive = Spray.MistLive();
	if (Flying == 0 && MistLive == 0 && !bWasFlying) return;
	const FTransform Hidden(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
	const std::vector<DeadIronSim::FWaterDrop>& Pool = Spray.Drops();
	for (int32 K = 0; K < Shown.Num(); ++K)
	{
		const DeadIronSim::FWaterDrop& D = Pool[(size_t)K];
		if (D.Life <= 0)
		{
			Shown[K] = Hidden;
			continue;
		}
		const FVector V(D.Vel.x, D.Vel.z, D.Vel.y);
		const double Len = D.Size + V.Size() * Streak;
		const FQuat Q = V.IsNearlyZero() ? FQuat::Identity : FRotationMatrix::MakeFromX(V).ToQuat();
		Shown[K] = FTransform(Q, FVector(D.Pos.x * 100.0, D.Pos.z * 100.0, D.Pos.y * 100.0), FVector(Len, D.Size * 0.7, D.Size * 0.7));
	}
	Drops->BatchUpdateInstancesTransforms(0, Shown, true, true, true);
	const std::vector<DeadIronSim::FMistPuff>& MP = Spray.Mist();
	for (int32 K = 0; K < MistShown.Num(); ++K)
	{
		const DeadIronSim::FMistPuff& M = MP[(size_t)K];
		if (!M.Live())
		{
			MistShown[K] = Hidden;
			continue;
		}
		const double S = M.Size(Spray.Config()) * M.Strength;
		MistShown[K] = FTransform(FQuat::Identity, FVector(M.Pos.x * 100.0, M.Pos.z * 100.0, M.Pos.y * 100.0), FVector(S));
		MistMesh->SetCustomDataValue(K, 0, (float)(M.Age / FMath::Max(M.Life, 1e-3)), false);
	}
	MistMesh->BatchUpdateInstancesTransforms(0, MistShown, true, true, true);
	bWasFlying = Flying > 0 || MistLive > 0;
	Drops->SetVisibility(Flying > 0);
	MistMesh->SetVisibility(MistLive > 0);
}
