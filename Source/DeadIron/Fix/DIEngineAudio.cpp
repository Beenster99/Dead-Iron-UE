#include "Fix/DIEngineAudio.h"
#include "Game/DISoundBank.h"
#include "Game/DISoundReach.h"
#include "Game/DISettings.h"

#include "Components/AudioComponent.h"
#include "DeadIron.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "Sim/Vehicle/SimJson.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruck.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"

// Dead Iron's config.audio.engine.
namespace DIEngineAudioDetail
{
// (0.15.0: "very weak ... sounds like a 250cc engine", and lost under the rain on the roof) 1.8 since the computed
// pipes went (PR 600): the recordings alone carry her now.
constexpr float Volume = 1.8f;
// Her body: each loop again an octave down, under a low-pass, so a big engine's weight is felt under the recording's
// firing (the same recording, slowed: no computed tone).
constexpr float BodyGain = 0.4f, BodyPitch = 0.5f, BodyTone = 450.f;
constexpr float RateMin = 0.25f, RateMax = 1.6f;
constexpr float Light = 0.75f;   // her voice at no fuel, running
constexpr float Motored = 0.7f;  // turning but not firing
constexpr float LoadGain = 0.7f, LoadCurve = 1.3f, LoadRpm = 1500.f, LoadFollow = 0.5f;
constexpr float StarterRpm = 200.f, StarterMin = 0.3f, StarterMax = 1.3f, StarterGain = 0.55f;
constexpr float GearClunk = 0.9f;
constexpr float MissDip = 0.6f;
constexpr float Cylinders = 6.f;
// With her pipes playing (config.audio.engine.pipes.loops, .roar; highFade): how much of the recordings is heard.
constexpr float PipedLoops = 0.6f, PipedRoar = 0.5f, FadeFrom = 0.95f, FadeTo = 1.18f, FadeKeep = 0.12f;
// The tone opens with the load (config.audio.engine.tone): a lowpass at 3,200 Hz light, 10,000 at full rack.
constexpr float ToneLight = 6000.f, ToneFull = 12000.f;   // (3,200 light until 0.15.1: too thin with no pipes)

// Eases a value toward a target with a time constant (s), as Web Audio's setTargetAtTime.
float Toward(float Now, float Want, float Tau, float Dt)
{
	return Tau <= 0.f ? Want : Want + (Now - Want) * FMath::Exp(-Dt / Tau);
}
} // namespace DIEngineAudioDetail

// The diesel's loops (ElevenLabs, 10 Dec 2026, Tools/sound/make_elevenlabs.py ENGINE): each played at the revs it
// runs at in its recording (its envelope's firing period, a six-cylinder's firing Hz x 20), looped from its steadiest
// four seconds so a sound engine runs even.
const UDIEngineAudio::FLoop UDIEngineAudio::Loops[4] = {
	{TEXT("idle"), 780.f, 1.0f},
	{TEXT("low"), 1110.f, 1.0f},
	{TEXT("mid"), 1840.f, 0.9f},
	{TEXT("high"), 2400.f, 1.0f},
};

// The Scout's petrol engine (the soundscape, 2 Dec 2026): steady loops, each played at the revs it was made at (its
// firing heard in it: the idle about 820 rpm, the middle 2,100, the top 3,150). Generated with ElevenLabs; the idle
// looped from its most even stretch so a sound engine idles solid and even.
const UDIEngineAudio::FLoop UDIEngineAudio::PetrolLoops[3] = {
	{TEXT("petrol_idle"), 820.f, 1.0f},
	{TEXT("petrol_mid"), 2100.f, 0.9f},
	{TEXT("petrol_high"), 3150.f, 0.9f},
};

void UDIEngineAudio::SetPetrol(bool bOn)
{
	if (bOn == bPetrol) return;
	bPetrol = bOn;
	if (!bBuilt || bRecOn || bBedOn) return;   // (her recorded engine or the V3 bed plays, petrol or not)
	// Swap her running loops now: the starter and the load layer carry on as they are.
	for (UAudioComponent* V : Voices)
		if (V) V->DestroyComponent();
	Voices.Reset();
	BuildLoops();
}

const DeadIronV3::Bed& UDIEngineAudio::V3Bed()
{
	static DeadIronV3::Bed Plan;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/V3/audio.json"));
		DeadIronSim::Json J;
		std::string Err;
		std::vector<std::string> Errors;
		if (DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err)) Plan = DeadIronV3::ReadBed(J, &Errors);
		else Errors.push_back(Err);
		if (Plan.Loops.size() > 4)
		{
			Errors.push_back("more than four loops");
			Plan = DeadIronV3::Bed();
		}
		for (const std::string& E : Errors)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] v3 audio: %s"), UTF8_TO_TCHAR(E.c_str()));
		}
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] v3 audio: %d loop(s) in Data/V3/audio.json"), int32(Plan.Loops.size()));
	}
	return Plan;
}

void UDIEngineAudio::SetV3(bool bOn)
{
	if (bOn == bV3) return;
	bV3 = bOn;
	// (Her voices are built again at the next frame: the pilot's bed, or her recorded engine with its starter's
	// cranks and its knock and tap, or the usual loops.)
	if (bBuilt) Teardown();
}

const DeadIronSim::RecordedEngines& UDIEngineAudio::Recorded()
{
	static DeadIronSim::RecordedEngines Plan;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sounds/Engines/engines.json"));
		DeadIronSim::Json J;
		std::string Err;
		std::vector<std::string> Errors;
		if (DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err)) Plan = DeadIronSim::ReadRecordedEngines(J, &Errors);
		else Errors.push_back(Err);
		for (const std::string& E : Errors)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] recorded engines: %s"), UTF8_TO_TCHAR(E.c_str()));
		}
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] recorded engines: %d set(s), %d kind(s) in Data/Sounds/Engines/engines.json"), int32(Plan.Sets.size()),
			int32(Plan.Kinds.size()));
	}
	return Plan;
}

