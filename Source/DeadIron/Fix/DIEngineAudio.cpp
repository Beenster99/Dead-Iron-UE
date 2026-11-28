#include "Fix/DIEngineAudio.h"

#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sim/Vehicle/Truck.h"
#include "Sound/SoundBase.h"

// Dead Iron's config.audio.engine.
namespace DIEngineAudioDetail
{
constexpr float Volume = 1.0f;
constexpr float RateMin = 0.25f, RateMax = 1.6f;
constexpr float Light = 0.55f;   // her voice at no fuel, running
constexpr float Motored = 0.7f;  // turning but not firing
constexpr float LoadGain = 0.7f, LoadCurve = 1.3f, LoadRpm = 1500.f, LoadFollow = 0.5f;
constexpr float StarterRpm = 200.f, StarterMin = 0.3f, StarterMax = 1.3f, StarterGain = 0.55f;
constexpr float GearClunk = 0.9f;
constexpr float MissDip = 0.6f;
constexpr float Click = 0.6f;
constexpr float Cylinders = 6.f;
// Heard out to this far (cm), full within the inner.
constexpr float Inner = 400.f, Falloff = 6000.f;

// Eases a value toward a target with a time constant (s), as Web Audio's setTargetAtTime.
float Toward(float Now, float Want, float Tau, float Dt)
{
	return Tau <= 0.f ? Want : Want + (Now - Want) * FMath::Exp(-Dt / Tau);
}
} // namespace DIEngineAudioDetail

const UDIEngineAudio::FLoop UDIEngineAudio::Loops[4] = {
	{TEXT("idle"), 560.f, 1.0f},
	{TEXT("low"), 920.f, 1.0f},
	{TEXT("mid"), 1400.f, 0.9f},
	{TEXT("high"), 2250.f, 1.0f},
};

UDIEngineAudio::UDIEngineAudio()
{
	PrimaryComponentTick.bCanEverTick = false;
}

