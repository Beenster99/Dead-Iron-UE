#include "TruckSound/DITruckSound.h"
#include "Game/DISoundBank.h"

#include "Sim/Vehicle/RunningGear.h"
#include "Game/DISoundReach.h"

#include <cmath>
#include <string>

#include "Components/AudioComponent.h"
#include "DeadIron.h"
#include "Fix/DIEngineAudio.h"
#include "Fix/DIFixTypes.h"
#include "Misc/Paths.h"
#include "Sim/TruckSound/Pieces.h"
#include "Sim/Vehicle/Ground.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Vehicle/VehicleSpec.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"

namespace DITruckSoundDetail
{
// Dead Iron's config.audio.engine.pipes.gain, .turbo, .miss; config.audio.chassis.cab; the Ranger's mass (her size).
constexpr float PipesGain = 0.6f, TurboShare = 0.7f, Miss = 0.15f;
constexpr float CabAir = 0.4f, CabCut = 700.f, CabStructure = 1.5f, CabOutside = 0.6f;
constexpr double RefMass = 7000.0;

void LowPass(double C[5], double Hz, double Rate, double QDb)
{
	// (Web Audio's lowpass: its Q in dB.)
	const double W0 = 2.0 * UE_DOUBLE_PI * FMath::Clamp(Hz, 10.0, Rate * 0.45) / Rate, Cs = FMath::Cos(W0), Al = FMath::Sin(W0) / (2.0 * FMath::Pow(10.0, QDb / 20.0));
	const double A0 = 1.0 + Al;
	C[0] = (1.0 - Cs) / 2.0 / A0;
	C[1] = (1.0 - Cs) / A0;
	C[2] = C[0];
	C[3] = -2.0 * Cs / A0;
	C[4] = (1.0 - Al) / A0;
}

void ToPcm(const TArray<float>& In, int32 N, TArray<uint8>& OutAudio, std::atomic<float>& Rms, std::atomic<int64>& Frames)
{
	OutAudio.SetNumUninitialized(N * int32(sizeof(int16)));
	int16* Out = reinterpret_cast<int16*>(OutAudio.GetData());
	double Sum = 0;
	for (int32 i = 0; i < N; i++)
	{
		const float V = FMath::Clamp(In[i], -1.f, 1.f);
		Sum += double(V) * V;
		Out[i] = int16(V * 32767.f);
	}
	Rms.store(N ? float(FMath::Sqrt(Sum / N)) : 0.f);
	Frames.fetch_add(N);
}
} // namespace DITruckSoundDetail
using namespace DITruckSoundDetail;

// ---------------------------------------------------------------- her engine bay

UDITruckEngineVoice::UDITruckEngineVoice(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	SetSampleRate(Rate);
	NumChannels = 1;
	SoundGroup = SOUNDGROUP_Default;
	Duration = INDEFINITELY_LOOPING_DURATION;
	bLooping = true;
}

void UDITruckEngineVoice::Setup(int32 Cylinders, double MaxRpm, const FString& Kind, uint32 Seed)
{
	FScopeLock L(&Lock);
	const std::string K = TCHAR_TO_UTF8(*Kind.ToLower());
	Pipes = MakeUnique<DeadIronSim::FPipesVoice>(double(Rate), Cylinders, MaxRpm, DeadIronSim::PipesSize(K), DeadIronSim::ExhaustVoice(K), Seed | 1u);
	Layers = MakeUnique<DeadIronSim::FTruckLayers>(double(Rate), (Seed * 2654435761u) | 1u);
	Faults = MakeUnique<DeadIronSim::FFaultLayers>(double(Rate), (Seed * 40503u) | 1u);
	Faults->SetGrains(UDITruckSound::FaultGrains());
	Layers->SetRecorded(UDITruckSound::RecordedLayers());
}

void UDITruckEngineVoice::Feed(float Rpm, float Load, float Boost, float Fire, const DeadIronSim::FLayerFeed& F, float Dt)
{
	FScopeLock L(&Lock);
	if (Pipes) Pipes->Set(Rpm, Load, Boost, Fire);
	if (Layers) Layers->Set(F, Dt);
}

