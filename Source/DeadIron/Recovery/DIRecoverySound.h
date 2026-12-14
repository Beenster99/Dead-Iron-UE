// Recovery's sounds, computed as Dead Iron computes them (src/audio/truckAudio.ts): no recordings.
//
//   Winch    a sawtooth through an 800 Hz low pass, its pitch the engine's (the winch is engine-driven:
//            70 + rpm * 0.07 Hz, less 25 Hz as it strains), louder with the pull (0.05 + 0.06 strain),
//            heard only while it works (engine running, lever held, hook off its rest).
//   Burst    one or more thumps: a burst of noise through a low pass, falling away exponentially (Dead
//            Iron's thump(freq, gain, dur)): a hook going on or off (2600 Hz, 0.45, 0.07 s), the clutch
//            slipping (1800, 0.4, 0.12), a crack (2400, 0.9, 0.05 and 260, 0.6, 0.22), the shovel (520,
//            0.3, 0.14).
//
// Made on the audio thread (USoundWaveProcedural); the game thread sets the winch's pitch and level.
#pragma once

#include <atomic>
#include <vector>

#include "CoreMinimal.h"
#include "Sound/SoundWaveProcedural.h"
#include "DIRecoverySound.generated.h"

class USoundAttenuation;

UCLASS()
class UDIRecoverySound : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	UDIRecoverySound(const FObjectInitializer& ObjectInitializer);

	// A winch's voice (loops until stopped). bMotor: a recovery winch's motor, played from the soundscape's
	// recording (Data/Sounds/Recovery/winch_motor.wav, sped up and slowed with the computed pitch) where it is read.
	static UDIRecoverySound* NewWinch(UObject* Outer, bool bMotor = false);
	// The recorded winch motor (null when it couldn't be read: the computed hum plays).
	static const std::vector<float>* MotorRecording();
	// A one-off of thumps; Seconds is how long it lasts.
	struct FThump
	{
		float Hz = 1000.f, Gain = 0.5f, Dur = 0.1f;
	};
	static UDIRecoverySound* NewBurst(UObject* Outer, TArrayView<const FThump> Thumps, float& OutSeconds);
	// Dead Iron's thumps for a recovery event (ERecoveryEvent, or 4 the winch slipping).
	static TArray<FThump> ThumpsFor(uint8 Kind, float Strength);

	// The winch (game thread): what it should sound like now.
	void SetWinch(float Hz, float InLevel)
	{
		WantHz.store(Hz);
		WantLevel.store(InLevel);
	}

	// Heard out of doors: fades over 40 m (one shared setting).
	static USoundAttenuation* Outdoors();

	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
	static constexpr int32 Rate = 44100;
	bool bWinch = false;
	// Winch.
	std::atomic<float> WantHz{120.f}, WantLevel{0.f};
	float Phase = 0.f, Lp = 0.f, Level = 0.f;
	const std::vector<float>* Motor = nullptr;
	// (10 Dec 2026) A hoist's or roller door's hum: silent (their recorded motor layers carry them, Data/Sounds/Workshop
	// hoist_lift and door_motor); only a recovery winch falls back to the computed hum without its recording.
	bool bQuietHum = false;
	double MotorPos = 0;
	// Burst.
	TArray<FThump> Parts;
	TArray<float> PartLp, PartLp2;
	int32 Done = 0;
	uint32 Noise = 22222u;
};
