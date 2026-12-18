// A truck's engine as it is heard (Dead Iron's src/audio/engineVoice.ts), on every machine that draws her.
//
// From recordings of real diesels (Data/Sounds/DeadIron/Engine, imported to /Game/Fix/Sounds by
// Tools/ue_build_fix.py), driven every frame by the engine model, never a canned sequence:
//   - each loop's speed follows her revs (a loop recorded at 920 rpm played 10 % faster is her at
//     1,012), and the two recorded nearest her revs are heard, crossfaded at equal power;
//   - the "working hard" layer comes in with the rack (the fuel the governor gives her);
//   - while she isn't firing but turning (cranked, running down) what is heard is quieter, fading with her speed;
//   - the starter's loop turns as fast as the model turns her, and clunks off when let go;
//   - a rough engine (air in the fuel, cold) drops beats: her voice dips as the model misses.
// So starting, catching, running up, lugging and stalling all come out of the model.
//
// (11 Dec 2026) Every truck's engine now comes from the person's own recordings (an LR101 and their Scout,
// Data/Sounds/Engines/engines.json, Sim/TruckSound/RecordedEngine): her kind plays one of the two sets at its own depth,
// louder up the revs, the starter's turn at the model's cranking speed (a flat battery labours), a catch for her coolant,
// knock and tap well behind, and every start a little different. Where those sounds aren't imported she plays as before.
//
// If a MetaSound source is at /Game/Fix/Sounds/MS_Engine (the editor script builds one where the
// engine's MetaSound builder is available), it plays instead, given the same model numbers as
// parameters each frame: Rpm, Rack, Cranking, Running, Rough, Temp, IdleRpm (floats).
#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Fix/DIFixTypes.h"
#include "Sim/TruckSound/Reach.h"
#include "Sim/TruckSound/RecordedEngine.h"
#include "Sim/V3/EngineBed.h"
#include "DIEngineAudio.generated.h"

class UAudioComponent;
class USoundBase;

UCLASS(ClassGroup = (DeadIron))
class UDIEngineAudio : public USceneComponent
{
	GENERATED_BODY()

public:
	UDIEngineAudio();

	virtual void OnRegister() override;
	virtual void OnUnregister() override;

	// Every frame, from the engine model as this machine draws her.
	void Feed(float Rpm, float Rack, bool bCranking, bool bRunning, float Rough, float Temp, float IdleRpm, float Dt);
	// A stroke of the lift pump's primer at a place, and what came out at the bleed screw.
	void PlayPrime(const FVector& At, EDIBleedSeen Out);
	// Her engine's events (DeadIronSim::ETruckEvent bits): a knock (the solenoid's click and clunk, a stall and the
	// winch slipping are computed, TruckSound/DITruckSound).
	void OnTruckEvents(int32 Events);
	// Her gear lever moved (Mag 0.4 into neutral, 1 into a gear): one of the recorded clunks.
	void PlayGear(float Mag);
	// (Engine plan E6) A gear grinding (EvCrunch).
	void PlayGrind();
	// Her computed pipes are playing over these (TruckSound/DITruckSound): the recordings then lie under them,
	// quieter (Dead Iron's "blend", config.audio.engine.pipes.loops and .roar), and fade above their top speed.
	void SetPiped(bool bOn) { bPiped = bOn; }
	// A listening rod held on her by this machine's player (TruckSound/DITruckSound, Sim/TruckSound/Listen.h): her
	// whole recorded engine at Gain, and dulled to Tone Hz (0: as she is). 1 and 0 when nobody listens.
	void SetListen(float InGain, float InTone) { ListenGain = InGain, ListenTone = InTone; }
	// A petrol engine (the Scout) runs on her own petrol loops (Data/Sounds/Petrol, the soundscape's), where they are
	// imported; her starter, its clunk and the load layer stay the recorded ones every truck has. Changing it (a
	// diesel conversion) swaps the loops at the next frame.
	void SetPetrol(bool bOn);
	// The V3 pilot's engine (Docs/V3.md, M4b): its own recorded loops (Data/V3/audio.json, Data/Sounds/V3) where all
	// are imported, each two-headed where the file says, with the governor's wander at speed; its computed pipes then
	// stay quiet (IsSampleLed). Not imported, or off: the usual loops. Starter, clunk and load layer are every truck's.
	void SetV3(bool bOn);
	// (11 Dec 2026) Her kind (Data/Sim/Vehicles/<Kind>.json) and her governed top revs: her engine from the person's own
	// recordings where engines.json has her kind and its sounds are imported (the V3 pilot keeps its own). A change
	// builds her voices again at the next frame.
	void SetRecorded(const FString& Kind, float MaxRpm);
	// (15 Dec 2026, after the 0.17.0 playtest) Her engine voice (Sim/TruckSound/EngineVoice, played by the MetaSound
	// MS_DIEngineVoice and its "DI Engine Voice" node, Fix/DIEngineVoiceNode.cpp): her whole engine made live from the
	// model's numbers, from the person's recordings or Engine Simulator's renders (Settings > Sound > Engine sounds),
	// where the asset is there and Data/Sounds/Engines/voice/voice.json has her kind. Her loops, starter, catches and
	// run-down then stay quiet (knock and tap, the gear's clunks and the starter's clunk off stay). Seed: hers for life
	// (ADITruck::VoiceSeed). Load: how hard she pulls, 0 coasting or free in neutral .. 1 full (the model's torque
	// against her full torque at these revs). Both set every frame before Feed.
	void SetVoice(uint32 Seed, float Load);
	// (18 Dec 2026, motorbikes) The engine voice only: none of a truck's loops, starter or clunks are built (a motorbike's
	// whole engine is its voice). Set before its first Feed.
	void SetVoiceOnly(bool bOn) { bVoiceOnly = bOn; }
	bool IsVoiced() const { return Voice != nullptr; }
	// Data/Sounds/Engines/voice/voice.json's kinds, read once (empty if missing or bad).
	static const TSet<FString>& VoiceKinds();
	// The source every voice plays now: Settings > Sound > Engine sounds (0 recordings, 1 simulated), or -DIEngineSounds=.
	static int32 EngineSoundsNow();
	// Data/Sounds/Engines/engines.json, read once (empty if missing or bad).
	static const DeadIronSim::RecordedEngines& Recorded();
	bool IsSampleLed() const { return bBedOn; }
	// Her engine is playing from a grain bank (engine cycles of a real recording) now.
	bool IsGranular() const { return Gran != nullptr; }
	// A beat was dropped this frame (a misfire heard): her exhaust coughs on it.
	bool MissedNow() const { return bMissedNow; }
	// Data/V3/audio.json, read once (an empty bed if missing or bad).
	static const DeadIronV3::Bed& V3Bed();

