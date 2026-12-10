#include "Recovery/DIRecoverySound.h"

#include "DeadIron.h"
#include "Misc/Paths.h"
#include "Sim/TruckSound/Pieces.h"
#include "Sound/SoundAttenuation.h"

namespace DIRecoverySoundDetail
{
// How loud Dead Iron's mixer levels come out here (its gains are into a master of about 0.25).
constexpr float Loudness = 2.5f;

// A one-pole low pass's coefficient for a corner frequency.
float PoleFor(float Hz, int32 Rate)
{
	return 1.f - FMath::Exp(-2.f * PI * FMath::Max(Hz, 10.f) / float(Rate));
}
} // namespace DIRecoverySoundDetail
using namespace DIRecoverySoundDetail;

UDIRecoverySound::UDIRecoverySound(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	SetSampleRate(Rate);
	NumChannels = 1;
	SoundGroup = SOUNDGROUP_Default;
}

const std::vector<float>* UDIRecoverySound::MotorRecording()
{
	static const TUniquePtr<std::vector<float>> Loaded = []() {
		TUniquePtr<std::vector<float>> S = MakeUnique<std::vector<float>>();
		const FString F = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sounds/Recovery/winch_motor.wav"));
		double R = 0;
		if (!DeadIronSim::ReadWav16(TCHAR_TO_UTF8(*F), *S, R) || S->size() < 2 || R <= 0)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] recovery: the winch motor recording (%s) wasn't read; the computed hum plays"), *F);
			S.Reset();
		}
		else if (R != double(Rate))
		{
			// (To this voice's rate, once: linear is plenty for a motor's hum.)
			std::vector<float> To(size_t(double(S->size()) * Rate / R));
			for (size_t i = 0; i < To.size(); i++)
			{
				const double P = double(i) * R / Rate;
				const size_t I = FMath::Min(size_t(P), S->size() - 2);
				To[i] = float((*S)[I] + ((*S)[I + 1] - (*S)[I]) * (P - double(I)));
			}
			*S = MoveTemp(To);
		}
		return S;
	}();
	return Loaded.Get();
}

UDIRecoverySound* UDIRecoverySound::NewWinch(UObject* Outer, bool bMotor)
{
	UDIRecoverySound* S = NewObject<UDIRecoverySound>(Outer);
	S->bWinch = true;
	S->Motor = bMotor ? MotorRecording() : nullptr;
	S->bQuietHum = !bMotor;
	S->Duration = INDEFINITELY_LOOPING_DURATION;
	S->bLooping = true;
	return S;
}

UDIRecoverySound* UDIRecoverySound::NewBurst(UObject* Outer, TArrayView<const FThump> Thumps, float& OutSeconds)
{
	UDIRecoverySound* S = NewObject<UDIRecoverySound>(Outer);
	S->bWinch = false;
	OutSeconds = 0.f;
	for (const FThump& T : Thumps)
	{
		S->Parts.Add(T);
		OutSeconds = FMath::Max(OutSeconds, T.Dur);
	}
	S->PartLp.Init(0.f, S->Parts.Num());
	S->PartLp2.Init(0.f, S->Parts.Num());
	OutSeconds += 0.05f;
	S->Duration = OutSeconds;
	S->bLooping = false;
	return S;
}

TArray<UDIRecoverySound::FThump> UDIRecoverySound::ThumpsFor(uint8 Kind, float Strength)
{
	TArray<FThump> T;
	switch (Kind)
	{
	case 0: // HookOn
	case 1: // HookOff
		T.Add({2600.f, 0.45f * Strength, 0.07f});
		break;
	case 2: // Crack: a sharp crack and the thud after it
		T.Add({2400.f, 0.9f, 0.05f});
		T.Add({260.f, 0.6f, 0.22f});
		break;
	case 3: // Dig: a dull chop
		T.Add({520.f, 0.3f, 0.14f});
		break;
	default: // the winch's clutch slipping
		T.Add({1800.f, 0.4f, 0.12f});
		break;
	}
	return T;
}

