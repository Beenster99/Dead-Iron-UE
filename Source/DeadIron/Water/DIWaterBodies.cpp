#include "Water/DIWaterBodies.h"

#include "Components/SplineComponent.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"
#include "WaterBodyRiverComponent.h"
#include "WaterSplineComponent.h"
#include "WaterSplineMetadata.h"
#include "WaterZoneActor.h"
#include "Water/DIWaterSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIWaterBodies, Log, All);

namespace
{
const FName BodyTag(TEXT("DIWaterBody"));
constexpr double SpateStepCm = 2.0;    // the drawn water follows the sim's once they part by this much
constexpr double SpateLookS = 0.5;     // how often it looks (floods rise over minutes)
}

ADIWaterBodies::ADIWaterBodies()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	bReplicates = false;
}

ADIWaterBodies* ADIWaterBodies::Find(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	for (TActorIterator<ADIWaterBodies> It(World); It; ++It) return *It;
	return nullptr;
}

void ADIWaterBodies::BeginPlay()
{
	Super::BeginPlay();
	FindBodies();
}

void ADIWaterBodies::FindBodies()
{
	bFound = true;
	Bodies.Reset();
	Mids.Reset();
	int32 Rivers = 0, Lochs = 0, Seas = 0;
	for (TActorIterator<AWaterBody> It(GetWorld()); It; ++It)
	{
		AWaterBody* A = *It;
		if (!A->Tags.Contains(BodyTag)) continue;
		FBody B;
		B.Actor = A;
		B.bSea = A->GetWaterBodyType() == EWaterBodyType::Ocean;
		B.bLoch = A->GetWaterBodyType() == EWaterBodyType::Lake;
		const UWaterSplineComponent* S = A->GetWaterSpline();
		if (S && S->GetNumberOfSplinePoints() > 0)
		{
			if (B.bLoch)
			{
				FVector C = FVector::ZeroVector;
				for (int32 I = 0; I < S->GetNumberOfSplinePoints(); ++I) C += S->GetLocationAtSplinePoint(I, ESplineCoordinateSpace::World);
				B.Probe = C / S->GetNumberOfSplinePoints();
			}
			else
			{
				B.Probe = S->GetLocationAtSplinePoint(S->GetNumberOfSplinePoints() / 2, ESplineCoordinateSpace::World);
			}
		}
		if (UWaterBodyComponent* C = A->GetWaterBodyComponent())
		{
			if (A->GetWaterBodyType() == EWaterBodyType::River)
			{
				// (The plugin's river width is per point in its metadata; 40 m covers both rivers' channels.)
				B.HalfWidthCm = 2000.0;
			}
			if (UMaterialInstanceDynamic* Mid = C->GetWaterMaterialInstance()) Mids.AddUnique(Mid);
			// (14 Dec) Where a river meets the sea or a loch it draws with its transition material: at the
			// yard's ford that is the whole river (the sea's extent covers the map), so the ripples go there too.
			if (UWaterBodyRiverComponent* R = Cast<UWaterBodyRiverComponent>(C))
			{
				if (UMaterialInstanceDynamic* Mid = R->GetRiverToOceanTransitionMaterialInstance()) Mids.AddUnique(Mid);
				if (UMaterialInstanceDynamic* Mid = R->GetRiverToLakeTransitionMaterialInstance()) Mids.AddUnique(Mid);
			}
		}
		Rivers += A->GetWaterBodyType() == EWaterBodyType::River;
		Lochs += B.bLoch;
		Seas += B.bSea;
		Bodies.Add(B);
	}
	UE_LOG(LogDIWaterBodies, Log, TEXT("water bodies: %d (the sea %d, lochs %d, river runs %d), %d water materials"),
		Bodies.Num(), Seas, Lochs, Rivers, Mids.Num());
}

const TArray<TObjectPtr<UMaterialInstanceDynamic>>& ADIWaterBodies::WaterMids()
{
	if (!bFound) FindBodies();
	return Mids;
}

