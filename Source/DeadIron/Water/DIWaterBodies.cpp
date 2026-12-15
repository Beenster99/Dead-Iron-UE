#include "Water/DIWaterBodies.h"

#include "Components/SplineComponent.h"
#include "Engine/Texture.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionGetMaterialAttributes.h"
#include "Materials/MaterialExpressionSetMaterialAttributes.h"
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
constexpr double SpateReachCm = 150.0; // the most it moves a body from where it was built (Saddell Water's spate is 1.2 m)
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

TArray<UMaterialExpression*> ADIWaterBodies::SplitMaterialOutput(UMaterial* Material)
{
	TArray<UMaterialExpression*> Out;
#if WITH_EDITOR
	if (!Material || !Material->bUseMaterialAttributes) return Out;
	FExpressionInput* Final = Material->GetExpressionInputForProperty(MP_MaterialAttributes);
	if (!Final || !Final->Expression) return Out;
	auto Add = [Material](UMaterialExpression* E)
	{
		Material->GetExpressionCollection().AddExpression(E);
		E->Material = Material;
		E->UpdateMaterialExpressionGuid(true, true);
	};
	Material->Modify();
	UMaterialExpressionGetMaterialAttributes* Split = NewObject<UMaterialExpressionGetMaterialAttributes>(Material, NAME_None, RF_Transactional);
	UMaterialExpressionSetMaterialAttributes* Join = NewObject<UMaterialExpressionSetMaterialAttributes>(Material, NAME_None, RF_Transactional);
	Add(Split);
	Add(Join);
	for (const EMaterialProperty P : {MP_Normal, MP_BaseColor, MP_Opacity, MP_Roughness})
	{
		Split->CreateOrGetOutputAttribute(P);
		Join->CreateOrGetInputAttribute(P);
	}
	Split->MaterialAttributes.Connect(Final->OutputIndex, Final->Expression);
	Join->ConnectInputAttribute(MP_MaterialAttributes, Split, 0);
	Final->Connect(0, Join);
	Out.Add(Split);
	Out.Add(Join);
#endif
	return Out;
}

