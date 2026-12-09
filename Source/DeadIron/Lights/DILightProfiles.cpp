#include "Lights/DILightProfiles.h"

#include "DeadIron.h"

#include "Components/LocalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/TextureLightProfile.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace DILightProfilesDetail
{
struct FTable
{
	bool bLoaded = false;
	TMap<FName, FDIFixture> Fixtures;
	TMap<FString, FName> ByModel;
	TArray<TPair<double, FName>> ByCone;
	double RollDeg = 0.0;
	TSet<FName> Missing;   // (profiles already said to be missing)
};

FTable& Table()
{
	static FTable T;
	if (T.bLoaded) return T;
	T.bLoaded = true;
	const FString Dir = FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Lights"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(Dir, TEXT("photometry.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] lamps: Data/Lights/photometry.json unreadable: lamps light in plain lumens"));
		return T;
	}
	TSharedPtr<FJsonObject> Index;
	FString IndexText;
	if (FFileHelper::LoadFileToString(IndexText, *FPaths::Combine(Dir, TEXT("IES/index.json"))))
	{
		TSharedPtr<FJsonObject> IndexRoot;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(IndexText), IndexRoot) && IndexRoot)
		{
			const TSharedPtr<FJsonObject>* F = nullptr;
			if (IndexRoot->TryGetObjectField(TEXT("fixtures"), F)) Index = *F;
		}
	}
	if (const TSharedPtr<FJsonObject>* Ue = nullptr; Root->TryGetObjectField(TEXT("ue"), Ue)) (*Ue)->TryGetNumberField(TEXT("rollDeg"), T.RollDeg);
	const TSharedPtr<FJsonObject>* Fx = nullptr;
	if (Root->TryGetObjectField(TEXT("fixtures"), Fx))
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : (*Fx)->Values)
		{
			const TSharedPtr<FJsonObject> O = P.Value->AsObject();
			if (!O) continue;
			FDIFixture F;
			F.Id = FName(*P.Key);
			O->TryGetStringField(TEXT("name"), F.Name);
			O->TryGetNumberField(TEXT("ratedLumens"), F.RatedLumens);
			O->TryGetNumberField(TEXT("tempK"), F.TempK);
			O->TryGetNumberField(TEXT("sourceRadiusCm"), F.SourceRadiusCm);
			O->TryGetNumberField(TEXT("sourceLengthCm"), F.SourceLengthCm);
			O->TryGetNumberField(TEXT("reachCm"), F.ReachCm);
			O->TryGetNumberField(TEXT("aimDown"), F.AimDown);
			O->TryGetNumberField(TEXT("lensNits"), F.LensNits);
			O->TryGetNumberField(TEXT("fogScatter"), F.FogScatter);
			const TSharedPtr<FJsonObject>* I = nullptr;
			if (Index && Index->TryGetObjectField(P.Key, I))
			{
				(*I)->TryGetNumberField(TEXT("peakCd"), F.PeakCd);
				(*I)->TryGetNumberField(TEXT("spreadDeg"), F.SpreadDeg);
			}
			else
				F.PeakCd = F.RatedLumens / (2.0 * UE_DOUBLE_PI);   // (a rough downlight's, until make_ies.py has run)
			T.Fixtures.Add(F.Id, F);
		}
	const TSharedPtr<FJsonObject>* Models = nullptr;
	if (Root->TryGetObjectField(TEXT("byModel"), Models))
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : (*Models)->Values) T.ByModel.Add(P.Key, FName(*P.Value->AsString()));
	const TArray<TSharedPtr<FJsonValue>>* Cones = nullptr;
	if (Root->TryGetArrayField(TEXT("beamByCone"), Cones))
		for (const TSharedPtr<FJsonValue>& V : *Cones)
		{
			const TArray<TSharedPtr<FJsonValue>>& A = V->AsArray();
			if (A.Num() >= 2) T.ByCone.Add({A[0]->AsNumber(), FName(*A[1]->AsString())});
		}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] lamps: %d fittings from Data/Lights/photometry.json (profile roll %.1f)"), T.Fixtures.Num(), T.RollDeg);
	return T;
}

UTextureLightProfile* Profile(FName Id)
{
	const FString Path = FString::Printf(TEXT("/Game/Lights/IES/IES_%s.IES_%s"), *Id.ToString(), *Id.ToString());
	UTextureLightProfile* P = LoadObject<UTextureLightProfile>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!P && !Table().Missing.Contains(Id))
	{
		Table().Missing.Add(Id);
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] lamps: %s isn't imported (run Tools/lights/ue_import_ies.py): it lights without its beam shape"), *Path);
	}
	return P;
}
} // namespace DILightProfilesDetail

const FDIFixture* DILightProfiles::Find(FName Id)
{
	return DILightProfilesDetail::Table().Fixtures.Find(Id);
}