void UDITruckEngineVoice::FeedFaults(const DeadIronSim::FFaultNoise& Noise, float Rpm, float Load, bool bRunning, float Temp, float Dt, int32 Cylinders)
{
	FScopeLock L(&Lock);
	if (Faults) Faults->Set(Noise, Rpm, Load, bRunning, Temp, Dt, Cylinders);
}

void UDITruckEngineVoice::SetListen(const DeadIronSim::FListenMix& Mix)
{
	FScopeLock L(&Lock);
	if (Faults) Faults->SetFocus(Mix.Faults);
	Muffle.Set(Mix.Layers, Mix.LayersTone);
}

void UDITruckEngineVoice::FaultMissed()
{
	FScopeLock L(&Lock);
	if (Faults) Faults->Missed();
}

void UDITruckEngineVoice::Shot(DeadIronSim::EShot Kind, float Mag)
{
	FScopeLock L(&Lock);
	if (Layers) Layers->Shot(Kind, Mag);
}

int32 UDITruckEngineVoice::OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples)
{
	Buf.SetNumUninitialized(NumSamples);
	{
		FScopeLock L(&Lock);
		if (Pipes && bPipesOn.load())
		{
			Pipes->Render(Buf.GetData(), NumSamples);
			for (int32 i = 0; i < NumSamples; i++) Buf[i] *= PipesGain;
		}
		else
			FMemory::Memzero(Buf.GetData(), NumSamples * sizeof(float));
		if (Layers) Layers->Render(Buf.GetData(), NumSamples);
		// (A listening rod on her: her layers as heard down it. The faults go on after, clear: Sim/TruckSound/Listen.h.)
		Muffle.Run(Buf.GetData(), NumSamples);
		// (Her engine's faults, D3: over her own sounds, never instead of them.)
		if (Faults) Faults->Render(Buf.GetData(), NumSamples);
	}
	ToPcm(Buf, NumSamples, OutAudio, Rms, Frames);
	return NumSamples;
}

// ---------------------------------------------------------------- the ground under her

UDITruckGroundVoice::UDITruckGroundVoice(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	SetSampleRate(Rate);
	NumChannels = 1;
	SoundGroup = SOUNDGROUP_Default;
	Duration = INDEFINITELY_LOOPING_DURATION;
	bLooping = true;
}

void UDITruckGroundVoice::Setup(double Size, double CreakSize, uint32 Seed)
{
	FScopeLock L(&Lock);
	Ground = MakeUnique<DeadIronSim::FGroundVoice>(double(Rate), Size, CreakSize, UDITruckSound::Pieces(), Seed | 1u);
	Ground->SetRecorded(UDITruckSound::RecordedGround());
}

void UDITruckGroundVoice::Feed(const DeadIronSim::FFeel& F, float Inside)
{
	FScopeLock L(&Lock);
	Shut = FMath::Clamp(Inside, 0.f, 1.f);
	if (Ground) Ground->Set(F);
}