void UDIEngineAudio::SetRecorded(const FString& Kind, float MaxRpm)
{
	if (Kind == RecKind && FMath::IsNearlyEqual(MaxRpm, RecMax, 1.f)) return;
	const bool bKindChanged = Kind != RecKind;
	RecKind = Kind;
	RecMax = MaxRpm;
	if (bBuilt && bKindChanged) Teardown();   // (built again at the next frame, as her kind's)
}

const DeadIronV3::Bed& UDIEngineAudio::BedNow() const
{
	return bRecOn && RecSet ? RecSet->Bed : V3Bed();
}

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
	UAudioComponent* A = NewObject<UAudioComponent>(GetOwner(), MakeUniqueObjectName(GetOwner(), UAudioComponent::StaticClass(), Name));
	A->SetupAttachment(this);
	A->bAutoActivate = false;
	DISoundReach::Apply(A, DeadIronSim::EReach::Engine);
	// Every engine voice (the starter too, stopped when she stops cranking) is a loop, whatever its import said (Tools/ue_build_fix.py sets
	// it, but a sound re-imported over the old one could come back as a one-shot and play once).
	if (USoundWave* W = Cast<USoundWave>(Sound)) W->bLooping = true;
	A->SetSound(Sound);
	// (0.15.0: "nothing when it fires and idles") Her engine's voices are what a player must always hear: never the
	// ones Unreal drops when it runs short of voices. A loop is started when it is wanted and stopped when it is not
	// (KeepAlive), rather than left playing at a whisper while she is off: Unreal culls a near-silent voice and a
	// culled one never came back, so she cranked (the starter is played on demand) and then idled in silence.
	A->bOverridePriority = true;
	A->Priority = 4.f;
	A->RegisterComponent();
	A->SetVolumeMultiplier(0.001f);
	if (bInCab) DISoundReach::SetInCab(A, DeadIronSim::EReach::Engine, true);
	return A;
}

void UDIEngineAudio::UpdateInCab()
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	const bool bNow = T && T->IsLocallyControlled() && T->InCabView();
	if (bNow == bInCab) return;
	bInCab = bNow;
	// Every voice of hers hangs on this component (MakeVoice): the engine voice, its old loops, starter, knock and tap.
	for (USceneComponent* C : GetAttachChildren())
		if (UAudioComponent* A = Cast<UAudioComponent>(C)) DISoundReach::SetInCab(A, DeadIronSim::EReach::Engine, bInCab);
}

void UDIEngineAudio::KeepAlive(UAudioComponent* A, float Want)
{
	if (!A) return;
	// Wanted and not sounding (finished, culled or never started): start it again somewhere in its turn. Not wanted:
	// stop it, so a parked fleet's engines hold no voices the doors and tools need.
	if (Want > 0.005f && !A->IsPlaying()) A->Play(FMath::FRandRange(0.f, 2.f));
	else if (Want < 0.002f && A->IsPlaying()) A->Stop();
}

int32 UDIEngineAudio::LoopsWanted() const
{
	if (Voice) return VoiceWant ? 1 : 0;
	if (Meta) return 1;
	if (Gran) return GranVol > 0.02f ? 1 : 0;
	int32 N = 0;
	for (int32 I = 0; I < NumLoops && I < Voices.Num(); ++I) N += Vol[I] > 0.02f ? 1 : 0;
	return N;
}

int32 UDIEngineAudio::LoopsSounding() const
{
	if (Voice) return VoiceWant && Voice->IsPlaying() && !Voice->IsVirtualized() ? 1 : 0;
	if (Meta) return Meta->IsPlaying() && !Meta->IsVirtualized() ? 1 : 0;
	if (Gran) return GranVol > 0.02f && Gran->IsPlaying() && !Gran->IsVirtualized() ? 1 : 0;
	int32 N = 0;
	for (int32 I = 0; I < NumLoops && I < Voices.Num(); ++I)
		if (Vol[I] > 0.02f && Voices[I] && Voices[I]->IsPlaying() && !Voices[I]->IsVirtualized()) ++N;
	return N;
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
	Rng = DeadIronV3::Rand(uint32(FMath::Rand()) * 2654435761u + 1u);   // (each truck her own rolls)
	const DeadIronSim::RecordedKind* RK = Recorded().KindOf(TCHAR_TO_UTF8(*RecKind));
	// (15 Dec 2026) Her engine voice, where it can play her: the rest below is still built for what stays (knock and
	// tap), its engine voices held quiet in Feed.
	BuildVoice();
	if (bVoiceOnly)
	{
		if (!Voice)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] engine voice: %s has no voice (voice.json kind or MS_DIEngineVoice missing): it is silent"), *RecKind);
		}
		return;
	}
	USoundBase* M = bV3 || RK || Voice ? nullptr : SoundOf(TEXT("Fix"), TEXT("MS_Engine"));
	if (M)
	{
		Meta = MakeVoice(M, TEXT("EngineMeta"));
		if (Meta) Meta->Play();
		return;
	}
	BuildLoops();
	Load = MakeVoice(SoundOf(TEXT("Fix"), TEXT("load")), TEXT("Engine_load"));
	if (Load)
	{
		Load->SetLowPassFilterEnabled(true);
		Load->Play(FMath::FRandRange(0.f, 8.f));
	}
	if (bRecOn)
	{
		// Her starter: the person's recorded turn at five speeds, crossfaded by how fast the model turns her (Feed).
		for (const DeadIronSim::RecordedCrank& C : RecSet->Cranks)
		{
			UAudioComponent* V = MakeVoice(SoundOf(TEXT("Fix"), UTF8_TO_TCHAR(C.Name.c_str())), FName(*(FString(TEXT("Engine_")) + UTF8_TO_TCHAR(C.Name.c_str()))));
			if (V)
			{
				V->bOverridePriority = true;
				V->Priority = 3.f;
			}
			Cranks.Add(V);
		}
		// Knock and tap: behind the engine, under a low-pass.
		for (const DeadIronSim::RecordedLayer* L : {&Recorded().Knock, &Recorded().Tap})
		{
			UAudioComponent* V = L->Name.empty() ? nullptr : MakeVoice(SoundOf(TEXT("Fix"), UTF8_TO_TCHAR(L->Name.c_str())), FName(*(FString(TEXT("Engine_")) + UTF8_TO_TCHAR(L->Name.c_str()))));
			if (V)
			{
				V->SetLowPassFilterEnabled(true);
				V->SetLowPassFilterFrequency(3500.f);
			}
			Mech.Add(V);
		}
		return;   // (no ElevenLabs starter loop under the person's own crank)
	}
	Starter = MakeVoice(SoundOf(TEXT("Fix"), TEXT("starter")), TEXT("Engine_starter"));
	// (Played when she is cranked, Feed, not left looping at a whisper: a voice at 0.001 is the first Unreal culls
	// when its voices run short, and a culled one never comes back (0.13.0: "no engine start from scout").)
	if (Starter)
	{
		Starter->bOverridePriority = true;
		Starter->Priority = 3.f;
	}
}

