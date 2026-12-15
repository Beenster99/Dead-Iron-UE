// THE WORLD'S OWN SOUND, played (Docs/Sound.md): the wind, the trees in it, the rain and the birds,
// computed as Dead Iron computes them (Sim/Ambience/Nature.h), nothing recorded. Until this, standing in
// the shed or on the estate made no sound at all (the 0.2.0 build): only a running engine, a tool or the
// water spoke.
//
// One ADIAmbience per machine that plays sound (spawned by UDIAmbienceSubsystem, never replicated): it
// follows the listener and reads the weather (ADIWeather: rain, cloud, fog, the hour, the daylight), the
// trees round about (the estate's ADIFoliage within 25 m) and whether there is a roof over you (a trace
// up: the shed, or a truck's cab when you are driving her).
//   - the wind and the trees: one stereo voice round you, as hard as Dead Iron's windLevel;
//   - the rain: in the same voice, Dead Iron's patter, duller and louder under a roof;
//   - the birds by day, an owl at night: each call from a perch round you, at Dead Iron's rates.
// All at the world's volume (Settings, Sound, World): their sounds are named "DIWeatherAmbience...", which
// Game/DISettings.cpp puts in the world's group.
//
// The packaged game's sound check (-DISoundCheck, ADISoundCheck below) proves it all reaches the speakers.
#pragma once

#include <atomic>
#include <vector>

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HAL/CriticalSection.h"
#include "Sound/SoundWaveProcedural.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Ambience/Nature.h"
#include "DIAmbience.generated.h"

class UAudioComponent;
class FDISubmixMeter;

// The soundscape's recordings of the outdoors (Data/Sounds/Nature), read once on first use from any thread; null
// when none could be read (the computed voices play instead).
const DeadIronSim::FRecordedNature* DIRecordedNature();

// The wind, the trees and the rain, round you (stereo), on the audio thread. The game thread sets it.
UCLASS()
class UDIAmbienceVoice : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	UDIAmbienceVoice(const FObjectInitializer& ObjectInitializer);
	static constexpr int32 Rate = 48000;

	void SetWorld(float InWind, float InCover, float InNeedles, float InRain, bool bInRoofed, bool bInCab)
	{
		Wind.store(InWind);
		Cover.store(InCover);
		Needles.store(InNeedles);
		Rain.store(InRain);
		Roof.store(bInCab ? 2 : (bInRoofed ? 1 : 0));
	}
	// For the check: frames made so far, and their loudness (rms of the last block).
	int64 FramesMade() const { return Frames.load(); }
	float LastRms() const { return Rms.load(); }

	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
	std::atomic<float> Wind{0.3f}, Cover{0.f}, Needles{0.5f}, Rain{0.f};
	std::atomic<int32> Roof{0};
	std::atomic<int64> Frames{0};
	std::atomic<float> Rms{0.f};
	DeadIronSim::FWindVoice WindV{double(Rate), 0x5EEDu};
	DeadIronSim::FRainVoice RainV{double(Rate), 0xA11Eu};
	bool bRecordedSet = false;
	TArray<float> Buf;
	// Under a roof the wind is mostly shut out and loses its top (Dead Iron's cab: half, and a low pass at 1100 Hz).
	float Gain = 1.f, Cut = 20000.f;
	double Lp[2][4] = {};
};

// A bird's call (mono, placed), on the audio thread. One voice sings one call at a time.
UCLASS()
class UDIBirdVoice : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	UDIBirdVoice(const FObjectInitializer& ObjectInitializer);
	static constexpr int32 Rate = 48000;

	// Game thread: sing this now (replaces what it was singing).
	void Call(DeadIronSim::EBird Kind, uint32 Seed, float Level);
	bool Busy() const { return bBusy.load(); }

	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
	FCriticalSection Lock;
	bool bPending = false;
	DeadIronSim::EBird PendingKind = DeadIronSim::EBird::Chaffinch;
	uint32 PendingSeed = 1u;
	float PendingLevel = 1.f;
	std::atomic<bool> bBusy{false};
	DeadIronSim::FBirdSong Song{double(Rate)};
	bool bRecordedSet = false;
	TArray<float> Buf;
};

UCLASS(NotPlaceable, Transient)
class ADIAmbience : public AActor
{
	GENERATED_BODY()

public:
	ADIAmbience();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	static ADIAmbience* Get(const UObject* WorldContext);