int32 UDITruckGroundVoice::OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples)
{
	Air.SetNumUninitialized(NumSamples);
	Str.SetNumUninitialized(NumSamples);
	float Want = 0.f;
	{
		FScopeLock L(&Lock);
		Want = Shut;
		if (Ground) Ground->Render(Air.GetData(), Str.GetData(), NumSamples);
		else
		{
			FMemory::Memzero(Air.GetData(), NumSamples * sizeof(float));
			FMemory::Memzero(Str.GetData(), NumSamples * sizeof(float));
		}
	}
	// Her cab's walls, to you inside her (Dead Iron's cabWalls: two lowpasses closing to 700 Hz, the air's share down
	// to 0.4); what comes through her frame up from 0.6 to 1.5.
	ShutNow += (Want - ShutNow) * FMath::Min(1.f, float(NumSamples) / (0.08f * Rate));
	const double Cut = 20000.0 * FMath::Pow(double(CabCut) / 20000.0, double(ShutNow));
	double C[5];
	LowPass(C, Cut, Rate, 0.6);
	const float AirG = 1.f + (CabAir - 1.f) * ShutNow, StrG = CabOutside + (CabStructure - CabOutside) * ShutNow;
	for (int32 i = 0; i < NumSamples; i++)
	{
		double X = Air[i];
		if (ShutNow > 0.001f)
			for (double* S : Walls)
			{
				const double Y = C[0] * X + C[1] * S[0] + C[2] * S[1] - C[3] * S[2] - C[4] * S[3];
				S[1] = S[0];
				S[0] = X;
				S[3] = S[2];
				S[2] = FMath::Abs(Y) < 1e-15 ? 0.0 : Y;
				X = Y;
			}
		Air[i] = float(X) * AirG + Str[i] * StrG;
	}
	ToPcm(Air, NumSamples, OutAudio, Rms, Frames);
	return NumSamples;
}

// ---------------------------------------------------------------- the component

UDITruckSound::UDITruckSound()
{
	PrimaryComponentTick.bCanEverTick = false;
}

const DeadIronSim::FChassisPieces* UDITruckSound::Pieces()
{
	static TUniquePtr<DeadIronSim::FChassisPieces> Loaded;
	static bool bTried = false;
	if (!bTried)
	{
		bTried = true;
		Loaded = MakeUnique<DeadIronSim::FChassisPieces>();
		const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sounds/DeadIron"));
		std::string Why;
		const bool bAll = DeadIronSim::LoadChassisPieces(TCHAR_TO_UTF8(*Dir), *Loaded, &Why);
		int32 N = 0;
		for (const DeadIronSim::FPieceSet& S : Loaded->Sets) N += int32(S.N.size());
		if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] truck sound: %d recorded creak and hit pieces read from %s"), N, *Dir); }
		else { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] truck sound: the recorded creaks and hits are not all there (%s): %s"), *Dir, UTF8_TO_TCHAR(Why.c_str())); }
		if (N == 0) Loaded.Reset();
	}
	return Loaded.Get();
}

const DeadIronSim::FRecordedLayers* UDITruckSound::RecordedLayers()
{
	static TUniquePtr<DeadIronSim::FRecordedLayers> Loaded;
	static bool bTried = false;
	if (!bTried)
	{
		bTried = true;
		Loaded = MakeUnique<DeadIronSim::FRecordedLayers>();
		const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sounds/Truck"));
		std::string Why;
		if (DeadIronSim::LoadRecordedLayers(TCHAR_TO_UTF8(*Dir), *Loaded, &Why)) { UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] truck sound: recorded layers read from %s"), *Dir); }
		else { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] truck sound: the recorded layers are not all there (%s): %s"), *Dir, UTF8_TO_TCHAR(Why.c_str())); }
		if (!Loaded->Any()) Loaded.Reset();
	}
	return Loaded.Get();
}

const DeadIronSim::FRecordedGround* UDITruckSound::RecordedGround()
{
	static TUniquePtr<DeadIronSim::FRecordedGround> Loaded;
	static bool bTried = false;
	if (!bTried)
	{
		bTried = true;
		Loaded = MakeUnique<DeadIronSim::FRecordedGround>();
		const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sounds/Ground"));
		std::string Why;
		if (DeadIronSim::LoadRecordedGround(TCHAR_TO_UTF8(*Dir), *Loaded, &Why)) { UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] truck sound: recorded ground read from %s"), *Dir); }
		else { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] truck sound: the recorded ground is not all there (%s): %s"), *Dir, UTF8_TO_TCHAR(Why.c_str())); }
		if (!Loaded->Any()) Loaded.Reset();
	}
	return Loaded.Get();
}