int32 UDIEngineAudio::EngineSoundsNow()
{
	// (Test runs keep the project's settings, DISettings.h: -DIEngineSounds=0|1 picks the source for one, so the drive and
	// sound checks can be run on each.)
	static const int32 Forced = []() {
		int32 V = -1;
		return FParse::Value(FCommandLine::Get(), TEXT("-DIEngineSounds="), V) ? FMath::Clamp(V, 0, 1) : -1;
	}();
	return Forced >= 0 ? Forced : FMath::Clamp(FDISettings::Get().EngineSounds, 0, 1);
}

namespace { TSet<FString> GVoiceRecorded; }   // (the kinds with a recorded set: VoiceKinds fills it)

static bool VoiceHasRecorded(const FString& Kind)
{
	UDIEngineAudio::VoiceKinds();
	return GVoiceRecorded.Contains(Kind);
}

const TSet<FString>& UDIEngineAudio::VoiceKinds()
{
	static TSet<FString> Kinds;
	static bool bRead = false;
	if (bRead) return Kinds;
	bRead = true;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sounds/Engines/voice/voice.json"));
	DeadIronSim::Json J;
	std::string Err;
	if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] engine voice: %s didn't read (%s): every engine plays as before"), *Path, UTF8_TO_TCHAR(Err.c_str()));
		return Kinds;
	}
	if (const DeadIronSim::Json* K = J.Get("kinds"))
		for (const auto& Pair : K->O)
		{
			Kinds.Add(UTF8_TO_TCHAR(Pair.first.c_str()));
			const DeadIronSim::Json* R = Pair.second.Get("recorded");
			if (R && !R->S.empty()) GVoiceRecorded.Add(UTF8_TO_TCHAR(Pair.first.c_str()));
		}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] engine voice: %d kind(s) in Data/Sounds/Engines/voice/voice.json"), Kinds.Num());
	return Kinds;
}

void UDIEngineAudio::SetVoice(uint32 Seed, float InLoad)
{
	VoiceLoad = FMath::Clamp(InLoad, 0.f, 1.f);
	if (Seed == VoiceSeed) return;
	VoiceSeed = Seed;
	if (Voice) Voice->SetIntParameter(TEXT("Seed"), int32(VoiceSeed));
}

void UDIEngineAudio::BuildVoice()
{
	// Her kind in voice.json and the MetaSound that plays it (Tools/ue_build_engine_metasound.py), both there; the V3
	// pilot's own recorded engine (Docs/V3.md) keeps its bed.
	if (bV3 || RecKind.IsEmpty() || !VoiceKinds().Contains(RecKind)) return;
	USoundBase* MS = SoundOf(TEXT("Fix"), TEXT("MS_DIEngineVoice"));
	if (!MS)
	{
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] engine voice: MS_DIEngineVoice missing (Tools/ue_build_engine_metasound.py): %s plays as before"), *RecKind);
		return;
	}
	Voice = MakeVoice(MS, FName(*FString::Printf(TEXT("Engine_%s_voice"), *RecKind)));
	if (!Voice) return;
	Voice->bOverridePriority = true;
	Voice->Priority = 4.f;
	VoiceSource = EngineSoundsNow();
	Voice->SetStringParameter(TEXT("Kind"), RecKind);
	Voice->SetIntParameter(TEXT("Seed"), int32(VoiceSeed ? VoiceSeed : 1u));
	Voice->SetIntParameter(TEXT("Source"), VoiceSource);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] engine voice: %s (seed %u) plays her engine from %s"), *RecKind, VoiceSeed,
		VoiceSource == 1 || !VoiceHasRecorded(RecKind) ? TEXT("Engine Simulator's renders") : TEXT("the person's recordings"));
}

void UDIEngineAudio::BuildGrains()
{
	// Her kind's grain bank (Data/Sounds/Engines/<bank>_grains.wav/.json, cut by Tools/sound/engine_extract.py from a
	// recording of an engine of her family: the same cylinder count) and the MetaSound that plays it, both there.
	if (RecK.Grains.empty() || !RecSet) return;
	const FString Bank = UTF8_TO_TCHAR(RecK.Grains.c_str());
	const FString Json = FPaths::ProjectDir() / TEXT("Data/Sounds/Engines") / (Bank + TEXT("_grains.json"));
	USoundBase* MS = SoundOf(TEXT("Fix"), TEXT("MS_DIGranularEngine"));
	if (!FPaths::FileExists(Json) || !MS)
	{
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] granular engine: %s's bank %s or MS_DIGranularEngine missing (Tools/ue_build_engine_metasound.py): her loops play"), *RecKind, *Bank);
		return;
	}
	Gran = MakeVoice(MS, FName(*FString::Printf(TEXT("Engine_%s_grains"), *Bank)));
	if (!Gran) return;
	Gran->SetStringParameter(TEXT("Bank"), Bank);
	Gran->SetIntParameter(TEXT("Seed"), int32(RecK.Seed));
	DeadIronSim::Json J;
	std::string Err;
	GranIdle = GranTop = 0.f;
	if (DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Json), J, &Err))
	{
		GranIdle = float(J.Num("idle_rpm", RecK.GrainIdle));
		GranTop = float(J.Num("top_rpm", 0));
	}
	if (RecK.GrainIdle > 0) GranIdle = float(RecK.GrainIdle);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] granular engine: %s plays bank %s (%.0f-%.0f rpm recorded)"), *RecKind, *Bank, GranIdle, GranTop);
}

