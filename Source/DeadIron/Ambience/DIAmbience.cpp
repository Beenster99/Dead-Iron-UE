// The world's own sound, played, and the packaged game's sound check (DIAmbience.h, Docs/Sound.md).
#include "Ambience/DIAmbience.h"

#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIEngineAudio.h"
#include "Foliage/EstateTrees.h"
#include "Game/DISettings.h"
#include "Sound/SoundClass.h"
#include "GameFramework/PlayerController.h"
#include "ISubmixBufferListener.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Map/DIFoliage.h"
#include "Recovery/DIRecoverySound.h"
#include "Water/DIWaterSound.h"
#include "Containers/Ticker.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundSubmix.h"
#include "TruckSound/DITruckSound.h"
#include "Vehicle/DITruck.h"
#include "Weather/DIWeather.h"

namespace DIAmbienceDetail
{
// How loud Dead Iron's mixer levels come out here (its gains are into a master of about 0.25), as the
// water's and the recovery's sounds (Water/DIWaterSound.cpp).
constexpr float Loudness = 2.5f;
// Dead Iron's CONFIG.audio.ambience: wind.cab, cab.gain and cab.cut, birds.gain.
constexpr float CabWind = 0.5f, CabGain = 0.5f, CabCut = 1100.f, BirdGain = 0.09f;
// Under the shed's roof (not in Dead Iron, which has no sheds to stand in): the wind through the door.
constexpr float RoofGain = 0.55f, RoofCut = 2600.f;
constexpr float TreesWithin = 2500.f;   // cm: the trees that count as "round you"
constexpr float TreesFull = 40.f;       // trees within that for full cover
constexpr int32 NumBirdVoices = 3;

// One RBJ low pass for the voice's roof.
void LowPass(double* C, double Hz, double Rate)
{
	const double W0 = 2.0 * UE_DOUBLE_PI * FMath::Clamp(Hz, 10.0, Rate * 0.45) / Rate, Cs = FMath::Cos(W0), Al = FMath::Sin(W0) / (2.0 * 0.7071);
	const double A0 = 1.0 + Al;
	C[0] = (1.0 - Cs) / 2.0 / A0;
	C[1] = (1.0 - Cs) / A0;
	C[2] = C[0];
	C[3] = -2.0 * Cs / A0;
	C[4] = (1.0 - Al) / A0;
}
} // namespace DIAmbienceDetail
using namespace DIAmbienceDetail;

// ---------------------------------------------------------------- the world's voice

const DeadIronSim::FRecordedNature* DIRecordedNature()
{
	static const TUniquePtr<DeadIronSim::FRecordedNature> Loaded = []() {
		TUniquePtr<DeadIronSim::FRecordedNature> R = MakeUnique<DeadIronSim::FRecordedNature>();
		const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sounds/Nature"));
		std::string Why;
		if (DeadIronSim::LoadRecordedNature(TCHAR_TO_UTF8(*Dir), *R, &Why)) { UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] ambience: recorded outdoors read from %s"), *Dir); }
		else { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] ambience: the recorded outdoors are not all there (%s): %s"), *Dir, UTF8_TO_TCHAR(Why.c_str())); }
		bool bAnyBird = false;
		for (const auto& B : R->Birds) bAnyBird |= !B.empty();
		if (!R->AnyWind() && !R->AnyRain() && !bAnyBird) R.Reset();
		return R;
	}();
	return Loaded.Get();
}

UDIAmbienceVoice::UDIAmbienceVoice(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	SetSampleRate(Rate);
	NumChannels = 2;
	SoundGroup = SOUNDGROUP_Default;
	Duration = INDEFINITELY_LOOPING_DURATION;
	bLooping = true;
}

int32 UDIAmbienceVoice::OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples)
{
	const int32 FramesN = NumSamples / 2;
	OutAudio.SetNumUninitialized(FramesN * 2 * int32(sizeof(int16)));
	int16* Out = reinterpret_cast<int16*>(OutAudio.GetData());
	Buf.SetNumUninitialized(FramesN * 2);
	const int32 Under = Roof.load();
	if (!bRecordedSet)
	{
		bRecordedSet = true;
		WindV.SetRecorded(DIRecordedNature());
		RainV.SetRecorded(DIRecordedNature());
	}
	WindV.Set(Wind.load(), Cover.load(), Needles.load());
	WindV.Render(Buf.GetData(), FramesN);
	// The wind under a roof or in a cab: less of it and no top.
	const float WantGain = Under == 2 ? CabWind * CabGain : (Under == 1 ? RoofGain : 1.f);
	const float WantCut = Under == 2 ? CabCut : (Under == 1 ? RoofCut : 20000.f);
	Cut += (WantCut - Cut) * FMath::Min(1.f, float(FramesN) / (0.2f * Rate));
	double C[5];
	LowPass(C, Cut, Rate);
	const float GEase = 1.f - FMath::Exp(-1.f / (0.25f * Rate));
	for (int32 i = 0; i < FramesN; i++)
	{
		Gain += (WantGain - Gain) * GEase;
		for (int32 c = 0; c < 2; c++)
		{
			double* S = Lp[c];
			const double X = Buf[2 * i + c];
			const double Y = Cut > 19000.f ? X : C[0] * X + C[1] * S[0] + C[2] * S[1] - C[3] * S[2] - C[4] * S[3];
			S[1] = S[0];
			S[0] = X;
			S[3] = S[2];
			S[2] = Y;
			Buf[2 * i + c] = float(Y) * Gain;
		}
	}
	// The rain (its own roof: duller and louder on a cab's or the shed's).
	RainV.Set(Rain.load(), Under != 0);
	RainV.Render(Buf.GetData(), FramesN);
	double Sum = 0;
	for (int32 i = 0; i < FramesN * 2; i++)
	{
		const float V = FMath::Clamp(Buf[i] * Loudness, -1.f, 1.f);
		Sum += double(V) * V;
		Out[i] = int16(V * 32767.f);
	}
	Rms.store(FramesN ? float(FMath::Sqrt(Sum / (FramesN * 2))) : 0.f);
	Frames.fetch_add(FramesN);
	return FramesN * 2;
}