const DeadIronSim::FFaultGrains* UDITruckSound::FaultGrains()
{
	static TUniquePtr<DeadIronSim::FFaultGrains> Loaded;
	static bool bTried = false;
	if (!bTried)
	{
		bTried = true;
		Loaded = MakeUnique<DeadIronSim::FFaultGrains>();
		const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sounds/Faults"));
		std::string Why;
		if (DeadIronSim::LoadFaultGrains(TCHAR_TO_UTF8(*Dir), *Loaded, &Why)) { UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] truck sound: fault hints read from %s"), *Dir); }
		else { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] truck sound: the fault hints are not all there (%s): %s"), *Dir, UTF8_TO_TCHAR(Why.c_str())); }
		if (!Loaded->Any()) Loaded.Reset();
	}
	return Loaded.Get();
}

UAudioComponent* UDITruckSound::Place(USoundWaveProcedural* Wave, FName Name, DeadIronSim::EReach Reach)
{
	if (!Wave || !GetOwner()) return nullptr;
	UAudioComponent* A = NewObject<UAudioComponent>(GetOwner(), Name);
	A->SetupAttachment(this);
	A->bAutoActivate = false;
	DISoundReach::Apply(A, Reach);
	A->SetSound(Wave);
	A->RegisterComponent();
	A->Play();
	return A;
}

void UDITruckSound::Build(const ADITruck* T)
{
	bBuilt = true;
	const DeadIronSim::TruckSim* Sim = T ? T->Sim() : nullptr;
	if (!Sim || !GetWorld() || !GetWorld()->IsGameWorld()) return;
	const DeadIronSim::VehicleSpec& Sp = Sim->Spec();
	const uint32 Seed = (uint32(FPlatformTime::Cycles()) ^ uint32(GetTypeHash(T->GetName()))) | 1u;
	// (Named for the settings, Game/DISettings.cpp: "DIEngineAudio..." plays at the engines' volume, the rest at the effects'.)
	EngineV = NewObject<UDITruckEngineVoice>(this, MakeUniqueObjectName(this, UDITruckEngineVoice::StaticClass(), TEXT("DIEngineAudioPipes")));
	EngineV->Setup(Sp.Engine.Cylinders, Sp.Engine.MaxRpm, UTF8_TO_TCHAR(Sp.Id.c_str()), Seed);
	const double Heft = (Sp.Mass > 0 ? Sp.Mass : RefMass) / RefMass;
	GroundV = NewObject<UDITruckGroundVoice>(this, MakeUniqueObjectName(this, UDITruckGroundVoice::StaticClass(), TEXT("DITruckGround")));
	GroundV->Setup(FMath::Clamp(std::cbrt(Heft), 0.75, 1.9), FMath::Clamp(std::cbrt(Heft), 0.6, 2.0), Seed * 2246822519u);
	EngineComp = Place(EngineV, TEXT("TruckSound_Engine"), DeadIronSim::EReach::Engine);
	GroundComp = Place(GroundV, TEXT("TruckSound_Ground"), DeadIronSim::EReach::Ground);
	LastAt = T->GetActorLocation();
}

void UDITruckSound::OnUnregister()
{
	if (EngineComp) EngineComp->DestroyComponent();
	if (GroundComp) GroundComp->DestroyComponent();
	EngineComp = GroundComp = nullptr;
	bInCab = false;
	Super::OnUnregister();
}