bool ADIWaterBodies::RiverShowsRipples(const FVector& At, const UTexture* Texture, FString& OutWhy) const
{
	const AWaterBody* River = nullptr;
	double Best = TNumericLimits<double>::Max();
	for (const FBody& B : Bodies)
	{
		const AWaterBody* A = B.Actor.Get();
		const UWaterSplineComponent* S = A && !B.bSea && !B.bLoch ? A->GetWaterSpline() : nullptr;
		if (!S) continue;
		const double D = FVector::Dist2D(S->FindLocationClosestToWorldLocation(At, ESplineCoordinateSpace::World), At);
		if (D <= B.HalfWidthCm && D < Best) Best = D, River = A;
	}
	UWaterBodyRiverComponent* R = River ? Cast<UWaterBodyRiverComponent>(River->GetWaterBodyComponent()) : nullptr;
	if (!R) { OutWhy = TEXT("no river body is drawn there"); return false; }
	// A body tied to no live zone is in the level and has its materials, but is never drawn.
	const AWaterZone* Zone = R->GetWaterZone();
	if (!IsValid(Zone) || Zone->GetWorld() != GetWorld())
	{
		OutWhy = FString::Printf(TEXT("%s is in no water zone, so it isn't drawn"), *River->GetName());
		return false;
	}
	const TPair<const TCHAR*, UMaterialInstanceDynamic*> Each[] = {
		{TEXT("its own"), R->GetWaterMaterialInstance()},
		{TEXT("into the sea"), R->GetRiverToOceanTransitionMaterialInstance()},
		{TEXT("into a loch"), R->GetRiverToLakeTransitionMaterialInstance()}};
	for (const TPair<const TCHAR*, UMaterialInstanceDynamic*>& E : Each)
	{
		UMaterialInstanceDynamic* Mid = E.Value;
		const UMaterial* Base = Mid ? Mid->GetBaseMaterial() : nullptr;
		if (!Base) { OutWhy = FString::Printf(TEXT("%s: no material %s"), *River->GetName(), E.Key); return false; }
		for (const TCHAR* Name : {TEXT("RippleOn"), TEXT("RippleX0"), TEXT("RippleY0"), TEXT("RippleSize")})
		{
			float V = 0.f;
			if (Base->GetScalarParameterValue(FName(Name), V)) continue;
			OutWhy = FString::Printf(TEXT("%s: the material %s (%s) has no %s parameter, so it can't draw the ripples"), *River->GetName(), E.Key, *Base->GetName(), Name);
			return false;
		}
		UTexture* T = nullptr;
		if (!Base->GetTextureParameterValue(FName(TEXT("Ripples")), T))
		{
			OutWhy = FString::Printf(TEXT("%s: the material %s (%s) has no Ripples texture"), *River->GetName(), E.Key, *Base->GetName());
			return false;
		}
		float On = 0.f, X0 = 0.f, Y0 = 0.f, Size = 0.f;
		Mid->GetScalarParameterValue(FName(TEXT("RippleOn")), On);
		Mid->GetScalarParameterValue(FName(TEXT("RippleX0")), X0);
		Mid->GetScalarParameterValue(FName(TEXT("RippleY0")), Y0);
		Mid->GetScalarParameterValue(FName(TEXT("RippleSize")), Size);
		Mid->GetTextureParameterValue(FName(TEXT("Ripples")), T);
		if (On < 0.5f || !Texture || T != Texture)
		{
			OutWhy = FString::Printf(TEXT("%s: the material %s has the ripples %s and %s"), *River->GetName(), E.Key,
				On < 0.5f ? TEXT("switched off") : TEXT("on"), Texture && T == Texture ? TEXT("holds their texture") : TEXT("doesn't hold their texture"));
			return false;
		}
		if (At.X < X0 || At.Y < Y0 || At.X > X0 + Size || At.Y > Y0 + Size)
		{
			OutWhy = FString::Printf(TEXT("%s: the ripples' square (%.0f, %.0f, %.0f cm) on the material %s doesn't cover %s"), *River->GetName(), X0, Y0, Size, E.Key, *At.ToString());
			return false;
		}
	}
	OutWhy = FString::Printf(TEXT("%s, all three materials"), *River->GetName());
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
		if (!A || B.bSea || B.bStuck) continue;
		DeadIronSim::WaterHere H;
		if (!W->At(UDIWaterSubsystem::SimX(B.Probe), UDIWaterSubsystem::SimZ(B.Probe), H)) continue;
		// The drawn surface at the probe now: the spline's own height there (the actor carries it).
		const UWaterSplineComponent* S = A->GetWaterSpline();
		if (!S) continue;
		const float Key = S->FindInputKeyClosestToWorldLocation(B.Probe);
		const double Drawn = S->GetLocationAtSplineInputKey(Key, ESplineCoordinateSpace::World).Z;
		const double Felt = H.Surface * 100.0;
		const double Z = A->GetActorLocation().Z;
		if (!B.bLooked)
		{
			// One probe can't speak for a whole run (a burn joining, a loch the sim reads as the sea): what the
			// builder drew stands, and only the flood's change from now is followed.
			B.bLooked = true;
			B.Base = Felt - Drawn;
			B.BuiltZ = Z;
			UE_LOG(LogDIWaterBodies, Log, TEXT("spate: %s starts %+.0f cm from the felt (drawn %.0f, felt %.0f cm at %.0f %.0f)"),
				*A->GetName(), B.Base, Drawn, Felt, B.Probe.X / 100.0, B.Probe.Y / 100.0);
			continue;
		}
		const double Free = Z + (Felt - B.Base - Drawn);
		const double To = FMath::Clamp(Free, B.BuiltZ - SpateReachCm, B.BuiltZ + SpateReachCm);
		if (To != Free && !B.bAtReach)
		{
			UE_LOG(LogDIWaterBodies, Warning, TEXT("spate: %s held at %+.0f cm from where it was built (it wants %+.0f)"),
				*A->GetName(), To - B.BuiltZ, Free - B.BuiltZ);
		}
		B.bAtReach = To != Free;
		if (FMath::Abs(To - Z) < SpateStepCm) continue;
		A->AddActorWorldOffset(FVector(0.0, 0.0, To - Z));
		if (FMath::Abs(A->GetActorLocation().Z - Z) < 0.1)
		{
			B.bStuck = true;
			UE_LOG(LogDIWaterBodies, Warning, TEXT("spate: %s can't be moved (its mobility); it stays as built"), *A->GetName());
			continue;
		}
		UE_LOG(LogDIWaterBodies, Log, TEXT("spate: %s moved %+.0f cm (drawn %.0f, felt %.0f cm)"), *A->GetName(), To - Z, Drawn, Felt);
		bMoved = true;
	}
	if (bMoved)
	{
		for (TActorIterator<AWaterZone> It(GetWorld()); It; ++It) It->MarkForRebuild(EWaterZoneRebuildFlags::All);
	}
}