void UDIEngineAudio::BuildLoops()
{
	// The petrol's own loops where all of them are imported (Tools/ue_build_fix.py), else the recorded diesel's.
	LoopSet = Loops, NumLoops = 4;
	bBedOn = false;
	bRecOn = false;
	RecSet = nullptr;
	const DeadIronSim::RecordedEngines& Rec = Recorded();
	const DeadIronSim::RecordedKind* RK = bV3 ? nullptr : Rec.KindOf(TCHAR_TO_UTF8(*RecKind));
	const DeadIronSim::RecordedSet* RS = RK ? Rec.SetOf(*RK) : nullptr;
	if (RS)
	{
		// Her kind's set from the person's recordings, where every loop and crank of it is imported.
		bool bAll = true;
		for (const DeadIronV3::BedLoop& L : RS->Bed.Loops) bAll = bAll && SoundOf(TEXT("Fix"), UTF8_TO_TCHAR(L.Name.c_str())) != nullptr;
		for (const DeadIronSim::RecordedCrank& C : RS->Cranks) bAll = bAll && SoundOf(TEXT("Fix"), UTF8_TO_TCHAR(C.Name.c_str())) != nullptr;
		if (bAll)
		{
			RecSet = RS;
			RecK = *RK;
			bRecOn = true;
			BuildGrains();
		}
		else
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] recorded engines: %s's sounds aren't imported (run Tools/ue_build_fix.py): the usual engine plays"), *RecKind);
		}
	}
	const DeadIronV3::Bed& Plan = BedNow();
	if (bRecOn)
	{
		for (int32 I = 0; I < int32(Plan.Loops.size()); ++I)
			BedLoops[I] = {UTF8_TO_TCHAR(Plan.Loops[I].Name.c_str()), float(Plan.Loops[I].Rpm), float(Plan.Loops[I].Gain)};
		LoopSet = BedLoops, NumLoops = int32(Plan.Loops.size()), bBedOn = true;
	}
	else if (bV3 && Plan.Valid())
	{
		bool bAll = true;
		for (const DeadIronV3::BedLoop& L : Plan.Loops) bAll = bAll && SoundOf(TEXT("Fix"), UTF8_TO_TCHAR(L.Name.c_str())) != nullptr;
		if (bAll)
		{
			for (int32 I = 0; I < int32(Plan.Loops.size()); ++I)
				BedLoops[I] = {UTF8_TO_TCHAR(Plan.Loops[I].Name.c_str()), float(Plan.Loops[I].Rpm), float(Plan.Loops[I].Gain)};
			LoopSet = BedLoops, NumLoops = int32(Plan.Loops.size()), bBedOn = true;
		}
		else
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] v3 audio: its loops aren't imported (run Tools/ue_build_fix.py): the usual engine plays"));
		}
	}
	else if (bPetrol)
	{
		bool bAll = true;
		for (const FLoop& L : PetrolLoops) bAll = bAll && SoundOf(TEXT("Fix"), L.Name) != nullptr;
		if (bAll) LoopSet = PetrolLoops, NumLoops = 3;
	}
	for (int32 I = 0; I < 6; ++I) Vol[I] = I < 4 ? 0.f : Vol[I];
	// Each loop starts somewhere else in its turn, so two never pulse together.
	for (int32 I = 0; I < NumLoops; ++I)
	{
		const FLoop& L = LoopSet[I];
		UAudioComponent* V = MakeVoice(SoundOf(TEXT("Fix"), L.Name), FName(*FString::Printf(TEXT("Engine_%s"), *L.Name)));
		Voices.Add(V);
		// The V3 loop's second head: the same recording half a loop on, so the two never show the same seam at once.
		const float Len = bBedOn ? float(Plan.Loops[I].Seconds) : 0.f;
		const bool bTwo = bBedOn && Plan.Loops[I].bTwoHeads && Len > 0.f;
		const float At = bTwo ? FMath::FRandRange(0.f, Len * 0.5f) : FMath::FRandRange(0.f, 4.f);
		UAudioComponent* B = bTwo ? MakeVoice(SoundOf(TEXT("Fix"), L.Name), FName(*FString::Printf(TEXT("Engine_%s_b"), *L.Name))) : nullptr;
		HeadsB.Add(B);
		VolB[I] = 0.f;
		// (Not under the V3 pilot's two-headed loops: its bed is its own. Under her recorded engine, her kind's low note.)
		UAudioComponent* Body = bBedOn && !bRecOn ? nullptr : MakeVoice(SoundOf(TEXT("Fix"), L.Name), FName(*FString::Printf(TEXT("Engine_%s_body"), *L.Name)));
		if (Body)
		{
			Body->SetLowPassFilterEnabled(true);
			Body->SetLowPassFilterFrequency(DIEngineAudioDetail::BodyTone);
			Body->Play(FMath::FRandRange(0.f, 4.f));
		}
		Bodies.Add(Body);
		if (V)
		{
			V->SetLowPassFilterEnabled(true);
			V->Play(At);
		}
		if (B)
		{
			B->SetLowPassFilterEnabled(true);
			B->Play(At + Len * 0.5f);
		}
	}
}

void UDIEngineAudio::OnUnregister()
{
	Teardown();
	Super::OnUnregister();
}