void ADIWaterBodies::SetShown(bool bShown)
{
	if (!bFound) FindBodies();
	for (const FBody& B : Bodies)
		if (AWaterBody* A = B.Actor.Get()) A->SetActorHiddenInGame(!bShown);
	for (TActorIterator<AWaterZone> It(GetWorld()); It; ++It)
	{
		It->SetActorHiddenInGame(!bShown);
		It->MarkForRebuild(EWaterZoneRebuildFlags::All);
	}
}

bool ADIWaterBodies::SetRiverCurves(AWaterBody* River, const TArray<float>& WidthCm, const TArray<float>& DepthCm,
	const TArray<float>& VelocityCmS)
{
	UWaterSplineMetadata* M = River ? River->GetWaterSplineMetadata() : nullptr;
	if (!M) return false;
	M->Modify();
	auto Fill = [](FInterpCurveFloat& Curve, const TArray<float>& Values)
	{
		Curve.Points.Reset(Values.Num());
		for (int32 I = 0; I < Values.Num(); ++I)
			Curve.Points.Emplace(float(I), Values[I], 0.f, 0.f, CIM_Linear);
	};
	Fill(M->RiverWidth, WidthCm);
	Fill(M->Depth, DepthCm);
	Fill(M->WaterVelocityScalar, VelocityCmS);
	if (UWaterSplineComponent* S = River->GetWaterSpline()) S->K2_SynchronizeAndBroadcastDataChange();
	return true;
}

bool ADIWaterBodies::DrawnSurface(const FVector& At, double& OutZ, FString* OutBody) const
{
	double Best = TNumericLimits<double>::Max();
	for (const FBody& B : Bodies)
	{
		const AWaterBody* A = B.Actor.Get();
		if (!A || B.bSea) continue;
		const UWaterSplineComponent* S = A->GetWaterSpline();
		if (!S) continue;
		const float Key = S->FindInputKeyClosestToWorldLocation(At);
		const FVector P = S->GetLocationAtSplineInputKey(Key, ESplineCoordinateSpace::World);
		const double D = FVector::Dist2D(P, At);
		if (B.bLoch)
		{
			// A loch is flat at its level wherever it is (its outline holds the point: nearest is good enough here).
			if (D < Best && D < 5000.0)
			{
				Best = D;
				OutZ = P.Z;
				if (OutBody) *OutBody = A->GetName();
			}
		}
		else if (D <= B.HalfWidthCm && D < Best)
		{
			Best = D;
			OutZ = P.Z;
			if (OutBody) *OutBody = A->GetName();
		}
	}
	return Best < TNumericLimits<double>::Max();
}

void ADIWaterBodies::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextSpateLook) return;
	NextSpateLook = Now + SpateLookS;
	if (!bFound) FindBodies();
	FollowSpate();
}

void ADIWaterBodies::FollowSpate()
{
	const DeadIronSim::IWater* W = UDIWaterSubsystem::WaterOf(this);
	if (!W) return;
	bool bMoved = false;
	for (FBody& B : Bodies)
	{
		AWaterBody* A = B.Actor.Get();
		if (!A || B.bSea) continue;
		DeadIronSim::WaterHere H;
		if (!W->At(UDIWaterSubsystem::SimX(B.Probe), UDIWaterSubsystem::SimZ(B.Probe), H)) continue;
		// The drawn surface at the probe now: the spline's own height there (the actor carries it).
		const UWaterSplineComponent* S = A->GetWaterSpline();
		if (!S) continue;
		const float Key = S->FindInputKeyClosestToWorldLocation(B.Probe);
		const double Drawn = S->GetLocationAtSplineInputKey(Key, ESplineCoordinateSpace::World).Z;
		const double Felt = H.Surface * 100.0;
		if (FMath::Abs(Felt - Drawn) < SpateStepCm) continue;
		A->AddActorWorldOffset(FVector(0.0, 0.0, Felt - Drawn));
		bMoved = true;
	}
	if (bMoved)
	{
		for (TActorIterator<AWaterZone> It(GetWorld()); It; ++It) It->MarkForRebuild(EWaterZoneRebuildFlags::All);
	}
}
