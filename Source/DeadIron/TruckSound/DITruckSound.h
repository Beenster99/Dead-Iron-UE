// EVERY SOUND OF A TRUCK BEYOND HER RECORDED ENGINE (Docs/Sound.md "Every sound of Dead Iron"), on every machine that
// draws her, from what that machine has of her (her latest snapshot, the dials' view, the host's own state where it has
// it), as Dead Iron makes them (src/audio/truckAudio.ts, chassisSound.ts, at 64766a9):
//   - her engine's PIPES (Sim/TruckSound/Pipes.h) over the recorded loops, which then lie under them quieter;
//   - the smaller noises of her engine bay (Sim/TruckSound/Layers.h): gear whine, the fan, the idle rattle, the brakes'
//     squeal, the HORN, the fuel bowl's trickle and the cracked injectors' spurts, her cooling ticks; and the one-offs:
//     the solenoid's click and clunk, a lever or switch, a stall, the winch slipping, the hand tools' computed sounds;
//   - the gear lever's recorded clunk when her gear changes;
//   - the ground, springs and body under her (Sim/TruckSound/Ground.h): gravel, earth, grass, tarmac, mud, the blows
//     of her springs on their stops and of landings, her joints creaking through the recorded squeaks and groans, the
//     recorded bang, rattle and load over a hard hit, loose things, her belly scraping, the air past her; in her cab
//     what comes through the air is shut out and what comes through her frame is felt more.
// Two procedural voices at her place: "DIEngineAudioPipes..." (Settings, Sound, Engines) and "DITruckGround..." (Effects).
#pragma once

#include <atomic>

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "HAL/CriticalSection.h"
#include "Sound/SoundWaveProcedural.h"
#include "Sim/TruckSound/Ground.h"
#include "Sim/TruckSound/Layers.h"
#include "Sim/TruckSound/FaultLayers.h"
#include "Sim/TruckSound/Listen.h"
#include "Sim/TruckSound/Pipes.h"
#include "Sim/TruckSound/Reach.h"
#include "DITruckSound.generated.h"

class ADITruck;
class UAudioComponent;
class UDIEngineAudio;
struct FDIFixView;

// Her pipes and the smaller noises of her engine bay, mono, at her engine.
UCLASS()
class UDITruckEngineVoice : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	UDITruckEngineVoice(const FObjectInitializer& ObjectInitializer);
	static constexpr int32 Rate = 48000;
	void Setup(int32 Cylinders, double MaxRpm, const FString& Kind, uint32 Seed);
	void Feed(float Rpm, float Load, float Boost, float Fire, const DeadIronSim::FLayerFeed& Layers, float Dt);
	// Her engine's faults as heard (D3), laid over the rest: silent, adding nothing, on a sound truck.
	void FeedFaults(const DeadIronSim::FFaultNoise& Noise, float Rpm, float Load, bool bRunning, float Temp, float Dt, int32 Cylinders = 6);
	// She just missed a firing (what a real engine may add to it: a bang in the exhaust; FaultLayers).
	void FaultMissed();
	// A listening rod held on her by this machine's player: the faults at that spot up close, her layers dulled.
	void SetListen(const DeadIronSim::FListenMix& Mix);
	void Shot(DeadIronSim::EShot Kind, float Mag);
	// The V3 pilot's engine is its recordings alone (Sim/V3/EngineBed, Docs/V3.md): its computed pipes off, the
	// smaller noises and the faults' layers still over them.
	void SetPipesOn(bool bOn) { bPipesOn.store(bOn); }
	int64 FramesMade() const { return Frames.load(); }
	float LastRms() const { return Rms.load(); }
	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
	FCriticalSection Lock;
	TUniquePtr<DeadIronSim::FPipesVoice> Pipes;
	TUniquePtr<DeadIronSim::FTruckLayers> Layers;
	TUniquePtr<DeadIronSim::FFaultLayers> Faults;
	DeadIronSim::FRodMuffle Muffle{double(Rate)};
	TArray<float> Buf;
	std::atomic<int64> Frames{0};
	std::atomic<float> Rms{0.f};
	std::atomic<bool> bPipesOn{false};   // (never on since 10 Dec 2026: every sound is recorded)
};

