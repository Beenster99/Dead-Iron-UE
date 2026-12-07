// THE WATER'S SOUNDS, played (Docs/Water.md, W3): the burn you hear before you see it, the wash round a
// truck's wheels as she goes through a ford, the thump and crash as she or a player runs into water
// fast, and a player's legs sloshing as they wade. Computed as Dead Iron computes them
// (Sim/Water/WaterVoice.h), playing the soundscape's recordings (Data/Sounds/Water) where they are read.
//
// One ADIWaterSound per machine that plays sound, spawned by UDIWaterSubsystem, never replicated: each
// machine hears its own from what it already draws of each wheel and player.
//   - the burn: one voice placed at the nearest burn's edge to the listener (looked for 4 times a
//     second), as loud as Dead Iron's burnLevel (swifter and in spate louder, gone at 140 m), its single
//     bubbles lost past 45 m; the world's volume (Settings, Sound, Ambience);
//   - each truck in water: a wash voice on her, from the sum over her wheels of depth x speed (Dead
//     Iron's swash), and a plunge when a wheel runs in faster than 1 m/s; the effects' volume;
//   - each player in water: the same voice, quieter, from their legs; a plunge jumping in.
#pragma once

#include <atomic>

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sound/SoundWaveProcedural.h"
#include "Sim/Water/WaterVoice.h"
#include "DIWaterSound.generated.h"

class UAudioComponent;
class USoundAttenuation;

// A water voice on the audio thread: the burn's or a wash (with its plunges). The game thread sets it.
UCLASS()
class UDIWaterVoice : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	UDIWaterVoice(const FObjectInitializer& ObjectInitializer);
	static UDIWaterVoice* NewBurn(UObject* Outer);
	static UDIWaterVoice* NewWash(UObject* Outer, uint32 Seed);
	// The soundscape's recordings of the water (Data/Sounds/Water), read once; null if none read (computed).
	static const DeadIronSim::FRecordedWater* Recorded();

	// The burn (game thread): its level 0..1 and what kind of water.
	void SetBurn(float InLevel, float Swift, float Spate, float Far)
	{
		WantLevel.store(InLevel);
		BurnSwift.store(Swift);
		BurnSpate.store(Spate);
		BurnFar.store(Far);
	}
	// A wash (game thread): Dead Iron's swash and the voice's own level; a plunge 0..1 to play now.
	void SetWash(float Swash, float InLevel)
	{
		WashSwash.store(Swash);
		WantLevel.store(InLevel);
	}
	void Plunge(float Mag, float InLevel)
	{
		PendingPlunge.store(FMath::Max(PendingPlunge.load(), Mag));
		PlungeLevel.store(InLevel);
	}

	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
	static constexpr int32 Rate = 44100;
	bool bBurn = false;
	std::atomic<float> WantLevel{0.f}, BurnSwift{0.5f}, BurnSpate{0.f}, BurnFar{0.f}, WashSwash{0.f}, PendingPlunge{0.f}, PlungeLevel{0.8f};
	float Level = 0.f;
	DeadIronSim::FBurnVoice Burn{Rate};
	DeadIronSim::FWashVoice Wash{Rate};
	TArray<float> Buf;
};

UCLASS(NotPlaceable, Transient)
class ADIWaterSound : public AActor
{
	GENERATED_BODY()

public:
	ADIWaterSound();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** For the tests: the burn's level now (0..1), and the loudest wash heard so far. */
	float BurnLevel() const { return LastBurn; }
	float MostWash() const { return MostSwash; }
	int32 Plunges() const { return PlungeCount; }

	// Dead Iron's: a sound's fall with distance d to its range (ambienceModel.ts fall), and a burn's level.
	static float Fall(float D, float Range);
	static float BurnLevelAt(float D, float Current, float Width, float Flood);

private:
	struct FVoice
	{
		TObjectPtr<UAudioComponent> Comp;
		TObjectPtr<UDIWaterVoice> Voice;
		TArray<float> Depth;   // each wheel's (or the legs') water last frame, m
		FVector LastFeet = FVector::ZeroVector;
		float Quiet = 0.f;     // s it has had nothing to say
	};
	FVoice& VoiceFor(AActor* A, bool bTruck);
	void FindBurn();

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> BurnComp;
	UPROPERTY(Transient)
	TObjectPtr<UDIWaterVoice> BurnVoice;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> Kept;   // the voices' sounds and components, held

	TMap<TWeakObjectPtr<AActor>, FVoice> Voices;
	double NextLook = 0.0;
	FVector BurnAt = FVector::ZeroVector;
	float BurnD = 1e9f, BurnCurrent = 0.f, BurnWidth = 0.f, BurnFlood = 0.f;
	float LastBurn = 0.f, MostSwash = 0.f;
	int32 PlungeCount = 0;
	uint32 NextSeed = 101u;
};