void UDIEngineAudio::Teardown()
{
	for (UAudioComponent* V : Voices)
		if (V) V->DestroyComponent();
	for (UAudioComponent* V : HeadsB)
		if (V) V->DestroyComponent();
	for (UAudioComponent* V : Bodies)
		if (V) V->DestroyComponent();
	for (UAudioComponent* V : Cranks)
		if (V) V->DestroyComponent();
	for (UAudioComponent* V : Mech)
		if (V) V->DestroyComponent();
	Voices.Reset();
	HeadsB.Reset();
	Bodies.Reset();
	Cranks.Reset();
	Mech.Reset();
	bBedOn = false;
	bRecOn = false;
	RecSet = nullptr;
	CatchAt = -1.f;
	bDown = false;
	if (Load) Load->DestroyComponent();
	if (Starter) Starter->DestroyComponent();
	if (Meta) Meta->DestroyComponent();
	if (Gran) Gran->DestroyComponent();
	if (Voice) Voice->DestroyComponent();
	Load = Starter = Meta = Gran = Voice = nullptr;
	VoiceSource = -1;
	VoiceWant = false;
	GranVol = 0.f;
	bBuilt = false;
}

void UDIEngineAudio::Feed(float Rpm, float Rack, bool bCranking, bool bRunning, float Rough, float Temp, float IdleRpm, float Dt)
{
	using namespace DIEngineAudioDetail;
	if (Dt <= 0.f) return;
	if (!bBuilt && GetWorld() && GetWorld()->IsGameWorld()) Build();
	UpdateInCab();
	Rpm = FMath::Abs(Rpm);
	// (15 Dec 2026) Her engine voice: the model's numbers as they are, every frame; the voice makes her starter, catch,
	// running and dying from them on the audio thread. Played while she turns at all, stopped once she is still.
	const bool bVoiced = Voice != nullptr;
	if (bVoiced)
	{
		const int32 Src = EngineSoundsNow();
		if (Src != VoiceSource)
		{
			VoiceSource = Src;
			Voice->SetIntParameter(TEXT("Source"), Src);   // (Settings, live: the voice crossfades)
		}
		Voice->SetFloatParameter(TEXT("Rpm"), Rpm);
		Voice->SetFloatParameter(TEXT("Throttle"), FMath::Clamp(Rack, 0.f, 1.f));
		Voice->SetFloatParameter(TEXT("Load"), bRunning ? VoiceLoad : 0.f);
		Voice->SetFloatParameter(TEXT("CrankRpm"), bCranking ? Rpm : 0.f);
		Voice->SetFloatParameter(TEXT("Coolant"), Temp);
		Voice->SetFloatParameter(TEXT("Rough"), FMath::Clamp(Rough, 0.f, 1.f));
		Voice->SetBoolParameter(TEXT("Cranking"), bCranking);
		Voice->SetBoolParameter(TEXT("Running"), bRunning);
		VoiceWant = bCranking || bRunning || Rpm > 5.f;
		KeepAlive(Voice, VoiceWant ? 1.f : 0.f);
		Voice->SetVolumeMultiplier(DIEngineAudioDetail::Volume * ListenGain);
		// (A listening rod on her: her voice dull, as down a steel rod. Sim/TruckSound/Listen.h)
		if ((ListenTone > 0.f) != bVoiceMuffled)
		{
			bVoiceMuffled = ListenTone > 0.f;
			Voice->SetLowPassFilterEnabled(bVoiceMuffled);
		}
		if (bVoiceMuffled) Voice->SetLowPassFilterFrequency(ListenTone);
	}
	// (11 Dec 2026) Her recorded engine: each start rolls its own small difference as the starter goes in; her revs are
	// put in the recording's terms (her idle its idle, her top past its top loop).
	const bool bRec = bRecOn && RecSet;
	if (bRec && bCranking && !bWasCranking) Jit = DeadIronSim::RollStart(RecK, Rng);
	const float SR = bRec ? float(DeadIronSim::SetRpm(*RecSet, Rpm, IdleRpm, FMath::Max(RecMax, IdleRpm * 1.5f))) : Rpm;
	// A cylinder that misses is a beat missing from her voice: the model's roughness (air in the fuel, a cold
	// engine's stumble) as beats dropped at random, one firing stroke long. Rolled here for both voices, so her
	// exhaust can cough on the very beat that is heard missing (MissedNow, Docs/Exhaust.md).
	bool bMiss = false;
	bMissedNow = false;
	if (bRunning && Rough > 0.01f && Rpm > 50.f)
	{
		const float Beat = 120.f / (Rpm * Cylinders); // s between firings
		MissClock += Dt;
		while (MissClock >= Beat)
		{
			MissClock -= Beat;
			if (FMath::FRand() < Rough * 0.5f)
			{
				if (MissFor <= 0.f) bMissedNow = true;
				MissFor = Beat;
			}
		}
		if (MissFor > 0.f)
		{
			bMiss = true;
			MissFor -= Dt;
		}
	}
	else MissFor = 0.f;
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
		const float Beat = bMiss ? 1.f - MissDip : 1.f;
		// How much of her voice there is: running, all of it and louder with the fuel; turning but
		// not firing, what is left is compression and the gear train, fading with her speed.
		float Alive = (bRunning ? Light + (1.f - Light) * Rack : Motored * FMath::Min(1.f, Rpm / FMath::Max(IdleRpm, 100.f))) * Beat;
		// (Her recorded engine: turning but not firing is her starter's own recording, Cranks, not the running loops
		// slowed to a rumble: the person, 16:37, "it should be more of a laboured crank not a low rumble".)
		if (bRec && !bRunning) Alive = 0.f;
		// (V3 M5) The pilot's start and stop are recordings: as she catches, its loops come up under the catch's
		// tail; shut off or stalled, the run-down's recording carries her down and the loops go quiet at once
		// (cranking, the loops still turn with her as every truck's do).
		if (bBedOn)
		{
			const DeadIronV3::Bed& Plan = BedNow();
			if (bRunning && !bWasRunning && Rpm < 0.9f * IdleRpm)   // (not one already running as she is drawn)
			{
				// Her catch: the V3 pilot's one, or her recorded set's for her coolant (a cold morning's fast idle, a
				// hot restart's quick one), at her depth and this start's own pitch.
				FString Shot;
				float Pitch = 1.f, Gain = 1.f;
				CatchSecs = 0.f;
				if (bRec)
				{
					const int32 C = DeadIronSim::PickCatch(*RecSet, Temp, Rng.Next());
					if (C >= 0)
					{
						Shot = UTF8_TO_TCHAR(RecSet->Catches[C].Name.c_str());
						Pitch = float(RecK.Pitch * Jit.Pitch);
						Gain = float(Jit.Gain);
						CatchSecs = float(RecSet->Catches[C].Seconds) / FMath::Max(Pitch, 0.3f);
					}
				}
				else if (!Plan.Catch.empty())
				{
					Shot = UTF8_TO_TCHAR(Plan.Catch.c_str());
					CatchSecs = float(Plan.CatchSeconds);
				}
				if (!Shot.IsEmpty() && !bVoiced)   // (her voice makes her catch from the model)
				{
					CatchAt = 0.f;
					PlayShot(TEXT("Fix"), Shot, DeadIronSim::EReach::Engine, Volume * Gain, Pitch);
				}
			}
			if (CatchAt >= 0.f)
			{
				Alive *= float(DeadIronV3::CatchShareOver(CatchSecs, CatchAt));
				CatchAt = bRunning && CatchAt < CatchSecs ? CatchAt + Dt : -1.f;
			}
			// Dying: her fuel cut (the stop) or the load too much for her (a stall). A governed engine never sits
			// this far under its idle, so it is her running down: the recording takes her from here.
			const bool bFalling = Rpm < LastRpm - 0.5f;
			if (bRunning && CatchAt < 0.f && !bDown && !bVoiced && Rpm < 0.6f * IdleRpm && bFalling) PlayDown(Rack > 0.5f);
			if (bRunning && bDown && Rpm > 0.85f * IdleRpm) bDown = false;   // (she pulled through: a deep lug, not a stall)
			if (bDown || (!bRunning && !bCranking)) Alive = 0.f;
			if (!bRunning && !bCranking && Rpm < 1.f) bDown = false;
		}
		bWasRunning = bRunning;
		LastRpm = Rpm;
		// The two loops recorded either side of her revs, crossfaded at equal power on a scale of ratios.
		const int32 Top = NumLoops - 1;
		float W[4] = {0, 0, 0, 0};
		if (SR <= LoopSet[0].Rpm) W[0] = 1.f;
		else if (SR >= LoopSet[Top].Rpm) W[Top] = 1.f;
		else
		{
			int32 I = 0;
			while (SR > LoopSet[I + 1].Rpm) ++I;
			const float U = FMath::Loge(SR / LoopSet[I].Rpm) / FMath::Loge(LoopSet[I + 1].Rpm / LoopSet[I].Rpm);
			W[I] = FMath::Cos(U * UE_PI * 0.5f);
			W[I + 1] = FMath::Sin(U * UE_PI * 0.5f);
		}
		// Under the pipes: quieter, and fading out above the top loop's speed (the pipes carry her there).
		float Share = 1.f, Roar = 1.f;
		if (bPiped && !bBedOn)
		{
			const float Hi = FMath::Clamp((Rpm / LoopSet[Top].Rpm - FadeFrom) / (FadeTo - FadeFrom), 0.f, 1.f);
			Share = PipedLoops * (1.f - Hi * (1.f - FadeKeep));
			Roar = PipedRoar * (1.f - Hi * (1.f - FadeKeep));
		}
		Tone = Toward(Tone, ToneLight + (ToneFull - ToneLight) * (bRunning ? FMath::Clamp(Rack, 0.f, 1.f) : 0.f), 0.08f, Dt);
		const float Tau = bMiss ? 0.012f : 0.04f;
		// The V3 pilot's: the governor's small hunt at speed (nothing at idle), and each two-headed loop's slow mix.
		float Hunt = 1.f;
		if (bBedOn)
		{
			const DeadIronV3::Bed& Plan = BedNow();
			Wand.Step(Plan, SR, Dt, Rng);
			Hunt = bRunning ? float(Wand.Factor(Plan, SR)) : 1.f;
			for (int32 I = 0; I < NumLoops; ++I) Mix[I].Step(Plan, Dt, Rng);
		}
		for (int32 I = 0; I < NumLoops && I < Voices.Num(); ++I)
		{
			// (Her grain bank playing: the loops give way to it.)
			const float Want = Gran || bVoiced ? 0.f : Volume * Share * LoopSet[I].Gain * Alive * W[I] * (bRec ? float(Jit.Gain) : 1.f);
			UAudioComponent* B = I < HeadsB.Num() ? HeadsB[I].Get() : nullptr;
			Vol[I] = Toward(Vol[I], B ? Want * float(Mix[I].GainA()) : Want, Tau, Dt);
			const float WantRate = bRec ? float(DeadIronSim::LoopRate(*RecSet, RecK, size_t(I), SR, RateMin, RateMax) * Jit.Pitch)
										: FMath::Clamp(Rpm / LoopSet[I].Rpm, RateMin, RateMax);
			Rate[I] = Toward(Rate[I], WantRate, 0.03f, Dt);
			if (UAudioComponent* V = Voices[I])
			{
				KeepAlive(V, Vol[I]);
				V->SetVolumeMultiplier(FMath::Max(Vol[I] * ListenGain, 0.001f));
				V->SetPitchMultiplier(Rate[I] * Hunt);
				V->SetLowPassFilterFrequency(ListenTone > 0.f ? FMath::Min(Tone, ListenTone) : Tone);
			}
			if (B)
			{
				VolB[I] = Toward(VolB[I], Want * float(Mix[I].GainB()), Tau, Dt);
				KeepAlive(B, VolB[I]);
				B->SetVolumeMultiplier(FMath::Max(VolB[I] * ListenGain, 0.001f));
				B->SetPitchMultiplier(Rate[I] * Hunt);
				B->SetLowPassFilterFrequency(ListenTone > 0.f ? FMath::Min(Tone, ListenTone) : Tone);
			}
			if (UAudioComponent* Bd = I < Bodies.Num() ? Bodies[I].Get() : nullptr)
			{
				const float BodyVol = Vol[I] * (bRec ? float(RecK.Body) : BodyGain);
				KeepAlive(Bd, BodyVol);
				Bd->SetVolumeMultiplier(FMath::Max(BodyVol * ListenGain, 0.001f));
				Bd->SetPitchMultiplier(FMath::Max(Rate[I] * Hunt * BodyPitch, 0.2f));
			}
		}
		// (Engine plan) Her grain bank: one voice for all her revs, her real engine's cycles at the model's speed and
		// load (pulling or coasting), at the loops' level; her depth within the family (GrainPitch) and this start's own
		// difference with it.
		if (Gran)
		{
			GranVol = Toward(GranVol, bVoiced ? 0.f : Volume * Share * Alive * float(Jit.Gain), Tau, Dt);
			KeepAlive(Gran, GranVol);
			Gran->SetVolumeMultiplier(FMath::Max(GranVol * ListenGain, 0.001f));
			// Her revs onto the recording's: her idle its idle, her governed top its top, on a scale of ratios (the
			// recordings rarely reach a governor; beyond its top the bank would only stretch).
			float BankRpm = Rpm;
			if (GranIdle > 0.f && GranTop > GranIdle && IdleRpm > 0.f)
			{
				const float TopRpm = FMath::Max(RecMax, IdleRpm * 1.5f);
				const float U = FMath::Loge(FMath::Max(Rpm, 1.f) / IdleRpm) / FMath::Loge(TopRpm / IdleRpm);
				BankRpm = GranIdle * FMath::Pow(GranTop / GranIdle, FMath::Max(U, -0.5f));
			}
			Gran->SetFloatParameter(TEXT("Rpm"), BankRpm);
			Gran->SetFloatParameter(TEXT("Load"), bRunning ? FMath::Clamp(Rack, 0.f, 1.f) : 0.f);
			Gran->SetPitchMultiplier(float(RecK.GrainPitch * Jit.Pitch) * Hunt);
			Gran->SetLowPassFilterFrequency(ListenTone > 0.f ? FMath::Min(Tone, ListenTone) : Tone);
		}
		// Working hard: the roar that comes with the fuel; mostly noise, so its pitch follows the revs part of the way.
		// (Under her recorded engine, half as much: the recordings carry her working; this only adds the strain.)
		Vol[4] = Toward(Vol[4], bRunning && !bVoiced ? Volume * Roar * LoadGain * (bRec ? 0.5f : 1.f) * FMath::Pow(FMath::Clamp(Rack, 0.f, 1.f), LoadCurve) : 0.f, 0.08f, Dt);
		Rate[4] = Toward(Rate[4], FMath::Clamp(FMath::Pow(FMath::Max(Rpm, 1.f) / LoadRpm, LoadFollow), 0.6f, 1.6f), 0.05f, Dt);
		if (Load)
		{
			KeepAlive(Load, Vol[4]);
			Load->SetVolumeMultiplier(FMath::Max(Vol[4] * ListenGain, 0.001f));
			Load->SetPitchMultiplier(Rate[4]);
			Load->SetLowPassFilterFrequency(ListenTone > 0.f ? FMath::Min(Tone, ListenTone) : Tone);
		}
		// Knock and tap, behind her (the person: "tapping and knocking which sits 'behind' the engine noise"): their
		// own rate follows her revs at her depth, a little louder as she works up the revs, never as loud as her.
		if (bRec)
		{
			const float Up = FMath::Clamp((SR - float(RecSet->IdleRpm)) / FMath::Max(float(RecSet->TopRpm() - RecSet->IdleRpm), 1.f), 0.f, 1.2f);
			const float MechRate = FMath::Clamp(float(RecK.Pitch * Jit.Pitch) * SR / float(FMath::Max(RecSet->IdleRpm, 1.0)), 0.5f, 1.8f);
			const DeadIronSim::RecordedLayer* Lay[2] = {&Recorded().Knock, &Recorded().Tap};
			for (int32 I = 0; I < 2 && I < Mech.Num(); ++I)
			{
				const float Want = Volume * Alive * FMath::Pow(10.f, float(Lay[I]->Db) / 20.f) * (1.f + 0.6f * Up);
				MechVol[I] = Toward(MechVol[I], Want, 0.06f, Dt);
				if (UAudioComponent* V = Mech[I])
				{
					KeepAlive(V, MechVol[I]);
					V->SetVolumeMultiplier(FMath::Max(MechVol[I] * ListenGain, 0.001f));
					V->SetPitchMultiplier(MechRate);
				}
			}
		}
	}
	// The starter turns as fast as the model turns her (its own sound, either way).
	if (bRec)
	{
		// Her recorded starter: the loops baked either side of how fast the model turns her (a flat battery's 80 rpm is
		// the slowest, labouring one; a healthy 165 the brisk one), at her starter's note and this start's own.
		const float Speed = Rpm / float(Recorded().CrankRpm);
		std::vector<double> CW;
		DeadIronSim::CrankWeights(*RecSet, Speed, CW);
		for (int32 I = 0; I < Cranks.Num() && I < 5 && I < int32(CW.size()); ++I)
		{
			const float Want = bCranking && !bVoiced ? Volume * float(Jit.Gain * CW[I]) : 0.f;
			CrankVol[I] = Toward(CrankVol[I], Want, bCranking ? 0.015f : 0.05f, Dt);
			if (UAudioComponent* V = Cranks[I])
			{
				KeepAlive(V, CrankVol[I]);
				V->SetVolumeMultiplier(FMath::Max(CrankVol[I] * ListenGain, 0.001f));
				V->SetPitchMultiplier(float(DeadIronSim::CrankRate(RecSet->Cranks[I], Speed, RecK.CrankPitch * Jit.CrankPitch)));
			}
		}
	}
	else if (!Meta)
	{
		Vol[5] = Toward(Vol[5], bCranking && !bVoiced ? Volume * StarterGain : 0.f, bCranking ? 0.015f : 0.04f, Dt);
		Rate[5] = Toward(Rate[5], FMath::Clamp(Rpm / StarterRpm, StarterMin, StarterMax), 0.05f, Dt);
		if (Starter)
		{
			if (bCranking && !bVoiced && !Starter->IsPlaying()) Starter->Play(FMath::FRandRange(0.f, 0.5f));
			Starter->SetVolumeMultiplier(FMath::Max(Vol[5] * ListenGain, 0.001f));
			Starter->SetPitchMultiplier(Rate[5]);
			if (!bCranking && Vol[5] < 0.002f && Starter->IsPlaying()) Starter->Stop();
		}
	}
	if (bWasCranking && !bCranking && !bVoiceOnly) PlayShot(TEXT("Fix"), TEXT("starterOff"), DeadIronSim::EReach::Hand, StarterGain * 0.7f);
	bWasCranking = bCranking;
}