// ---------------------------------------------------------------- a bird

UDIBirdVoice::UDIBirdVoice(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	SetSampleRate(Rate);
	NumChannels = 1;
	SoundGroup = SOUNDGROUP_Default;
	Duration = INDEFINITELY_LOOPING_DURATION;
	bLooping = true;
}

void UDIBirdVoice::Call(DeadIronSim::EBird Kind, uint32 Seed, float Level)
{
	FScopeLock L(&Lock);
	bPending = true;
	PendingKind = Kind;
	PendingSeed = Seed;
	PendingLevel = Level;
	bBusy.store(true);
}

int32 UDIBirdVoice::OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples)
{
	{
		FScopeLock L(&Lock);
		if (bPending)
		{
			bPending = false;
			if (!bRecordedSet)
			{
				bRecordedSet = true;
				Song.SetRecorded(DIRecordedNature());
			}
			Song.Start(PendingKind, PendingSeed, PendingLevel);
		}
	}
	OutAudio.SetNumUninitialized(NumSamples * int32(sizeof(int16)));
	int16* Out = reinterpret_cast<int16*>(OutAudio.GetData());
	Buf.Init(0.f, NumSamples);
	const bool bOn = Song.Render(Buf.GetData(), NumSamples);
	for (int32 i = 0; i < NumSamples; i++) Out[i] = int16(FMath::Clamp(Buf[i], -1.f, 1.f) * 32767.f);
	if (!bOn)
	{
		FScopeLock L(&Lock);
		if (!bPending) bBusy.store(false);
	}
	return NumSamples;
}

// ---------------------------------------------------------------- the actor

ADIAmbience::ADIAmbience()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Dice.Seed = 0xB1D5u;
}

ADIAmbience* ADIAmbience::Get(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<ADIAmbience> It(W); It; ++It) return *It;
	return nullptr;
}

void ADIAmbience::BeginPlay()
{
	Super::BeginPlay();
	Dice.Seed = uint32(FPlatformTime::Cycles()) | 1u;
	// (Named for the settings: "DIWeather..." plays at the world's volume, Game/DISettings.cpp.)
	WorldVoice = NewObject<UDIAmbienceVoice>(this, MakeUniqueObjectName(this, UDIAmbienceVoice::StaticClass(), TEXT("DIWeatherAmbienceWind")));
	// (Its volume is the World setting's, set on its component every frame: Tick.)
	WorldVoice->SoundClassObject = FDISettings::OwnVolumeClass();
	WorldComp = UGameplayStatics::CreateSound2D(this, WorldVoice, 1.f, 1.f, 0.f, nullptr, false, false);   // sound-reach: 2D, the world round you
	if (WorldComp)
	{
		// Wind and rain are one voice for the whole world: never the one stolen when voices run short.
		WorldComp->bOverridePriority = true;
		WorldComp->Priority = 100.f;
		WorldComp->Play();
	}
	for (int32 I = 0; I < NumBirdVoices; ++I)
	{
		UDIBirdVoice* V = NewObject<UDIBirdVoice>(this, MakeUniqueObjectName(this, UDIBirdVoice::StaticClass(), TEXT("DIWeatherAmbienceBird")));
		V->SoundClassObject = FDISettings::OwnVolumeClass();
		UAudioComponent* C = UGameplayStatics::SpawnSoundAtLocation(this, V, GetActorLocation(), FRotator::ZeroRotator, 1.f, 1.f, 0.f, nullptr, nullptr, false);   // sound-reach: own, the voice falls with each bird's distance
		if (C)
		{
			// Placed, but its level by distance is set by hand (Dead Iron's inverse fall), as the burn's.
			C->bAllowSpatialization = true;
			C->bOverrideAttenuation = true;
			C->AttenuationOverrides.bSpatialize = true;
			C->AttenuationOverrides.bAttenuate = false;
			C->SetLowPassFilterEnabled(true);
		}
		BirdVoices.Add(V);
		BirdComps.Add(C);
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] ambience: wind, trees, rain and %d bird voices playing (%s)"), BirdVoices.Num(), WorldComp ? TEXT("world voice on") : TEXT("NO world voice"));
}

void ADIAmbience::EndPlay(const EEndPlayReason::Type Reason)
{
	if (WorldComp) WorldComp->Stop();
	for (UAudioComponent* C : BirdComps)
		if (C) C->Stop();
	Super::EndPlay(Reason);
}

void ADIAmbience::Look(const FVector& Ear)
{
	UWorld* W = GetWorld();
	APlayerController* PC = W->GetFirstPlayerController();
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	bInCab = Me && Me->IsA<ADITruck>();
	// A roof over you: anything solid within 12 m straight up.
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIAmbienceRoof), false);
	if (Me) Q.AddIgnoredActor(Me);
	bRoofed = W->LineTraceSingleByChannel(Hit, Ear + FVector(0, 0, 20), Ear + FVector(0, 0, 1200), ECC_Visibility, Q);
	// The trees round you (once a second): the solid trees within 25 m, from the trees' own chunk grid
	// (Sim/Foliage/EstateTrees, as the job director counts them). Not the tree meshes' instances: asking
	// those looks at every one of the map's two million trees, 12 ms once a second (15 Dec, the ford).
	const double Now = W->GetTimeSeconds();
	if (Now < NextTrees) return;
	NextTrees = Now + 1.0;
	int32 Trees = 0;
	for (TActorIterator<ADIFoliage> It(W); It; ++It)
	{
		if (!It->bIsTrees) continue;   // (the rocks are drawn the same way: no birdsong from boulders)
		const DeadIronSim::FEstateTrees* T = It->Trees();
		if (!T) continue;
		// (A tree at the map's (x, z) m stands at (x, z) * 100 cm in the actor's frame: Map/DIFoliage.)
		const FVector L = It->GetActorTransform().InverseTransformPosition(Ear);
		NearTrees.clear();
		T->AnchorsNear(L.X / 100.0, L.Y / 100.0, TreesWithin / 100.0, NearTrees);
		Trees = FMath::Max(Trees, int32(NearTrees.size()));
	}
	LastEnv.Cover = FMath::Clamp(Trees / TreesFull, 0.f, 1.f);
	LastEnv.Biome = LastEnv.Cover < 0.2 ? "moor" : "forest";
}

