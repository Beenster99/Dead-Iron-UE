#include "Leak/DIOilLook.h"
#include "Vehicle/DIPartIds.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"

using namespace DeadIronLeak;
using DeadIronSim::V3;

namespace DIOilLook
{
namespace
{
const std::map<std::string, KindOil>& All()
{
	static std::map<std::string, KindOil> S;
	static bool bLoaded = false;
	if (!bLoaded)
	{
		bLoaded = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Leaks/oil_sources.json"));
		std::string Error;
		if (LoadOilSourcesFile(TCHAR_TO_UTF8(*Path), S, &Error))
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] oil: %d kinds' engines in pieces, from %s"), int32(S.size()), *Path);
		}
		else
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] oil: couldn't read %s (%s): no oil drawn on her pieces"), *Path, UTF8_TO_TCHAR(Error.c_str()));
		}
	}
	return S;
}

V3 Com(const ADITruck* T) { return T && T->Sim() ? T->Sim()->Kit().Com : V3(); }

FLinearColor Four(const FVector& P, double W) { return FLinearColor(float(P.X), float(P.Y), float(P.Z), float(W)); }

const FName PA[PartOilLook::MaxSegs] = {TEXT("OilA0"), TEXT("OilA1"), TEXT("OilA2"), TEXT("OilA3")};
const FName PB[PartOilLook::MaxSegs] = {TEXT("OilB0"), TEXT("OilB1"), TEXT("OilB2"), TEXT("OilB3")};
const FName PBand[PartOilLook::MaxBands] = {TEXT("OilBand0"), TEXT("OilBand1")};
// (A band round a joint is this deep each side of it, cm.)
constexpr double BandHalfCm = 1.6;
} // namespace

const KindOil* SourcesOf(const ADITruck* T)
{
	if (!T) return nullptr;
	const auto& S = All();
	const auto It = S.find(std::string(TCHAR_TO_UTF8(*T->Kind.ToString().ToLower())));
	return It == S.end() ? nullptr : &It->second;
}

V3 DownOf(const ADITruck* T)
{
	if (!T) return V3(0, -1, 0);
	const FVector L = T->GetActorTransform().InverseTransformVectorNoScale(FVector(0, 0, -1));
	// (Unreal's local (x, y, z) is her design frame's (x, z, y): DITruckFrame.)
	return V3(L.X, L.Z, L.Y).Normalized();
}

FVector WorldOf(const ADITruck* T, const V3& Design)
{
	if (!T) return FVector::ZeroVector;
	return T->GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(Design - Com(T)));
}

std::array<OilRun, OilLeakCount> RunsOf(const ADITruck* T)
{
	const KindOil* K = SourcesOf(T);
	return K ? TraceAll(*K, DownOf(T)) : std::array<OilRun, OilLeakCount>{};
}

FName PieceAt(const ADITruck* T, FName Part)
{
	const KindOil* K = SourcesOf(T);
	if (!K || Part.IsNone()) return NAME_None;
	return K->Box(DIPartIds::Std(Part)) ? Part : FName();
}

bool SetOn(UStaticMeshComponent* C, const ADITruck* T, const PartOilLook& L)
{
	if (!C || !T) return false;
	const FTransform& Xf = C->GetComponentTransform();
	const double Scale = FMath::Max(0.01, Xf.GetScale3D().GetAbsMax());
	auto Local = [&](const V3& D) { return Xf.InverseTransformPosition(WorldOf(T, D)); };
	FLinearColor A[PartOilLook::MaxSegs], B[PartOilLook::MaxSegs], Band[PartOilLook::MaxBands];
	float Fresh[PartOilLook::MaxSegs] = {0, 0, 0, 0}, Grime[PartOilLook::MaxSegs] = {0, 0, 0, 0};
	for (int32 i = 0; i < PartOilLook::MaxSegs; ++i)
	{
		A[i] = B[i] = FLinearColor(0, 0, 0, 0);
		if (i >= L.NumSegs) continue;
		const PartOilLook::Seg& S = L.Segs[i];
		A[i] = Four(Local(S.A), S.Width * 100.0 / Scale);
		B[i] = Four(Local(S.B), 0.0);
		Fresh[i] = float(S.Fresh);
		Grime[i] = float(S.Grime);
	}
	for (int32 i = 0; i < PartOilLook::MaxBands; ++i)
	{
		Band[i] = FLinearColor(0, 0, 0, 0);
		if (i >= L.NumBands) continue;
		// (Its height in the piece's own frame: a point of her design frame at the joint, over the piece.)
		const V3 D = DITruckFrame::FromUnreal(T->GetActorTransform().InverseTransformPosition(C->Bounds.Origin)) + Com(T);
		const FVector At = Local(V3(D.x, L.Bands[i].Y, D.z));
		Band[i] = FLinearColor(float(At.Z), float(BandHalfCm / Scale), float(L.Bands[i].Fresh), float(L.Bands[i].Grime));
	}
	const bool bOn = L.Any();
	bool bAny = false;
	for (int32 m = 0; m < C->GetNumMaterials(); ++m)
	{
		UMaterialInterface* Mat = C->GetMaterial(m);
		if (!Mat) continue;
		UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(Mat);
		if (!D)
		{
			if (!bOn) continue;   // (clean, and never drawn oily: leave it as it is)
			D = UMaterialInstanceDynamic::Create(Mat, C);
			if (!D) continue;
			C->SetMaterial(m, D);
		}
		D->SetScalarParameterValue(TEXT("OilOn"), bOn ? 1.f : 0.f);
		if (bOn)
		{
			for (int32 i = 0; i < PartOilLook::MaxSegs; ++i)
			{
				D->SetVectorParameterValue(PA[i], A[i]);
				D->SetVectorParameterValue(PB[i], B[i]);
			}
			D->SetVectorParameterValue(TEXT("OilFresh"), FLinearColor(Fresh[0], Fresh[1], Fresh[2], Fresh[3]));
			D->SetVectorParameterValue(TEXT("OilGrime"), FLinearColor(Grime[0], Grime[1], Grime[2], Grime[3]));
			for (int32 i = 0; i < PartOilLook::MaxBands; ++i) D->SetVectorParameterValue(PBand[i], Band[i]);
		}
		bAny = true;
	}
	return bAny;
}
} // namespace DIOilLook