	// A sound of /Game/Fix/Sounds or /Game/Workshop/Sounds by name (null if not imported).
	static USoundBase* SoundOf(const TCHAR* Folder, const FString& Name);
	// For the sound check: her running loops she wants heard now, and how many of those are actually sounding (playing,
	// not virtualised). They must match while she runs (0.15.0 idled silent).
	int32 LoopsWanted() const;
	int32 LoopsSounding() const;

private:
	struct FLoop
	{
		FString Name;
		float Rpm;  // the speed it was recorded at
		float Gain;
	};
	static const FLoop Loops[4];
	static const FLoop PetrolLoops[3];
	// The running loops in use (the diesel's four, or the petrol's three) and how many.
	const FLoop* LoopSet = Loops;
	int32 NumLoops = 4;
	float ListenGain = 1.f, ListenTone = 0.f;
	bool bVoiceMuffled = false;
	bool bPetrol = false;
	// The V3 pilot's loops: wanted, and in use (all imported).
	bool bV3 = false;
	bool bVoiceOnly = false;
	bool bBedOn = false;
	FLoop BedLoops[4];
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> HeadsB; // a loop's second head, half a loop on (null where it has one head)
	float VolB[4] = {0, 0, 0, 0};
	DeadIronV3::HeadMix Mix[4];
	DeadIronV3::Wander Wand;
	DeadIronV3::Rand Rng;
	// (11 Dec 2026) The person's recordings: her kind as asked, her top revs, and, built, her set and kind's entry.
	FString RecKind;
	float RecMax = 0.f;
	bool bRecOn = false;
	const DeadIronSim::RecordedSet* RecSet = nullptr;
	DeadIronSim::RecordedKind RecK;
	DeadIronSim::StartJitter Jit;   // this start's own small difference
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> Cranks;   // her starter turning her over, slowest first (in place of Starter)
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> Mech;     // knock, tap: behind the engine
	float CrankVol[5] = {0, 0, 0, 0, 0};
	float MechVol[2] = {0, 0};
	float CatchSecs = 0.f;   // the catch playing's length
	// The bed playing: the V3 pilot's or her recorded set's.
	const DeadIronV3::Bed& BedNow() const;
	// (M5) How long since she caught (the catch's recording playing; <0: none), and whether she was running.
	float CatchAt = -1.f;
	bool bWasRunning = false;
	// (M5) Her run-down's recording has started (she is dying: well under her idle and falling, the catch over).
	bool bDown = false;
	float LastRpm = 0.f;
	void PlayDown(bool bStall);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> Voices; // idle, low, mid, high
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> Bodies; // each loop an octave down under a low-pass (null under the V3 bed)
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Load;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Starter;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Meta;
	// (Engine plan, 14 Dec 2026) Her running engine as real engine cycles (MetaSound MS_DIGranularEngine and its
	// "DI Granular Engine" node, Fix/DIGranularNode.cpp) where her kind has a grain bank: the loops then stay quiet.
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Gran;
	// (15 Dec 2026) Her engine voice (SetVoice), its seed and load as last given, and the source it was told.
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Voice;
	uint32 VoiceSeed = 0;
	float VoiceLoad = 0.f;
	int32 VoiceSource = -1;
	bool VoiceWant = false;   // she is cranked, running or still turning: her voice wanted
	void BuildVoice();
	float GranVol = 0.f;
	float GranIdle = 0.f, GranTop = 0.f;   // the bank's own idle and top revs: her idle..top mapped onto them
	void BuildGrains();

	// Each voice's volume and rate as heard now (eased toward what the model says, as Dead Iron's setTargetAtTime).
	float Vol[6] = {0, 0, 0, 0, 0, 0};
	float Rate[6] = {1, 1, 1, 1, 1, 1};
	bool bWasCranking = false;
	bool bPiped = false;
	float Tone = 3200.f;
	bool bBuilt = false;
	// The local player sits in her cab: her voices play unpanned (DISoundReach::SetInCab).
	bool bInCab = false;
	void UpdateInCab();
	// A missed beat: how long her voice is dipped for.
	float MissFor = 0.f;
	bool bMissedNow = false;
	float MissClock = 0.f;

	UAudioComponent* MakeVoice(USoundBase* Sound, FName Name);
	static void KeepAlive(UAudioComponent* A, float Want);
	void Build();
	void Teardown();
	void BuildLoops();
	void PlayShot(const FString& Folder, const FString& Name, DeadIronSim::EReach Reach, float Volume, float Pitch = 1.f, const FVector* At = nullptr);
};