FName DILightProfiles::ForModel(const FString& Model)
{
	const FName* F = DILightProfilesDetail::Table().ByModel.Find(Model);
	return F ? *F : NAME_None;
}

FName DILightProfiles::ForCone(double OuterDeg, bool bWork)
{
	if (bWork) return FName(TEXT("work_flood"));
	for (const TPair<double, FName>& C : DILightProfilesDetail::Table().ByCone)
		if (OuterDeg <= C.Key) return C.Value;
	return FName(TEXT("work_flood"));
}

FQuat DILightProfiles::Turn(FName Fixture)
{
	const FDIFixture* F = Find(Fixture);
	return FRotator(F ? -float(F->AimDown) : 0.f, 0.f, float(DILightProfilesDetail::Table().RollDeg)).Quaternion();
}

float DILightProfiles::LensNits(FName Fixture)
{
	const FDIFixture* F = Find(Fixture);
	return F ? float(F->LensNits) : 0.f;
}

void DILightProfiles::SetLevel(ULocalLightComponent* L, FName Fixture, double Lumens, float Level)
{
	const FDIFixture* F = Find(Fixture);
	if (!L || !F) return;
	const double Scale = (Lumens > 0.0 ? Lumens : F->RatedLumens) / FMath::Max(F->RatedLumens, 1.0) * FMath::Max(Level, 0.f);
	if (L->IESTexture && L->bUseIESBrightness)
	{
		if (!FMath::IsNearlyEqual(L->IESBrightnessScale, float(Scale), 1e-3f)) L->SetIESBrightnessScale(float(Scale));
	}
	else
	{
		const float Cd = float(F->PeakCd * Scale);
		if (!FMath::IsNearlyEqual(L->Intensity, Cd, FMath::Max(Cd * 1e-3f, 0.01f))) L->SetIntensity(Cd);
	}
}

bool DILightProfiles::Apply(ULocalLightComponent* L, FName Fixture, double Lumens, bool bShadows)
{
	using namespace DILightProfilesDetail;
	const FDIFixture* F = Find(Fixture);
	if (!L || !F)
	{
		if (L) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] lamps: no fitting '%s' in Data/Lights/photometry.json for %s"), *Fixture.ToString(), *L->GetName()); }
		return false;
	}
	UTextureLightProfile* P = Profile(Fixture);
	// Real candela: the profile's own (Unreal reads its peak from the file) with "use IES brightness", or, with no
	// profile, the same peak as a plain intensity.
	L->SetIntensityUnits(ELightUnits::Candelas);
	L->SetIESTexture(P);
	L->SetUseIESBrightness(P != nullptr);
	if (!P) L->SetIESBrightnessScale(1.f);
	SetLevel(L, Fixture, Lumens, 1.f);
	L->SetUseTemperature(true);
	L->SetTemperature(float(F->TempK));
	L->SetAttenuationRadius(float(F->ReachCm));
	if (UPointLightComponent* Pt = Cast<UPointLightComponent>(L))
	{
		Pt->SetSourceRadius(float(F->SourceRadiusCm));
		Pt->SetSoftSourceRadius(0.f);
		Pt->SetSourceLength(float(F->SourceLengthCm));
		Pt->SetUseInverseSquaredFalloff(true);
	}
	if (USpotLightComponent* S = Cast<USpotLightComponent>(L))
	{
		// The profile shapes the beam; the cone only stops light past where the fitting has none.
		const float Outer = FMath::Clamp(float(F->SpreadDeg) + 3.f, 2.f, 80.f);
		S->SetOuterConeAngle(Outer);
		S->SetInnerConeAngle(Outer * 0.96f);
	}
	// Every lamp casts its shadow (ray traced by MegaLights, Config/DefaultEngine.ini) and lights the fog (as much
	// as its fogScatter: the outdoor fog weather fills the shed too, and at 1 its lamps turned it a beige white-out).
	L->SetCastShadows(bShadows);
	L->bCastVolumetricShadow = bShadows;
	L->SetVolumetricScatteringIntensity(float(FMath::Clamp(F->FogScatter, 0.0, 1.0)));
	L->MarkRenderStateDirty();
	return P != nullptr;
}

FString DILightProfiles::Describe(const ULocalLightComponent* L)
{
	if (!L) return TEXT("(none)");
	if (L->IESTexture && L->bUseIESBrightness)
		return FString::Printf(TEXT("%s: profile %s, %.0f cd x %.2f"), *L->GetName(), *L->IESTexture->GetName(), L->IESTexture->Brightness, L->IESBrightnessScale);
	return FString::Printf(TEXT("%s: %.0f %s, no profile"), *L->GetName(), L->Intensity, L->IntensityUnits == ELightUnits::Candelas ? TEXT("cd") : TEXT("units"));
}