USoundAttenuation* UDIRecoverySound::Outdoors()
{
	static TWeakObjectPtr<USoundAttenuation> Kept;
	if (Kept.IsValid()) return Kept.Get();
	USoundAttenuation* A = NewObject<USoundAttenuation>(GetTransientPackage(), TEXT("DIRecoveryOutdoors"));
	A->AddToRoot();
	A->Attenuation.bAttenuate = true;
	A->Attenuation.bSpatialize = true;
	A->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
	A->Attenuation.AttenuationShapeExtents = FVector(300.f, 0.f, 0.f);
	A->Attenuation.FalloffDistance = 4000.f;
	Kept = A;
	return A;
}

int32 UDIRecoverySound::OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples)
{
	OutAudio.SetNumUninitialized(NumSamples * int32(sizeof(int16)));
	int16* Out = reinterpret_cast<int16*>(OutAudio.GetData());
	if (bWinch)
	{
		const float Hz = WantHz.load();
		const float Want = WantLevel.load();
		const float Pole = PoleFor(800.f, Rate);
		// (The level eases as Dead Iron's setTargetAtTime does: a 0.08 s time constant.)
		const float Ease = 1.f - FMath::Exp(-1.f / (0.08f * float(Rate)));
		if (Motor)
		{
			// The recording, sped up and slowed by the pitch (recorded about 150 Hz's worth), as loud as the hum was
			// (its 0.16 rms to the hum's 0.53).
			const std::vector<float>& M = *Motor;
			const double Speed = FMath::Clamp(double(Hz) / 150.0, 0.6, 1.7);
			const double N = double(M.size());
			for (int32 i = 0; i < NumSamples; i++)
			{
				const size_t I = size_t(MotorPos);
				const double F = MotorPos - double(I);
				const float Y = float(M[I % M.size()] * (1.0 - F) + M[(I + 1) % M.size()] * F);
				MotorPos += Speed;
				if (MotorPos >= N) MotorPos -= N;
				Level += (Want - Level) * Ease;
				Out[i] = int16(FMath::Clamp(Y * 3.3f * Level * Loudness, -1.f, 1.f) * 32767.f);
			}
			return NumSamples;
		}
		if (bQuietHum)
		{
			FMemory::Memzero(Out, NumSamples * sizeof(int16));
			return NumSamples;
		}
		for (int32 i = 0; i < NumSamples; i++)
		{
			Phase += Hz / float(Rate);
			Phase -= FMath::FloorToFloat(Phase);
			const float Saw = 2.f * Phase - 1.f;
			Lp += (Saw - Lp) * Pole;
			Level += (Want - Level) * Ease;
			Out[i] = int16(FMath::Clamp(Lp * Level * Loudness, -1.f, 1.f) * 32767.f);
		}
		return NumSamples;
	}
	for (int32 i = 0; i < NumSamples; i++)
	{
		const float t = float(Done + i) / float(Rate);
		float Sum = 0.f;
		for (int32 k = 0; k < Parts.Num(); k++)
		{
			const FThump& P = Parts[k];
			if (t >= P.Dur) continue;
			// White noise through two poles at the thump's frequency, falling from its gain to 0.001 over its length.
			Noise = Noise * 1664525u + 1013904223u;
			const float N = float(int32(Noise >> 8) - (1 << 23)) / float(1 << 23);
			const float Pole = PoleFor(P.Hz, Rate);
			PartLp[k] += (N - PartLp[k]) * Pole;
			PartLp2[k] += (PartLp[k] - PartLp2[k]) * Pole;
			const float Env = P.Gain * FMath::Pow(0.001f / FMath::Max(P.Gain, 0.002f), t / P.Dur);
			// (A low pass takes the level down; made up by how much of the band is left.)
			const float MakeUp = FMath::Sqrt(float(Rate) / (2.f * PI * FMath::Max(P.Hz, 50.f)));
			Sum += PartLp2[k] * Env * MakeUp;
		}
		Out[i] = int16(FMath::Clamp(Sum * Loudness * 0.5f, -1.f, 1.f) * 32767.f);
	}
	Done += NumSamples;
	return NumSamples;
}