void UDIEngineAudio::PlayShot(const FString& Folder, const FString& Name, DeadIronSim::EReach Reach, float Volume, float Pitch, const FVector* At)
{
	USoundBase* S = SoundOf(*Folder, Name);
	if (!S) return;
	DISoundReach::PlayAt(this, S, At ? *At : GetComponentLocation(), Reach, Volume, Pitch);
}

void UDIEngineAudio::OnTruckEvents(int32 Events)
{
	// (A knock of too much starting spray: the recorded hit, low. The solenoid's click and clunk are Dead Iron's computed
	// ones now, TruckSound/DITruckSound; the gear clunks go with her gear lever, PlayGear.)
	// (V3 M5) The pilot shut off or stalled before Feed heard her die (a sudden stop): its run-down now.
	if (bBedOn && !bDown && (Events & (DeadIronSim::EvStall | DeadIronSim::EvStop))) PlayDown((Events & DeadIronSim::EvStall) != 0);
	if (Events & DeadIronSim::EvKnock)
		PlayShot(TEXT("Fix"), FString::Printf(TEXT("hit_A_%02d"), FMath::RandRange(0, 9)), DeadIronSim::EReach::Loud, 0.8f, 0.7f);
	// (Engine plan E4/E6, Shift.inl) The gear going in when her gearbox takes it (not when the lever moves: the change
	// takes its time), and a grind when it is pushed at with the clutch in or rushed without synchromesh.
	if (Events & DeadIronSim::EvGearIn) PlayGear(1.f);
	if (Events & DeadIronSim::EvCrunch) PlayGrind();
}