void UDITruckSound::Shot(DeadIronSim::EShot Kind, float Mag)
{
	// The soundscape's recording of it where there is one (Game/DISoundBank), placed at her; else her engine voice's
	// (Sim/TruckSound/Layers), which plays her own recorded takes for the solenoid's click and clunk, a stall and the
	// cooling ticks (Data/Sounds/Truck).
	using DeadIronSim::EShot;
	const TCHAR* Name = nullptr;
	switch (Kind)
	{
	case EShot::Lever: Name = TEXT("lever"); break;
	case EShot::WinchSlip: Name = TEXT("winch_slip"); break;
	case EShot::Crunch: Name = TEXT("crunch"); break;
	case EShot::Hook: Name = TEXT("hook"); break;
	case EShot::Crack: Name = TEXT("crack"); break;
	case EShot::Dig: Name = TEXT("dig"); break;
	case EShot::Ratchet: Name = TEXT("ratchet"); break;
	case EShot::Clink: Name = TEXT("clink"); break;
	case EShot::Squeal: Name = TEXT("squeal"); break;
	case EShot::Tink: Name = TEXT("tink"); break;
	case EShot::Squirt: Name = TEXT("squirt"); break;
	case EShot::Wheeze: Name = TEXT("wheeze"); break;
	case EShot::PumpWhoosh: Name = TEXT("pump_whoosh"); break;
	// (EShot::TyreHiss has no bank: the let-down hiss is a looping voice of its own, UDIFixHands::UpdateHiss, and this
	// computed breath is only its stand-in before the recording is imported.)
	case EShot::Probe: Name = TEXT("probe"); break;
	case EShot::Scrub: Name = TEXT("scrub"); break;
	case EShot::Spray: Name = TEXT("spray"); break;
	case EShot::Prime: Name = TEXT("prime"); break;
	case EShot::Take: Name = TEXT("take"); break;
	case EShot::SpitAir: Name = TEXT("spit_air"); break;
	case EShot::SpitFroth: Name = TEXT("spit_froth"); break;
	case EShot::SpitFuel: Name = TEXT("spit_fuel"); break;
	default: break;
	}
	const FVector At = EngineComp ? EngineComp->GetComponentLocation() : (GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector);
	if (Name && DISoundBank::Play(this, Name, At, FMath::Clamp(Mag, 0.3f, 2.f))) return;
	if (EngineV) EngineV->Shot(Kind, Mag);
}

void UDITruckSound::OnTruckEvents(int32 Events)
{
	using namespace DeadIronSim;
	// (Dead Iron's: the solenoid's click and clunk computed, a stall or a boil a dull thump, the winch slipping.)
	if (Events & EvClick) Shot(EShot::Click);
	if (Events & EvClunk) Shot(EShot::Clunk);
	if (Events & (EvStall | EvOverheat)) Shot(EShot::Stall);
	if (Events & EvWinchSlip) Shot(EShot::WinchSlip);
	// (Docs/RunningGear.md) A worn universal joint taking up, and a worn synchro letting her jump out of gear.
	if (Events & EvDriveClunk) Shot(EShot::Clunk, 0.7f);
	if (Events & EvJumpOut) Shot(EShot::Clunk, 1.0f);
	// (V3 M8, Docs/V3.md) The Surveyor III's air governor blowing off, and its brake valve's puff as the pedal comes up.
	if (Events & EvAirBlow) Shot(EShot::AirBlow);
	if (Events & EvAirRelease) Shot(EShot::AirRelease);
}

