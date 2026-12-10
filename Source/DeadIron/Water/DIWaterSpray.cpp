// Spray and splash, drawn (DIWaterSpray.h).
#include "Water/DIWaterSpray.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fx/DIAuthoredFx.h"
#include "GameFramework/Character.h"
#include "Map/DIEstate.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Water/DIWaterRipples.h"
#include "Water/DIWaterSubsystem.h"

namespace DIWaterSprayDetail
{
const double DripFor = 20.0;     // s a truck drips after coming out
// Drops and puffs sent to Niagara at most a frame (the rest of a burst still flies in the CPU's own count).
constexpr int32 MostBorn = 1024, MostMist = 128;
} // namespace DIWaterSprayDetail
using namespace DIWaterSprayDetail;

ADIWaterSpray::ADIWaterSpray()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Tags.Add(TEXT("DINotGround"));
}

void ADIWaterSpray::BeginPlay()
{
	Super::BeginPlay();
	SetActorTransform(FTransform::Identity);
	// The spray's look: the hand-authored NS_DIWheelSpray (Docs/WorkshopFx.md). Missing, it says so once and
	// nothing older stands in (Docs/Authoring.md rule 3); the drops still fly here for the ripples and tests.
	Fx = DIAuthoredFx::Make(this, TEXT("NS_DIWheelSpray"), TEXT("SprayFx"));
	if (Fx)
	{
		Fx->SetVariableInt(TEXT("User.Born"), 0);
		Fx->SetVariableInt(TEXT("User.Mist"), 0);
	}
	WasLife.Init(0.0, (int32)Spray.Drops().size());
	WasAge.Init(1e9, (int32)Spray.Mist().size());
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

	// What Niagara is sent: the drops and mist puffs thrown this frame (a slot whose life went up was just
	// thrown again). Niagara flies them on, sheets and splashes them on the GPU.
	const int32 Flying = Spray.Flying();
	Most = FMath::Max(Most, Flying);
	const std::vector<DeadIronSim::FWaterDrop>& Pool = Spray.Drops();
	const std::vector<DeadIronSim::FMistPuff>& MP = Spray.Mist();
	BornAt.Reset();
	BornVel.Reset();
	BornWater.Reset();
	MistAt.Reset();
	MistVel.Reset();
	for (int32 K = 0; K < WasLife.Num() && K < (int32)Pool.size(); ++K)
	{
		const DeadIronSim::FWaterDrop& D = Pool[(size_t)K];
		const bool bNew = D.Life > 0 && D.Life > WasLife[K] + 1e-6;
		WasLife[K] = D.Life;
		if (!bNew || BornAt.Num() >= MostBorn) continue;
		const FVector P(D.Pos.x * 100.0, D.Pos.z * 100.0, D.Pos.y * 100.0);
		BornAt.Add(FVector4f(float(P.X), float(P.Y), float(P.Z), float(D.Size * 100.0)));
		BornVel.Add(FVector4f(float(D.Vel.x * 100.0), float(D.Vel.z * 100.0), float(D.Vel.y * 100.0), float(D.Life)));
		DeadIronSim::WaterHere Q;
		BornWater.Add(Water->At(P.X / 100.0, P.Y / 100.0, Q) ? float(Q.Surface * 100.0) : float(P.Z - 30.0));
	}
	for (int32 K = 0; K < WasAge.Num() && K < (int32)MP.size(); ++K)
	{
		const DeadIronSim::FMistPuff& M = MP[(size_t)K];
		const bool bNew = M.Live() && M.Age < WasAge[K];
		WasAge[K] = M.Live() ? M.Age : 1e9;
		if (!bNew || MistAt.Num() >= MostMist) continue;
		MistAt.Add(FVector4f(float(M.Pos.x * 100.0), float(M.Pos.z * 100.0), float(M.Pos.y * 100.0), float(M.Strength)));
		MistVel.Add(FVector4f(float(M.Vel.x * 100.0), float(M.Vel.z * 100.0), float(M.Vel.y * 100.0), float(M.Life)));
	}
	Sent += BornAt.Num();
	const bool bBusy = Flying > 0 || Spray.MistLive() > 0;
	if (Fx)
	{
		if (BornAt.Num() > 0 || bWasSending)
		{
			UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Fx, TEXT("User.BornAt"), TConstArrayView<FVector4f>(BornAt));
			UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Fx, TEXT("User.BornVel"), TConstArrayView<FVector4f>(BornVel));
			UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayFloat(Fx, TEXT("User.BornWater"), BornWater);
		}
		if (MistAt.Num() > 0 || bWasSending)
		{
			UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Fx, TEXT("User.MistAt"), TConstArrayView<FVector4f>(MistAt));
			UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Fx, TEXT("User.MistVel"), TConstArrayView<FVector4f>(MistVel));
		}
		Fx->SetVariableInt(TEXT("User.Born"), BornAt.Num());
		Fx->SetVariableInt(TEXT("User.Mist"), MistAt.Num());
		FBox Box(EForceInit::ForceInit);
		for (int32 K = 0; K < BornAt.Num(); ++K)
		{
			const FVector P(BornAt[K].X, BornAt[K].Y, BornAt[K].Z);
			const FVector V(BornVel[K].X, BornVel[K].Y, BornVel[K].Z);
			Box += P;
			Box += P + V * double(BornVel[K].W);
			Box += FVector(P.X, P.Y, BornWater[K] - 30.0);
		}
		for (int32 K = 0; K < MistAt.Num(); ++K)
		{
			const FVector P(MistAt[K].X, MistAt[K].Y, MistAt[K].Z);
			Box += P;
			Box += P + FVector(MistVel[K].X, MistVel[K].Y, MistVel[K].Z) * double(MistVel[K].W);
		}
		if (Box.IsValid) DIAuthoredFx::Cover(Fx, Box.ExpandBy(150.0));
		DIAuthoredFx::Wake(Fx, bBusy, Quiet, Dt, 3.0);
	}
	bWasSending = BornAt.Num() > 0 || MistAt.Num() > 0;
	bWasFlying = bBusy;
}