void UDIEngineAudio::PlayGrind()
{
	using namespace DIEngineAudioDetail;
	// The person's recorded grind where it is imported (Tools/sound/make_recorded_engines.py, gear_grind); until then a
	// gear clunk pitched down, twice, as teeth skipping.
	if (SoundOf(TEXT("Fix"), TEXT("gear_grind")))
	{
		PlayShot(TEXT("Fix"), TEXT("gear_grind"), DeadIronSim::EReach::Cab, GearClunk, FMath::FRandRange(0.92f, 1.08f));
		return;
	}
	for (int32 I = 0; I < 2; ++I)
		PlayShot(TEXT("Fix"), FString::Printf(TEXT("gear%d"), FMath::RandRange(1, 4)), DeadIronSim::EReach::Cab, GearClunk * 0.7f, FMath::FRandRange(0.6f, 0.75f));
}

void UDIEngineAudio::PlayDown(bool bStall)
{
	bDown = true;
	const DeadIronV3::Bed& Plan = BedNow();
	const std::string& Down = bStall && !Plan.Stall.empty() ? Plan.Stall : Plan.Stop;
	const float Pitch = bRecOn ? float(RecK.Pitch * Jit.Pitch) : 1.f;
	if (!Down.empty()) PlayShot(TEXT("Fix"), UTF8_TO_TCHAR(Down.c_str()), DeadIronSim::EReach::Engine, DIEngineAudioDetail::Volume, Pitch);
}