void UDITruckSound::Feed(const ADITruck* T, const FDIFixView& Seen, UDIEngineAudio* Recorded, float Dt)
{
	if (!T || Dt <= 0.f) return;
	if (!bBuilt) Build(T);
	if (!EngineV || !GroundV) return;
	const DeadIronSim::TruckSim* Sim = T->Sim();
	if (!Sim) return;
	const DeadIronSim::VehicleSpec& Sp = Sim->Spec();
	const DeadIronSim::TruckState* St = T->SimState();   // (the host's own: what only the host knows)
	const FDITruckSnap& Snap = T->ShownSnap();
	const FDITruckControls& C = Snap.Controls;
	const TArray<FDIDrawnWheel>& Drawn = T->Wheels();
	const float Rpm = FMath::Abs(Snap.Rpm);
	const bool bRunning = Snap.bRunning;
	if (Recorded && RecordedV.Get() != Recorded)
	{
		RecordedV = Recorded;
		// (10 Dec 2026, the person: every sound from ElevenLabs) her recorded loops carry her engine alone, at their
		// full level: the computed pipes are never heard (Docs/Sound.md "Every sound is ElevenLabs'").
		Recorded->SetPiped(false);
	}
	EngineV->SetPipesOn(false);

	// ---- her pipes: revs, the fuel, the turbo's boost, how much of her fires ----
	float Fire = 0.f;
	if (bRunning)
	{
		bool bMiss = false;
		if (St) bMiss = !St->Engine.Hit;
		else if (Seen.Rough > 0.01f && FMath::FRand() < Seen.Rough * 0.5f) bMiss = true;
		Fire = bMiss ? Miss : 1.f;
		if (bMiss) EngineV->FaultMissed();
	}
	float Boost = 0.f;
	if (St) Boost = float(St->Engine.Turbo * St->Engine.Turbo);
	else if (Sp.Engine.Turbo.Gain > 0 && Sp.Engine.Turbo.FullRpm > Sp.Engine.Turbo.SpoolRpm)
	{
		const float S = FMath::Clamp(float((Rpm - Sp.Engine.Turbo.SpoolRpm) / (Sp.Engine.Turbo.FullRpm - Sp.Engine.Turbo.SpoolRpm)), 0.f, 1.f) * (bRunning ? Seen.Rack : 0.f);
		Boost = S * S;
	}

	// ---- the smaller noises ----
	DeadIronSim::FLayerFeed L;
	L.Rpm = Rpm;
	L.Fuel = bRunning ? Seen.Rack : 0.f;
	L.Rough = Seen.Rough;
	L.Torque = St ? St->Engine.Torque : (bRunning && C.Gear != 0 ? Seen.Rack * 400.0 : 0.0);
	L.bRunning = bRunning;
	L.Cylinders = Sp.Engine.Cylinders;
	L.Speed = Snap.Speed;
	L.ShaftPerMetre = Sp.Wheel.Radius > 0 ? Sp.Gearbox.Axle / (2.0 * UE_DOUBLE_PI * Sp.Wheel.Radius) : 0.0;
	if (const DeadIronSim::RecordedKind* RK = UDIEngineAudio::Recorded().KindOf(Sp.Id)) L.WhineLevel = RK->Whine;
	L.Temp = Seen.Temp;
	{
		std::vector<DeadIronSim::FSquealWheel> Q;
		for (int32 i = 0; i < Snap.Spin.Num(); i++)
		{
			const double Rusted = St && i < int32(St->Wheels.size()) ? St->Wheels[i].Seized : 0.0;
			Q.push_back({FMath::Max3(double(C.Brake), i >= 2 && C.bHandbrake ? 1.0 : 0.0, Rusted), double(Snap.Spin[i])});
		}
		L.Squeal = DeadIronSim::BrakeSqueal(Q, Sp.Wheel.Radius);
	}
	// (V4: air horns, a vehicle upgrade, sound from the compressor's air while she runs, louder and lower.)
	L.Horn = Sp.Horn.Air ? DeadIronSim::AirHornShare(C.bHorn, C.bMaster, bRunning) : DeadIronSim::HornShare(C.bHorn, C.bMaster, Seen.Volts, Sp.Electrics.RestVolts1);
	L.HornLevel = Sp.Horn.Level;
	L.HornPitch = Sp.Horn.Pitch;
	L.bBowl = Seen.bDrainOpen && Seen.DrainOut != EDIOutSeen::Nothing;
	L.bCracked = Seen.bCracked;
	L.bOilRun = St && St->Systems.FilterOff && St->Systems.OilLevel > 0.005;
	L.OilLevel = St ? St->Systems.OilLevel : 0.0;
	PourFor -= Dt;
	L.bPouring = PourFor > 0.f;
	// (Docs/RunningGear.md) Her running gear's faults as extra layers, where her sim runs (the host): a sound
	// truck feeds zeros and they add nothing.
	if (St)
	{
		namespace RG = DeadIronSim::RunningGear;
		const int32 NW = FMath::Min(int32(St->Wheels.size()), 6);
		double Hub = 0, Shoes = 0;
		for (int32 i = 0; i < NW; i++)
		{
			if (!St->IsGone(RG::HubPlace(i).c_str())) Hub = FMath::Max(Hub, St->FaultIn(RG::HubPlace(i).c_str(), "worn"));
			if (!St->IsGone(RG::ShoesPlace(i).c_str())) Shoes = FMath::Max(Shoes, St->FaultIn(RG::ShoesPlace(i).c_str(), "worn"));
		}
		auto Dry = [](double Level) { return FMath::Clamp((0.65 - Level) / 0.65, 0.0, 1.0); };
		double Axle = 1;
		for (int32 a = 1; a * 2 < NW && a < 3; a++) Axle = FMath::Min(Axle, RG::AxleLevel(*St, a));
		L.FaultRumble = Hub;
		L.FaultGearWhine = St->Gear != 0 ? Dry(RG::GearboxLevel(*St)) : 0.0;
		L.FaultAxleWhine = Dry(Axle);
		L.FaultRelease = RG::ReleaseNoise(*St);
		L.FaultGrind = FMath::Abs(Snap.Speed) > 0.5 ? Shoes * FMath::Clamp(double(C.Brake), 0.0, 1.0) : 0.0;
		// (V3 M8) The Surveyor III's air brakes: zero on every other truck.
		L.AirLeak = RG::AirHiss(Sp, *St);
		L.AirPump = RG::AirPump(Sp, *St);
		L.bAirBuzzer = RG::AirLowBuzzer(Sp, *St, C.bMaster);
		// (V3 M8) A bent propeller shaft's drone, by her rear wheels' spin.
		L.FaultShaft = St->Wheels.size() > 2 ? RG::ShaftShake(*St, St->Wheels[2].Omega) : 0.0;
	}
	// ---- a listening rod held on her by this machine's player (the person, 16 Dec 2026): that spot up close ----
	ListenFor = FMath::Max(0.f, ListenFor - Dt);
	Listen = DeadIronSim::ListenToward(Listen, DeadIronSim::ListenMix(Listening()), Dt);
	EngineV->SetListen(Listen);
	if (Recorded) Recorded->SetListen(float(Listen.Engine), float(Listen.Tone));
	L.FaultRelease *= Listen.Release;
	L.FaultGearWhine *= Listen.GearWhine;
	L.AirLeakNear = Listen.AirLeak;
	L.AirPumpNear = Listen.AirPump;
	EngineV->Feed(Rpm, bRunning ? Seen.Rack : 0.f, Boost * TurboShare, Fire, L, Dt);
	{
		DeadIronSim::FFaultNoise N;
		N.Knock = Seen.NoiseKnock, N.Tap = Seen.NoiseTap, N.Whine = Seen.NoiseWhine;
		N.Slip = Seen.NoiseSlip, N.Hiss = Seen.NoiseHiss, N.Puff = Seen.NoisePuff;
		N.Nail = Seen.NoiseNail, N.Gasket = Seen.NoiseGasket, N.Spark = Seen.NoiseSpark, N.Lean = Seen.NoiseLean, N.Rich = Seen.NoiseRich;
		EngineV->FeedFaults(N, Rpm, bRunning ? Seen.Rack : 0.f, bRunning, Seen.Temp, Dt, Sp.Engine.Cylinders);
	}

	// ---- her levers and switches, and her gear lever's clunk (every machine sees her controls change) ----
	if (bHadControls)
	{
		// (A kind whose gears take their time, Shift.inl, clunks as the gear goes in: UDIEngineAudio::OnTruckEvents. Into
		// neutral, and on a kind with no pause, as the lever moves.)
		if (C.Gear != LastGear && Recorded && (C.Gear == 0 || Sp.Gearbox.ShiftTime <= 0)) Recorded->PlayGear(C.Gear == 0 ? 0.4f : 1.f);
		if (C.bHandbrake != bLastHandbrake || C.Range != LastRange || C.bFourWD != bLastFourWD || C.bDiffLock != bLastDiffLock || C.Ctis != LastCtis)
			Shot(DeadIronSim::EShot::Lever);
	}
	bHadControls = true;
	LastGear = C.Gear;
	LastRange = C.Range;
	bLastHandbrake = C.bHandbrake;
	bLastFourWD = C.bFourWD;
	bLastDiffLock = C.bDiffLock;
	LastCtis = C.Ctis;

	// ---- the ground under her, her springs and body ----
	DeadIronSim::FChassisIn In;
	In.MinLength = Sp.Suspension.MinLength;
	In.MaxLength = Sp.Suspension.HangLength();
	In.bTracked = Sp.Tracked;
	for (int32 i = 0; i < Snap.Spring.Num(); i++)
	{
		DeadIronSim::FChassisWheel W;
		W.Length = Snap.Spring[i];
		const bool bHost = St && i < int32(St->Wheels.size());
		W.bContact = bHost ? St->Wheels[i].Contact : (Drawn.IsValidIndex(i) ? Drawn[i].bContact : true);
		W.Slip = bHost ? St->Wheels[i].Slip : (Drawn.IsValidIndex(i) ? Drawn[i].Slip : 0.0);
		W.Soft = bHost ? St->Wheels[i].Soft : (Drawn.IsValidIndex(i) ? Drawn[i].Soft : 0.0);
		// (A client has no load: the spring's squeeze stands in for it, as much as it is to her standing weight.)
		W.Load = bHost ? St->Wheels[i].Load : (W.bContact ? 50000.0 * FMath::Max(0.0, In.MaxLength - W.Length) : 0.0);
		In.Wheels.push_back(W);
	}
	// How fast each hub came down since the last frame: a wheel lands as hard as it came down, so a wheel
	// hanging at the ground (her up on her own legs) touching again is no bang.
	In.bHubSpeed = Dt > 0.f && Drawn.Num() == int32(In.Wheels.size()) && LastHubZ.Num() == Drawn.Num();
	for (int32 i = 0; i < int32(In.Wheels.size()) && In.bHubSpeed; i++)
		In.Wheels[i].Drop = FMath::Clamp((LastHubZ[i] - Drawn[i].Hub.Z) / 100.0 / Dt, -20.0, 20.0);
	LastHubZ.SetNum(Drawn.Num());
	for (int32 i = 0; i < Drawn.Num(); i++) LastHubZ[i] = Drawn[i].Hub.Z;
	In.Speed = Snap.Speed;
	In.Side = FVector::DotProduct(FVector(Snap.Vel), T->GetActorRightVector()) / 100.0;
	In.Torque = St ? St->Engine.Torque : 0.0;
	In.bLocked = St && St->Engine.Locked;
	if (St)
		for (const DeadIronSim::TruckState::Spot& S : St->Scrape) In.Touching += S.Set ? 1 : 0;
	SurfaceIn -= Dt;
	if (SurfaceIn <= 0.f)
	{
		SurfaceIn = 0.25f;
		if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
		{
			const DeadIronSim::V3 P = DITruckFrame::FromUnreal(T->GetActorLocation());
			Surface = Trucks->GroundAround(P.y).Surface(P.x, P.z);
		}
	}
	In.Surface = Surface;
	In.Age = St ? FMath::Clamp(St->OwnWear, 0.0, 1.0) : 0.5;
	In.CargoKg = St ? St->Cargo : 0.0;
	const FVector At = T->GetActorLocation();
	In.Moved = FVector::Dist(At, LastAt) / 100.0;
	LastAt = At;
	Feel = Tracker.Update(In, Dt);
	const float Inside = T->IsLocallyControlled() && T->InCabView() ? 1.f : 0.f;
	GroundV->Feed(Feel, Inside);
	// (0.18.0) To you in her cab, her pipes and her running gear all round you, not panned from her middle.
	if ((Inside > 0.5f) != bInCab)
	{
		bInCab = Inside > 0.5f;
		if (EngineComp) DISoundReach::SetInCab(EngineComp, DeadIronSim::EReach::Engine, bInCab);
		if (GroundComp) DISoundReach::SetInCab(GroundComp, DeadIronSim::EReach::Ground, bInCab);
	}
}