USoundBase* UDIEngineAudio::SoundOf(const TCHAR* Folder, const FString& Name)
{
	static TMap<FString, TWeakObjectPtr<USoundBase>> Cache;
	const FString Path = FString::Printf(TEXT("/Game/%s/Sounds/%s.%s"), Folder, *Name, *Name);
	if (const TWeakObjectPtr<USoundBase>* Found = Cache.Find(Path))
		if (Found->IsValid()) return Found->Get();
	USoundBase* S = Cast<USoundBase>(StaticLoadObject(USoundBase::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
	Cache.Add(Path, S);
	return S;
}

UAudioComponent* UDIEngineAudio::MakeVoice(USoundBase* Sound, FName Name)
{
	using namespace DIEngineAudioDetail;
	if (!Sound || !GetOwner()) return nullptr;
	UAudioComponent* A = NewObject<UAudioComponent>(GetOwner(), Name);
	A->SetupAttachment(this);
	A->bAutoActivate = false;
	A->bAllowSpatialization = true;
	A->bOverrideAttenuation = true;
	A->AttenuationOverrides.bAttenuate = true;
	A->AttenuationOverrides.bSpatialize = true;
	A->AttenuationOverrides.AttenuationShape = EAttenuationShape::Sphere;
	A->AttenuationOverrides.AttenuationShapeExtents = FVector(Inner, 0.f, 0.f);
	A->AttenuationOverrides.FalloffDistance = Falloff;
	A->SetSound(Sound);
	A->RegisterComponent();
	A->SetVolumeMultiplier(0.001f);
	return A;
}

void UDIEngineAudio::OnRegister()
{
	Super::OnRegister();
	// (Its voices are made on the first frame it is fed, not while it is being registered.)
}

void UDIEngineAudio::Build()
{
	if (bBuilt) return;
	bBuilt = true;
	if (USoundBase* M = SoundOf(TEXT("Fix"), TEXT("MS_Engine")))
	{
		Meta = MakeVoice(M, TEXT("EngineMeta"));
		if (Meta) Meta->Play();
		return;
	}
	// Each loop starts somewhere else in its turn, so two never pulse together.
	for (const FLoop& L : Loops)
	{
		UAudioComponent* V = MakeVoice(SoundOf(TEXT("Fix"), L.Name), FName(*FString::Printf(TEXT("Engine_%s"), L.Name)));
		Voices.Add(V);
		if (V) V->Play(FMath::FRandRange(0.f, 4.f));
	}
	Load = MakeVoice(SoundOf(TEXT("Fix"), TEXT("load")), TEXT("Engine_load"));
	if (Load) Load->Play(FMath::FRandRange(0.f, 8.f));
	Starter = MakeVoice(SoundOf(TEXT("Fix"), TEXT("starter")), TEXT("Engine_starter"));
	if (Starter) Starter->Play();
}

void UDIEngineAudio::OnUnregister()
{
	for (UAudioComponent* V : Voices)
		if (V) V->DestroyComponent();
	Voices.Reset();
	if (Load) Load->DestroyComponent();
	if (Starter) Starter->DestroyComponent();
	if (Meta) Meta->DestroyComponent();
	Load = Starter = Meta = nullptr;
	bBuilt = false;
	Super::OnUnregister();
}

void UDIEngineAudio::Feed(float Rpm, float Rack, bool bCranking, bool bRunning, float Rough, float Temp, float IdleRpm, float Dt)
{
	using namespace DIEngineAudioDetail;
	if (Dt <= 0.f) return;
	if (!bBuilt && GetWorld() && GetWorld()->IsGameWorld()) Build();
	Rpm = FMath::Abs(Rpm);
	if (Meta)
	{
		Meta->SetFloatParameter(TEXT("Rpm"), Rpm);
		Meta->SetFloatParameter(TEXT("Rack"), Rack);
		Meta->SetFloatParameter(TEXT("Cranking"), bCranking ? 1.f : 0.f);
		Meta->SetFloatParameter(TEXT("Running"), bRunning ? 1.f : 0.f);
		Meta->SetFloatParameter(TEXT("Rough"), Rough);
		Meta->SetFloatParameter(TEXT("Temp"), Temp);
		Meta->SetFloatParameter(TEXT("IdleRpm"), IdleRpm);
	}
	else
	{
		// A cylinder that misses is a beat missing from her voice: the model's roughness (air in the
		// fuel, a cold engine's stumble) as beats dropped at random, one firing stroke long.
		bool bMiss = false;
		if (bRunning && Rough > 0.01f && Rpm > 50.f)
		{
			const float Beat = 120.f / (Rpm * Cylinders); // s between firings
			MissClock += Dt;
			while (MissClock >= Beat)
			{
				MissClock -= Beat;
				if (FMath::FRand() < Rough * 0.5f) MissFor = Beat;
			}
			if (MissFor > 0.f)
			{
				bMiss = true;
				MissFor -= Dt;
			}
		}
		const float Beat = bMiss ? 1.f - MissDip : 1.f;
		// How much of her voice there is: running, all of it and louder with the fuel; turning but
		// not firing, what is left is compression and the gear train, fading with her speed.
		const float Alive = (bRunning ? Light + (1.f - Light) * Rack : Motored * FMath::Min(1.f, Rpm / FMath::Max(IdleRpm, 100.f))) * Beat;
		// The two loops recorded either side of her revs, crossfaded at equal power on a scale of ratios.
		float W[4] = {0, 0, 0, 0};
		if (Rpm <= Loops[0].Rpm) W[0] = 1.f;
		else if (Rpm >= Loops[3].Rpm) W[3] = 1.f;
		else
		{
			int32 I = 0;
			while (Rpm > Loops[I + 1].Rpm) ++I;
			const float U = FMath::Loge(Rpm / Loops[I].Rpm) / FMath::Loge(Loops[I + 1].Rpm / Loops[I].Rpm);
			W[I] = FMath::Cos(U * UE_PI * 0.5f);
			W[I + 1] = FMath::Sin(U * UE_PI * 0.5f);
		}
		const float Tau = bMiss ? 0.012f : 0.04f;
		for (int32 I = 0; I < 4 && I < Voices.Num(); ++I)
		{
			Vol[I] = Toward(Vol[I], Volume * Loops[I].Gain * Alive * W[I], Tau, Dt);
			Rate[I] = Toward(Rate[I], FMath::Clamp(Rpm / Loops[I].Rpm, RateMin, RateMax), 0.03f, Dt);
			if (UAudioComponent* V = Voices[I])
			{
				V->SetVolumeMultiplier(FMath::Max(Vol[I], 0.001f));
				V->SetPitchMultiplier(Rate[I]);
			}
		}
		// Working hard: the roar that comes with the fuel; mostly noise, so its pitch follows the revs part of the way.
		Vol[4] = Toward(Vol[4], bRunning ? Volume * LoadGain * FMath::Pow(FMath::Clamp(Rack, 0.f, 1.f), LoadCurve) : 0.f, 0.08f, Dt);
		Rate[4] = Toward(Rate[4], FMath::Clamp(FMath::Pow(FMath::Max(Rpm, 1.f) / LoadRpm, LoadFollow), 0.6f, 1.6f), 0.05f, Dt);
		if (Load)
		{
			Load->SetVolumeMultiplier(FMath::Max(Vol[4], 0.001f));
			Load->SetPitchMultiplier(Rate[4]);
		}
	}
	// The starter turns as fast as the model turns her (its own sound, either way).
	if (!Meta)
	{
		Vol[5] = Toward(Vol[5], bCranking ? Volume * StarterGain : 0.f, bCranking ? 0.015f : 0.04f, Dt);
		Rate[5] = Toward(Rate[5], FMath::Clamp(Rpm / StarterRpm, StarterMin, StarterMax), 0.05f, Dt);
		if (Starter)
		{
			Starter->SetVolumeMultiplier(FMath::Max(Vol[5], 0.001f));
			Starter->SetPitchMultiplier(Rate[5]);
		}
	}
	if (bWasCranking && !bCranking) PlayShot(TEXT("Fix"), TEXT("starterOff"), StarterGain * 0.7f);
	bWasCranking = bCranking;
}

void UDIEngineAudio::PlayShot(const FString& Folder, const FString& Name, float Volume, float Pitch, const FVector* At)
{
	USoundBase* S = SoundOf(*Folder, Name);
	if (!S) return;
	UGameplayStatics::PlaySoundAtLocation(this, S, At ? *At : GetComponentLocation(), Volume, Pitch);
}

void UDIEngineAudio::OnTruckEvents(int32 Events)
{
	using namespace DIEngineAudioDetail;
	// The solenoid's click with nothing behind it (flat batteries): a clink of the tool sounds, short.
	if (Events & DeadIronSim::EvClick)
		PlayShot(TEXT("Workshop"), FString::Printf(TEXT("clink_A_%02d"), FMath::RandRange(0, 7)), Click, 1.6f);
	if (Events & DeadIronSim::EvClunk)
		PlayShot(TEXT("Fix"), FString::Printf(TEXT("gear%d"), FMath::RandRange(1, 4)), GearClunk, FMath::FRandRange(0.9f, 1.1f));
	if (Events & DeadIronSim::EvKnock)
		PlayShot(TEXT("Fix"), FString::Printf(TEXT("hit_A_%02d"), FMath::RandRange(0, 9)), 0.8f, 0.7f);
}

void UDIEngineAudio::PlayPrime(const FVector& At, EDIBleedSeen Out)
{
	// The primer's lever (the workshop's pump strokes, small), and, at an open screw, air hissing or fuel spitting.
	PlayShot(TEXT("Workshop"), FString::Printf(TEXT("pump_C_%02d"), FMath::RandRange(0, 9)), Out == EDIBleedSeen::Hard ? 0.35f : 0.55f, 1.5f, &At);
	if (Out == EDIBleedSeen::Air || Out == EDIBleedSeen::Froth)
		PlayShot(TEXT("Fix"), TEXT("spray_B"), Out == EDIBleedSeen::Air ? 0.35f : 0.25f, 1.8f, &At);
}
