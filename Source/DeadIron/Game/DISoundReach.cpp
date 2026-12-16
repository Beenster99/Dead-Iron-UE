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
	// Into the room's reverb (Game/DIAcoustics): a sound close by mostly dry, one across the shed mostly room.
	S.bEnableReverbSend = true;
	S.ReverbSendMethod = EReverbSendMethod::Linear;
	S.ReverbWetLevelMin = 0.15f;
	S.ReverbWetLevelMax = 0.8f;
	S.ReverbDistanceMin = float(F.Inner * 100.0);
	S.ReverbDistanceMax = float((F.Inner + F.Falloff) * 100.0);
	// Air dulls a sound with distance: full brightness within its inner reach, down to a muffled 2.5 kHz at its edge.
	S.bAttenuateWithLPF = true;
	S.LPFRadiusMin = float(F.Inner * 100.0);
	S.LPFRadiusMax = float((F.Inner + F.Falloff) * 100.0);
	S.LPFFrequencyAtMin = 20000.f;
	S.LPFFrequencyAtMax = 2500.f;
	// Behind something solid (a wall of the shed, a parked truck, a bank of earth) it is muffled and quieter: a trace
	// from the listener to the sound each so often, eased so it doesn't jump as a post goes by. Only for the sounds
	// placed in the open (a tool, a machine, a bang); a hand's sound or her engine's is placed inside the part that
	// makes it, where the trace would always find the part itself in the way.
	const DeadIronSim::EReach K = DeadIronSim::EReach(I);
	S.bEnableOcclusion = K == DeadIronSim::EReach::Tool || K == DeadIronSim::EReach::Machine || K == DeadIronSim::EReach::Loud;
	S.OcclusionTraceChannel = ECC_Visibility;
	S.OcclusionLowPassFilterFrequency = 1200.f;
	S.OcclusionVolumeAttenuation = 0.45f;
	S.OcclusionInterpolationTime = 0.25f;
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

void SetInCab(UAudioComponent* A, DeadIronSim::EReach R, bool bInCab)
{
	USoundAttenuation* Base = A ? Of(R) : nullptr;
	if (!Base) return;
	FSoundAttenuationSettings S = Base->Attenuation;
	if (bInCab)
	{
		// Wholly unpanned within 15 m (a whole truck from any seat), easing back to placed by 20 m: a mono voice then
		// plays alike in both speakers.
		S.NonSpatializedRadiusStart = 2000.f;
		S.NonSpatializedRadiusEnd = 1500.f;
	}
	A->AdjustAttenuation(S);
	if (!bInCab)
	{
		A->bOverrideAttenuation = false;
		A->AttenuationSettings = Base;
	}
}

void PlayAt(const UObject* Context, USoundBase* Sound, const FVector& At, DeadIronSim::EReach R, float Volume, float Pitch)
{
	if (!Context || !Sound) return;
	UGameplayStatics::PlaySoundAtLocation(Context, Sound, At, Volume, Pitch, 0.f, Of(R));
}
} // namespace DISoundReach