void ADIAmbience::CallNow(DeadIronSim::EBird Kind)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC) return;
	FVector Ear, Front, Right;
	PC->GetAudioListenerPosition(Ear, Front, Right);
	int32 Free = INDEX_NONE;
	for (int32 I = 0; I < BirdVoices.Num(); ++I)
		if (BirdVoices[I] && BirdComps[I] && !BirdVoices[I]->Busy())
		{
			Free = I;
			break;
		}
	if (Free == INDEX_NONE) return;   // (three singing at once is plenty)
	double Near, Far, High;
	DeadIronSim::FBirdSong::PerchFor(Kind, Near, Far, High);
	const double D = Near + (Far - Near) * FMath::Pow(Dice.Rnd(), 0.7);
	const double A = Dice.Rnd() * 2.0 * UE_DOUBLE_PI;
	const FVector At = Ear + FVector(FMath::Cos(A) * D * 100.0, FMath::Sin(A) * D * 100.0, High * (0.5 + Dice.Rnd()) * 100.0);
	UAudioComponent* C = BirdComps[Free];
	C->SetWorldLocation(At);
	// Dead Iron's panner (inverse, 10 m, rolloff 0.8) and the air taking the top off with distance; a cab's or a roof's too.
	const float Fall = float(10.0 / (10.0 + 0.8 * FMath::Max(0.0, D - 10.0)));
	const float Shut = bInCab ? CabGain : (bRoofed ? RoofGain : 1.f);
	C->SetVolumeMultiplier(FMath::Max(0.001f, Fall * Shut * FDISettings::Get().VolumeFor(FDISettings::SoundWorld)));
	C->SetLowPassFilterFrequency(FMath::Min(float(14000.0 / (1.0 + D / 120.0)), bInCab ? CabCut : (bRoofed ? RoofCut : 20000.f)));
	BirdVoices[Free]->Call(Kind, uint32(Dice.Rnd() * 4294967295.0) | 1u, BirdGain * Loudness);
	++CallCount;
	UE_LOG(LogDeadIron, Verbose, TEXT("[DeadIron] ambience: a %s %.0f m off"), UTF8_TO_TCHAR(DeadIronSim::BirdName(Kind)), D);
}

void ADIAmbience::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!PC || !WorldVoice) return;
	// The World slider (Settings, Sound): the wind, trees and rain at its volume, heard at once.
	if (WorldComp) WorldComp->SetVolumeMultiplier(FMath::Max(0.0005f, FDISettings::Get().VolumeFor(FDISettings::SoundWorld)));
	FVector Ear, Front, Right;
	PC->GetAudioListenerPosition(Ear, Front, Right);
	SetActorLocation(Ear);
	const double Now = W->GetTimeSeconds();
	if (Now >= NextLook)
	{
		NextLook = Now + 0.25;
		Look(Ear);
	}
	if (const ADIWeather* Wx = ADIWeather::Get(this))
	{
		const DeadIronSim::FWeatherNow Wn = Wx->GetNow();
		// ([L4] the rain and cloud over the listener, from the weather field: a shower you are under, not the spell)
		LastEnv.Rain = Wx->Rain01Here();
		LastEnv.Cloud = FMath::Max(Wx->GetSkyWeather().LowCloud, Wx->GetSkyWeather().MidCloud);
		LastEnv.Fog = Wn.Fog;
		LastEnv.Hour = Wx->ClockHour();
		LastEnv.Daylight = Wx->GetDayLight();
	}
	LastWind = float(DeadIronSim::WindLevel(LastEnv));
	WorldVoice->SetWorld(LastWind, float(LastEnv.Cover), 0.5f, float(LastEnv.Rain), bRoofed, bInCab);

	// Birds, and at night an owl: calls at their rate, each from somewhere round you.
	const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.25f);
	LastBirds = float(DeadIronSim::BirdRate(LastEnv));
	const float Owl = float(DeadIronSim::OwlRate(LastEnv));
	NextBird -= Dt;
	NextOwl -= Dt;
	if (NextBird <= 0.f)
	{
		NextBird = LastBirds > 0.01f ? float(DeadIronSim::NextCallIn(LastBirds, Dice.Rnd(), 1.5)) : 5.f;
		if (LastBirds > 0.01f) CallNow(DeadIronSim::PickBird(LastEnv, Dice.Rnd()));
	}
	if (NextOwl <= 0.f)
	{
		NextOwl = Owl > 0.01f ? float(DeadIronSim::NextCallIn(Owl, Dice.Rnd(), 6.0)) : 8.f;
		if (Owl > 0.01f) CallNow(DeadIronSim::EBird::Owl);
	}
	if (Now >= NextLog)
	{
		NextLog = Now + 60.0;
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] ambience: wind %.2f, trees %.2f (%s), rain %.2f, %s, birds %.1f a minute, owl %.1f, %d calls so far, out rms %.4f"),
			LastWind, LastEnv.Cover, UTF8_TO_TCHAR(LastEnv.Biome.c_str()), LastEnv.Rain, bInCab ? TEXT("in a cab") : (bRoofed ? TEXT("under a roof") : TEXT("in the open")),
			LastBirds, Owl, CallCount, WorldVoice->LastRms());
	}
}

// ---------------------------------------------------------------- the sound check