// The ground, her springs and body: what comes through the air and through her frame, mixed for where you are.
UCLASS()
class UDITruckGroundVoice : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	UDITruckGroundVoice(const FObjectInitializer& ObjectInitializer);
	static constexpr int32 Rate = 48000;
	void Setup(double Size, double CreakSize, uint32 Seed);
	// Inside: 0 heard from outside .. 1 from her shut cab, in her seat.
	void Feed(const DeadIronSim::FFeel& F, float Inside);
	int64 FramesMade() const { return Frames.load(); }
	float LastRms() const { return Rms.load(); }
	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
	FCriticalSection Lock;
	TUniquePtr<DeadIronSim::FGroundVoice> Ground;
	TArray<float> Air, Str;
	float Shut = 0.f, ShutNow = 0.f;
	double Walls[2][4] = {};
	std::atomic<int64> Frames{0};
	std::atomic<float> Rms{0.f};
};

UCLASS(ClassGroup = (DeadIron))
class UDITruckSound : public USceneComponent
{
	GENERATED_BODY()

public:
	UDITruckSound();
	virtual void OnUnregister() override;

	// Every frame, from her as this machine has her (Fix/DIFixComponent): Recorded is her recorded engine (told it lies
	// under the pipes).
	void Feed(const ADITruck* T, const FDIFixView& Seen, UDIEngineAudio* Recorded, float Dt);
	// Her engine's and her own events (DeadIronSim::ETruckEvent bits).
	void OnTruckEvents(int32 Events);
	// A one-off at her engine (the tools' computed sounds, a lever).
	void Shot(DeadIronSim::EShot Kind, float Mag = 1.f);
	// This machine's player is pouring a can into one of her fillers (for a moment: say so each frame it goes on).
	void NotePouring() { PourFor = 0.25f; }
	// This machine's player holds the listening rod on her, at L (for a moment: say so each frame it stays there).
	void NoteListening(DeadIronSim::EListen L) { ListenAt = L, ListenFor = 0.25f; }
	// What the rod is hearing now (the tests): None once it has been taken off.
	DeadIronSim::EListen Listening() const { return ListenFor > 0.f ? ListenAt : DeadIronSim::EListen::None; }
	const DeadIronSim::FListenMix& ListenNow() const { return Listen; }

	// The recorded creaks and hits (Data/Sounds/DeadIron/Chassis), read once for the game; null if they could not be.
	static const DeadIronSim::FChassisPieces* Pieces();
	// The soundscape's recorded fault hints (Data/Sounds/Faults, read loose like the pieces); null if none read.
	static const DeadIronSim::FFaultGrains* FaultGrains();
	// The soundscape's recordings of her continuous layers (Data/Sounds/Truck, read loose: gear whine, brake squeal,
	// horn, the running gear's faults, oil and fuel running); null if none read (the computed layers play).
	static const DeadIronSim::FRecordedLayers* RecordedLayers();
	// The soundscape's recordings of tyres on each surface (Data/Sounds/Ground), read once; null if none read.
	static const DeadIronSim::FRecordedGround* RecordedGround();
	// For the sound check (Ambience/ADISoundCheck) and the tests.
	const UDITruckEngineVoice* EngineVoice() const { return EngineV; }
	const UDITruckGroundVoice* GroundVoice() const { return GroundV; }
	const DeadIronSim::FFeel& LastFeel() const { return Feel; }

private:
	void Build(const ADITruck* T);
	UAudioComponent* Place(USoundWaveProcedural* Wave, FName Name, DeadIronSim::EReach Reach);

	UPROPERTY(Transient)
	TObjectPtr<UDITruckEngineVoice> EngineV;
	UPROPERTY(Transient)
	TObjectPtr<UDITruckGroundVoice> GroundV;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> EngineComp;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> GroundComp;
	DeadIronSim::EListen ListenAt = DeadIronSim::EListen::None;
	float ListenFor = 0.f;
	DeadIronSim::FListenMix Listen;
	bool bInCab = false;   // the local player in her cab: her pipes and running gear unpanned (DISoundReach::SetInCab)
	TWeakObjectPtr<UDIEngineAudio> RecordedV;

	bool bBuilt = false, bHadControls = false;
	DeadIronSim::FChassisTracker Tracker;
	DeadIronSim::FFeel Feel;
	FVector LastAt = FVector::ZeroVector;
	TArray<double> LastHubZ;  // each wheel's hub height last frame, cm (its Drop)
	int32 Surface = 0;
	float SurfaceIn = 0.f, PourFor = 0.f, MissFor = 0.f;
	int8 LastGear = 0;
	uint8 LastRange = 1;
	int8 LastCtis = 0;
	bool bLastHandbrake = true, bLastFourWD = false, bLastDiffLock = false;
};
