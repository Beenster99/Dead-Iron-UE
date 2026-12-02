#include "Game/DISoundReach.h"

#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/Package.h"

namespace DISoundReach
{
USoundAttenuation* Of(DeadIronSim::EReach R)
{
	static TWeakObjectPtr<USoundAttenuation> Made[int(DeadIronSim::EReach::Count)];
	const int32 I = FMath::Clamp(int32(R), 0, int32(DeadIronSim::EReach::Count) - 1);
	if (Made[I].IsValid()) return Made[I].Get();
	const DeadIronSim::FReach& F = DeadIronSim::ReachOf(DeadIronSim::EReach(I));
	USoundAttenuation* A = NewObject<USoundAttenuation>(GetTransientPackage(), *(FString(TEXT("DIReach_")) + UTF8_TO_TCHAR(DeadIronSim::ReachName(DeadIronSim::EReach(I)))));
	A->AddToRoot();
	FSoundAttenuationSettings& S = A->Attenuation;
	S.bAttenuate = true;
	S.bSpatialize = true;
	S.AttenuationShape = EAttenuationShape::Sphere;
	S.AttenuationShapeExtents = FVector(float(F.Inner * 100.0), 0.f, 0.f);
	S.FalloffDistance = float(F.Falloff * 100.0);
	S.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	S.dBAttenuationAtMax = -60.f;
	Made[I] = A;
	return A;
}

void Apply(UAudioComponent* A, DeadIronSim::EReach R)
{
	if (!A) return;
	A->bAllowSpatialization = true;
	A->bOverrideAttenuation = false;
	A->AttenuationSettings = Of(R);
}

void PlayAt(const UObject* Context, USoundBase* Sound, const FVector& At, DeadIronSim::EReach R, float Volume, float Pitch)
{
	if (!Context || !Sound) return;
	UGameplayStatics::PlaySoundAtLocation(Context, Sound, At, Volume, Pitch, 0.f, Of(R));
}
} // namespace DISoundReach