// What the game sends to the speakers: the main submix's loudness, summed on the audio thread.
class FDISubmixMeter : public ISubmixBufferListener
{
public:
	virtual void OnNewSubmixBuffer(const USoundSubmix* OwningSubmix, float* AudioData, int32 NumSamples, int32 NumChannels, const int32 SampleRate, double AudioClock) override
	{
		double S = 0;
		float P = 0;
		for (int32 i = 0; i < NumSamples; i++)
		{
			S += double(AudioData[i]) * AudioData[i];
			P = FMath::Max(P, FMath::Abs(AudioData[i]));
		}
		FScopeLock L(&Lock);
		Sum += S;
		Count += NumSamples;
		Peak = FMath::Max(Peak, P);
		++Buffers;
	}
	void Read(double& OutRms, float& OutPeak, int64& OutBuffers)
	{
		FScopeLock L(&Lock);
		OutRms = Count ? FMath::Sqrt(Sum / double(Count)) : 0.0;
		OutPeak = Peak;
		OutBuffers = Buffers;
	}

private:
	FCriticalSection Lock;
	double Sum = 0;
	int64 Count = 0, Buffers = 0;
	float Peak = 0;
};

namespace DISoundCheckRun
{
// One check a run of the game: its clock (real seconds, not the world's: a paused or slowed world still ends it),
// where it has got to, and whether it has given its verdict.
double StartedAt = -1.0;
float Wait = 12.f;
FString At = TEXT("not started");
bool bVerdict = false;
FTSTicker::FDelegateHandle Watch;

double Elapsed() { return StartedAt < 0.0 ? 0.0 : FPlatformTime::Seconds() - StartedAt; }

// If no level gives the verdict in time (none ticking, paused, or gone), say so and where it stopped, and quit.
bool Watchdog(float)
{
	if (bVerdict) return false;
	if (Elapsed() < Wait + 30.0) return true;
	bVerdict = true;
	const UWorld* W = nullptr;
	if (GEngine)
		for (const FWorldContext& C : GEngine->GetWorldContexts())
			if (C.World() && C.World()->IsGameWorld()) W = C.World();
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED sound:%s: no verdict after %.0f s: the check stopped at \"%s\" (level %s, %s)"),
		W ? *FPackageName::GetShortName(W->GetPackage()->GetName()) : TEXT("none"), Elapsed(), *At, W ? *W->GetMapName() : TEXT("none"),
		W ? (W->IsPaused() ? TEXT("paused") : TEXT("running")) : TEXT("no game level"));
	FPlatformMisc::RequestExit(false);
	return false;
}
} // namespace DISoundCheckRun

void ADISoundCheck::Stage(const TCHAR* What)
{
	DISoundCheckRun::At = What;
	UE_LOG(LogDeadIron, Display, TEXT("sound: %s (%.1f s)"), What, DISoundCheckRun::Elapsed());
}

ADISoundCheck::ADISoundCheck()
{
	PrimaryActorTick.bCanEverTick = true;
	// (Its clock runs on while a menu or the help has the world paused.)
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
}

bool ADISoundCheck::IsAsked()
{
	return FParse::Param(FCommandLine::Get(), TEXT("DISoundCheck")) || FCString::Strifind(FCommandLine::Get(), TEXT("-DISoundCheck=")) != nullptr;
}