	// What it is doing now (for the check, the log and the tests).
	const DeadIronSim::FAmbientEnv& Env() const { return LastEnv; }
	float WindNow() const { return LastWind; }
	float BirdsPerMinute() const { return LastBirds; }
	int32 Calls() const { return CallCount; }
	bool Roofed() const { return bRoofed; }
	bool InCab() const { return bInCab; }
	const UDIAmbienceVoice* Voice() const { return WorldVoice; }
	// Sings a bird now (the check uses it so a call is heard whatever the hour).
	void CallNow(DeadIronSim::EBird Kind);

private:
	void Look(const FVector& Ear);
	UPROPERTY(Transient)
	TObjectPtr<UDIAmbienceVoice> WorldVoice;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> WorldComp;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UDIBirdVoice>> BirdVoices;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> BirdComps;

	DeadIronSim::FAmbientEnv LastEnv;
	DeadIronSim::FAmbNoise Dice;
	float LastWind = 0.3f, LastBirds = 0.f;
	double NextLook = 0.0, NextLog = 0.0, NextTrees = 0.0;
	std::vector<size_t> NearTrees;   // (the trees found round you, kept between looks)
	float NextBird = 6.f, NextOwl = 15.f;
	bool bRoofed = false, bInCab = false;
	int32 CallCount = 0;
};

// The packaged game's sound check (Docs/Sound.md "The sound check"):
//
//   DeadIron.exe /Game/Maps/Estate -DISoundCheck[=<seconds>]
//
// Listens to what the game actually sends to the speakers (the main submix), loads every recorded sound
// the code plays by path (the engine's loops and clunks, the workshop's tools), plays the engine's idle
// loop, a spanner's clink and a bird for a moment, and after the wait (default 12 s) logs one line
//   DI TEST PASS sound:<map>: output rms ..., <n> sounds, world voice ...
//   DI TEST FAILED sound:<map>: <what>
// then quits. Fails when there is no audio device, any of those sounds is missing from the package, the
// world's voice made nothing, or nothing at all reached the output. Tools/sound_test.ps1 runs it after
// every package (Tools/release/package.ps1).
// One sound of the sound check's layered play (ADISoundCheck: every recorded sound at once).
struct FDISoundCheckLayer
{
	FString Name;
	double Start = 0.0;    // when it was played (check clock, s)
	float Len = 0.f;       // its length, s (huge for a loop)
	double End = -1.0;     // when it stopped (-1 still playing)
	bool bLost = false;    // seen virtualised, or never started
};

UCLASS(NotPlaceable, Transient)
class ADISoundCheck : public AActor
{
	GENERATED_BODY()

public:
	ADISoundCheck();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	float WaitSeconds = 12.f;
	static bool IsAsked();
	// The recorded sounds the code loads by path, as "Folder/Name" under /Game/<Folder>/Sounds.
	static const TArray<FString>& Required();

	// The check's clock and where it has got to, kept across levels (a level loaded after the first carries it on)
	// and watched by a core ticker that gives a verdict even if no level ticks (0.6.0: "DI TEST start" and then nothing).
	static void Stage(const TCHAR* What);

private:
	double Age = 0.0;
	bool bPlayed = false, bDone = false, bFocusedAtStart = true;
	// How near a truck must be to be heard (her voices' falloff, TruckSound/DITruckSound, less a margin).
	static constexpr double EarshotCm = 5000.0;
	// Fewest voices the audio mixer may have (Config/DefaultEngine.ini AudioMaxChannels).
	static constexpr int32 MinVoices = 256;
	TSharedPtr<FDISubmixMeter, ESPMode::ThreadSafe> Meter;
	// A truck's computed engine (her pipes and engine bay, TruckSound/DITruckSound) idling for a moment, so the
	// check proves it renders in the package even with no truck in the level.
	UPROPERTY(Transient)
	TObjectPtr<class UDITruckEngineVoice> Pipes;
	// (0.15.0 cranked and then idled in silence) A truck's recorded engine taken through off, cranking and idling
	// beside the listener: every loop it wants heard must be sounding.
	UPROPERTY(Transient)
	TObjectPtr<class UDIEngineAudio> EngineCheck;
	int32 EngineWanted = 0, EngineSounding = 0;
	bool bEngineRead = false;
	// ("we have to be able to hear them all layered on top of each other") Every recorded sound at once, with the
	// weather and the engine on: none may be cut short, dropped or left inaudible (virtualised) by Unreal.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> Layered;
	TArray<FDISoundCheckLayer> LayerRuns;
	double LayeredAt = -1.0;
	void PlayLayered();
	void WatchLayered();
	void Run();
};

UCLASS()
class UDIAmbienceSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
};
