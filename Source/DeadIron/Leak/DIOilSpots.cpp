#include "Leak/DIOilSpots.h"

#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace DIOilSpotsDetail
{
// (Set again now and then while wet: a part's look is rebuilt by other things too, the workshop's finish,
// its condition, which make new material instances.)
constexpr double ResetEvery = 0.5;
const FName SpotOn(TEXT("OilSpotOn"));
const FName SpotDark(TEXT("OilSpotDark"));
const FName SpotA[4] = {TEXT("OilSpotA0"), TEXT("OilSpotA1"), TEXT("OilSpotA2"), TEXT("OilSpotA3")};
const FName SpotB[4] = {TEXT("OilSpotB0"), TEXT("OilSpotB1"), TEXT("OilSpotB2"), TEXT("OilSpotB3")};
} // namespace DIOilSpotsDetail
using namespace DIOilSpotsDetail;

UDIOilSpots* UDIOilSpots::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIOilSpots>() : nullptr;
}

bool UDIOilSpots::Shows(const UMaterialInterface* M)
{
	float V = 0.f;
	return M && M->GetScalarParameterValue(FHashedMaterialParameterInfo(SpotOn), V);
}

bool UDIOilSpots::Land(UPrimitiveComponent* Prim, const FVector& At, const FVector& Normal, double Ml)
{
	UMeshComponent* C = Cast<UMeshComponent>(Prim);
	if (!C || Ml <= 0.0 || (GetWorld() && GetWorld()->GetNetMode() == NM_DedicatedServer)) return false;
	FWetted* W = Wetted.Find(C);
	if (!W)
	{
		bool bShows = false;
		for (int32 m = 0; m < C->GetNumMaterials() && !bShows; ++m) bShows = Shows(C->GetMaterial(m));
		if (!bShows) return false;
		W = &Wetted.Add(C);
	}
	// Into the part's own frame, as the material's LocalPosition has it (unscaled), with its down and the
	// face's normal there.
	const FTransform& X = C->GetComponentTransform();
	const FVector L = X.InverseTransformPosition(At);
	const FVector Down = X.InverseTransformVectorNoScale(FVector(0, 0, -1)).GetSafeNormal();
	const FVector N = X.InverseTransformVectorNoScale(Normal).GetSafeNormal();
	// (Spot sizes are real centimetres on the part: scaled into its unscaled frame.)
	const double Scale = FMath::Max(X.GetMaximumAxisScale(), 1e-3);
	W->Set.Add(L.X * Scale, L.Y * Scale, L.Z * Scale, Down.X, Down.Y, Down.Z, N.X, N.Y, N.Z, Ml);
	W->bChanged = true;
	return true;
}

const DeadIronLeak::OilSpotSet* UDIOilSpots::On(const UPrimitiveComponent* C) const
{
	const FWetted* W = Wetted.Find(TWeakObjectPtr<UMeshComponent>(const_cast<UMeshComponent*>(Cast<UMeshComponent>(C))));
	return W ? &W->Set : nullptr;
}

void UDIOilSpots::SetOn(UMeshComponent* C, const FWetted& W, bool bClear) const
{
	const double Scale = FMath::Max(C->GetComponentTransform().GetMaximumAxisScale(), 1e-3);
	FLinearColor A[4], B[4];
	float Dark[4] = {0, 0, 0, 0};
	const auto& S = W.Set.Spots();
	for (int32 i = 0; i < 4; ++i)
	{
		A[i] = B[i] = FLinearColor(0, 0, 0, 0);
		if (bClear || i >= int32(S.size()) || !S[size_t(i)].Used()) continue;
		const DeadIronLeak::OilSpot& P = S[size_t(i)];
		A[i] = FLinearColor(float(P.Ax / Scale), float(P.Ay / Scale), float(P.Az / Scale), float(P.Radius / Scale));
		B[i] = FLinearColor(float(P.Bx / Scale), float(P.By / Scale), float(P.Bz / Scale), float(P.Wet));
		Dark[i] = float(P.Dark);
	}
	for (int32 m = 0; m < C->GetNumMaterials(); ++m)
	{
		UMaterialInterface* Mat = C->GetMaterial(m);
		if (!Shows(Mat)) continue;
		UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(Mat);
		if (!D)
		{
			if (bClear) continue;
			D = UMaterialInstanceDynamic::Create(Mat, C);
			if (!D) continue;
			C->SetMaterial(m, D);
		}
		D->SetScalarParameterValue(SpotOn, bClear ? 0.f : 1.f);
		for (int32 i = 0; i < 4; ++i)
		{
			D->SetVectorParameterValue(SpotA[i], A[i]);
			D->SetVectorParameterValue(SpotB[i], B[i]);
		}
		D->SetVectorParameterValue(SpotDark, FLinearColor(Dark[0], Dark[1], Dark[2], Dark[3]));
	}
}

void UDIOilSpots::Tick(float Dt)
{
	for (auto It = Wetted.CreateIterator(); It; ++It)
	{
		UMeshComponent* C = It.Key().Get();
		FWetted& W = It.Value();
		if (!C)
		{
			It.RemoveCurrent();
			continue;
		}
		const bool bLeft = W.Set.Step(Dt);
		W.SinceSet += Dt;
		if (!bLeft)
		{
			SetOn(C, W, true);
			It.RemoveCurrent();
			continue;
		}
		// (While it's sprayed, every frame; after, as it soaks in, twice a second is plenty.)
		if (W.bChanged || W.SinceSet >= ResetEvery)
		{
			SetOn(C, W, false);
			W.SinceSet = 0.0;
			W.bChanged = false;
		}
	}
}

TStatId UDIOilSpots::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIOilSpots, STATGROUP_Tickables); }