void UDIEngineAudio::PlayGear(float Mag)
{
	using namespace DIEngineAudioDetail;
	PlayShot(TEXT("Fix"), FString::Printf(TEXT("gear%d"), FMath::RandRange(1, 4)), DeadIronSim::EReach::Cab, GearClunk * Mag, FMath::FRandRange(0.9f, 1.1f));
}

void UDIEngineAudio::PlayPrime(const FVector& At, EDIBleedSeen Out)
{
	// The primer's lever, and, at an open screw, air hissing or fuel spitting: the soundscape's recordings
	// (Game/DISoundBank), or the workshop's pump strokes and a spray where they aren't there.
	if (DISoundBank::Play(this, TEXT("prime"), At, Out == EDIBleedSeen::Hard ? 0.7f : 1.f))
	{
		if (Out == EDIBleedSeen::Air) DISoundBank::Play(this, TEXT("spit_air"), At);
		else if (Out == EDIBleedSeen::Froth) DISoundBank::Play(this, TEXT("spit_froth"), At);
		else if (Out == EDIBleedSeen::Fuel) DISoundBank::Play(this, TEXT("spit_fuel"), At);
		return;
	}
	PlayShot(TEXT("Workshop"), FString::Printf(TEXT("pump_C_%02d"), FMath::RandRange(0, 9)), DeadIronSim::EReach::Hand, Out == EDIBleedSeen::Hard ? 0.35f : 0.55f, 1.5f, &At);
	if (Out == EDIBleedSeen::Air || Out == EDIBleedSeen::Froth)
		PlayShot(TEXT("Fix"), TEXT("spray_B"), DeadIronSim::EReach::Hand, Out == EDIBleedSeen::Air ? 0.35f : 0.25f, 1.8f, &At);
}