const TArray<FString>& ADISoundCheck::Required()
{
	static TArray<FString> R;
	if (R.Num()) return R;
	// The engine (Fix/DIEngineAudio.cpp): her loops, the starter, the gear lever, a knock, the primer.
	for (const TCHAR* N : {TEXT("idle"), TEXT("low"), TEXT("mid"), TEXT("high"), TEXT("load"), TEXT("starter"), TEXT("petrol_idle"), TEXT("petrol_mid"), TEXT("petrol_high"), TEXT("starterOff"), TEXT("gear1"), TEXT("gear2"),
			 TEXT("gear3"), TEXT("gear4"), TEXT("spray_B")})
		R.Add(FString::Printf(TEXT("Fix/%s"), N));
	for (int32 I = 0; I <= 9; ++I) R.Add(FString::Printf(TEXT("Fix/hit_A_%02d"), I));
	// (11 Dec 2026) Every truck's engine from the person's own recordings (Data/Sounds/Engines/engines.json): every set's
	// loops, cranks, catches, stop and stall, and the knock and tap behind them.
	{
		const DeadIronSim::RecordedEngines& Rec = UDIEngineAudio::Recorded();
		for (const auto& Pair : Rec.Sets)
		{
			const DeadIronSim::RecordedSet& S = Pair.second;
			for (const DeadIronV3::BedLoop& L : S.Bed.Loops) R.Add(FString(TEXT("Fix/")) + UTF8_TO_TCHAR(L.Name.c_str()));
			for (const DeadIronSim::RecordedCrank& C : S.Cranks) R.Add(FString(TEXT("Fix/")) + UTF8_TO_TCHAR(C.Name.c_str()));
			for (const DeadIronSim::RecordedCatch& C : S.Catches) R.Add(FString(TEXT("Fix/")) + UTF8_TO_TCHAR(C.Name.c_str()));
			for (const std::string* N : {&S.Bed.Stop, &S.Bed.Stall})
				if (!N->empty()) R.Add(FString(TEXT("Fix/")) + UTF8_TO_TCHAR(N->c_str()));
		}
		for (const DeadIronSim::RecordedLayer* L : {&Rec.Knock, &Rec.Tap})
			if (!L->Name.empty()) R.Add(FString(TEXT("Fix/")) + UTF8_TO_TCHAR(L->Name.c_str()));
	}
	// The workshop's tools (Workshop/DIWorkshopHands.cpp) and the solenoid's click and the lift pump.
	for (const TCHAR* N : {TEXT("blast_0"), TEXT("blast_on_0"), TEXT("blast_off_0"), TEXT("spray_gun_0"), TEXT("drop_C"), TEXT("torque_beep_0"), TEXT("telephone_ring_0")}) R.Add(FString::Printf(TEXT("Workshop/%s"), N));
	for (int32 I = 0; I <= 9; ++I) R.Add(FString::Printf(TEXT("Workshop/ratchet_A_%02d"), I));
	for (int32 I = 0; I <= 9; ++I) R.Add(FString::Printf(TEXT("Workshop/pump_C_%02d"), I));
	for (int32 I = 0; I <= 7; ++I) R.Add(FString::Printf(TEXT("Workshop/clink_A_%02d"), I));
	for (int32 I = 0; I <= 4; ++I) R.Add(FString::Printf(TEXT("Workshop/hit_D_%02d"), I));
	for (int32 I = 0; I <= 3; ++I) R.Add(FString::Printf(TEXT("Workshop/metal_drop_%d"), I));
	// The soundscape's recordings (Game/DISoundBank): every take of every sound in Data/Sounds/Workshop/soundscape.json.
	for (const TCHAR* N : {TEXT("lever"), TEXT("winch_slip"), TEXT("crunch"), TEXT("hook"), TEXT("crack"), TEXT("dig"), TEXT("clink"), TEXT("squeal"), TEXT("tink"),
			 TEXT("squirt"), TEXT("wheeze"), TEXT("probe"), TEXT("scrub"), TEXT("spray"), TEXT("prime"), TEXT("take"), TEXT("spit_air"), TEXT("spit_froth"),
			 TEXT("spit_fuel"), TEXT("drop"), TEXT("jack_stroke"), TEXT("jack_creak"), TEXT("jack_lower"), TEXT("heavy_clunk")})
		for (int32 I = 0; I <= 2; ++I) R.Add(FString::Printf(TEXT("Workshop/sc_%s_%d"), N, I));
	for (int32 I = 0; I <= 17; ++I) R.Add(FString::Printf(TEXT("Workshop/sc_ratchet_%d"), I));
	// A cab's switches (Vehicle/DITruck PressCabControl), its doors, bonnet and boot (Workshop/DITeardownComponent
	// MulticastSwung): the 0.13.0 playtest heard none of them on the Scout.
	for (int32 I = 0; I <= 2; ++I) R.Add(FString::Printf(TEXT("Workshop/sc_switch_%d"), I));
	// (10 Dec 2026) a roller door's thumps and the ping's call tone, recorded (Upgrades/DIRollerDoor, Ping/DIPing).
	for (int32 I = 0; I <= 2; ++I) R.Add(FString::Printf(TEXT("Workshop/sc_door_thump_%d"), I));
	R.Add(TEXT("Workshop/sc_ping_0"));
	// Every door's creak and slam (Sim/Workshop/DoorSounds.h, 15 Dec 2026).
	for (const TCHAR* What : {TEXT("creak"), TEXT("slam")})
		for (const TCHAR* Voice : {TEXT("cab"), TEXT("locker"), TEXT("tail"), TEXT("bonnet")})
			for (int32 I = 0; I < 6; ++I) R.Add(FString::Printf(TEXT("Workshop/door_%s_%s_%d"), What, Voice, I));
	return R;
}

void ADISoundCheck::BeginPlay()
{
	Super::BeginPlay();
	// A packaged game is silent while its window is not in front (Unreal's UnfocusedVolumeMultiplier, 0 by default):
	// the release runs this check hands off, often with another window in front, which read as "nothing reached the
	// speakers" (0.4.0, build 7). The check hears the game as if it were in front.
	bFocusedAtStart = FApp::HasFocus();
	FApp::SetUnfocusedVolumeMultiplier(1.0f);
	SetTickableWhenPaused(true);
	if (DISoundCheckRun::StartedAt < 0.0)
	{
		DISoundCheckRun::StartedAt = FPlatformTime::Seconds();
		DISoundCheckRun::Wait = WaitSeconds;
		DISoundCheckRun::Watch = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&DISoundCheckRun::Watchdog), 1.0f);
	}
	FAudioDeviceHandle Dev = GetWorld()->GetAudioDevice();
	if (Dev.IsValid())
	{
		Meter = MakeShared<FDISubmixMeter, ESPMode::ThreadSafe>();
		Dev->RegisterSubmixBufferListener(Meter.ToSharedRef(), Dev->GetMainSubmixObject());
	}
	Stage(*FString::Printf(TEXT("listening on %s, %s"), *GetWorld()->GetMapName(), Dev.IsValid() ? TEXT("an audio device open") : TEXT("no audio device")));
}

void ADISoundCheck::EndPlay(const EEndPlayReason::Type Reason)
{
	if (!DISoundCheckRun::bVerdict) Stage(*FString::Printf(TEXT("its level %s ended before the verdict (a level loaded after it carries the check on)"), GetWorld() ? *GetWorld()->GetMapName() : TEXT("?")));
	FAudioDeviceHandle Dev = GetWorld() ? GetWorld()->GetAudioDevice() : FAudioDeviceHandle();
	if (Dev.IsValid() && Meter.IsValid()) Dev->UnregisterSubmixBufferListener(Meter.ToSharedRef(), Dev->GetMainSubmixObject());
	Super::EndPlay(Reason);
}

void ADISoundCheck::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (DISoundCheckRun::bVerdict) return;
	Age = DISoundCheckRun::Elapsed();
	if (!bPlayed && Age >= 3.0)
	{
		Stage(TEXT("playing the idle loop, a clink, a bird and a truck's engine bay"));
		// A moment of the recorded sounds and a bird, whatever the hour and the weather.
		bPlayed = true;
		if (USoundBase* Idle = UDIEngineAudio::SoundOf(TEXT("Fix"), TEXT("idle")))
			if (UAudioComponent* C = UGameplayStatics::SpawnSound2D(this, Idle, 0.6f)) C->FadeOut(2.5f, 0.f);   // sound-reach: 2D, the sound check
		if (USoundBase* Clink = UDIEngineAudio::SoundOf(TEXT("Workshop"), TEXT("clink_A_00"))) UGameplayStatics::PlaySound2D(this, Clink, 0.8f);   // sound-reach: 2D, the sound check
		if (ADIAmbience* Amb = ADIAmbience::Get(this)) Amb->CallNow(DeadIronSim::EBird::Blackbird);
		// And a truck's engine-bay voice at idle (her recorded layers and fault hints; no computed pipes since 10 Dec 2026).
		Pipes = NewObject<UDITruckEngineVoice>(this, TEXT("DIEngineAudioPipesCheck"));
		Pipes->Setup(6, 2800.0, TEXT("ranger"), 7u);
		DeadIronSim::FLayerFeed Idle;
		Idle.Rpm = 560.0;
		Idle.Fuel = 0.15;
		Idle.bRunning = true;
		Idle.Temp = 80.0;
		Pipes->Feed(560.f, 0.15f, 0.f, 1.f, Idle, 0.016f);
		if (UAudioComponent* C = UGameplayStatics::SpawnSound2D(this, Pipes, 0.6f)) C->FadeOut(2.5f, 0.f);   // sound-reach: 2D, the sound check
	}
	// The engine beside the listener: off till 4.5 s, cranking till 6 s, then idling; read at 9 s.
	if (bPlayed)
	{
		if (!EngineCheck)
		{
			EngineCheck = NewObject<UDIEngineAudio>(this, TEXT("DIEngineAudioCheck"));
			SetRootComponent(EngineCheck);
			EngineCheck->RegisterComponent();
			// (11 Dec 2026) A Ranger's engine from the person's own recordings: its crank, catch and idle loops.
			EngineCheck->SetRecorded(TEXT("ranger"), 2700.f);
		}
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			FVector Ear, Front, Right;
			PC->GetAudioListenerPosition(Ear, Front, Right);
			SetActorLocation(Ear + Front * 300.0);
		}
		const float Dt = FMath::Max(DeltaSeconds, 0.001f);
		if (bEngineRead) EngineCheck->Feed(0.f, 0.f, false, false, 0.f, 80.f, 560.f, Dt);
		else if (Age < 4.5) EngineCheck->Feed(0.f, 0.f, false, false, 0.f, 20.f, 560.f, Dt);
		else if (Age < 6.0) EngineCheck->Feed(150.f, 0.3f, true, false, 0.f, 20.f, 560.f, Dt);
		else EngineCheck->Feed(600.f, 0.15f, false, true, 0.f, 40.f, 560.f, Dt);
		if (!bEngineRead && Age >= 9.0)
		{
			bEngineRead = true;
			EngineWanted = EngineCheck->LoopsWanted();
			EngineSounding = EngineCheck->LoopsSounding();
			Stage(*FString::Printf(TEXT("engine idling: %d of %d loops sounding"), EngineSounding, EngineWanted));
		}
	}
	if (bPlayed && LayeredAt == -1.0 && Age >= 4.0) PlayLayered();
	if (LayeredAt >= 0.0) WatchLayered();
	if (!bDone && Age >= WaitSeconds)
	{
		bDone = true;
		Stage(TEXT("deciding"));
		DISoundCheckRun::bVerdict = true;
		Run();
		UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
	}
}

void ADISoundCheck::PlayLayered()
{
	LayeredAt = Age;
	// (14 Dec 2026: with every engine family's sets the list passed the 256 voices the game has, so more were asked
	// at once than any scene could ever play: the engine sets are never all heard together. At most 160 are layered,
	// spread evenly through the list, which leaves the weather and the trucks running here their voices; every one is
	// still checked as packaged in Run.)
	const TArray<FString>& All = Required();
	constexpr int32 MostLayered = 160;
	const int32 Step = FMath::Max(1, FMath::DivideAndRoundUp(All.Num(), MostLayered));
	Stage(*FString::Printf(TEXT("playing %d of the %d recorded sounds at once"), FMath::DivideAndRoundUp(All.Num(), Step), All.Num()));
	for (int32 Ix = 0; Ix < All.Num(); Ix += Step)
	{
		const FString& R = All[Ix];
		FString Folder, Name;
		R.Split(TEXT("/"), &Folder, &Name);
		USoundBase* S = UDIEngineAudio::SoundOf(*Folder, Name);
		if (!S) continue;   // (counted as missing in Run)
		FDISoundCheckLayer L;
		L.Name = R;
		L.Start = Age;
		L.Len = S->GetDuration();
		// (Kept after it ends, to read when it did.)
		UAudioComponent* C = UGameplayStatics::SpawnSound2D(this, S, 0.2f, 1.f, 0.f, nullptr, false, false);   // sound-reach: 2D, the sound check
		L.bLost = C == nullptr;
		Layered.Add(C);
		LayerRuns.Add(L);
	}
}

void ADISoundCheck::WatchLayered()
{
	const bool bClose = Age >= LayeredAt + 5.0;
	for (int32 I = 0; I < LayerRuns.Num(); ++I)
	{
		FDISoundCheckLayer& L = LayerRuns[I];
		UAudioComponent* C = Layered[I];
		if (!C || L.End >= 0.0) continue;
		if (Age < LayeredAt + 0.2) continue;   // (give the mixer a moment to start them)
		if (!C->IsPlaying()) L.End = Age;
		else if (C->IsVirtualized()) L.bLost = true;
		if (bClose && C->IsPlaying()) C->Stop();
	}
	if (bClose)
	{
		for (int32 I = 0; I < LayerRuns.Num(); ++I)
			if (LayerRuns[I].End < 0.0) LayerRuns[I].End = LayeredAt + 5.0;
		LayeredAt = -2.0;   // (watched; Run reads LayerRuns)
	}
}

void ADISoundCheck::Run()
{
	UWorld* World = GetWorld();
	const FString Map = FPackageName::GetShortName(World->GetPackage()->GetName()).Replace(TEXT("UEDPIE_0_"), TEXT(""));
	TArray<FString> Bad;
	FAudioDeviceHandle Dev = World->GetAudioDevice();
	if (!Dev.IsValid()) Bad.Add(TEXT("no audio device (started with -nosound, or no sound card)"));
	// Enough voices for every truck, the weather and the tools at once (Config/DefaultEngine.ini AudioMaxChannels):
	// at Unreal's 32, new sounds stole old ones and the rain stopped while a truck creaked (build 31).
	const int32 MaxVoices = Dev.IsValid() ? Dev->GetMaxChannels() : 0;
	if (Dev.IsValid() && MaxVoices < MinVoices) Bad.Add(FString::Printf(TEXT("only %d voices (sounds cut each other off; want %d)"), MaxVoices, MinVoices));
	int32 Loaded = 0;
	TArray<FString> Missing;
	for (const FString& R : Required())
	{
		FString Folder, Name;
		R.Split(TEXT("/"), &Folder, &Name);
		if (UDIEngineAudio::SoundOf(*Folder, Name)) ++Loaded;
		else Missing.Add(R);
	}
	if (Missing.Num())
	{
		TArray<FString> First(Missing.GetData(), FMath::Min(Missing.Num(), 10));
		Bad.Add(FString::Printf(TEXT("%d of %d recorded sounds not in the package (%s%s)"), Missing.Num(), Required().Num(), *FString::Join(First, TEXT(", ")),
			Missing.Num() > First.Num() ? TEXT(", ...") : TEXT("")));
	}
	const ADIAmbience* Amb = ADIAmbience::Get(this);
	const UDIAmbienceVoice* V = Amb ? Amb->Voice() : nullptr;
	if (!Amb) Bad.Add(TEXT("no ambience in the level"));
	else if (!V || V->FramesMade() <= 0) Bad.Add(TEXT("the wind and rain voice made nothing (the procedural sound never ran)"));
	// The truck's own sounds: the recorded creaks and hits read from Data/Sounds/DeadIron, her computed pipes rendering,
	// and every truck in the level making her two voices.
	int32 PieceCount = 0;
	if (const DeadIronSim::FChassisPieces* Pc = UDITruckSound::Pieces())
		for (const DeadIronSim::FPieceSet& Set : Pc->Sets) PieceCount += int32(Set.N.size());
	if (PieceCount == 0) Bad.Add(TEXT("the recorded creaks and hits (Data/Sounds/DeadIron/Chassis) were not read"));
	// And the soundscape's engine fault hints (Data/Sounds/Faults): every one read.
	{
		const DeadIronSim::FFaultGrains* G = UDITruckSound::FaultGrains();
		if (!G || G->Nail.empty() || G->Tick.empty() || G->Pop.empty() || G->Spit.empty() || G->Burble.empty())
			Bad.Add(TEXT("the recorded engine fault hints (Data/Sounds/Faults) were not all read"));
		const DeadIronSim::FRecordedLayers* L = UDITruckSound::RecordedLayers();
		if (!L || L->GearWhine.empty() || L->BrakeSqueal.empty() || L->Horn.empty() || L->Rumble.empty() || L->GearWhineFault.empty() || L->AxleWhine.empty() ||
			L->Release.empty() || L->Grind.empty() || L->OilRun.empty() || L->Trickle.empty() || L->Pour.empty() || L->Fan.empty() || L->Rattle.empty() ||
			L->Spurt.empty() || L->Click.empty() || L->Clunk.empty() || L->Stall.empty() || L->Tick.empty())
			Bad.Add(TEXT("the soundscape's recorded truck layers (Data/Sounds/Truck) were not all read"));
		const DeadIronSim::FRecordedNature* N = DIRecordedNature();
		bool bBirds = N != nullptr;
		if (N)
			for (const auto& B : N->Birds) bBirds &= !B.empty();
		if (!N || !N->AnyWind() || !N->AnyRain() || N->Leaves.empty() || N->Needles.empty() || !bBirds)
			Bad.Add(TEXT("the soundscape's recorded outdoors (Data/Sounds/Nature) were not all read"));
		const DeadIronSim::FRecordedGround* Gr = UDITruckSound::RecordedGround();
		if (!Gr || Gr->Gravel.empty() || Gr->Earth.empty() || Gr->Grass.empty() || Gr->Mud.empty() || Gr->Lugs.empty() || Gr->Rumble.empty() ||
			Gr->Howl.empty() || Gr->Air.empty() || Gr->Scrape.empty() || Gr->Stones.empty() || Gr->Thud.empty() || Gr->Clank.empty())
			Bad.Add(TEXT("the soundscape's recorded ground (Data/Sounds/Ground) was not all read"));
		const DeadIronSim::FRecordedWater* Wa = UDIWaterVoice::Recorded();
		if (!Wa || !Wa->AnyBurn() || Wa->Wash.empty() || Wa->Plunges.empty())
			Bad.Add(TEXT("the soundscape's recorded water (Data/Sounds/Water) was not all read"));
		if (!UDIRecoverySound::MotorRecording()) Bad.Add(TEXT("the recorded winch motor (Data/Sounds/Recovery) was not read"));
	}
	const int64 PipesFrames = Pipes ? Pipes->FramesMade() : 0;
	if (PipesFrames <= 0) Bad.Add(TEXT("a truck's engine-bay voice made nothing"));
	// Her recorded engine once she fires (0.15.0: the starter and then silence).
	if (!bEngineRead) Bad.Add(TEXT("the recorded engine was never run"));
	else if (EngineWanted == 0) Bad.Add(TEXT("the recorded engine idled with no loop wanted (its loops not imported?)"));
	else if (EngineSounding < EngineWanted) Bad.Add(FString::Printf(TEXT("the recorded engine idled with only %d of its %d loops sounding"), EngineSounding, EngineWanted));
	// Every recorded sound layered at once: each must play its length (or the 5 s watched) without being dropped.
	TArray<FString> Cut;
	for (const FDISoundCheckLayer& L : LayerRuns)
	{
		// (Played for less than most of its length, or of the 5 s watched: cut off.)
		const double Want = 0.8 * FMath::Min(double(L.Len), 5.0) - 0.1;
		if (L.bLost || L.End - L.Start < Want) Cut.Add(FString::Printf(TEXT("%s %.1f/%.1f s%s"), *L.Name, FMath::Max(L.End - L.Start, 0.0), FMath::Min(L.Len, 5.f), L.bLost ? TEXT(" dropped") : TEXT("")));
	}
	if (LayerRuns.Num() == 0) Bad.Add(TEXT("the recorded sounds were never played layered"));
	else if (LayeredAt != -2.0) Bad.Add(TEXT("the layered sounds were not watched to the end"));
	else if (Cut.Num())
	{
		TArray<FString> First(Cut.GetData(), FMath::Min(Cut.Num(), 12));
		Bad.Add(FString::Printf(TEXT("%d of %d sounds layered at once were cut off or dropped (%s%s)"), Cut.Num(), LayerRuns.Num(), *FString::Join(First, TEXT(", ")), Cut.Num() > First.Num() ? TEXT(", ...") : TEXT("")));
	}
	// (Only trucks within earshot: Unreal makes no sound beyond its falloff, so a far truck's voices never run.)
	FVector Ear = FVector::ZeroVector, Front, Right;
	bool bEar = false;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		PC->GetAudioListenerPosition(Ear, Front, Right);
		bEar = true;
	}
	int32 Trucks = 0, TrucksHeard = 0, TrucksFar = 0;
	for (TActorIterator<ADITruck> It(World); It; ++It)
	{
		if (bEar && FVector::Dist(It->GetActorLocation(), Ear) > EarshotCm)
		{
			++TrucksFar;
			continue;
		}
		// (A truck whose sound is built: every drawn truck with her engine's numbers, Fix/DIFixComponent.)
		const UDITruckSound* TS = It->FindComponentByClass<UDITruckSound>();
		if (!TS || !TS->EngineVoice()) continue;
		++Trucks;
		if (TS->EngineVoice()->FramesMade() > 0 && TS->GroundVoice() && TS->GroundVoice()->FramesMade() > 0) ++TrucksHeard;
	}
	if (TrucksHeard < Trucks) Bad.Add(FString::Printf(TEXT("%d of %d trucks made none of their own sounds"), Trucks - TrucksHeard, Trucks));
	double Rms = 0;
	float Peak = 0;
	int64 Buffers = 0;
	if (Meter.IsValid()) Meter->Read(Rms, Peak, Buffers);
	if (Dev.IsValid() && Buffers == 0) Bad.Add(TEXT("the main submix never ran (no audio rendered)"));
	else if (Dev.IsValid() && Rms < 1e-4) Bad.Add(FString::Printf(TEXT("nothing reached the speakers (output rms %.6f, peak %.4f)"), Rms, Peak));
	const FDISettings& S = FDISettings::Get();
	const FString Volumes = FString::Printf(TEXT("volumes master %.2f engines %.2f effects %.2f world %.2f"), S.Master, S.Engine, S.Sfx, S.Ambience);
	if (S.Master <= 0.f) { UE_LOG(LogDeadIron, Warning, TEXT("sound: the player's master volume is 0 (Settings, Sound)")); }
	const FString Detail = FString::Printf(TEXT("output rms %.4f peak %.3f over %lld buffers, %d/%d recorded sounds, world voice %lld frames (wind %.2f, rain %.2f), %d bird calls, %d creak and hit pieces, pipes %lld frames, engine %d/%d loops, %d sounds layered, %d/%d trucks in earshot heard (%d further off), window %s, %d voices; %s"),
		Rms, Peak, Buffers, Loaded, Required().Num(), V ? V->FramesMade() : 0ll, Amb ? Amb->WindNow() : 0.f, Amb ? float(Amb->Env().Rain) : 0.f, Amb ? Amb->Calls() : 0, PieceCount, PipesFrames, EngineSounding, EngineWanted, LayerRuns.Num(), TrucksHeard, Trucks, TrucksFar, bFocusedAtStart ? TEXT("in front") : TEXT("behind another (heard anyway)"), MaxVoices, *Volumes);
	// (Had the window gone behind another during the check: a silent output then says it was the focus, not the sound.)
	if (!FApp::HasFocus()) { UE_LOG(LogDeadIron, Display, TEXT("sound: the check's window was behind another window when it ended")); }
	if (Bad.Num() == 0) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS sound:%s: %s"), *Map, *Detail); }
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED sound:%s: %s; %s"), *Map, *FString::Join(Bad, TEXT("; ")), *Detail); }
}

// ---------------------------------------------------------------- the subsystem

void UDIAmbienceSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_DedicatedServer) return;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	InWorld.SpawnActor<ADIAmbience>(ADIAmbience::StaticClass(), FTransform::Identity, Params);
	if (ADISoundCheck::IsAsked() && InWorld.GetNetMode() != NM_Client && !DISoundCheckRun::bVerdict)
	{
		float Wait = 12.f;
		FParse::Value(FCommandLine::Get(), TEXT("DISoundCheck="), Wait);
		Wait = FMath::Max(5.f, Wait);
		// (Once a run: a level loaded after the first carries the same check on, by the same clock.)
		if (DISoundCheckRun::StartedAt < 0.0) { UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: sound in %.0f s"), Wait); }
		// (Deferred, so its wait is set before its BeginPlay starts the clock.)
		if (ADISoundCheck* T = InWorld.SpawnActorDeferred<ADISoundCheck>(ADISoundCheck::StaticClass(), FTransform::Identity))
		{
			T->SetFlags(RF_Transient);
			T->WaitSeconds = Wait;
			T->FinishSpawning(FTransform::Identity);
		}
	}
}
